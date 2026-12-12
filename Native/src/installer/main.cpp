#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int kPayloadResId = 101;
constexpr wchar_t kAppName[] = L"Netch";
constexpr wchar_t kAppVersion[] = L"3.0.0";
constexpr wchar_t kUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Netch";
constexpr wchar_t kSettingsKey[] = L"Software\\Netch\\NetchNative";

constexpr int kIdPathEdit = 1001;
constexpr int kIdBrowseBtn = 1002;
constexpr int kIdSpaceLabel = 1003;
constexpr int kIdDesktopChk = 1004;
constexpr int kIdStartMenuChk = 1005;
constexpr int kIdLaunchChk = 1006;
constexpr int kIdInstallBtn = 1007;
constexpr int kIdCancelBtn = 1008;
constexpr int kIdProgress = 1009;
constexpr int kIdStatusLabel = 1010;
constexpr int kIdDetailLabel = 1011;

constexpr UINT kMsgProgress = WM_APP + 1;
constexpr UINT kMsgFinished = WM_APP + 2;

struct InstallOptions {
    std::wstring installDir;
    bool createDesktop = true;
    bool createStartMenu = true;
    bool launchAfter = true;
    bool silent = false;
    bool uninstall = false;
    bool elevated = false;
};

struct ProgressPayload {
    int percent = 0;
    std::wstring status;
};

struct FinishedPayload {
    bool ok = false;
    std::wstring message;
};

struct ArchiveEntry {
    std::string relPath;
    uint64_t rawSize = 0;
    const uint8_t* compressed = nullptr;
    uint64_t compressedSize = 0;
};

struct ArchiveView {
    std::vector<ArchiveEntry> entries;
    uint64_t totalRawBytes = 0;
};

std::wstring utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int len = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring wide(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), len);
    return wide;
}

std::wstring getSelfPath() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0) return {};
        if (len < buf.size() - 1) {
            buf.resize(len);
            return buf;
        }
        buf.resize(buf.size() * 2);
    }
}

bool isSafeRelativePath(const std::string& rel) {
    if (rel.empty() || rel.front() == '/' || rel.front() == '\\') return false;
    if (rel.find(':') != std::string::npos || rel.find('\\') != std::string::npos) return false;
    size_t start = 0;
    while (start <= rel.size()) {
        const size_t slash = rel.find('/', start);
        const size_t end = (slash == std::string::npos) ? rel.size() : slash;
        const auto part = rel.substr(start, end - start);
        if (part.empty() || part == "." || part == "..") return false;
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return true;
}

template <typename T>
bool readLe(const uint8_t*& cur, const uint8_t* end, T& out) {
    if (static_cast<size_t>(end - cur) < sizeof(T)) return false;
    uint64_t val = 0;
    for (size_t i = 0; i < sizeof(T); ++i) {
        val |= static_cast<uint64_t>(cur[i]) << (i * 8);
    }
    cur += sizeof(T);
    out = static_cast<T>(val);
    return true;
}

bool loadEmbeddedArchive(ArchiveView& view, std::wstring& err) {
    const HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(kPayloadResId), RT_RCDATA);
    if (!res) {
        err = L"安装包资源损坏（未找到 PAYLOAD）";
        return false;
    }
    const DWORD size = SizeofResource(nullptr, res);
    const HGLOBAL mem = LoadResource(nullptr, res);
    const auto* data = mem ? static_cast<const uint8_t*>(LockResource(mem)) : nullptr;
    if (!data || size < 8 || std::string(reinterpret_cast<const char*>(data), 4) != "NPAK") {
        err = L"安装包载荷格式无效";
        return false;
    }

    const uint8_t* cur = data + 4;
    const uint8_t* end = data + size;
    uint32_t count = 0;
    if (!readLe(cur, end, count) || count == 0) {
        err = L"安装包文件列表为空或已损坏";
        return false;
    }

    view.entries.reserve(count);
    view.totalRawBytes = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint16_t pathLen = 0;
        uint64_t rawSize = 0;
        uint64_t compSize = 0;
        if (!readLe(cur, end, pathLen) || !readLe(cur, end, rawSize) || !readLe(cur, end, compSize)) {
            err = L"安装包索引读取失败";
            return false;
        }
        if (static_cast<size_t>(end - cur) < pathLen) {
            err = L"安装包路径越界";
            return false;
        }
        std::string rel(reinterpret_cast<const char*>(cur), pathLen);
        cur += pathLen;
        if (!isSafeRelativePath(rel) || static_cast<uint64_t>(end - cur) < compSize) {
            err = L"安装包包含非法路径或截断数据";
            return false;
        }
        view.entries.push_back({std::move(rel), rawSize, cur, compSize});
        view.totalRawBytes += rawSize;
        cur += compSize;
    }
    return true;
}

std::wstring readRegString(HKEY root, const wchar_t* subkey, const wchar_t* name) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &key) != ERROR_SUCCESS) return {};
    DWORD type = 0;
    DWORD bytes = 0;
    std::wstring result;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &bytes) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && bytes >= sizeof(wchar_t)) {
        result.resize(bytes / sizeof(wchar_t));
        if (RegQueryValueExW(key, name, nullptr, nullptr, reinterpret_cast<LPBYTE>(result.data()), &bytes) == ERROR_SUCCESS) {
            while (!result.empty() && result.back() == L'\0') result.pop_back();
        } else {
            result.clear();
        }
    }
    RegCloseKey(key);
    return result;
}

void writeRegString(HKEY root, const wchar_t* subkey, const wchar_t* name, const std::wstring& value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS) return;
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                   static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
}

void writeRegDword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS) return;
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
}

std::wstring defaultInstallDir() {
    if (auto existing = readRegString(HKEY_CURRENT_USER, kUninstallKey, L"InstallLocation"); !existing.empty()) {
        return existing;
    }
    if (auto existing = readRegString(HKEY_LOCAL_MACHINE, kUninstallKey, L"InstallLocation"); !existing.empty()) {
        return existing;
    }
    PWSTR localAppData = nullptr;
    std::wstring base;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)) && localAppData) {
        base = localAppData;
        CoTaskMemFree(localAppData);
    } else {
        base = L"C:\\Users\\Public";
    }
    return base + L"\\Programs\\Netch";
}

std::wstring normalizeDir(std::wstring dir) {
    while (!dir.empty() && (dir.back() == L' ' || dir.back() == L'\t')) dir.pop_back();
    while (dir.size() > 3 && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    std::error_code ec;
    const fs::path p = fs::path(dir).lexically_normal();
    return p.wstring();
}

bool isRunningElevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elev{};
    DWORD len = sizeof(elev);
    const bool ok = GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &len) && elev.TokenIsElevated;
    CloseHandle(token);
    return ok;
}

bool canWriteDirectory(const std::wstring& dir, bool& accessDenied) {
    accessDenied = false;
    std::error_code ec;
    fs::path probeDir(dir);
    std::vector<fs::path> probeChain;
    while (!probeDir.empty() && !fs::exists(probeDir, ec)) {
        probeChain.push_back(probeDir);
        const auto parent = probeDir.parent_path();
        if (parent == probeDir) break;
        probeDir = parent;
    }
    if (fs::exists(dir, ec)) {
        const fs::path testFile = fs::path(dir) / L".netch_write_test.tmp";
        HANDLE h = CreateFileW(testFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            accessDenied = (GetLastError() == ERROR_ACCESS_DENIED);
            return false;
        }
        CloseHandle(h);
        return true;
    }
    if (probeChain.empty() || !fs::exists(probeDir, ec)) return false;
    const fs::path testFile = probeDir / L".netch_write_test.tmp";
    HANDLE h = CreateFileW(testFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        accessDenied = (GetLastError() == ERROR_ACCESS_DENIED);
        return false;
    }
    CloseHandle(h);
    return true;
}

std::wstring quoteArg(const std::wstring& s) {
    std::wstring out = L"\"";
    for (wchar_t ch : s) {
        if (ch == L'"') out += L"\\\"";
        else out += ch;
    }
    out += L'"';
    return out;
}

bool relaunchElevated(HWND hwnd, const InstallOptions& opts) {
    const std::wstring self = getSelfPath();
    std::wstring params = L"--elevated --dir " + quoteArg(opts.installDir)
        + L" --desktop " + (opts.createDesktop ? L"1" : L"0")
        + L" --startmenu " + (opts.createStartMenu ? L"1" : L"0")
        + L" --launch " + (opts.launchAfter ? L"1" : L"0");
    if (opts.silent) params += L" --silent";
    if (opts.uninstall) params += L" --uninstall";

    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.hwnd = hwnd;
    sei.lpVerb = L"runas";
    sei.lpFile = self.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&sei) != FALSE;
}

bool createShortcut(const fs::path& lnkPath, const fs::path& targetPath, const fs::path& workDir,
                    const fs::path& iconPath, const std::wstring& args, const std::wstring& desc) {
    std::error_code ec;
    fs::create_directories(lnkPath.parent_path(), ec);
    IShellLinkW* psl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&psl)))) return false;
    psl->SetPath(targetPath.c_str());
    psl->SetWorkingDirectory(workDir.c_str());
    if (!iconPath.empty()) psl->SetIconLocation(iconPath.c_str(), 0);
    if (!args.empty()) psl->SetArguments(args.c_str());
    if (!desc.empty()) psl->SetDescription(desc.c_str());

    IPersistFile* ppf = nullptr;
    bool ok = false;
    if (SUCCEEDED(psl->QueryInterface(IID_PPV_ARGS(&ppf)))) {
        ok = SUCCEEDED(ppf->Save(lnkPath.c_str(), TRUE));
        ppf->Release();
    }
    psl->Release();
    return ok;
}

std::wstring knownFolderPath(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)) && p) {
        out = p;
        CoTaskMemFree(p);
    }
    return out;
}

bool terminateTargetProcesses(const fs::path& installRoot, std::wstring& err) {
    std::wstring prefix = installRoot.lexically_normal().wstring();
    std::transform(prefix.begin(), prefix.end(), prefix.begin(), ::towlower);
    if (!prefix.empty() && prefix.back() != L'\\') prefix += L'\\';

    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return true;

    std::vector<DWORD> pids;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    const DWORD selfPid = GetCurrentProcessId();
    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID == selfPid) continue;
            const HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
            if (!proc) continue;
            wchar_t pathBuf[MAX_PATH * 2];
            DWORD cap = ARRAYSIZE(pathBuf);
            if (QueryFullProcessImageNameW(proc, 0, pathBuf, &cap)) {
                std::wstring exePath(pathBuf, cap);
                std::transform(exePath.begin(), exePath.end(), exePath.begin(), ::towlower);
                if (exePath.rfind(prefix, 0) == 0) {
                    pids.push_back(pe.th32ProcessID);
                }
            }
            CloseHandle(proc);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);

    for (DWORD pid : pids) {
        if (const HANDLE proc = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid)) {
            TerminateProcess(proc, 0);
            WaitForSingleObject(proc, 3000);
            CloseHandle(proc);
        } else {
            err = L"无法结束目标目录正在运行的 Netch 进程";
            return false;
        }
    }
    return true;
}

bool extractArchive(const ArchiveView& view, const fs::path& destRoot,
                    const std::function<void(int, const std::wstring&)>& onProgress, std::wstring& err) {
    std::error_code ec;
    fs::create_directories(destRoot, ec);
    if (ec) {
        err = L"无法创建安装目录：" + utf8ToWide(ec.message());
        return false;
    }

    std::ofstream manifest(destRoot / L"install-manifest.txt", std::ios::binary | std::ios::trunc);
    if (!manifest) {
        err = L"无法写入安装清单文件";
        return false;
    }

    const size_t total = view.entries.size();
    for (size_t i = 0; i < total; ++i) {
        const auto& e = view.entries[i];
        const int pct = static_cast<int>(((i + 1) * 95) / std::max<size_t>(total, 1));
        if (onProgress) onProgress(pct, L"正在安装：" + utf8ToWide(e.relPath));

        const fs::path target = destRoot / fs::path(utf8ToWide(e.relPath));
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            err = L"创建子目录失败：" + target.parent_path().wstring();
            return false;
        }

        std::vector<Bytef> outBuf(static_cast<size_t>(e.rawSize));
        if (e.rawSize > 0) {
            uLongf outLen = static_cast<uLongf>(e.rawSize);
            if (uncompress(outBuf.data(), &outLen, e.compressed, static_cast<uLong>(e.compressedSize)) != Z_OK ||
                outLen != e.rawSize) {
                err = L"文件解压校验失败：" + utf8ToWide(e.relPath);
                return false;
            }
        }

        std::ofstream outFile(target, std::ios::binary | std::ios::trunc);
        if (!outFile) {
            err = L"无法写入文件（可能正被占用）：" + target.wstring();
            return false;
        }
        if (!outBuf.empty() && !outFile.write(reinterpret_cast<const char*>(outBuf.data()), static_cast<std::streamsize>(outBuf.size()))) {
            err = L"写入文件失败：" + target.wstring();
            return false;
        }
        manifest << e.relPath << "\n";
    }
    return true;
}

bool performInstall(const ArchiveView& view, const InstallOptions& opts,
                    const std::function<void(int, const std::wstring&)>& onProgress, std::wstring& err) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const fs::path destRoot = normalizeDir(opts.installDir);
    if (destRoot.empty()) {
        err = L"安装目录不能为空";
        CoUninitialize();
        return false;
    }
    if (!terminateTargetProcesses(destRoot, err)) {
        CoUninitialize();
        return false;
    }
    if (!extractArchive(view, destRoot, onProgress, err)) {
        CoUninitialize();
        return false;
    }

    if (onProgress) onProgress(97, L"正在创建快捷方式与卸载信息…");
    const fs::path selfExe = getSelfPath();
    const fs::path uninstaller = destRoot / L"Uninstall.exe";
    std::error_code ec;
    fs::copy_file(selfExe, uninstaller, fs::copy_options::overwrite_existing, ec);

    const fs::path mainExe = destRoot / L"bin" / L"Netch.exe";
    const fs::path binDir = destRoot / L"bin";
    createShortcut(destRoot / L"Netch.lnk", mainExe, binDir, mainExe, {}, L"Netch 游戏加速工作台");

    if (opts.createDesktop) {
        if (const auto desktop = knownFolderPath(FOLDERID_Desktop); !desktop.empty()) {
            createShortcut(fs::path(desktop) / L"Netch.lnk", mainExe, binDir, mainExe, {}, L"Netch 游戏加速工作台");
        }
    }
    if (opts.createStartMenu) {
        if (const auto programs = knownFolderPath(FOLDERID_Programs); !programs.empty()) {
            const fs::path menuDir = fs::path(programs) / L"Netch";
            createShortcut(menuDir / L"Netch.lnk", mainExe, binDir, mainExe, {}, L"Netch 游戏加速工作台");
            createShortcut(menuDir / L"卸载 Netch.lnk", uninstaller, destRoot, uninstaller, L"--uninstall", L"卸载 Netch");
        }
    }

    // Update corePath if empty or pointing to a missing file
    const auto existingCore = readRegString(HKEY_CURRENT_USER, kSettingsKey, L"corePath");
    if (existingCore.empty() || !fs::exists(existingCore, ec)) {
        const fs::path bundledCore = binDir / L"sing-box.exe";
        if (fs::exists(bundledCore, ec)) {
            writeRegString(HKEY_CURRENT_USER, kSettingsKey, L"corePath", bundledCore.wstring());
        }
    }

    // Register Windows Uninstall entry
    HKEY regRoot = isRunningElevated() ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
    // Also clean the other hive if reinstalling
    RegDeleteTreeW(regRoot == HKEY_LOCAL_MACHINE ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE, kUninstallKey);
    writeRegString(regRoot, kUninstallKey, L"DisplayName", kAppName);
    writeRegString(regRoot, kUninstallKey, L"DisplayVersion", kAppVersion);
    writeRegString(regRoot, kUninstallKey, L"Publisher", L"Netch");
    writeRegString(regRoot, kUninstallKey, L"InstallLocation", destRoot.wstring());
    writeRegString(regRoot, kUninstallKey, L"DisplayIcon", mainExe.wstring());
    writeRegString(regRoot, kUninstallKey, L"UninstallString", quoteArg(uninstaller.wstring()) + L" --uninstall");
    writeRegString(regRoot, kUninstallKey, L"QuietUninstallString", quoteArg(uninstaller.wstring()) + L" --uninstall --silent");
    writeRegDword(regRoot, kUninstallKey, L"NoModify", 1);
    writeRegDword(regRoot, kUninstallKey, L"NoRepair", 1);
    writeRegDword(regRoot, kUninstallKey, L"EstimatedSize", static_cast<DWORD>(view.totalRawBytes / 1024));

    if (onProgress) onProgress(100, L"安装完成");
    CoUninitialize();
    return true;
}

int performUninstall(const InstallOptions& opts) {
    const fs::path uninstallerPath = getSelfPath();
    fs::path root = opts.installDir.empty() ? uninstallerPath.parent_path() : fs::path(normalizeDir(opts.installDir));

    if (!opts.silent) {
        const std::wstring prompt = L"确定要从以下目录卸载 Netch 吗？\n\n" + root.wstring();
        if (MessageBoxW(nullptr, prompt.c_str(), L"卸载 Netch", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return 0;
        }
    }

    bool accessDenied = false;
    if (!canWriteDirectory(root.wstring(), accessDenied) && accessDenied && !isRunningElevated()) {
        if (relaunchElevated(nullptr, opts)) return 0;
    }

    std::wstring err;
    terminateTargetProcesses(root, err);

    std::error_code ec;
    const fs::path manifestPath = root / L"install-manifest.txt";
    std::ifstream in(manifestPath, std::ios::binary);
    if (in) {
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (isSafeRelativePath(line)) {
                fs::remove(root / fs::path(utf8ToWide(line)), ec);
            }
        }
        in.close();
    }
    fs::remove(manifestPath, ec);
    fs::remove(root / L"Netch.lnk", ec);

    for (const auto* sub : {L"bin", L"plugins", L"qml", L"share"}) {
        const fs::path subDir = root / sub;
        if (fs::exists(subDir, ec)) {
            std::vector<fs::path> dirs;
            for (const auto& entry : fs::recursive_directory_iterator(subDir, ec)) {
                if (entry.is_directory()) dirs.push_back(entry.path());
            }
            std::sort(dirs.begin(), dirs.end(), [](const fs::path& a, const fs::path& b) {
                return a.wstring().size() > b.wstring().size();
            });
            for (const auto& d : dirs) {
                if (fs::is_empty(d, ec)) fs::remove(d, ec);
            }
            if (fs::is_empty(subDir, ec)) fs::remove(subDir, ec);
        }
    }

    if (const auto desktop = knownFolderPath(FOLDERID_Desktop); !desktop.empty()) {
        fs::remove(fs::path(desktop) / L"Netch.lnk", ec);
    }
    if (const auto programs = knownFolderPath(FOLDERID_Programs); !programs.empty()) {
        fs::remove_all(fs::path(programs) / L"Netch", ec);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallKey);
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kUninstallKey);

    // Self-delete Uninstall.exe and remove empty root folder
    if (uninstallerPath.parent_path() == root) {
        const std::wstring cmd = L"/c ping 127.0.0.1 -n 2 >nul & del /f /q " + quoteArg(uninstallerPath.wstring()) +
            L" & rmdir " + quoteArg(root.wstring()) + L" 2>nul";
        ShellExecuteW(nullptr, L"open", L"cmd.exe", cmd.c_str(), nullptr, SW_HIDE);
    }

    if (!opts.silent) {
        MessageBoxW(nullptr, L"Netch 已完成卸载。", L"卸载完成", MB_OK | MB_ICONINFORMATION);
    }
    return 0;
}

InstallOptions parseCommandLine(int argc, wchar_t** argv) {
    InstallOptions opts;
    opts.installDir = defaultInstallDir();
    bool explicitLaunch = false;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if ((arg == L"--dir" || arg == L"/DIR") && i + 1 < argc) {
            opts.installDir = argv[++i];
        } else if (arg == L"--silent" || arg == L"/S" || arg == L"/SILENT") {
            opts.silent = true;
        } else if (arg == L"--uninstall") {
            opts.uninstall = true;
        } else if (arg == L"--elevated") {
            opts.elevated = true;
        } else if (arg == L"--no-desktop") {
            opts.createDesktop = false;
        } else if (arg == L"--no-startmenu") {
            opts.createStartMenu = false;
        } else if (arg == L"--launch" && i + 1 < argc) {
            explicitLaunch = true;
            opts.launchAfter = (std::wstring(argv[++i]) != L"0");
        } else if (arg == L"--desktop" && i + 1 < argc) {
            opts.createDesktop = (std::wstring(argv[++i]) != L"0");
        } else if (arg == L"--startmenu" && i + 1 < argc) {
            opts.createStartMenu = (std::wstring(argv[++i]) != L"0");
        }
    }
    if (opts.silent && !explicitLaunch) {
        opts.launchAfter = false;
    }
    return opts;
}

struct WizardState {
    ArchiveView archive;
    InstallOptions opts;
    HFONT uiFont = nullptr;
    HFONT titleFont = nullptr;
    HFONT smallFont = nullptr;
    HICON headerIcon = nullptr;
    HWND hwnd = nullptr;
    HWND pathEdit = nullptr;
    HWND browseBtn = nullptr;
    HWND spaceLabel = nullptr;
    HWND desktopChk = nullptr;
    HWND startMenuChk = nullptr;
    HWND launchChk = nullptr;
    HWND installBtn = nullptr;
    HWND cancelBtn = nullptr;
    HWND progressBar = nullptr;
    HWND statusLabel = nullptr;
    HWND detailLabel = nullptr;
    bool installing = false;
    bool installedOk = false;
    int dpi = 96;

    int sc(int px) const { return MulDiv(px, dpi, 96); }
};

void updateSpaceHint(WizardState& s) {
    wchar_t text[1024]{};
    GetWindowTextW(s.pathEdit, text, ARRAYSIZE(text));
    const std::wstring dir = normalizeDir(text);
    std::wstring root;
    if (dir.size() >= 2 && dir[1] == L':') {
        root = dir.substr(0, 2) + L"\\";
    } else {
        root = dir;
    }
    ULARGE_INTEGER freeBytes{};
    const double needMb = static_cast<double>(s.archive.totalRawBytes) / (1024.0 * 1024.0);
    wchar_t buf[256];
    if (!root.empty() && GetDiskFreeSpaceExW(root.c_str(), &freeBytes, nullptr, nullptr)) {
        const double freeGb = static_cast<double>(freeBytes.QuadPart) / (1024.0 * 1024.0 * 1024.0);
        swprintf_s(buf, L"所需空间：约 %.1f MB    |    目标磁盘可用空间：%.1f GB", needMb, freeGb);
    } else {
        swprintf_s(buf, L"所需空间：约 %.1f MB    |    请选择有效的本机安装目录", needMb);
    }
    SetWindowTextW(s.spaceLabel, buf);
}

void browseFolder(WizardState& s) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    DWORD options = 0;
    dlg->GetOptions(&options);
    dlg->SetOptions(options | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(L"选择 Netch 安装文件夹");

    wchar_t curText[1024]{};
    GetWindowTextW(s.pathEdit, curText, ARRAYSIZE(curText));
    fs::path seed(curText);
    std::error_code ec;
    while (!seed.empty() && !fs::exists(seed, ec)) {
        const auto parent = seed.parent_path();
        if (parent == seed) break;
        seed = parent;
    }
    if (fs::exists(seed, ec)) {
        IShellItem* folderItem = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(seed.c_str(), nullptr, IID_PPV_ARGS(&folderItem)))) {
            dlg->SetFolder(folderItem);
            folderItem->Release();
        }
    }

    if (SUCCEEDED(dlg->Show(s.hwnd))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR chosen = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &chosen)) && chosen) {
                fs::path selected(chosen);
                // If user selects a parent folder like D:\Apps or C:\Program Files, append \Netch cleanly
                const auto name = selected.filename().wstring();
                std::wstring lowerName = name;
                std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(), ::towlower);
                if (lowerName != L"netch" && !fs::exists(selected / L"bin" / L"Netch.exe", ec)) {
                    bool emptyDir = fs::is_directory(selected, ec) && fs::is_empty(selected, ec);
                    if (!emptyDir) selected /= L"Netch";
                }
                SetWindowTextW(s.pathEdit, selected.c_str());
                updateSpaceHint(s);
                CoTaskMemFree(chosen);
            }
            item->Release();
        }
    }
    dlg->Release();
}

void startInstallWorker(WizardState& s) {
    wchar_t dirBuf[1024]{};
    if (s.pathEdit) {
        GetWindowTextW(s.pathEdit, dirBuf, ARRAYSIZE(dirBuf));
        s.opts.installDir = normalizeDir(dirBuf);
    }
    if (s.opts.installDir.empty()) {
        MessageBoxW(s.hwnd, L"请先输入或选择安装目录。", L"提示", MB_OK | MB_ICONWARNING);
        return;
    }
    if (s.desktopChk) s.opts.createDesktop = (SendMessageW(s.desktopChk, BM_GETCHECK, 0, 0) == BST_CHECKED);
    if (s.startMenuChk) s.opts.createStartMenu = (SendMessageW(s.startMenuChk, BM_GETCHECK, 0, 0) == BST_CHECKED);
    if (s.launchChk) s.opts.launchAfter = (SendMessageW(s.launchChk, BM_GETCHECK, 0, 0) == BST_CHECKED);

    bool accessDenied = false;
    if (!canWriteDirectory(s.opts.installDir, accessDenied)) {
        if (accessDenied && !isRunningElevated()) {
            if (relaunchElevated(s.hwnd, s.opts)) {
                DestroyWindow(s.hwnd);
            }
            return;
        }
        MessageBoxW(s.hwnd, (L"无法写入安装目录：\n" + s.opts.installDir).c_str(), L"权限或路径错误", MB_OK | MB_ICONERROR);
        return;
    }

    s.installing = true;
    EnableWindow(s.pathEdit, FALSE);
    EnableWindow(s.browseBtn, FALSE);
    EnableWindow(s.desktopChk, FALSE);
    EnableWindow(s.startMenuChk, FALSE);
    EnableWindow(s.launchChk, FALSE);
    EnableWindow(s.installBtn, FALSE);
    EnableWindow(s.cancelBtn, FALSE);
    ShowWindow(s.progressBar, SW_SHOW);
    ShowWindow(s.statusLabel, SW_SHOW);

    WizardState* statePtr = &s;
    std::thread([statePtr] {
        std::wstring err;
        const bool ok = performInstall(statePtr->archive, statePtr->opts,
            [statePtr](int pct, const std::wstring& status) {
                auto* payload = new ProgressPayload{pct, status};
                PostMessageW(statePtr->hwnd, kMsgProgress, 0, reinterpret_cast<LPARAM>(payload));
            }, err);
        auto* fin = new FinishedPayload{ok, ok ? (L"已安装到：" + statePtr->opts.installDir) : err};
        PostMessageW(statePtr->hwnd, kMsgFinished, 0, reinterpret_cast<LPARAM>(fin));
    }).detach();
}

LRESULT CALLBACK wizardProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* s = reinterpret_cast<WizardState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_CREATE: {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        s = static_cast<WizardState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(s));
        s->hwnd = hwnd;
        s->dpi = static_cast<int>(GetDpiForWindow(hwnd));
        if (s->dpi <= 0) s->dpi = 96;

        s->uiFont = CreateFontW(-s->sc(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        s->titleFont = CreateFontW(-s->sc(21), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        s->smallFont = CreateFontW(-s->sc(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        s->headerIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                      s->sc(44), s->sc(44), LR_DEFAULTCOLOR));

        const int margin = s->sc(24);
        const int width = s->sc(540);
        const int contentW = width - margin * 2;

        HWND iconCtrl = CreateWindowExW(0, L"STATIC", nullptr, WS_CHILD | WS_VISIBLE | SS_ICON,
                                        margin, s->sc(22), s->sc(44), s->sc(44), hwnd, nullptr, cs->hInstance, nullptr);
        SendMessageW(iconCtrl, STM_SETICON, reinterpret_cast<WPARAM>(s->headerIcon), 0);

        HWND title = CreateWindowExW(0, L"STATIC", L"Netch 安装向导", WS_CHILD | WS_VISIBLE,
                                     margin + s->sc(58), s->sc(20), contentW - s->sc(58), s->sc(28), hwnd, nullptr, cs->hInstance, nullptr);
        SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(s->titleFont), TRUE);

        HWND subtitle = CreateWindowExW(0, L"STATIC", L"版本 V3.0.0 · 原生 Qt Quick 加速客户端 · 支持自定义路径",
                                        WS_CHILD | WS_VISIBLE, margin + s->sc(58), s->sc(50),
                                        contentW - s->sc(58), s->sc(20), hwnd, nullptr, cs->hInstance, nullptr);
        SendMessageW(subtitle, WM_SETFONT, reinterpret_cast<WPARAM>(s->smallFont), TRUE);

        HWND pathLbl = CreateWindowExW(0, L"STATIC", L"安装目录：", WS_CHILD | WS_VISIBLE,
                                       margin, s->sc(90), contentW, s->sc(20), hwnd, nullptr, cs->hInstance, nullptr);
        SendMessageW(pathLbl, WM_SETFONT, reinterpret_cast<WPARAM>(s->uiFont), TRUE);

        const int btnW = s->sc(88);
        s->pathEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", s->opts.installDir.c_str(),
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                      margin, s->sc(114), contentW - btnW - s->sc(8), s->sc(28),
                                      hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdPathEdit)), cs->hInstance, nullptr);
        SendMessageW(s->pathEdit, WM_SETFONT, reinterpret_cast<WPARAM>(s->uiFont), TRUE);

        s->browseBtn = CreateWindowExW(0, L"BUTTON", L"浏览…", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                       margin + contentW - btnW, s->sc(114), btnW, s->sc(28),
                                       hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBrowseBtn)), cs->hInstance, nullptr);
        SendMessageW(s->browseBtn, WM_SETFONT, reinterpret_cast<WPARAM>(s->uiFont), TRUE);

        s->spaceLabel = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                                        margin, s->sc(148), contentW, s->sc(18),
                                        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdSpaceLabel)), cs->hInstance, nullptr);
        SendMessageW(s->spaceLabel, WM_SETFONT, reinterpret_cast<WPARAM>(s->smallFont), TRUE);

        s->desktopChk = CreateWindowExW(0, L"BUTTON", L"创建桌面快捷方式", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                        margin, s->sc(182), contentW, s->sc(22),
                                        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdDesktopChk)), cs->hInstance, nullptr);
        SendMessageW(s->desktopChk, WM_SETFONT, reinterpret_cast<WPARAM>(s->uiFont), TRUE);
        SendMessageW(s->desktopChk, BM_SETCHECK, s->opts.createDesktop ? BST_CHECKED : BST_UNCHECKED, 0);

        s->startMenuChk = CreateWindowExW(0, L"BUTTON", L"创建开始菜单程序组（含卸载入口）",
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                          margin, s->sc(208), contentW, s->sc(22),
                                          hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdStartMenuChk)), cs->hInstance, nullptr);
        SendMessageW(s->startMenuChk, WM_SETFONT, reinterpret_cast<WPARAM>(s->uiFont), TRUE);
        SendMessageW(s->startMenuChk, BM_SETCHECK, s->opts.createStartMenu ? BST_CHECKED : BST_UNCHECKED, 0);

        s->launchChk = CreateWindowExW(0, L"BUTTON", L"安装完成后立即启动 Netch",
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                       margin, s->sc(234), contentW, s->sc(22),
                                       hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdLaunchChk)), cs->hInstance, nullptr);
        SendMessageW(s->launchChk, WM_SETFONT, reinterpret_cast<WPARAM>(s->uiFont), TRUE);
        SendMessageW(s->launchChk, BM_SETCHECK, s->opts.launchAfter ? BST_CHECKED : BST_UNCHECKED, 0);

        s->statusLabel = CreateWindowExW(0, L"STATIC", L"准备安装…", WS_CHILD,
                                         margin, s->sc(270), contentW, s->sc(18),
                                         hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdStatusLabel)), cs->hInstance, nullptr);
        SendMessageW(s->statusLabel, WM_SETFONT, reinterpret_cast<WPARAM>(s->smallFont), TRUE);

        s->progressBar = CreateWindowExW(0, PROGRESS_CLASSW, nullptr, WS_CHILD | PBS_SMOOTH,
                                         margin, s->sc(292), contentW, s->sc(18),
                                         hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdProgress)), cs->hInstance, nullptr);
        SendMessageW(s->progressBar, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

        const int actBtnW = s->sc(104);
        const int actY = s->sc(326);
        s->installBtn = CreateWindowExW(0, L"BUTTON", L"立即安装", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                        margin + contentW - actBtnW * 2 - s->sc(10), actY, actBtnW, s->sc(32),
                                        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdInstallBtn)), cs->hInstance, nullptr);
        SendMessageW(s->installBtn, WM_SETFONT, reinterpret_cast<WPARAM>(s->uiFont), TRUE);

        s->cancelBtn = CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                       margin + contentW - actBtnW, actY, actBtnW, s->sc(32),
                                       hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdCancelBtn)), cs->hInstance, nullptr);
        SendMessageW(s->cancelBtn, WM_SETFONT, reinterpret_cast<WPARAM>(s->uiFont), TRUE);

        updateSpaceHint(*s);
        if (s->opts.elevated) {
            PostMessageW(hwnd, WM_COMMAND, MAKEWPARAM(kIdInstallBtn, BN_CLICKED), 0);
        }
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        const HDC hdc = reinterpret_cast<HDC>(wParam);
        const HWND ctrl = reinterpret_cast<HWND>(lParam);
        SetBkMode(hdc, TRANSPARENT);
        if (s && (ctrl == s->spaceLabel || ctrl == s->statusLabel)) {
            SetTextColor(hdc, RGB(96, 106, 120));
        } else {
            SetTextColor(hdc, RGB(24, 30, 40));
        }
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    }
    case WM_COMMAND: {
        if (!s) break;
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);
        if (id == kIdPathEdit && code == EN_CHANGE) {
            updateSpaceHint(*s);
        } else if (id == kIdBrowseBtn && code == BN_CLICKED) {
            browseFolder(*s);
        } else if (id == kIdInstallBtn && code == BN_CLICKED) {
            if (s->installedOk) {
                if (SendMessageW(s->launchChk, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                    const fs::path exe = fs::path(s->opts.installDir) / L"bin" / L"Netch.exe";
                    ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, exe.parent_path().c_str(), SW_SHOWNORMAL);
                }
                DestroyWindow(hwnd);
            } else if (!s->installing) {
                startInstallWorker(*s);
            }
        } else if (id == kIdCancelBtn && code == BN_CLICKED && !s->installing) {
            DestroyWindow(hwnd);
        }
        return 0;
    }
    case kMsgProgress: {
        auto* payload = reinterpret_cast<ProgressPayload*>(lParam);
        if (payload && s) {
            SendMessageW(s->progressBar, PBM_SETPOS, static_cast<WPARAM>(payload->percent), 0);
            SetWindowTextW(s->statusLabel, payload->status.c_str());
        }
        delete payload;
        return 0;
    }
    case kMsgFinished: {
        auto* payload = reinterpret_cast<FinishedPayload*>(lParam);
        if (payload && s) {
            s->installing = false;
            if (payload->ok) {
                s->installedOk = true;
                SendMessageW(s->progressBar, PBM_SETPOS, 100, 0);
                SetWindowTextW(s->statusLabel, payload->message.c_str());
                SetWindowTextW(s->installBtn, L"完成");
                EnableWindow(s->installBtn, TRUE);
                EnableWindow(s->launchChk, TRUE);
                ShowWindow(s->cancelBtn, SW_HIDE);
            } else {
                SetWindowTextW(s->statusLabel, L"安装失败");
                EnableWindow(s->pathEdit, TRUE);
                EnableWindow(s->browseBtn, TRUE);
                EnableWindow(s->desktopChk, TRUE);
                EnableWindow(s->startMenuChk, TRUE);
                EnableWindow(s->launchChk, TRUE);
                EnableWindow(s->installBtn, TRUE);
                EnableWindow(s->cancelBtn, TRUE);
                MessageBoxW(hwnd, payload->message.c_str(), L"安装失败", MB_OK | MB_ICONERROR);
            }
        }
        delete payload;
        return 0;
    }
    case WM_CLOSE:
        if (s && s->installing) return 0;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (s) {
            if (s->uiFont) DeleteObject(s->uiFont);
            if (s->titleFont) DeleteObject(s->titleFont);
            if (s->smallFont) DeleteObject(s->smallFont);
            if (s->headerIcon) DestroyIcon(s->headerIcon);
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    InstallOptions opts = argv ? parseCommandLine(argc, argv) : InstallOptions{};
    if (argv) LocalFree(argv);

    if (opts.uninstall) {
        return performUninstall(opts);
    }

    ArchiveView archive;
    std::wstring err;
    if (!loadEmbeddedArchive(archive, err)) {
        MessageBoxW(nullptr, err.c_str(), L"Netch 安装程序", MB_OK | MB_ICONERROR);
        return 1;
    }

    if (opts.silent) {
        bool accessDenied = false;
        if (!canWriteDirectory(opts.installDir, accessDenied) && accessDenied && !isRunningElevated()) {
            return relaunchElevated(nullptr, opts) ? 0 : 1;
        }
        if (!performInstall(archive, opts, nullptr, err)) {
            return 1;
        }
        if (opts.launchAfter) {
            const fs::path exe = fs::path(opts.installDir) / L"bin" / L"Netch.exe";
            ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, exe.parent_path().c_str(), SW_SHOWNORMAL);
        }
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wizardProc;
    wc.hInstance = hInstance;
    wc.hIcon = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"NetchSetupWizardWindow";
    RegisterClassExW(&wc);

    WizardState state;
    state.archive = std::move(archive);
    state.opts = std::move(opts);

    const int sysDpi = static_cast<int>(GetDpiForSystem());
    const int scale = sysDpi > 0 ? sysDpi : 96;
    RECT rc{0, 0, MulDiv(540, scale, 96), MulDiv(380, scale, 96)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRectExForDpi(&rc, style, FALSE, 0, static_cast<UINT>(scale));
    const int winW = rc.right - rc.left;
    const int winH = rc.bottom - rc.top;
    const int x = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
    const int y = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Netch V3.0.0 安装程序", style,
                                x, y, winW, winH, nullptr, nullptr, hInstance, &state);
    if (!hwnd) {
        CoUninitialize();
        return 1;
    }
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    CoUninitialize();
    return 0;
}
