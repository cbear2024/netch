#include "AppController.hpp"
#include <QFile>
#include <QGuiApplication>
#include <QFont>
#include <QFontDatabase>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScreen>
#include <QSettings>
#include <QTimer>
#include <QTemporaryDir>
#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

namespace {
void applyWindowDarkTitlebar(QQuickWindow* window, bool dark) {
#ifdef Q_OS_WIN
    if (!window) return;
    const auto hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) return;
    BOOL value = dark ? TRUE : FALSE;
    if (FAILED(DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &value, sizeof(value)))) {
        DwmSetWindowAttribute(hwnd, 19, &value, sizeof(value));
    }
#else
    Q_UNUSED(window);
    Q_UNUSED(dark);
#endif
}

void applyWindowIcon(QQuickWindow* window) {
#ifdef Q_OS_WIN
    if (!window) return;
    const auto hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) return;
    const auto inst = GetModuleHandleW(nullptr);
    if (const auto big = reinterpret_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
            GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED)))
        SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(big));
    if (const auto small = reinterpret_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
            GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED)))
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(small));
#else
    Q_UNUSED(window);
#endif
}

bool rectVisibleOnAnyScreen(const QRect& rect) {
    const QRect probe(rect.x(), rect.y(), qMin(rect.width(), 180), 48);
    for (const auto* screen : QGuiApplication::screens()) {
        if (screen && screen->availableGeometry().intersects(probe))
            return true;
    }
    return false;
}

void restoreWindowGeometry(QQuickWindow* window) {
    if (!window) return;
    QSettings settings;
    const int w = settings.value("window/width", 0).toInt();
    const int h = settings.value("window/height", 0).toInt();
    const bool hasPos = settings.contains("window/x") && settings.contains("window/y");
    const int x = settings.value("window/x", 0).toInt();
    const int y = settings.value("window/y", 0).toInt();
    const bool maximized = settings.value("window/maximized", false).toBool();
    if (w >= 640 && h >= 480) {
        if (hasPos && rectVisibleOnAnyScreen(QRect(x, y, w, h))) {
            window->setGeometry(x, y, w, h);
        } else if (const auto* primary = QGuiApplication::primaryScreen()) {
            const auto avail = primary->availableGeometry();
            const int cw = qMin(w, avail.width());
            const int ch = qMin(h, avail.height());
            window->setGeometry(avail.x() + (avail.width() - cw) / 2,
                                avail.y() + (avail.height() - ch) / 2, cw, ch);
        }
    }
    if (maximized) window->showMaximized();
}
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName("Netch"); app.setApplicationName("NetchNative");
    app.setApplicationVersion("3.0.0");
#ifdef Q_OS_WIN
    // The generic offscreen font database does not discover Windows TTC
    // collections like the native Windows platform does. Load them for QA.
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen") {
        const auto fonts = qEnvironmentVariable("WINDIR", "C:/Windows") + "/Fonts/";
        QFontDatabase::addApplicationFont(fonts + "msyh.ttc");
        QFontDatabase::addApplicationFont(fonts + "msyhbd.ttc");
        QFontDatabase::addApplicationFont(fonts + "seguisym.ttf");
    }
#endif
    app.setFont(QFont("Microsoft YaHei", 10));
    QQuickStyle::setStyle("Basic");
    const auto args = app.arguments();
    const auto renderIndex = args.indexOf("--render");
    const bool isSmoke = args.contains("--smoke");
    const bool interactive = (renderIndex < 0) && !isSmoke;

    static constexpr auto instanceServerName = "netch-native-desktop-instance";
#ifdef Q_OS_WIN
    HANDLE instanceMutex = nullptr;
    if (interactive) {
        instanceMutex = CreateMutexW(nullptr, FALSE, L"Local\\NetchNativeDesktopInstance");
        if (instanceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
            QLocalSocket sock;
            sock.connectToServer(QString::fromLatin1(instanceServerName));
            if (sock.waitForConnected(500)) {
                sock.write("show\n");
                sock.waitForBytesWritten(500);
                sock.disconnectFromServer();
            }
            CloseHandle(instanceMutex);
            return 0;
        }
    }
#endif
    QLocalServer instanceServer;
    if (interactive) {
        QLocalServer::removeServer(QString::fromLatin1(instanceServerName));
        instanceServer.listen(QString::fromLatin1(instanceServerName));
    }

    QTemporaryDir renderData;
    // Screenshot runs cannot import fixtures into the user's real library.
    AppController controller(nullptr, renderIndex >= 0 ? renderData.path() : QString{});
    QQmlApplicationEngine engine;
    const bool cliDark = args.contains("--dark") || args.contains("--render-dark");
    const bool cliLight = args.contains("--render-light");
    const bool initialDark = cliDark ? true : (cliLight ? false : controller.darkMode());
    QVariantMap initial{{"backend", QVariant::fromValue(&controller)}, {"dark", initialDark}};
    auto argValue = [&args](const QString& flag) -> QString {
        const auto idx = args.indexOf(flag);
        return (idx >= 0 && idx + 1 < args.size()) ? args[idx + 1] : QString{};
    };
    const QString pageArg = !argValue("--render-page").isEmpty() ? argValue("--render-page") : argValue("--page");
    if (!pageArg.isEmpty()) initial.insert("page", qBound(0, pageArg.toInt(), 4));
    const QString subTabArg = argValue("--render-subtab");
    if (!subTabArg.isEmpty()) {
        const int sub = qBound(0, subTabArg.toInt(), 3);
        initial.insert("gameSubTab", sub);
        initial.insert("settingsSubTab", sub);
    }
    engine.setInitialProperties(initial);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Netch.Desktop", "Main");

    auto* window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    bool lastDarkTitlebar = initialDark;
    QRect normalRect;
    if (window) {
        applyWindowIcon(window);
        applyWindowDarkTitlebar(window, lastDarkTitlebar);
        QObject::connect(window, &QWindow::visibleChanged, &app, [window, cliDark, cliLight, &controller](bool visible) {
            if (visible) {
                applyWindowIcon(window);
                applyWindowDarkTitlebar(window, cliDark ? true : (cliLight ? false : controller.darkMode()));
            }
        });
        QObject::connect(&controller, &AppController::changed, window, [window, &controller, &lastDarkTitlebar] {
            const bool wantDark = controller.darkMode();
            if (wantDark != lastDarkTitlebar) {
                lastDarkTitlebar = wantDark;
                applyWindowDarkTitlebar(window, wantDark);
            }
        });
        if (interactive) {
            restoreWindowGeometry(window);
            normalRect = window->geometry();
            const auto recordNormal = [window, &normalRect] {
                if (window->visibility() == QWindow::Windowed)
                    normalRect = window->geometry();
            };
            QObject::connect(window, &QWindow::xChanged, window, recordNormal);
            QObject::connect(window, &QWindow::yChanged, window, recordNormal);
            QObject::connect(window, &QWindow::widthChanged, window, recordNormal);
            QObject::connect(window, &QWindow::heightChanged, window, recordNormal);
            const auto saveGeometry = [window, &normalRect] {
                QSettings settings;
                const bool maximized = (window->visibility() == QWindow::Maximized);
                const QRect r = maximized ? normalRect : window->geometry();
                if (r.width() >= 640 && r.height() >= 480) {
                    settings.setValue("window/x", r.x());
                    settings.setValue("window/y", r.y());
                    settings.setValue("window/width", r.width());
                    settings.setValue("window/height", r.height());
                }
                settings.setValue("window/maximized", maximized);
            };
            QObject::connect(&app, &QCoreApplication::aboutToQuit, window, saveGeometry);
            QObject::connect(&instanceServer, &QLocalServer::newConnection, window, [&instanceServer, window] {
                while (auto* client = instanceServer.nextPendingConnection()) {
                    QObject::connect(client, &QLocalSocket::readyRead, window, [client, window] {
                        const auto cmd = client->readAll();
                        if (cmd.contains("show")) {
                            if (window->visibility() == QWindow::Minimized) window->showNormal();
                            else window->show();
                            window->raise();
                            window->requestActivate();
                        }
                    });
                    QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
                }
            });
        }
    }

    if (isSmoke) {
        QTimer::singleShot(300, &app, [window] { QCoreApplication::exit(window ? 0 : 2); });
        return app.exec();
    }

    // Reproducible offscreen UI smoke/render, without opening drivers or cores.
    if (renderIndex >= 0 && renderIndex + 1 < args.size()) {
        const auto wArg = argValue("--render-width");
        const auto hArg = argValue("--render-height");
        if (window && (!wArg.isEmpty() || !hArg.isEmpty())) {
            const int rw = !wArg.isEmpty() ? qMax(800, wArg.toInt()) : window->width();
            const int rh = !hArg.isEmpty() ? qMax(600, hArg.toInt()) : window->height();
            window->resize(rw, rh);
        }
        const auto importIndex = args.indexOf("--render-import");
        if (importIndex >= 0 && importIndex + 1 < args.size()) controller.importProfile(QUrl::fromLocalFile(args[importIndex + 1]));
        const auto linksIndex = args.indexOf("--render-links");
        if (linksIndex >= 0 && linksIndex + 1 < args.size()) {
            QFile f(args[linksIndex + 1]);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) controller.importNodeLinks(QString::fromUtf8(f.readAll()));
        }
        const auto gameIndex = args.indexOf("--render-game");
        if (gameIndex >= 0 && gameIndex + 1 < args.size()) controller.addGame(QUrl::fromLocalFile(args[gameIndex + 1]), QStringLiteral("Counter-Strike 2"));
        QTimer capture;
        capture.setInterval(700);
        int attempts = 0;
        QObject::connect(&capture, &QTimer::timeout, &app, [&] {
            if ((controller.subscriptionBusy() || controller.gameScanBusy()) && ++attempts < 10) return;
            if (window) QMetaObject::invokeMethod(window, "dismissToast");
            QCoreApplication::exit(window && window->grabWindow().save(args[renderIndex + 1]) ? 0 : 2);
        });
        capture.start();
        return app.exec();
    }
    const int rc = app.exec();
#ifdef Q_OS_WIN
    if (instanceMutex) CloseHandle(instanceMutex);
#endif
    return rc;
}
