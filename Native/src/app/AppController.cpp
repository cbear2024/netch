#include "AppController.hpp"
#include "Profile.hpp"
#include "GameRoutes.hpp"
#include "HttpLatencyProbe.hpp"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTcpServer>
#include <QSet>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#endif

namespace {
constexpr qsizetype stderrTailLimit = 2048;

void appendStderrTail(QByteArray& buffer, const QByteArray& chunk) {
    if (chunk.isEmpty()) return;
    buffer += chunk;
    if (buffer.size() > stderrTailLimit)
        buffer = buffer.right(stderrTailLimit);
}

QString formatStderrTail(const QByteArray& buffer) {
    auto text = QString::fromUtf8(buffer).trimmed();
    if (text.isEmpty()) return {};
    static const QRegularExpression secretQuery(QStringLiteral("(token|key|secret|password)=([^&\\s]+)"),
                                                QRegularExpression::CaseInsensitiveOption);
    text.replace(secretQuery, QStringLiteral("\\1=***"));
    text.replace(QRegularExpression(QStringLiteral("[\\r\\n]+")), QStringLiteral(" | "));
    if (text.size() > 240) text = text.right(240);
    return text;
}

QString resolveHelperExe(const QString& root, const QString& fileName) {
    const auto appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + "/" + fileName,
        root + "/bin/" + fileName,
        root + "/" + fileName,
    };
    for (const auto& candidate : candidates) {
        if (QFileInfo(candidate).isFile()) return candidate;
    }
    const auto inPath = QStandardPaths::findExecutable(fileName);
    if (!inPath.isEmpty()) return inPath;
    return appDir + "/" + fileName;
}

QString formatHelperStartError(const QString& label, const QProcess& process) {
    const auto program = QDir::toNativeSeparators(process.program());
    if (!QFileInfo::exists(process.program()))
        return QStringLiteral("无法启动%1（缺少 %2），请检查安装目录").arg(label, program);
    const auto reason = process.errorString().trimmed();
    return reason.isEmpty()
        ? QStringLiteral("无法启动%1（%2），请检查安装目录").arg(label, program)
        : QStringLiteral("无法启动%1（%2：%3）").arg(label, program, reason);
}

quint16 pickLoopbackPort(quint16 preferred = 17890) {
    QTcpServer probe;
    if (probe.listen(QHostAddress::LocalHost, preferred)) {
        const auto port = probe.serverPort();
        probe.close();
        return port;
    }
    if (probe.listen(QHostAddress::LocalHost, 0)) {
        const auto port = probe.serverPort();
        probe.close();
        return port;
    }
    return preferred;
}

QPair<QString, quint16> parseStunTarget(const QString& raw) {
    auto trimmed = raw.trimmed();
    if (trimmed.isEmpty()) trimmed = QStringLiteral("stun.cloudflare.com");
    quint16 port = 0;
    const auto colon = trimmed.lastIndexOf(':');
    if (colon > 0 && colon + 1 < trimmed.size()) {
        bool ok = false;
        const auto parsed = trimmed.mid(colon + 1).toUShort(&ok);
        if (ok && parsed != 0) {
            port = parsed;
            trimmed = trimmed.left(colon).trimmed();
        }
    }
    if (port == 0) {
        port = trimmed.endsWith(QStringLiteral(".google.com"), Qt::CaseInsensitive) ? 19302 : 3478;
    }
    return {trimmed, port};
}

#ifdef Q_OS_WIN
quint32 crc32(const char* data, qsizetype len) {
    static const auto table = [] {
        std::array<quint32, 256> t{};
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            t[i] = c;
        }
        return t;
    }();
    quint32 c = 0xFFFFFFFFu;
    for (qsizetype i = 0; i < len; ++i) c = table[(c ^ uchar(data[i])) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

void appendBe32(QByteArray& out, quint32 value) {
    out.append(char((value >> 24) & 0xFF));
    out.append(char((value >> 16) & 0xFF));
    out.append(char((value >> 8) & 0xFF));
    out.append(char(value & 0xFF));
}

void appendPngChunk(QByteArray& out, const char type[4], const QByteArray& data) {
    appendBe32(out, quint32(data.size()));
    const qsizetype typeOffset = out.size();
    out.append(type, 4);
    out.append(data);
    appendBe32(out, crc32(out.constData() + typeOffset, 4 + data.size()));
}

bool writeRgbaPng(const QString& path, int width, int height, const std::vector<uchar>& rgba) {
    if (width <= 0 || height <= 0 || qsizetype(rgba.size()) < qsizetype(width) * height * 4) return false;
    QByteArray raw;
    raw.reserve(qsizetype(height) * (1 + qsizetype(width) * 4));
    const qsizetype rowBytes = qsizetype(width) * 4;
    for (int y = 0; y < height; ++y) {
        raw.append('\0');
        raw.append(reinterpret_cast<const char*>(rgba.data() + qsizetype(y) * rowBytes), rowBytes);
    }
    const QByteArray compressed = qCompress(raw, 6);
    if (compressed.size() <= 4) return false;

    QByteArray png;
    static constexpr char sig[8] = {'\x89', 'P', 'N', 'G', '\r', '\n', '\x1A', '\n'};
    png.append(sig, 8);
    QByteArray ihdr;
    appendBe32(ihdr, quint32(width));
    appendBe32(ihdr, quint32(height));
    ihdr.append('\x08'); // 8-bit depth
    ihdr.append('\x06'); // RGBA
    ihdr.append('\0');   // deflate
    ihdr.append('\0');   // filter
    ihdr.append('\0');   // no interlace
    appendPngChunk(png, "IHDR", ihdr);
    appendPngChunk(png, "IDAT", compressed.mid(4));
    appendPngChunk(png, "IEND", {});

    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    return file.write(png) == png.size() && file.commit();
}

bool extractExeIconPng(const QString& exePath, const QString& pngPath) {
    const auto nativePath = QDir::toNativeSeparators(exePath).toStdWString();
    HICON hIcon = nullptr;
    if (ExtractIconExW(nativePath.c_str(), 0, &hIcon, nullptr, 1) == 0 || !hIcon) {
        SHFILEINFOW shfi{};
        if (SHGetFileInfoW(nativePath.c_str(), 0, &shfi, sizeof(shfi), SHGFI_ICON | SHGFI_LARGEICON))
            hIcon = shfi.hIcon;
    }
    if (!hIcon) return false;

    ICONINFO ii{};
    if (!GetIconInfo(hIcon, &ii)) {
        DestroyIcon(hIcon);
        return false;
    }
    HBITMAP colorBmp = ii.hbmColor;
    HBITMAP maskBmp = ii.hbmMask;

    BITMAP bm{};
    if (!colorBmp || !GetObjectW(colorBmp, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0 ||
        bm.bmWidth > 512 || bm.bmHeight > 512) {
        if (colorBmp) DeleteObject(colorBmp);
        if (maskBmp) DeleteObject(maskBmp);
        DestroyIcon(hIcon);
        return false;
    }

    const int w = bm.bmWidth;
    const int h = bm.bmHeight;
    HDC hdc = GetDC(nullptr);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    std::vector<uchar> pixels(size_t(w) * size_t(h) * 4, 0);
    const int copied = hdc ? GetDIBits(hdc, colorBmp, 0, UINT(h), pixels.data(), &bmi, DIB_RGB_COLORS) : 0;
    bool hasAlpha = false;
    if (copied > 0) {
        for (size_t i = 3; i < pixels.size(); i += 4) {
            if (pixels[i] != 0) { hasAlpha = true; break; }
        }
        if (!hasAlpha && maskBmp && hdc) {
            std::vector<uchar> maskPixels(size_t(w) * size_t(h) * 4, 0);
            if (GetDIBits(hdc, maskBmp, 0, UINT(h), maskPixels.data(), &bmi, DIB_RGB_COLORS) > 0) {
                for (size_t i = 0; i < pixels.size(); i += 4) {
                    const bool transparent = (maskPixels[i] > 127);
                    pixels[i + 3] = transparent ? 0 : 255;
                }
            } else {
                for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
            }
        }
        for (size_t i = 0; i < pixels.size(); i += 4) std::swap(pixels[i], pixels[i + 2]); // BGRA -> RGBA
    }

    if (hdc) ReleaseDC(nullptr, hdc);
    if (colorBmp) DeleteObject(colorBmp);
    if (maskBmp) DeleteObject(maskBmp);
    DestroyIcon(hIcon);

    if (copied <= 0) return false;
    return writeRgbaPng(pngPath, w, h, pixels);
}
#endif
}

AppController::AppController(QObject* parent, const QString& dataDirectory) : QObject(parent),
    dataDirectory_(dataDirectory.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) : dataDirectory),
    store_(dataDirectory_ + "/subscriptions.json"), gameLibrary_(dataDirectory_ + "/games.json") {
    QDir directory(QCoreApplication::applicationDirPath());
    for (int level = 0; level < 8; ++level) {
        if (directory.exists("Storage/mode") || directory.exists("mode") || directory.exists("share/netch/mode")) { root_ = directory.absolutePath(); break; }
        if (!directory.cdUp()) break;
    }
    if (root_.isEmpty()) root_ = QCoreApplication::applicationDirPath();
    QString modeDirectory = root_ + "/Storage/mode";
    if (!QDir(modeDirectory).exists()) modeDirectory = QDir(root_ + "/share/netch/mode").exists() ? root_ + "/share/netch/mode" : root_ + "/mode";
    modeDirectory_ = modeDirectory;
    QStringList modePaths;
    QDirIterator iterator(modeDirectory, {"*.json", "*.txt"}, QDir::Files, QDirIterator::Subdirectories);
    while (iterator.hasNext()) modePaths.append(iterator.next());
    legacyModeCount_ = int(modePaths.size());
    gameStoreError_ = gameLibrary_.load();
    gameStatus_ = gameStoreError_.isEmpty() ? QStringLiteral("自动识别 Steam / Epic / GOG 和常见游戏安装记录，也可手动添加") : gameStoreError_;
    gameDeadline_.setSingleShot(true);
    connect(&gameDeadline_, &QTimer::timeout, this, [this] { gameWorker_.kill(); });
    connect(&gameWorker_, &QProcess::started, this, [this] { gameWorker_.write(gameRequest_); gameWorker_.closeWriteChannel(); });
    connect(&gameWorker_, &QProcess::stateChanged, this, [this] { emit gamesChanged(); });
    connect(&gameWorker_, &QProcess::readyReadStandardOutput, this, [this] {
        gameOutput_ += gameWorker_.readAllStandardOutput(); if (gameOutput_.size() > 8 * 1024 * 1024) gameWorker_.kill();
    });
    connect(&gameWorker_, &QProcess::readyReadStandardError, this, [this] {
        appendStderrTail(gameStderr_, gameWorker_.readAllStandardError());
    });
    connect(&gameWorker_, &QProcess::errorOccurred, this, [this](auto e) {
        if (e == QProcess::FailedToStart) {
            gameDeadline_.stop();
            gameRequest_.clear();
            gameOutput_.clear();
            gameAction_.clear();
            gameStatus_ = formatHelperStartError(QStringLiteral("游戏扫描组件"), gameWorker_);
            emit actionNotice(QStringLiteral("error"), QStringLiteral("游戏扫描失败"), gameStatus_);
            emit gamesChanged();
        }
    });
    connect(&gameWorker_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &AppController::finishGameTask);
    // Tests and renders use an explicitly isolated data directory; only a normal
    // interactive launch automatically reads this computer's launcher records.
    if (dataDirectory.isEmpty()) QTimer::singleShot(0, this, &AppController::scanGames);
    latencyDeadline_.setSingleShot(true);
    connect(&latencyDeadline_, &QTimer::timeout, this, [this] { latencyTimedOut_ = true; latencyWorker_.kill(); });
    connect(&latencyWorker_, &QProcess::started, this, [this] { latencyWorker_.write(latencyRequest_); });
    connect(&latencyWorker_, &QProcess::readyReadStandardOutput, this, &AppController::receiveLatency);
    connect(&latencyWorker_, &QProcess::readyReadStandardError, this, [this] {
        appendStderrTail(latencyStderr_, latencyWorker_.readAllStandardError());
    });
    connect(&latencyWorker_, &QProcess::errorOccurred, this, [this](auto error) {
        if (error != QProcess::FailedToStart || !latencyActive_) return;
        latencyDeadline_.stop();
        const auto errMsg = formatHelperStartError(QStringLiteral("测速组件"), latencyWorker_);
        storeLatencyResult({{"category", "worker_error"}, {"detail", errMsg}});
        latencyStatus_ = errMsg;
        emit actionNotice(QStringLiteral("error"), QStringLiteral("测速组件启动失败"), latencyStatus_);
        endLatencyTests();
    });
    connect(&latencyWorker_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &AppController::finishLatencyTest);
    latencyExpiry_.setInterval(30000);
    connect(&latencyExpiry_, &QTimer::timeout, this, [this] {
        if (latencyResults_.isEmpty()) return;
        const auto now = QDateTime::currentDateTimeUtc();
        bool newlyStale = false;
        for (auto it = latencyResults_.begin(); it != latencyResults_.end(); ++it) {
            if (it.value().value("stale").toBool()) continue;
            const auto sampled = QDateTime::fromString(it.value().value("sampledAt").toString(), Qt::ISODateWithMs);
            if (sampled.isValid() && sampled.secsTo(now) >= 300) {
                it.value()["stale"] = true;
                newlyStale = true;
            }
        }
        if (newlyStale) emit changed();
    });
    latencyExpiry_.start();
    protocols_ = netch::protocolCatalog().value("protocols").toArray().toVariantList();
    if (corePath().isEmpty()) {
        for (const auto& suffix : {"/bin/sing-box.exe", "/bin/sing_box/sing-box.exe"})
            if (QFileInfo::exists(root_ + suffix)) { setCorePath(root_ + suffix); break; }
    }
    profilePath_ = dataDirectory_ + "/node.json";
    const bool hadSubscriptionStore = QFileInfo::exists(dataDirectory_ + "/subscriptions.json");
    storeError_ = store_.load();
    if (!storeError_.isEmpty()) subscriptionStatus_ = storeError_;
    if (!hadSubscriptionStore && storeError_.isEmpty() && store_.groups().isEmpty() && QFileInfo::exists(profilePath_)) {
        const auto profile = netch::readProfile(profilePath_);
        if (profile) {
            const auto parsed = netch::parseSubscription(QJsonDocument(netch::profileObject(profile.profile)).toJson());
            const auto error = store_.add(QStringLiteral("本地节点"), {}, {}, parsed);
            if (!error.isEmpty()) subscriptionStatus_ = error;
        }
    }
    refreshProfileName();
    subscriptionDeadline_.setSingleShot(true);
    connect(&subscriptionDeadline_, &QTimer::timeout, this, [this] { subscriptionWorker_.kill(); });
    connect(&subscriptionWorker_, &QProcess::started, this, [this] {
        subscriptionWorker_.write(subscriptionRequest_); subscriptionWorker_.closeWriteChannel();
    });
    connect(&subscriptionWorker_, &QProcess::stateChanged, this, [this] { emit changed(); });
    connect(&subscriptionWorker_, &QProcess::readyReadStandardOutput, this, [this] {
        subscriptionOutput_ += subscriptionWorker_.readAllStandardOutput();
        if (subscriptionOutput_.size() > 8 * 1024 * 1024) subscriptionWorker_.kill();
    });
    connect(&subscriptionWorker_, &QProcess::readyReadStandardError, this, [this] {
        appendStderrTail(subscriptionStderr_, subscriptionWorker_.readAllStandardError());
    });
    connect(&subscriptionWorker_, &QProcess::errorOccurred, this, [this](auto e) {
        if (e == QProcess::FailedToStart) {
            subscriptionDeadline_.stop(); subscriptionRequest_.clear();
            subscriptionStatus_ = formatHelperStartError(QStringLiteral("订阅组件"), subscriptionWorker_);
            emit actionNotice(QStringLiteral("error"), QStringLiteral("订阅组件启动失败"), subscriptionStatus_);
            emit changed();
        }
    });
    connect(&subscriptionWorker_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &AppController::finishSubscription);
    killTimer_.setSingleShot(true);
    connect(&killTimer_, &QTimer::timeout, this, [this] { worker_.kill(); });
    connect(&worker_, &QProcess::readyReadStandardOutput, this, &AppController::receive);
    connect(&worker_, &QProcess::readyReadStandardError, this, [this] {
        appendStderrTail(workerStderr_, worker_.readAllStandardError());
    });
    connect(&worker_, &QProcess::errorOccurred, this, [this](auto error) {
        if (error == QProcess::FailedToStart) {
            gameStarting_ = false;
            message("failed", formatHelperStartError(QStringLiteral("核心转发组件"), worker_));
            emit actionNotice(QStringLiteral("error"), QStringLiteral("加速启动失败"), detail_);
        }
        if (quitting_ && worker_.state() == QProcess::NotRunning) QCoreApplication::quit();
    });
    connect(&worker_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this](int code, auto status) {
        killTimer_.stop(); receive();
        appendStderrTail(workerStderr_, worker_.readAllStandardError());
        captureActive_ = false; gameStarting_ = false;
        if (state_ != "failed") {
            if (state_ != "stopping" && (status != QProcess::NormalExit || code != 0)) {
                const auto errTail = formatStderrTail(workerStderr_);
                const auto msg = errTail.isEmpty()
                    ? QStringLiteral("转发进程意外退出 (code %1)").arg(code)
                    : QStringLiteral("转发进程意外退出 (code %1): %2").arg(code).arg(errTail);
                message("failed", msg);
                emit actionNotice(QStringLiteral("error"), QStringLiteral("加速异常退出"), msg);
            } else {
                message("idle", QStringLiteral("连接已停止"));
            }
        }
        workerStderr_.clear();
        uploadBps_ = 0; downloadBps_ = 0; peakBps_ = 0;
        lastUploadBytes_ = 0; lastDownloadBytes_ = 0; hasStatsSample_ = false;
        speedHistory_.clear();
        emit changed();
        emit telemetryChanged();
        if (quitting_) QCoreApplication::quit();
    });
}
AppController::~AppController() {
    latencyActive_ = false;
    if (latencyWorker_.state() != QProcess::NotRunning) { latencyWorker_.kill(); latencyWorker_.waitForFinished(2000); }
    if (gameScanBusy()) { gameWorker_.kill(); gameWorker_.waitForFinished(2000); }
    if (subscriptionBusy()) { subscriptionWorker_.kill(); subscriptionWorker_.waitForFinished(2000); }
    if (worker_.state() != QProcess::NotRunning) { worker_.kill(); worker_.waitForFinished(2000); }
}
void AppController::setCorePath(const QString& path) {
    if (busy() || latencyBusy()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("核心使用中"), QStringLiteral("请先停止加速或测速后再修改核心路径"));
        emit changed();
        return;
    }
    settings_.setValue("corePath", QDir::toNativeSeparators(path.trimmed()));
    emit changed();
}
void AppController::setDarkMode(bool enabled) {
    if (enabled == darkMode()) return;
    settings_.setValue("darkMode", enabled);
    emit changed();
}
void AppController::setStunHost(const QString& host) {
    if (busy()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("核心运行中"), QStringLiteral("请先停止当前加速后再修改 STUN 服务器"));
        emit changed();
        return;
    }
    const auto trimmed = host.trimmed();
    if (trimmed.isEmpty()) {
        settings_.setValue("stunHost", QStringLiteral("stun.cloudflare.com"));
        emit changed();
        return;
    }
    static const QRegularExpression validHost(QStringLiteral("^[A-Za-z0-9.-]{1,253}(:[0-9]{1,5})?$"));
    if (!validHost.match(trimmed).hasMatch() || trimmed.startsWith('-')) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("STUN 地址无效"), QStringLiteral("请输入有效的主机名或 主机:端口（如 stun.cloudflare.com）"));
        emit changed();
        return;
    }
    settings_.setValue("stunHost", trimmed);
    emit changed();
}
void AppController::toggleFavoriteNode(const QString& id) {
    if (id.isEmpty()) return;
    auto favs = favoriteNodes();
    const bool removed = favs.removeAll(id) > 0;
    if (!removed) favs.append(id);
    settings_.setValue("favoriteNodes", favs);
    emit changed();
}
void AppController::clearLogs() {
    logs_.clear();
    emit changed();
    emit actionNotice(QStringLiteral("info"), QStringLiteral("日志已清空"), QStringLiteral("运行事件记录已重置"));
}
void AppController::runDiagnostics() {
    QVariantList list;
    const auto appDir = QCoreApplication::applicationDirPath();
    auto addItem = [&](const QString& name, bool ok, const QString& status, const QString& detail) {
        list.append(QVariantMap{{"name", name}, {"ok", ok}, {"status", status}, {"detail", detail}});
    };

    // 1. sing-box.exe
    const auto core = corePath();
    if (core.isEmpty() || !QFileInfo(core).isFile()) {
        addItem(QStringLiteral("sing-box 核心"), false, QStringLiteral("缺失"),
                QStringLiteral("未找到 sing-box.exe，请在设置中指定核心路径"));
    } else {
        QString versionOut;
        bool ok = false;
        for (const auto& arg : {QStringLiteral("version"), QStringLiteral("--version")}) {
            QProcess proc;
            proc.start(core, {arg});
            if (proc.waitForFinished(3000) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
                const auto text = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
                versionOut = text.section('\n', 0, 0).trimmed();
                ok = !versionOut.isEmpty();
                if (ok) break;
            }
        }
        addItem(QStringLiteral("sing-box 核心"), ok,
                ok ? QStringLiteral("正常") : QStringLiteral("异常"),
                ok ? versionOut : QStringLiteral("无法执行 sing-box 版本检查：%1").arg(core));
    }

    // 2. Helper executables
    for (const auto& bin : {QStringLiteral("NetchWorker.exe"), QStringLiteral("NetchLatency.exe"),
                            QStringLiteral("NetchSubscription.exe"), QStringLiteral("NetchGameScan.exe")}) {
        const auto full = resolveHelperExe(root_, bin);
        const bool exists = QFileInfo(full).isFile();
        addItem(bin, exists, exists ? QStringLiteral("就绪") : QStringLiteral("缺失"),
                exists ? QDir::toNativeSeparators(full) : QStringLiteral("运行目录缺少 %1").arg(bin));
    }

    // 3. Redirector.bin + nfapi.dll
    const bool hasRedir = QFileInfo::exists(appDir + "/Redirector.bin");
    const bool hasNfapi = QFileInfo::exists(appDir + "/nfapi.dll");
    const bool redirOk = hasRedir && hasNfapi;
    QString redirDetail;
    if (redirOk) redirDetail = QStringLiteral("Redirector.bin 与 nfapi.dll 均已就绪");
    else if (!hasRedir && !hasNfapi) redirDetail = QStringLiteral("缺少 Redirector.bin 与 nfapi.dll（仅影响游戏进程拦截）");
    else redirDetail = QStringLiteral("缺少 %1").arg(hasRedir ? QStringLiteral("nfapi.dll") : QStringLiteral("Redirector.bin"));
    addItem(QStringLiteral("Redirector 转发库"), redirOk, redirOk ? QStringLiteral("就绪") : QStringLiteral("缺失"), redirDetail);

#ifdef Q_OS_WIN
    // 4. netfilter2 service
    bool svcOk = false;
    QString svcStatus = QStringLiteral("未安装");
    QString svcDetail = QStringLiteral("未检测到 netfilter2 驱动服务，请使用经典版安装驱动");
    if (const auto scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT)) {
        if (const auto svc = OpenServiceW(scm, L"netfilter2", SERVICE_QUERY_STATUS)) {
            SERVICE_STATUS st{};
            if (QueryServiceStatus(svc, &st)) {
                svcOk = (st.dwCurrentState == SERVICE_RUNNING);
                if (st.dwCurrentState == SERVICE_RUNNING) {
                    svcStatus = QStringLiteral("运行中");
                    svcDetail = QStringLiteral("netfilter2 驱动服务正在运行");
                } else if (st.dwCurrentState == SERVICE_STOPPED) {
                    svcStatus = QStringLiteral("已停止");
                    svcDetail = QStringLiteral("netfilter2 服务已安装但未运行，游戏加速需其处于运行状态");
                } else {
                    svcStatus = QStringLiteral("过渡态");
                    svcDetail = QStringLiteral("netfilter2 服务状态码：%1").arg(st.dwCurrentState);
                }
            }
            CloseServiceHandle(svc);
        }
        CloseServiceHandle(scm);
    }
    addItem(QStringLiteral("netfilter2 驱动"), svcOk, svcStatus, svcDetail);

    // 5. Admin elevation
    const bool isAdmin = IsUserAnAdmin() != FALSE;
    addItem(QStringLiteral("管理员权限"), isAdmin,
            isAdmin ? QStringLiteral("已提权") : QStringLiteral("标准用户"),
            isAdmin ? QStringLiteral("当前具备管理员权限，可执行系统级游戏流量拦截")
                    : QStringLiteral("当前为标准权限；SOCKS 模式可用，游戏进程拦截建议以管理员身份运行"));
#endif

    diagnostics_ = std::move(list);
    int failCount = 0;
    for (const auto& item : diagnostics_) if (!item.toMap().value("ok").toBool()) ++failCount;
    emit changed();
    emit actionNotice(failCount == 0 ? QStringLiteral("success") : QStringLiteral("info"),
                      QStringLiteral("环境诊断完成"),
                      failCount == 0 ? QStringLiteral("全部 %1 项检查通过").arg(diagnostics_.size())
                                     : QStringLiteral("完成 %1 项检查，其中 %2 项需关注").arg(diagnostics_.size()).arg(failCount));
}
void AppController::message(QString state, QString detail) {
    state_ = std::move(state); detail_ = std::move(detail);
    logs_.prepend(QDateTime::currentDateTime().toString("HH:mm:ss") + "  " + detail_);
    while (logs_.size() > 150) logs_.removeLast();
    emit changed();
    emit telemetryChanged();
}
void AppController::importProfile(const QUrl& url) {
    if (!url.isLocalFile()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("无效文件"), QStringLiteral("请选择本地节点配置文件"));
        return;
    }
    fetchSubscription({{"file", url.toLocalFile()}}, QFileInfo(url.toLocalFile()).completeBaseName(), {}, {});
}
void AppController::importNodeLinks(const QString& text) {
    const auto data = text.trimmed().toUtf8();
    if (data.isEmpty() || data.size() > netch::pastedNodeLimit) {
        subscriptionStatus_ = QStringLiteral("请输入节点分享链接，粘贴内容最多 256 KiB");
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("分享链接无效"), subscriptionStatus_);
        emit changed();
        return;
    }
    fetchSubscription({{"pastedNodes", QString::fromLatin1(data.toBase64())}}, {}, {}, {});
}
void AppController::start() { startWorker({}); }
QString AppController::gameRoutePath() const {
    if (hasCustomGameRoute()) return customGameRoutePath();
    const auto game = gameLibrary_.selectedGame();
    return netch::findGameRoutes(modeDirectory_, game.value("name").toString(), game.value("executable").toString());
}
QString AppController::customGameRoutePath() const {
    const auto id = gameLibrary_.selectedId();
    if (id.isEmpty()) return {};
    const auto key = QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha256).toHex();
    return dataDirectory_ + "/game-rules/" + QString::fromLatin1(key) + ".json";
}
bool AppController::hasCustomGameRoute() const { return QFileInfo(customGameRoutePath()).isFile(); }
QString AppController::gameRouteName() const {
    return hasCustomGameRoute() ? QStringLiteral("自定义分流") : QFileInfo(gameRoutePath()).completeBaseName();
}
void AppController::importGameRoute(const QUrl& url) {
    const auto destination = customGameRoutePath();
    if (busy()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("加速运行中"), QStringLiteral("请先停止加速后再修改分流规则"));
        return;
    }
    if (!url.isLocalFile() || destination.isEmpty()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("无法导入规则"), QStringLiteral("请先选择游戏并指定本地 JSON 分流文件"));
        return;
    }
    QFile source(url.toLocalFile());
    bool ok = false;
    if (QFileInfo(source).suffix().compare("json", Qt::CaseInsensitive) != 0) {
        gameStatus_ = QStringLiteral("请选择游戏分流 JSON 文件");
    } else if (!source.open(QIODevice::ReadOnly) || !QDir().mkpath(QFileInfo(destination).absolutePath())) {
        gameStatus_ = QStringLiteral("无法读取或保存游戏分流规则");
    } else {
        const auto data = source.read(256 * 1024 + 1);
        QSaveFile file(destination);
        if (const auto rule = netch::parseGameRoutePolicy(data); !rule.error.isEmpty()) {
            gameStatus_ = rule.error;
        } else if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
            gameStatus_ = QStringLiteral("游戏分流规则保存失败");
        } else {
            setPreferGameRoutes(true);
            gameStatus_ = QStringLiteral("已为所选游戏导入分流规则");
            ok = true;
        }
    }
    emit actionNotice(ok ? QStringLiteral("success") : QStringLiteral("error"),
                      ok ? QStringLiteral("分流规则已导入") : QStringLiteral("导入规则失败"), gameStatus_);
    emit gamesChanged();
}
void AppController::clearGameRoute() {
    if (busy()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("加速运行中"), QStringLiteral("请先停止加速后再移除自定义规则"));
        return;
    }
    if (!hasCustomGameRoute()) return;
    const bool removed = QFile::remove(customGameRoutePath());
    gameStatus_ = removed
        ? QStringLiteral("已移除自定义规则，恢复默认分流")
        : QStringLiteral("无法移除自定义规则");
    emit actionNotice(removed ? QStringLiteral("info") : QStringLiteral("error"),
                      QStringLiteral("分流规则"), gameStatus_);
    emit gamesChanged();
}
void AppController::setPreferGameRoutes(bool enabled) {
    if (busy()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("加速运行中"), QStringLiteral("请先停止当前加速后再切换游戏分流"));
        emit changed();
        return;
    }
    settings_.setValue("preferGameRoutes", enabled);
    emit changed();
    emit telemetryChanged();
}
void AppController::setAcceleratePlatforms(bool enabled) {
    if (busy()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("加速运行中"), QStringLiteral("请先停止当前加速后再切换平台加速"));
        emit changed();
        return;
    }
    settings_.setValue("acceleratePlatforms", enabled);
    emit changed();
    emit telemetryChanged();
}
void AppController::startGame() {
    if (busy() || subscriptionBusy()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("操作进行中"),
                          busy() ? QStringLiteral("加速核心已在运行或正在停止") : QStringLiteral("正在更新订阅，请稍候"));
        return;
    }
    const auto path = gameLibrary_.selectedGame().value("executable").toString();
    const bool withPlatforms = acceleratePlatforms();
    if (path.isEmpty() && !withPlatforms) {
        const auto msg = QStringLiteral("请先选择游戏，或开启「同时加速游戏平台」");
        message("failed", msg);
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("未选择游戏"), msg);
        return;
    }
    const QString rule = !path.isEmpty() && preferGameRoutes()
        ? (withPlatforms ? (hasCustomGameRoute() ? customGameRoutePath() : QString{}) : gameRoutePath())
        : QString{};
    startWorker(path, rule, withPlatforms);
}
void AppController::startWorker(const QString& executable, const QString& gameRule, bool includePlatforms) {
    if (busy() || subscriptionBusy()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("操作进行中"),
                          busy() ? QStringLiteral("加速核心已在运行或正在停止") : QStringLiteral("正在更新订阅，请稍候"));
        return;
    }
    const auto selected = store_.selectedProfile();
    if (selected.isEmpty()) {
        const auto msg = QStringLiteral("请先添加订阅或导入节点，并选择节点");
        message("failed", msg);
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("未选择节点"), msg);
        return;
    }
    const auto usable = netch::parseProfile(selected);
    if (!usable) {
        message("failed", usable.error);
        emit actionNotice(QStringLiteral("error"), QStringLiteral("节点配置无效"), usable.error);
        return;
    }
    if (!QFileInfo(corePath()).isFile()) {
        const auto msg = QStringLiteral("请在设置中选择 sing-box.exe");
        message("failed", msg);
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("缺少核心程序"), msg);
        return;
    }
    if (latencyActive_) {
        cancelLatencyTests();
        emit actionNotice(QStringLiteral("info"), QStringLiteral("已停止测速"), QStringLiteral("正在启动节点连接"));
    }
    QDir().mkpath(QFileInfo(profilePath_).absolutePath());
    QSaveFile profile(profilePath_);
    const auto data = QJsonDocument(selected).toJson(QJsonDocument::Compact);
    if (!profile.open(QIODevice::WriteOnly)) {
        const auto msg = QStringLiteral("无法保存连接配置");
        message("failed", msg);
        emit actionNotice(QStringLiteral("error"), QStringLiteral("启动失败"), msg);
        return;
    }
    profile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (profile.write(data) != data.size() || !profile.commit()) {
        const auto msg = QStringLiteral("连接配置保存失败");
        message("failed", msg);
        emit actionNotice(QStringLiteral("error"), QStringLiteral("启动失败"), msg);
        return;
    }
    pending_.clear();
    workerStderr_.clear();
    const bool hasGame = !executable.isEmpty();
    gameStarting_ = hasGame || includePlatforms;
    captureTraffic_ = QStringLiteral("—");
    udpPrioritySent_ = -1;
    udpProbe_.clear();
    uploadBps_ = 0; downloadBps_ = 0; peakBps_ = 0;
    lastUploadBytes_ = 0; lastDownloadBytes_ = 0; hasStatsSample_ = false;
    speedHistory_.clear();
    statsClock_.restart();
    const quint16 socksPort = pickLoopbackPort(17890);
    worker_.setProgram(resolveHelperExe(root_, QStringLiteral("NetchWorker.exe")));
    QStringList arguments{"--core", corePath(), "--profile", profilePath_, "--port", QString::number(socksPort)};
    if (gameStarting_) {
        const auto [stunAddr, stunPort] = parseStunTarget(stunHost());
        arguments.append({"--stun", stunAddr, "--stun-port", QString::number(stunPort)});
        if (hasGame) {
            const auto game = gameLibrary_.selectedGame();
            arguments.append({"--game", executable});
            const auto gameRoot = game.value("installDir").toString(), platform = game.value("source").toString();
            if (!gameRoot.isEmpty()) arguments.append({"--game-root", gameRoot});
            if (!platform.isEmpty()) arguments.append({"--game-platform", platform});
        }
        if (includePlatforms) arguments.append("--include-platforms");
    }
    if (!gameRule.isEmpty()) arguments.append({"--game-rule", gameRule});
    worker_.setArguments(arguments);
    message("starting", QStringLiteral("正在启动隔离核心进程（端口 %1）").arg(socksPort));
    worker_.start(); emit changed();
}
void AppController::stop() {
    if (!busy()) return;
    message("stopping", QStringLiteral("正在关闭节点"));
    worker_.write("stop\n"); killTimer_.start(4000);
}
void AppController::shutdown() {
    quitting_ = true;
    cancelLatencyTests();
    if (gameScanBusy()) gameWorker_.kill();
    if (subscriptionBusy()) subscriptionWorker_.kill();
    if (busy()) stop(); else QCoreApplication::quit();
}
void AppController::refreshProfileName() {
    profileName_ = store_.selectedProfile()["name"].toString(QStringLiteral("尚未选择节点"));
}
QString AppController::gameIconCachePath(const QString& id) const {
    static const QRegularExpression safeHex(QStringLiteral("^[0-9a-fA-F]{1,64}$"));
    const QString key = safeHex.match(id).hasMatch()
        ? id
        : QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha256).toHex());
    return dataDirectory_ + "/icons/" + key + ".png";
}
QVariantMap AppController::enrichGame(const QJsonObject& obj, int* extractBudget, bool* morePending) const {
    if (obj.isEmpty()) return {};
    static const QStringList colors{"#d9e5e8", "#dce5d9", "#e9e0d0", "#e9dcd2", "#e1dded"};
    auto g = obj.toVariantMap();
    const auto id = obj.value("id").toString();
    const auto name = obj.value("name").toString();
    QString initials;
    for (const auto& word : name.split(' ', Qt::SkipEmptyParts)) {
        if (!word.isEmpty()) initials += word.left(1).toUpper();
        if (initials.size() >= 3) break;
    }
    g["monogram"] = initials.isEmpty() ? QStringLiteral("G") : initials;
    g["tint"] = colors[int(id.left(2).toUInt(nullptr, 16) % uint(colors.size()))];
    g["subtitle"] = obj.value("source").toString();
    g["hasRule"] = !obj.value("ruleName").toString().isEmpty();

    const auto coverPath = obj.value("coverPath").toString();
    g["coverUrl"] = (!coverPath.isEmpty() && QFileInfo::exists(coverPath))
        ? QUrl::fromLocalFile(coverPath).toString()
        : QString{};

    QString iconUrl;
    const auto iconPath = obj.value("iconPath").toString();
    if (!iconPath.isEmpty() && QFileInfo::exists(iconPath)) {
        iconUrl = QUrl::fromLocalFile(iconPath).toString();
    } else if (!id.isEmpty()) {
        const auto cachePath = gameIconCachePath(id);
        if (QFileInfo::exists(cachePath)) {
            iconUrl = QUrl::fromLocalFile(cachePath).toString();
        }
#ifdef Q_OS_WIN
        else {
            const auto exe = obj.value("executable").toString();
            if (!exe.isEmpty() && QFileInfo::exists(exe) && !iconAttempted_.contains(id)) {
                if (!extractBudget || *extractBudget > 0) {
                    if (extractBudget) --(*extractBudget);
                    iconAttempted_.insert(id);
                    if (extractExeIconPng(exe, cachePath))
                        iconUrl = QUrl::fromLocalFile(cachePath).toString();
                } else if (morePending) {
                    *morePending = true;
                }
            }
        }
#endif
    }
    g["iconUrl"] = iconUrl;
    return g;
}
QVariantMap AppController::selectedGame() const {
    return enrichGame(gameLibrary_.selectedGame());
}
QVariantList AppController::games() const {
    QVariantList result;
    int budget = 8;
    bool morePending = false;
    for (const auto& v : gameLibrary_.games()) {
        result.append(enrichGame(v.toObject(), &budget, &morePending));
    }
    if (morePending && !pendingIconRefresh_) {
        pendingIconRefresh_ = true;
        auto* self = const_cast<AppController*>(this);
        QTimer::singleShot(25, self, [self] {
            self->pendingIconRefresh_ = false;
            emit self->gamesChanged();
        });
    }
    return result;
}
void AppController::requestGameTask(QJsonObject request) {
    if (gameScanBusy() || quitting_) {
        if (gameScanBusy()) emit actionNotice(QStringLiteral("warn"), QStringLiteral("扫描中"), QStringLiteral("游戏扫描正在进行，请稍候"));
        return;
    }
    if (!gameStoreError_.isEmpty()) {
        gameStatus_ = gameStoreError_;
        emit actionNotice(QStringLiteral("error"), QStringLiteral("游戏库异常"), gameStoreError_);
        emit gamesChanged();
        return;
    }
    gameAction_ = request["action"].toString(); request["modeDirectory"] = modeDirectory_;
    gameRequest_ = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    if (gameRequest_.size() > 1024 * 1024) { gameStatus_ = QStringLiteral("扫描请求超过上限"); emit gamesChanged(); return; }
    gameOutput_.clear();
    gameStderr_.clear();
    gameStatus_ = gameAction_ == "scan" ? QStringLiteral("正在扫描已安装游戏…") : QStringLiteral("正在检查游戏程序…");
    gameWorker_.setProgram(resolveHelperExe(root_, QStringLiteral("NetchGameScan.exe"))); gameWorker_.setArguments({});
    gameWorker_.start(); gameDeadline_.start(30000); emit gamesChanged();
}
void AppController::scanGames() {
    QJsonArray existing;
    for (const auto& v : gameLibrary_.games()) {
        const auto g = v.toObject(); existing.append(QJsonObject{{"id", g["id"]}, {"installDir", g["installDir"]}, {"executable", g["executable"]}});
    }
    requestGameTask({{"action", "scan"}, {"existing", existing}});
}
void AppController::addGame(const QUrl& executable, const QString& name) {
    if (!executable.isLocalFile()) {
        gameStatus_ = QStringLiteral("请选择本机游戏 .exe 文件");
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("文件无效"), gameStatus_);
        emit gamesChanged();
        return;
    }
    requestGameTask({{"action", "add"}, {"executable", executable.toLocalFile()}, {"name", name.left(256)}});
}
bool AppController::updateGame(const QString& id, const QString& name, const QUrl& executable) {
    if (gameScanBusy() || captureActive_ || gameStarting_ || !gameStoreError_.isEmpty()) {
        const auto msg = !gameStoreError_.isEmpty() ? gameStoreError_ : QStringLiteral("游戏扫描或加速运行中，暂无法修改游戏信息");
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("暂无法修改"), msg);
        return false;
    }
    if (!executable.isEmpty() && !executable.isLocalFile()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("程序路径无效"), QStringLiteral("请选择本机游戏 .exe 文件"));
        return false;
    }
    const QString exePath = executable.isLocalFile() ? executable.toLocalFile() : QString{};
    const auto error = gameLibrary_.updateGame(id, name, exePath, modeDirectory_);
    if (!error.isEmpty()) {
        gameStatus_ = error;
        emit actionNotice(QStringLiteral("error"), QStringLiteral("修改游戏失败"), error);
        emit gamesChanged();
        return false;
    }
    if (!exePath.isEmpty()) {
        iconAttempted_.remove(id);
        QFile::remove(gameIconCachePath(id));
    }
    gameStatus_ = QStringLiteral("游戏信息已更新");
    emit actionNotice(QStringLiteral("success"), QStringLiteral("已更新游戏"), gameStatus_);
    emit gamesChanged();
    return true;
}
void AppController::removeGame(const QString& id) {
    if (gameScanBusy() || captureActive_ || gameStarting_ || !gameStoreError_.isEmpty()) {
        const auto msg = !gameStoreError_.isEmpty() ? gameStoreError_ : QStringLiteral("游戏扫描或加速运行中，暂无法移除游戏");
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("暂无法移除"), msg);
        return;
    }
    const auto error = gameLibrary_.remove(id);
    gameStatus_ = error.isEmpty() ? QStringLiteral("已从我的游戏移除，本地游戏文件保留") : error;
    if (error.isEmpty()) {
        iconAttempted_.remove(id);
        QFile::remove(gameIconCachePath(id));
        emit actionNotice(QStringLiteral("info"), QStringLiteral("已移除游戏"), gameStatus_);
    } else {
        emit actionNotice(QStringLiteral("error"), QStringLiteral("移除游戏失败"), error);
    }
    emit gamesChanged();
}
void AppController::selectGame(const QString& id) {
    if (gameScanBusy() || captureActive_ || gameStarting_ || !gameStoreError_.isEmpty()) {
        const auto msg = !gameStoreError_.isEmpty() ? gameStoreError_ : QStringLiteral("游戏扫描或加速运行中，暂无法切换游戏");
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("暂无法切换游戏"), msg);
        return;
    }
    const auto error = gameLibrary_.select(id);
    if (!error.isEmpty()) {
        gameStatus_ = error;
        emit actionNotice(QStringLiteral("error"), QStringLiteral("切换游戏失败"), error);
    }
    emit gamesChanged();
}
bool AppController::launchGame() {
    const auto game = gameLibrary_.selectedGame();
    const auto exe = game.value("executable").toString();
    if (exe.isEmpty()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("未选择游戏"), QStringLiteral("请先在游戏库中选择一款游戏"));
        return false;
    }
    if (!QFileInfo(exe).isFile()) {
        emit actionNotice(QStringLiteral("error"), QStringLiteral("找不到游戏程序"), QStringLiteral("文件不存在：%1").arg(exe));
        return false;
    }
    QString workDir = game.value("installDir").toString();
    if (workDir.isEmpty() || !QFileInfo(workDir).isDir())
        workDir = QFileInfo(exe).absolutePath();
    qint64 pid = 0;
    if (!QProcess::startDetached(exe, {}, workDir, &pid)) {
        emit actionNotice(QStringLiteral("error"), QStringLiteral("启动游戏失败"),
                          QStringLiteral("无法启动 %1，请检查文件权限或以管理员权限重试").arg(QFileInfo(exe).fileName()));
        return false;
    }
    emit actionNotice(QStringLiteral("success"), QStringLiteral("已启动游戏"), game.value("name").toString());
    return true;
}
void AppController::finishGameTask(int code, QProcess::ExitStatus status) {
    gameDeadline_.stop(); gameRequest_.clear(); gameOutput_ += gameWorker_.readAllStandardOutput();
    appendStderrTail(gameStderr_, gameWorker_.readAllStandardError());
    const auto errTail = formatStderrTail(gameStderr_);
    gameStderr_.clear();
    QJsonParseError parseError;
    const auto output = QJsonDocument::fromJson(gameOutput_, &parseError).object(); gameOutput_.clear();
    if (status != QProcess::NormalExit || parseError.error != QJsonParseError::NoError) {
        gameStatus_ = errTail.isEmpty()
            ? QStringLiteral("游戏扫描异常或超时，原游戏库已保留")
            : QStringLiteral("游戏扫描异常：%1").arg(errTail);
        logs_.prepend(QDateTime::currentDateTime().toString("HH:mm:ss") + "  " + gameStatus_);
        while (logs_.size() > 150) logs_.removeLast();
        emit actionNotice(QStringLiteral("error"), QStringLiteral("游戏扫描异常"), gameStatus_);
    } else if (code != 0 || !output["error"].toString().isEmpty()) {
        gameStatus_ = output["error"].toString(errTail.isEmpty() ? QStringLiteral("操作失败，原游戏库已保留") : errTail);
        emit actionNotice(QStringLiteral("error"), QStringLiteral("操作失败"), gameStatus_);
    } else if (gameAction_ == "add") {
        const auto error = gameLibrary_.add({output["game"].toObject(), {}});
        gameStatus_ = error.isEmpty() ? QStringLiteral("游戏已添加，重复条目已合并") : error;
        emit actionNotice(error.isEmpty() ? QStringLiteral("success") : QStringLiteral("error"),
                          error.isEmpty() ? QStringLiteral("已添加游戏") : QStringLiteral("添加失败"), gameStatus_);
    } else {
        netch::GameScanResult result{output["games"].toArray(), output["availability"].toObject(), {}, output["limited"].toBool()};
        const auto error = gameLibrary_.mergeScan(result);
        gameStatus_ = error.isEmpty() ? QStringLiteral("扫描完成：发现 %1 个安装项目；游戏库共 %2 项%3").arg(result.games.size()).arg(gameLibrary_.games().size())
            .arg(result.limited ? QStringLiteral("（部分目录达扫描上限，可手动添加）") : QString{}) : error;
        if (!error.isEmpty())
            emit actionNotice(QStringLiteral("error"), QStringLiteral("保存扫描结果失败"), error);
    }
    emit gamesChanged();
}
QVariantList AppController::subscriptions() const {
    QVariantList result;
    for (const auto& value : store_.groups()) {
        const auto g = value.toObject();
        // Never send subscription tokens or node credentials to the UI model.
        result.append(QVariantMap{{"id", g["id"].toString()}, {"name", g["name"].toString()},
            {"count", g["nodes"].toArray().size()}, {"remote", !g["url"].toString().isEmpty()},
            {"host", QUrl(g["url"].toString()).host()}, {"updated", g["updated"].toString()}, {"metadata", g["metadata"].toObject().toVariantMap()}});
    }
    return result;
}
int AppController::nodeCount() const {
    int count = 0;
    for (const auto& value : store_.groups())
        count += value.toObject()["nodes"].toArray().size();
    return count;
}
QVariantMap AppController::liveRates() const {
    return QVariantMap{
        {"uploadBps", uploadBps_},
        {"downloadBps", downloadBps_},
        {"totalBps", uploadBps_ + downloadBps_},
        {"peakBps", peakBps_},
        {"uploadTotal", lastUploadBytes_},
        {"downloadTotal", lastDownloadBytes_},
        {"history", speedHistory_}
    };
}
QVariantMap AppController::selectedNodeMeta() const {
    const auto p = store_.selectedProfile();
    if (p.isEmpty()) return {};
    return netch::describeProfileMetadata(p).toVariantMap();
}
QVariantList AppController::nodes() const {
    QVariantList result;
    const QSet<QString> favs = [this] {
        const auto list = favoriteNodes();
        return QSet<QString>(list.cbegin(), list.cend());
    }();
    for (const auto& value : store_.groups()) {
        const auto g = value.toObject();
        for (const auto& n : g["nodes"].toArray()) {
            const auto p = n.toObject();
            const auto id = g["id"].toString() + "/" + p["id"].toString();
            auto latency = latencyResults_.value(id);
            const auto sampled = QDateTime::fromString(latency.value("sampledAt").toString(), Qt::ISODateWithMs);
            latency["stale"] = sampled.isValid() && sampled.secsTo(QDateTime::currentDateTimeUtc()) >= 300;
            const auto meta = netch::describeProfileMetadata(p);
            QVariantMap entry{{"id", id}, {"name", p["name"].toString()}, {"protocol", p["protocol"].toString()},
                {"group", g["name"].toString()}, {"groupId", g["id"].toString()}, {"latency", latency},
                {"latencyHistory", latencyHistory_.value(id)},
                {"favorite", favs.contains(id)},
                {"transport", meta.value("transport").toString()}, {"security", meta.value("security").toString()},
                {"features", meta.value("features").toArray().toVariantList()}, {"summary", meta.value("summary").toString()},
                {"filterGroup", meta.value("filterGroup").toString()}, {"gameTier", meta.value("gameTier").toInt()},
                {"udpReady", meta.value("udpReady").toBool()},
                {"region", meta.value("region").toString()}, {"regionCode", meta.value("regionCode").toString()},
                {"connectionError", netch::parseProfile(p).error}};
            result.append(entry);
        }
    }
    return result;
}
void AppController::fetchSubscription(QJsonObject request, QString name, QString url, QString agent, QString updateId) {
    if (busy() || subscriptionBusy() || latencyBusy()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("操作进行中"), QStringLiteral("请等待当前任务完成后再更新订阅"));
        return;
    }
    if (!storeError_.isEmpty()) {
        subscriptionStatus_ = storeError_;
        emit actionNotice(QStringLiteral("error"), QStringLiteral("订阅存储异常"), storeError_);
        emit changed();
        return;
    }
    subscriptionName_ = std::move(name); subscriptionUrl_ = std::move(url); subscriptionAgent_ = std::move(agent); subscriptionUpdateId_ = std::move(updateId);
    manualNodeImport_ = request.contains("pastedNodes");
    subscriptionRequest_ = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    subscriptionOutput_.clear();
    subscriptionStderr_.clear();
    subscriptionWorker_.setProgram(resolveHelperExe(root_, QStringLiteral("NetchSubscription.exe")));
    subscriptionWorker_.setArguments({});
    subscriptionStatus_ = manualNodeImport_ ? QStringLiteral("正在解析分享链接…") : QStringLiteral("正在获取并解析订阅…");
    subscriptionWorker_.start(); subscriptionDeadline_.start(30000); emit changed();
}
void AppController::addSubscription(const QString& name, const QString& url, const QString& userAgent) {
    const auto link = url.trimmed();
    if (!netch::validSubscriptionUrl(link) || userAgent.size() > 256 || userAgent.contains('\r') || userAgent.contains('\n')) {
        subscriptionStatus_ = QStringLiteral("请输入有效的 HTTP / HTTPS 订阅地址及 User-Agent");
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("订阅参数无效"), subscriptionStatus_);
        emit changed();
        return;
    }
    for (const auto& g : store_.groups()) if (g.toObject()["url"].toString() == link) {
        subscriptionStatus_ = QStringLiteral("该订阅已存在，请点击更新");
        emit actionNotice(QStringLiteral("info"), QStringLiteral("订阅已存在"), subscriptionStatus_);
        emit changed();
        return;
    }
    fetchSubscription({{"url", link}, {"userAgent", userAgent}}, name, link, userAgent);
}
void AppController::updateSubscription(const QString& id) {
    for (const auto& value : store_.groups()) {
        const auto g = value.toObject();
        if (g["id"].toString() == id && !g["url"].toString().isEmpty()) {
            fetchSubscription({{"url", g["url"]}, {"userAgent", g["userAgent"]}}, g["name"].toString(), g["url"].toString(), g["userAgent"].toString(), id); return;
        }
    }
    emit actionNotice(QStringLiteral("warn"), QStringLiteral("无法更新"), QStringLiteral("仅远程订阅支持更新"));
}
void AppController::removeSubscription(const QString& id) {
    if (busy() || subscriptionBusy() || latencyBusy() || !storeError_.isEmpty()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("暂无法移除"), QStringLiteral("加速、测速或订阅更新期间无法移除分组"));
        return;
    }
    const auto error = store_.remove(id);
    if (error.isEmpty()) {
        auto favs = favoriteNodes();
        const auto prefix = id + QStringLiteral("/");
        favs.erase(std::remove_if(favs.begin(), favs.end(), [&](const QString& s) { return s.startsWith(prefix); }), favs.end());
        settings_.setValue("favoriteNodes", favs);
    }
    subscriptionStatus_ = error.isEmpty() ? QStringLiteral("分组已移除") : error;
    emit actionNotice(error.isEmpty() ? QStringLiteral("info") : QStringLiteral("error"),
                      error.isEmpty() ? QStringLiteral("已移除分组") : QStringLiteral("移除失败"), subscriptionStatus_);
    refreshProfileName(); emit changed();
}
void AppController::selectNode(const QString& id) {
    if (busy() || subscriptionBusy() || !storeError_.isEmpty()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("暂无法切换节点"),
                          busy() ? QStringLiteral("请先停止当前加速后再切换节点") : QStringLiteral("订阅更新期间无法切换节点"));
        return;
    }
    const auto error = store_.select(id);
    subscriptionStatus_ = error.isEmpty() ? netch::parseProfile(store_.selectedProfile()).error : error;
    if (subscriptionStatus_.isEmpty()) subscriptionStatus_ = QStringLiteral("节点已选择，连接时将校验核心兼容性");
    refreshProfileName(); emit changed();
}
void AppController::setLatencyTarget(const QString& value) {
    if (latencyBusy()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("测速进行中"), QStringLiteral("请先等待或取消当前测速后再修改测试地址"));
        emit changed();
        return;
    }
    const auto target = value.trimmed();
    if (!netch::validLatencyTarget(QUrl(target, QUrl::StrictMode))) {
        latencyStatus_ = QStringLiteral("请输入有效的 HTTP / HTTPS 测试地址，不含用户名或片段");
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("测试地址无效"), latencyStatus_);
        emit changed();
        return;
    }
    if (target != latencyTarget()) {
        settings_.setValue("latencyTarget", target);
        latencyResults_.clear();
        latencyHistory_.clear();
    }
    latencyStatus_ = QStringLiteral("测试地址已保存，推荐使用返回 204 的 HTTPS 地址"); emit changed();
}
void AppController::testNode(const QString& id) { testNodes({id}); }
void AppController::testAndOptimize(const QStringList& ids) {
    if (latencyActive_ || subscriptionBusy() || quitting_) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("测速不可用"), QStringLiteral("测速或订阅更新正在进行中"));
        return;
    }
    autoSelectAfterLatency_ = true;
    latencySelectionPool_ = ids;
    testNodes(ids);
    if (!latencyActive_) { autoSelectAfterLatency_ = false; latencySelectionPool_.clear(); }
}
bool AppController::selectBestNode(const QStringList& candidateIds) {
    if (busy() || subscriptionBusy() || !storeError_.isEmpty()) {
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("暂无法优选节点"), QStringLiteral("请先停止加速或等待订阅更新完成"));
        return false;
    }
    const QSet<QString> allowed(candidateIds.cbegin(), candidateIds.cend());
    const bool filter = !allowed.isEmpty();
    const auto now = QDateTime::currentDateTimeUtc();
    QString bestId, bestName, staleId, staleName, fallbackId, fallbackName;
    double bestScore = 1e9, bestMs = 1e9, staleScore = 1e9, staleMs = 1e9;
    int bestTier = -1, staleTier = -1, fallbackScore = -1;
    for (const auto& groupValue : store_.groups()) {
        const auto g = groupValue.toObject();
        const auto groupId = g["id"].toString();
        for (const auto& nodeValue : g["nodes"].toArray()) {
            const auto p = nodeValue.toObject();
            const auto id = groupId + "/" + p["id"].toString();
            if (filter && !allowed.contains(id)) continue;
            if (!netch::parseProfile(p)) continue;
            const auto meta = netch::describeProfileMetadata(p);
            if (!meta["udpReady"].toBool()) continue;
            const int tier = meta["gameTier"].toInt();
            const auto lat = latencyResults_.value(id);
            const auto cat = lat["category"].toString();
            const auto sampled = QDateTime::fromString(lat.value("sampledAt").toString(), Qt::ISODateWithMs);
            const bool isStale = lat.value("stale").toBool() || (sampled.isValid() && sampled.secsTo(now) >= 300);
            if (lat["ok"].toBool()) {
                const double ms = lat["latencyMs"].toDouble();
                const double score = ms - (tier >= 3 ? 12.0 : tier == 2 ? 4.0 : 0.0);
                if (!isStale) {
                    if (bestId.isEmpty() || score < bestScore || (qFuzzyCompare(score, bestScore) && (ms < bestMs || tier > bestTier))) {
                        bestId = id; bestName = p["name"].toString(); bestScore = score; bestMs = ms; bestTier = tier;
                    }
                } else {
                    if (staleId.isEmpty() || score < staleScore || (qFuzzyCompare(score, staleScore) && (ms < staleMs || tier > staleTier))) {
                        staleId = id; staleName = p["name"].toString(); staleScore = score; staleMs = ms; staleTier = tier;
                    }
                }
            } else {
                const bool notFailed = cat.isEmpty() || cat == "cancelled" || cat == "queued";
                const int rank = (notFailed ? 100 : 0) + tier;
                if (rank > fallbackScore) { fallbackScore = rank; fallbackId = id; fallbackName = p["name"].toString(); }
            }
        }
    }
    const QString chosenId = !bestId.isEmpty() ? bestId : (!staleId.isEmpty() ? staleId : fallbackId);
    if (chosenId.isEmpty()) {
        subscriptionStatus_ = QStringLiteral("当前列表中没有可用的游戏协议节点");
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("无可用节点"), subscriptionStatus_);
        emit changed();
        return false;
    }
    const auto err = store_.select(chosenId);
    if (!err.isEmpty()) {
        subscriptionStatus_ = err;
        emit actionNotice(QStringLiteral("error"), QStringLiteral("选择节点失败"), err);
        emit changed();
        return false;
    }
    refreshProfileName();
    if (!bestId.isEmpty()) {
        subscriptionStatus_ = QStringLiteral("已智能优选节点：%1（%2 ms）").arg(bestName).arg(qRound(bestMs));
    } else if (!staleId.isEmpty()) {
        subscriptionStatus_ = QStringLiteral("已优选过期测速节点：%1（%2 ms，建议重新测速）").arg(staleName).arg(qRound(staleMs));
    } else {
        subscriptionStatus_ = QStringLiteral("尚未完成测速，已按协议等级推荐：%1").arg(fallbackName);
    }
    emit actionNotice(QStringLiteral("success"), QStringLiteral("已选定优选节点"), subscriptionStatus_);
    emit changed();
    return true;
}
void AppController::testNodes(const QStringList& ids) {
    if (latencyActive_ || subscriptionBusy() || quitting_) {
        if (!quitting_) emit actionNotice(QStringLiteral("warn"), QStringLiteral("测速不可用"), QStringLiteral("测速或订阅更新正在进行中"));
        return;
    }
    if (!QFileInfo(corePath()).isFile()) {
        latencyStatus_ = QStringLiteral("请先在设置中选择可信的 sing-box.exe");
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("缺少核心程序"), latencyStatus_);
        emit changed();
        return;
    }
    if (!netch::validLatencyTarget(QUrl(latencyTarget(), QUrl::StrictMode))) {
        latencyStatus_ = QStringLiteral("测试地址无效，请重新设置");
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("测试地址无效"), latencyStatus_);
        emit changed();
        return;
    }
    if (ids.isEmpty() || ids.size() > 512) {
        latencyStatus_ = QStringLiteral("每批支持 1–512 个节点，请先筛选列表");
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("测速数量受限"), latencyStatus_);
        emit changed();
        return;
    }
    QHash<QString, QJsonObject> profiles;
    for (const auto& v : store_.groups()) {
        const auto group = v.toObject();
        for (const auto& n : group["nodes"].toArray()) {
            const auto p = n.toObject(); profiles.insert(group["id"].toString() + "/" + p["id"].toString(), p);
        }
    }
    latencyQueue_.clear();
    QSet<QString> seen;
    for (const auto& id : ids) if (profiles.contains(id) && !seen.contains(id)) { latencyQueue_.append({id, profiles[id]}); seen.insert(id); }
    if (latencyQueue_.isEmpty()) { latencyStatus_ = QStringLiteral("没有可测试的节点"); emit changed(); return; }
    latencyDirectory_ = std::make_unique<QTemporaryDir>();
    if (!latencyDirectory_->isValid()) { latencyStatus_ = QStringLiteral("无法创建测试配置目录"); emit changed(); return; }
    latencyIndex_ = 0; latencySuccess_ = 0; latencyCancelled_ = false; latencyActive_ = true;
    latencyCore_ = QFileInfo(corePath()).absoluteFilePath(); latencyBatchTarget_ = latencyTarget();
    for (const auto& item : latencyQueue_) latencyResults_[item.first] = {{"category", "queued"}};
    nextLatencyTest();
}
void AppController::nextLatencyTest() {
    if (!latencyActive_) return;
    if (latencyCancelled_ || latencyIndex_ >= latencyQueue_.size()) {
        latencyStatus_ = latencyCancelled_ ? QStringLiteral("测试已取消") : QStringLiteral("测试完成：%1 / %2 个节点收到成功响应").arg(latencySuccess_).arg(latencyQueue_.size());
        endLatencyTests(); return;
    }
    const auto& item = latencyQueue_[latencyIndex_]; latencyId_ = item.first;
    latencyPending_.clear(); latencyStderr_.clear(); latencyResult_ = {}; latencyFailure_.clear(); latencyTimedOut_ = false;
    const auto profilePath = latencyDirectory_->filePath("probe-node.json");
    QSaveFile file(profilePath); const auto data = QJsonDocument(item.second).toJson(QJsonDocument::Compact);
    if (!file.open(QIODevice::WriteOnly)) {
        storeLatencyResult({{"category", "local_error"}, {"detail", QStringLiteral("无法写入测试配置")}});
        ++latencyIndex_; QTimer::singleShot(0, this, &AppController::nextLatencyTest); return;
    }
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (file.write(data) != data.size() || !file.commit()) {
        storeLatencyResult({{"category", "local_error"}, {"detail", QStringLiteral("测试配置保存失败")}});
        ++latencyIndex_; QTimer::singleShot(0, this, &AppController::nextLatencyTest); return;
    }
    latencyRequest_ = QJsonDocument(QJsonObject{{"core", latencyCore_}, {"profile", profilePath}, {"target", latencyBatchTarget_}, {"timeoutMs", 8000}}).toJson(QJsonDocument::Compact) + '\n';
    latencyResults_[latencyId_] = {{"category", "testing"}};
    latencyStatus_ = QStringLiteral("正在测试 %1 / %2：%3").arg(latencyIndex_ + 1).arg(latencyQueue_.size()).arg(item.second["name"].toString());
    latencyWorker_.setProgram(resolveHelperExe(root_, QStringLiteral("NetchLatency.exe"))); latencyWorker_.setArguments({});
    latencyWorker_.start(); latencyDeadline_.start(35000); emit changed();
}
void AppController::receiveLatency() {
    latencyPending_ += latencyWorker_.readAllStandardOutput();
    if (latencyPending_.size() > 64 * 1024) { latencyFailure_ = QStringLiteral("测试组件输出超过上限"); latencyWorker_.kill(); return; }
    qsizetype end;
    while ((end = latencyPending_.indexOf('\n')) >= 0) {
        const auto line = latencyPending_.left(end); latencyPending_.remove(0, end + 1);
        const auto event = QJsonDocument::fromJson(line).object();
        if (event["state"].toString() == "latency_result") latencyResult_ = event;
        else if (event["state"].toString() == "failed") latencyFailure_ = event["detail"].toString();
    }
}
void AppController::storeLatencyResult(QVariantMap result) {
    if (!result.contains("sampledAt")) result["sampledAt"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    result["target"] = latencyBatchTarget_;
    if (result.value("ok").toBool()) {
        auto& hist = latencyHistory_[latencyId_];
        hist.append(result.value("latencyMs").toDouble());
        while (hist.size() > 5) hist.removeFirst();
        while (latencyHistory_.size() > 2048) {
            auto it = latencyHistory_.begin();
            if (it.key() == latencyId_) ++it;
            if (it == latencyHistory_.end()) break;
            latencyHistory_.erase(it);
        }
    } else {
        result.remove("latencyMs");
    }
    latencyResults_[latencyId_] = result;
    // Retain a bounded session cache, never write old network measurements as
    // current state to the subscription library.
    while (latencyResults_.size() > 2048) {
        auto oldest = latencyResults_.end();
        for (auto i = latencyResults_.begin(); i != latencyResults_.end(); ++i) {
            const auto category = i.value().value("category").toString();
            if (category == "queued" || category == "testing" || i.key() == latencyId_) continue;
            if (oldest == latencyResults_.end() || i.value().value("sampledAt").toString() < oldest.value().value("sampledAt").toString()) oldest = i;
        }
        if (oldest == latencyResults_.end()) break;
        latencyResults_.erase(oldest);
    }
}
void AppController::finishLatencyTest(int code, QProcess::ExitStatus status) {
    latencyDeadline_.stop(); receiveLatency(); latencyRequest_.clear();
    appendStderrTail(latencyStderr_, latencyWorker_.readAllStandardError());
    const auto errTail = formatStderrTail(latencyStderr_);
    latencyStderr_.clear();
    if (!latencyActive_) return;
    QVariantMap result;
    if (latencyCancelled_) result = {{"category", "cancelled"}, {"detail", QStringLiteral("测试已取消")}};
    else if (latencyTimedOut_) result = {{"category", "timeout"}, {"detail", QStringLiteral("测试进程超时")}};
    else if (status != QProcess::NormalExit || code != 0 || latencyResult_.isEmpty()) {
        const auto detail = !latencyFailure_.isEmpty()
            ? latencyFailure_
            : (!errTail.isEmpty() ? QStringLiteral("测速组件异常：%1").arg(errTail)
                                  : QStringLiteral("核心校验、启动或测试组件失败"));
        result = {{"category", "core_error"}, {"detail", detail}};
    } else {
        result = latencyResult_.toVariantMap();
        const auto ms = result.value("latencyMs").toDouble();
        const auto statusCode = result.value("httpStatus").toInt();
        if (result.value("ok").toBool() && (!latencyResult_.value("latencyMs").isDouble() || !std::isfinite(ms) || ms < 0 || ms > 15000 ||
            result.value("category").toString() != "success" || QUrl(result.value("target").toString()) != QUrl(latencyBatchTarget_) || statusCode < 200 || statusCode > 299))
            result = {{"category", "invalid_response"}, {"detail", QStringLiteral("测试结果无效")}};
    }
    if (result.value("ok").toBool()) ++latencySuccess_;
    storeLatencyResult(result); ++latencyIndex_; emit changed();
    QTimer::singleShot(0, this, &AppController::nextLatencyTest);
}
void AppController::cancelLatencyTests() {
    if (!latencyActive_) return;
    latencyCancelled_ = true;
    autoSelectAfterLatency_ = false;
    latencySelectionPool_.clear();
    if (latencyWorker_.state() != QProcess::NotRunning) { latencyWorker_.write("stop\n"); latencyDeadline_.start(2000); }
    else { latencyStatus_ = QStringLiteral("测试已取消"); endLatencyTests(); }
    emit changed();
    emit telemetryChanged();
}
void AppController::endLatencyTests() {
    for (const auto& item : latencyQueue_) {
        const auto category = latencyResults_.value(item.first).value("category").toString();
        if (category == "queued" || category == "testing") latencyResults_[item.first] = {{"category", "cancelled"}};
    }
    const bool optimize = autoSelectAfterLatency_ && !latencyCancelled_;
    const auto pool = latencySelectionPool_;
    autoSelectAfterLatency_ = false;
    latencySelectionPool_.clear();
    latencyActive_ = false; latencyDeadline_.stop(); latencyQueue_.clear(); latencyDirectory_.reset();
    latencyRequest_.clear(); latencyId_.clear();
    if (optimize) selectBestNode(pool);
    emit changed();
}
void AppController::finishSubscription(int exitCode, QProcess::ExitStatus status) {
    subscriptionDeadline_.stop(); subscriptionRequest_.clear();
    subscriptionOutput_ += subscriptionWorker_.readAllStandardOutput();
    appendStderrTail(subscriptionStderr_, subscriptionWorker_.readAllStandardError());
    const auto errTail = formatStderrTail(subscriptionStderr_);
    subscriptionStderr_.clear();
    QJsonParseError e;
    const auto doc = QJsonDocument::fromJson(subscriptionOutput_, &e).object(); subscriptionOutput_.clear();
    if (status != QProcess::NormalExit || e.error != QJsonParseError::NoError) {
        subscriptionStatus_ = errTail.isEmpty()
            ? QStringLiteral("订阅组件异常或超时，旧节点已保留")
            : QStringLiteral("订阅组件异常：%1").arg(errTail);
        logs_.prepend(QDateTime::currentDateTime().toString("HH:mm:ss") + "  " + subscriptionStatus_);
        while (logs_.size() > 150) logs_.removeLast();
        emit actionNotice(QStringLiteral("error"), QStringLiteral("订阅处理异常"), subscriptionStatus_);
    } else if (exitCode != 0 || !doc["error"].toString().isEmpty()) {
        subscriptionStatus_ = doc["error"].toString(errTail.isEmpty() ? QStringLiteral("订阅更新失败，旧节点已保留") : errTail);
        emit actionNotice(QStringLiteral("error"), QStringLiteral("订阅更新失败"), subscriptionStatus_);
    } else {
        // Validate child output again before it becomes persisted configuration.
        const auto parsed = netch::parseSubscription(QJsonDocument(doc["nodes"].toArray()).toJson(QJsonDocument::Compact));
        auto r = parsed; r.metadata = doc["metadata"].toObject();
        qsizetype saved = r.nodes.size();
        const auto error = manualNodeImport_ ? store_.appendManual(r, saved)
            : subscriptionUpdateId_.isEmpty() ? store_.add(subscriptionName_, subscriptionUrl_, subscriptionAgent_, r)
                                             : store_.replace(subscriptionUpdateId_, r);
        if (!error.isEmpty()) {
            subscriptionStatus_ = error;
            emit actionNotice(QStringLiteral("error"), QStringLiteral("保存节点失败"), error);
        } else if (manualNodeImport_ && saved == 0) {
            subscriptionStatus_ = QStringLiteral("识别到的节点已在「手动节点」分组中");
            emit actionNotice(QStringLiteral("info"), QStringLiteral("未新增节点"), subscriptionStatus_);
        } else {
            subscriptionStatus_ = QStringLiteral("已保存 %1 个节点，跳过 %2 个不兼容条目").arg(saved).arg(doc["skipped"].toInt());
            emit actionNotice(QStringLiteral("success"), QStringLiteral("节点已更新"), subscriptionStatus_);
        }
        refreshProfileName();
    }
    emit changed();
    emit telemetryChanged();
}
void AppController::receive() {
    pending_ += worker_.readAllStandardOutput();
    if (pending_.size() > 64 * 1024) { message("failed", QStringLiteral("worker 消息超过上限")); worker_.kill(); return; }
    qsizetype end;
    while ((end = pending_.indexOf('\n')) >= 0) {
        auto line = pending_.left(end); pending_.remove(0, end + 1);
        const auto event = QJsonDocument::fromJson(line).object();
        const auto state = event.value("state").toString();
        if (state == "udp_probe") {
            if (captureActive_ && state_ != "stopping") {
                if (event.contains("status")) {
                    udpProbe_.remove("rttMs");
                    udpProbe_.remove("jitterMs");
                    udpProbe_.remove("mapping");
                }
                const auto fields = event.toVariantMap();
                for (auto it = fields.cbegin(); it != fields.cend(); ++it)
                    udpProbe_.insert(it.key(), it.value());
                emit telemetryChanged();
            }
            continue;
        }
        if (state == "capture_stats") {
            if (captureActive_ && state_ != "stopping") {
                const QLocale locale;
                const qint64 up = event.value("upload").toInteger();
                const qint64 down = event.value("download").toInteger();
                const double elapsed = hasStatsSample_ ? std::max(0.25, double(statsClock_.restart()) / 1000.0) : 1.0;
                if (hasStatsSample_ && up >= lastUploadBytes_ && down >= lastDownloadBytes_) {
                    uploadBps_ = double(up - lastUploadBytes_) / elapsed;
                    downloadBps_ = double(down - lastDownloadBytes_) / elapsed;
                    const double total = uploadBps_ + downloadBps_;
                    if (total > peakBps_) peakBps_ = total;
                    speedHistory_.append(total);
                    while (speedHistory_.size() > 48) speedHistory_.removeFirst();
                } else {
                    statsClock_.restart();
                }
                lastUploadBytes_ = up;
                lastDownloadBytes_ = down;
                hasStatsSample_ = true;
                captureTraffic_ = QStringLiteral("上传 %1 · 下载 %2 · UDP 丢弃 %3")
                    .arg(locale.formattedDataSize(up),
                         locale.formattedDataSize(down),
                         locale.toString(event.value("udpDropped").toInteger()));
                udpPrioritySent_ = event.value("udpPrioritySent").toInteger(-1);
                emit telemetryChanged();
            }
            continue;
        }
        if (state_ == "stopping" && state != "failed" && state != "stopped") continue;
        if (state == "ready" && gameStarting_) {
            message("starting", QStringLiteral("核心已就绪，正在启用游戏流量转发"));
            continue;
        }
        if (state == "capture_ready") {
            gameStarting_ = false; captureActive_ = event.value("captureActive").toBool();
            QStringList programs;
            for (const auto& name : event.value("programs").toArray()) programs.append(name.toString());
            if (!programs.isEmpty())
                message("capture_ready", QStringLiteral("进程匹配范围：%1").arg(programs.join("、")));
        }
        if (state == "failed" || state == "stopped") {
            gameStarting_ = false; captureActive_ = false;
        }
        if (!state.isEmpty()) message(state, event.value("detail").toString());
    }
}
void AppController::openLegacy() {
    const auto path = root_ + "/Netch.exe";
    if (!QFileInfo::exists(path)) {
        const auto msg = QStringLiteral("请从现有 Netch 发布目录运行，以打开经典版");
        message("failed", msg);
        emit actionNotice(QStringLiteral("warn"), QStringLiteral("未找到经典版"), msg);
        return;
    }
    QProcess::startDetached(path, {}, root_);
}
