#include "GameCapture.hpp"
#include "GameProcesses.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {
// Keep these values aligned with Redirector's public aio_dial ABI.
enum Option { Loopback, Intranet, Parent, Icmp, Tcp, Udp, Dns, IcmpDelay, DnsOnly,
    DnsProxy, DnsHost, DnsPort, TargetHost, TargetPort, TargetUser, TargetPassword, Clear, Include, Bypass, UdpPriority };
QString exactPathRule(const QString& path) {
    QString rule = "^";
    for (const auto character : QDir::toNativeSeparators(path)) {
        if (QStringLiteral("\\.^$|()[]{}*+?").contains(character)) rule += '\\';
        rule += character;
    }
    return rule + "$";
}
bool driverRunning() {
    const auto manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) return false;
    const auto driver = OpenServiceW(manager, L"netfilter2", SERVICE_QUERY_STATUS);
    SERVICE_STATUS status{};
    const bool running = driver && QueryServiceStatus(driver, &status) && status.dwCurrentState == SERVICE_RUNNING;
    if (driver) CloseServiceHandle(driver);
    CloseServiceHandle(manager);
    return running;
}
}
#endif

GameCapture::~GameCapture() { stop(); }
QString GameCapture::start(const QString& executable, const QString& gameRoot, const QString& platform,
                           const QString& corePath, quint16 port, const QByteArray& user, const QByteArray& password,
                           bool includePlatforms) {
#ifdef Q_OS_WIN
    const bool hasGame = !executable.trimmed().isEmpty();
    QString path;
    if (hasGame) {
        const QFileInfo file(executable);
        path = file.canonicalFilePath();
        if (path.isEmpty() || !file.isFile() || file.suffix().compare("exe", Qt::CaseInsensitive) != 0)
            return QStringLiteral("找不到游戏主程序，请在我的游戏中重新指定");
        if (netch::excludedGameProcess(path))
            return QStringLiteral("所选程序属于浏览器、下载器、推流软件或本客户端，请选择游戏本体");
    } else if (!includePlatforms) {
        return QStringLiteral("找不到游戏主程序，请在我的游戏中重新指定");
    }
    if (!driverRunning()) return QStringLiteral("netfilter2 驱动未运行或无法读取状态，请通过经典版准备驱动");
    library_.setFileName(QCoreApplication::applicationDirPath() + "/Redirector.bin");
    if (!library_.load()) return QStringLiteral("无法加载 Redirector.bin，请使用完整 Windows 安装目录");
    const auto abi = reinterpret_cast<ULONG (__cdecl*)()>(library_.resolve("aio_getAbiVersion"));
    const auto dial = reinterpret_cast<BOOL (__cdecl*)(int, wchar_t*)>(library_.resolve("aio_dial"));
    const auto init = reinterpret_cast<BOOL (__cdecl*)()>(library_.resolve("aio_init"));
    if (!abi || abi() != 0x00020000 || !dial || !init || !library_.resolve("aio_free"))
        return QStringLiteral("Redirector 版本不兼容");
    const auto set = [&](Option option, const QString& value) {
        auto wide = value.toStdWString(); return dial(option, wide.data()) != FALSE;
    };
    const auto core = QFileInfo(corePath).canonicalFilePath();
    const bool hasUdpPriority = library_.resolve("aio_getUdpPrioritySent") != nullptr;
    if (!set(Clear, "") || !set(Bypass, netch::excludedGameProcessRule()) ||
        (!core.isEmpty() && !set(Bypass, exactPathRule(core))) ||
        !set(Loopback, "false") || !set(Intranet, "false") || !set(Parent, includePlatforms ? "true" : "false") ||
        !set(Icmp, "false") || !set(Dns, "false") || !set(Tcp, "true") || !set(Udp, "true") ||
        (hasUdpPriority && !set(UdpPriority, "true")) ||
        !set(TargetHost, "127.0.0.1") || !set(TargetPort, QString::number(port)) ||
        !set(TargetUser, QString::fromLatin1(user)) || !set(TargetPassword, QString::fromLatin1(password)))
        return QStringLiteral("无法设置游戏转发规则");
    const auto paths = hasGame
        ? netch::gameProcessPaths(path, gameRoot, platform, netch::installedGameProcessSources(), includePlatforms)
        : netch::platformProcessPaths(netch::installedGameProcessSources());
    if (paths.isEmpty())
        return hasGame
            ? QStringLiteral("未找到可以转发的游戏程序")
            : QStringLiteral("未检测到已安装的游戏平台客户端（Steam / Epic / EA / 育碧 / 战网等）");
    programs_.clear();
    for (const auto& program : paths) {
        if (!core.isEmpty() && program.compare(core, Qt::CaseInsensitive) == 0) continue;
        if (!set(Include, exactPathRule(program))) return QStringLiteral("无法设置游戏或关联进程规则");
        programs_.append(QFileInfo(program).fileName());
    }
    if (programs_.isEmpty()) return QStringLiteral("未找到可以转发的游戏程序");
    if (!init()) return QStringLiteral("驱动接管失败。若经典版正在加速，请先停止经典版，再重试");
    active_ = true;
    return {};
#else
    Q_UNUSED(executable); Q_UNUSED(gameRoot); Q_UNUSED(platform); Q_UNUSED(corePath);
    Q_UNUSED(port); Q_UNUSED(user); Q_UNUSED(password);
    return QStringLiteral("仅 Windows 支持游戏进程接管");
#endif
}
void GameCapture::stop() {
#ifdef Q_OS_WIN
    if (!active_) return;
    active_ = false;
    reinterpret_cast<void (__cdecl*)()>(library_.resolve("aio_free"))();
#endif
}
QJsonObject GameCapture::counters() {
    QJsonObject result;
#ifdef Q_OS_WIN
    if (!active_) return result;
    for (const auto& field : {std::pair{"upload", "aio_getUP"}, {"download", "aio_getDL"},
                              {"udpDropped", "aio_getUdpDropped"}, {"udpPrioritySent", "aio_getUdpPrioritySent"}}) {
        const auto read = reinterpret_cast<ULONG64 (__cdecl*)()>(library_.resolve(field.second));
        if (read) result[field.first] = double(read());
    }
#endif
    return result;
}
