#include <zlib.h>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {
template <typename T>
void writeLe(std::ostream& out, T value) {
    for (size_t i = 0; i < sizeof(T); ++i) {
        const auto byte = static_cast<char>((static_cast<uint64_t>(value) >> (i * 8)) & 0xFFu);
        out.put(byte);
    }
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: netch_pack <input_dir> <output_npk>\n";
        return 1;
    }
    std::error_code ec;
    const auto toU8Path = [](const char* s) {
        return fs::path(std::u8string(reinterpret_cast<const char8_t*>(s)));
    };
    const fs::path inputRoot = fs::weakly_canonical(toU8Path(argv[1]), ec);
    if (ec || !fs::is_directory(inputRoot)) {
        std::cerr << "Invalid input directory: " << argv[1] << "\n";
        return 1;
    }

    struct Entry {
        std::string relPath;
        fs::path fullPath;
        uint64_t rawSize{};
    };
    std::vector<Entry> entries;
    for (const auto& item : fs::recursive_directory_iterator(inputRoot, ec)) {
        if (ec) {
            std::cerr << "Failed iterating directory: " << ec.message() << "\n";
            return 1;
        }
        if (!item.is_regular_file()) continue;
        const auto rel = item.path().lexically_relative(inputRoot).generic_u8string();
        std::string relStr(rel.begin(), rel.end());
        if (relStr == "Netch.lnk" || relStr == "Uninstall.exe" || relStr == "install-manifest.txt") continue;
        entries.push_back({std::move(relStr), item.path(), item.file_size()});
    }

    const fs::path outPath = toU8Path(argv[2]);
    fs::create_directories(outPath.parent_path(), ec);
    std::ofstream out(outPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        std::cerr << "Failed opening output file: " << argv[2] << "\n";
        return 1;
    }

    out.write("NPAK", 4);
    writeLe<uint32_t>(out, static_cast<uint32_t>(entries.size()));

    uint64_t totalRaw = 0;
    uint64_t totalCompressed = 0;
    for (const auto& entry : entries) {
        std::ifstream in(entry.fullPath, std::ios::binary);
        if (!in) {
            std::cerr << "Failed reading file: " << entry.relPath << "\n";
            return 1;
        }
        std::vector<Bytef> raw(static_cast<size_t>(entry.rawSize));
        if (!raw.empty() && !in.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(raw.size()))) {
            std::cerr << "Short read on: " << entry.relPath << "\n";
            return 1;
        }

        uLongf bound = compressBound(static_cast<uLong>(raw.size()));
        std::vector<Bytef> compressed(bound);
        if (compress2(compressed.data(), &bound, raw.empty() ? reinterpret_cast<const Bytef*>("") : raw.data(),
                      static_cast<uLong>(raw.size()), 6) != Z_OK) {
            std::cerr << "zlib compress2 failed on: " << entry.relPath << "\n";
            return 1;
        }
        compressed.resize(bound);

        if (entry.relPath.size() > 65535) {
            std::cerr << "Relative path too long: " << entry.relPath << "\n";
            return 1;
        }
        writeLe<uint16_t>(out, static_cast<uint16_t>(entry.relPath.size()));
        writeLe<uint64_t>(out, entry.rawSize);
        writeLe<uint64_t>(out, static_cast<uint64_t>(compressed.size()));
        out.write(entry.relPath.data(), static_cast<std::streamsize>(entry.relPath.size()));
        if (!compressed.empty()) {
            out.write(reinterpret_cast<const char*>(compressed.data()), static_cast<std::streamsize>(compressed.size()));
        }
        totalRaw += entry.rawSize;
        totalCompressed += compressed.size();
    }
    if (!out) {
        std::cerr << "Failed flushing archive\n";
        return 1;
    }
    std::cout << "Packed " << entries.size() << " files (" << (totalRaw / (1024 * 1024)) << " MB -> "
              << (totalCompressed / (1024 * 1024)) << " MB)\n";
    return 0;
}
