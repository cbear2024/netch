#pragma once

#include "AppController.hpp"
#include <souistd.h>
#include <interface/shostwnd-i.h>
#include <functional>
#include <list>

namespace netch::desktop {
class MainWindow final {
public:
    MainWindow(AppController& backend, SOUI::IHostWnd* host);
    ~MainWindow();
    bool initialize();
    HWND hwnd() const { return host_->GetHwnd(); }
    void openPage(int page);
    void smokeImport();
    bool savePreview(SOUI::IRenderFactory* render, const QString& path);

private:
    enum class Form { None, Subscription, ShareLinks, RemoveGame, RemoveGroup };
    using Action = std::function<void(SOUI::IEvtArgs*)>;
    SOUI::SWindow* control(const wchar_t* name);
    SOUI::SListBox* list(const wchar_t* name);
    SOUI::SListCtrl* nodeTable();
    void bind(const wchar_t* name, DWORD event, Action action);
    void button(const wchar_t* name, std::function<void()> action);
    void text(const wchar_t* name, const QString& value);
    QString input(const wchar_t* name);
    void enabled(const wchar_t* name, bool value);
    static LRESULT CALLBACK onWindowMessage(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    void closeWindow();
    void refresh();
    void refreshGames();
    void refreshHomeTelemetry();
    void updateGameClock();
    void refreshNodes();
    void refreshMonitor();
    void refreshSettings();
    void showForm(Form form);
    void submitForm();
    void addGame();
    QString pickFile(const wchar_t* title, const wchar_t* types);
    QStringList visibleNodeIds() const;

    AppController& backend_;
    SOUI::SAutoRefPtr<SOUI::IHostWnd> host_;
    QObject bindings_;
    std::list<Action> callbacks_;
    QVariantList games_, displayedNodes_, groups_;
    QStringList nodeIds_, groupRows_, eventRows_;
    QList<QStringList> nodeRows_;
    QString groupId_;
    QString confirmationId_;
    int page_{}, gameOffset_{};
    bool syncingNodeSelection_{};
    bool expandedGameState_{};
    QElapsedTimer gameClock_;
    QTimer gameClockTick_;
    Form form_{Form::None};
};
}
