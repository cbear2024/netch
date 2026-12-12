#include "MainWindow.hpp"
#include <SouiFactory.h>
#include <commgr2.h>
#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>

using namespace SOUI;

namespace {
class SouiMessageFilter final : public QAbstractNativeEventFilter {
public:
    explicit SouiMessageFilter(IMessageLoop* loop) : loop_(loop) {}
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr* result) override {
        if (!loop_ || type != "windows_generic_MSG" || !loop_->PreTranslateMessage(static_cast<MSG*>(message)))
            return false;
        if (result) *result = 0;
        return true;
    }
private:
    IMessageLoop* loop_;
};

int startupError(const wchar_t* detail) {
    ::MessageBoxW(nullptr, detail, L"Netch", MB_ICONERROR);
    return 1;
}

struct WindowPresentation {
    RECT bounds;
    int scale;
};

WindowPresentation initialWindowPresentation() {
    constexpr int preferredScale = 125;
    RECT workArea{};
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0)) return {{0, 0, 1800, 1125}, preferredScale};
    const LONG availableWidth = workArea.right - workArea.left;
    const LONG availableHeight = workArea.bottom - workArea.top;
    const auto scale = std::clamp(static_cast<int>(std::min(100 * availableWidth / 1050, 100 * availableHeight / 695)), 70, preferredScale);
    const auto insetX = std::clamp(availableWidth - MulDiv(1050, scale, 100), 0L, 48L);
    const auto insetY = std::clamp(availableHeight - MulDiv(695, scale, 100), 0L, 48L);
    const auto width = std::min<LONG>(MulDiv(1440, scale, 100), availableWidth - insetX);
    const auto height = std::min<LONG>(MulDiv(900, scale, 100), availableHeight - insetY);
    const auto x = workArea.left + (availableWidth - width) / 2;
    const auto y = workArea.top + (availableHeight - height) / 2;
    return {{x, y, x + width, y + height}, scale};
}

int run(QCoreApplication& app) {
    const auto instance = GetModuleHandleW(nullptr);
    const auto systemFile = app.applicationDirPath() + "/soui-sys-resource.dll";
    const auto systemModule = LoadLibraryW(systemFile.toStdWString().c_str());
    if (!systemModule) return startupError(L"缺少 SOUI4 系统资源，请使用完整安装目录。");
    const auto releaseSystem = qScopeGuard([&] { FreeLibrary(systemModule); });

    SComMgr2 components(L"imgdecoder-png");
    SAutoRefPtr<IRenderFactory> render;
    SAutoRefPtr<IImgDecoderFactory> decoder;
    if (!components.CreateRender_GDI(reinterpret_cast<IObjRef**>(&render)) ||
        !components.CreateImgDecoder(reinterpret_cast<IObjRef**>(&decoder)))
        return startupError(L"无法启动 SOUI4 渲染组件。");
    render->SetImgDecoderFactory(decoder);
    SApplication ui(render, instance);
    SouiMessageFilter messages(ui.GetMsgLoop());
    app.installNativeEventFilter(&messages);
    SouiFactory factory;
    SAutoRefPtr<IResProvider> systemResources, applicationResources;
    systemResources.Attach(factory.CreateResProvider(RES_PE));
    applicationResources.Attach(factory.CreateResProvider(RES_PE));
    if (!systemResources || !applicationResources ||
        !systemResources->Init(reinterpret_cast<WPARAM>(systemModule), 0) ||
        !applicationResources->Init(reinterpret_cast<WPARAM>(instance), 0))
        return startupError(L"无法载入 SOUI4 布局资源。");
    ui.LoadSystemNamedResource(systemResources);
    ui.AddResProvider(applicationResources, L"UIDEF:THEME");

    const auto args = app.arguments();
    const bool smoke = args.contains("--smoke");
    const auto renderIndex = args.indexOf("--render");
    const bool preview = renderIndex >= 0 && renderIndex + 1 < args.size();
    QTemporaryDir smokeData;
    if ((smoke || preview) && !smokeData.isValid()) return 2;
    AppController backend(nullptr, smoke || preview ? smokeData.path() : QString{});
    SAutoRefPtr<IHostWnd> host;
    host.Attach(factory.CreateHostWnd(L"LAYOUT:MAIN"));
    const auto presentation = initialWindowPresentation();
    const auto& rect = presentation.bounds;
    if (!host || !host->Create(nullptr, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top))
        return smoke ? 2 : startupError(L"无法创建 Netch 主窗口。");
    host->SetScale(presentation.scale, &rect);
    netch::desktop::MainWindow window(backend, host);
    if (!window.initialize())
        return smoke ? 2 : startupError(L"无法创建 Netch 主窗口。");
    const auto pageIndex = args.indexOf("--page");
    if (pageIndex >= 0 && pageIndex + 1 < args.size()) window.openPage(args[pageIndex + 1].toInt());
    QTimer capture;
    if (preview) {
        const auto output = args[renderIndex + 1];
        const auto gameIndex = args.indexOf("--render-game");
        if (gameIndex >= 0 && gameIndex + 1 < args.size())
            backend.addGame(QUrl::fromLocalFile(args[gameIndex + 1]), {});
        const auto nodesIndex = args.indexOf("--render-nodes");
        if (nodesIndex >= 0 && nodesIndex + 1 < args.size())
            backend.importProfile(QUrl::fromLocalFile(args[nodesIndex + 1]));
        ::SetWindowPos(window.hwnd(), nullptr, -16000, -16000, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        ::ShowWindow(window.hwnd(), SW_SHOWNOACTIVATE);
        capture.setInterval(80);
        QObject::connect(&capture, &QTimer::timeout, &app, [&app, &backend, &window, &render, &capture, output] {
            if (backend.gameScanBusy() || backend.subscriptionBusy()) return;
            capture.stop();
            app.exit(window.savePreview(render, output) ? 0 : 4);
        });
        capture.start();
    } else if (!smoke) ::ShowWindow(window.hwnd(), SW_SHOWNORMAL);
    else QTimer::singleShot(0, &app, [&] {
        for (int page = 0; page < 5; ++page) window.openPage(page);
        QObject::connect(&backend, &AppController::changed, &app, [&] {
            if (backend.nodeCount() == 1) app.exit(0);
        });
        window.smokeImport();
        QTimer::singleShot(8000, &app, [&] { app.exit(3); });
    });
    return app.exec();
}
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName("Netch");
    app.setApplicationName("NetchNative");
    app.setApplicationVersion("3.0.0");
    const auto ole = OleInitialize(nullptr);
    if (FAILED(ole)) return startupError(L"无法初始化 Windows 桌面组件。");
    const auto releaseOle = qScopeGuard([] { OleUninitialize(); });
    return run(app);
}
