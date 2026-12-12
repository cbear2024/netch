#include "MainWindow.hpp"
#include <QDateTime>
#include <QFileInfo>
#include <QLocale>
#include <QScopedValueRollback>
#include <QTimer>
#include <commdlg.h>
#include <richedit.h>
#include <algorithm>
#include <array>
#include <limits>

using namespace SOUI;

namespace netch::desktop {
namespace {
constexpr std::array pages{L"games_page", L"nodes_page", L"monitor_page", L"protocols_page", L"settings_page"};
constexpr std::array navigation{L"nav_games", L"nav_nodes", L"nav_monitor", L"nav_protocols", L"nav_settings"};
constexpr std::array dockButtons{L"game_0", L"game_1", L"game_2", L"game_3", L"game_4", L"game_5"};
constexpr std::array dockTitles{L"game_title_0", L"game_title_1", L"game_title_2", L"game_title_3", L"game_title_4", L"game_title_5"};
constexpr std::array dockSources{L"game_source_0", L"game_source_1", L"game_source_2", L"game_source_3", L"game_source_4", L"game_source_5"};
constexpr int pageSize = static_cast<int>(dockButtons.size());
const QString dash = QStringLiteral("—");

QString millis(double value) {
    return value < 1.0 ? QStringLiteral("< 1 ms") : QStringLiteral("%1 ms").arg(qRound(value));
}
QString latencyLabel(const QVariantMap& result) {
    if (result.value("ok").toBool()) {
        const auto delay = millis(result.value("latencyMs").toDouble());
        return result.value("stale").toBool() ? delay + QStringLiteral("（旧）") : delay;
    }
    const auto category = result.value("category").toString();
    if (category == "testing") return QStringLiteral("测试中");
    if (category == "queued") return QStringLiteral("排队中");
    if (category.isEmpty()) return QStringLiteral("未测试");
    if (category.contains("timeout")) return QStringLiteral("超时");
    return QStringLiteral("连接失败");
}
void setRows(SListBox* list, const QStringList& values, QStringList& old) {
    if (old == values) return;
    list->DeleteAll();
    for (const auto& line : values) list->AddString(line.toStdWString().c_str());
    old = values;
}
QString speed(double bytes) {
    return QLocale().formattedDataSize(qRound64(bytes)) + QStringLiteral("/s");
}
}

MainWindow::MainWindow(AppController& backend, IHostWnd* host) : backend_(backend), host_(host) {}
MainWindow::~MainWindow() { if (hwnd()) ::DestroyWindow(hwnd()); }

SWindow* MainWindow::control(const wchar_t* name) {
    return static_cast<SWindow*>(host_->FindIChildByName(name));
}
SListBox* MainWindow::list(const wchar_t* name) {
    return static_cast<SWindow*>(host_->GetIRoot())->FindChildByName2<SListBox>(name);
}
SListCtrl* MainWindow::nodeTable() {
    return static_cast<SWindow*>(host_->GetIRoot())->FindChildByName2<SListCtrl>(L"nodes");
}

void MainWindow::bind(const wchar_t* name, DWORD event, Action action) {
    callbacks_.push_back(std::move(action));
    const auto slot = Subscriber(+[](IEvtArgs* args, void* context) -> BOOL {
        (*static_cast<Action*>(context))(args);
        return TRUE;
    }, &callbacks_.back());
    control(name)->SubscribeEvent(event, &slot);
}
void MainWindow::button(const wchar_t* name, std::function<void()> action) {
    bind(name, EventCmd::EventID, [action = std::move(action)](IEvtArgs*) { action(); });
}
void MainWindow::text(const wchar_t* name, const QString& value) {
    auto* target = control(name);
    if (auto* label = target->FindChildByName(L"button_label", 1)) target = label;
    if (QString::fromWCharArray(target->GetWindowText(TRUE).c_str()) != value)
        target->SetWindowText(value.toStdWString().c_str());
}
QString MainWindow::input(const wchar_t* name) {
    return QString::fromWCharArray(control(name)->GetWindowText(TRUE).c_str());
}
void MainWindow::enabled(const wchar_t* name, bool value) {
    control(name)->EnableWindow(value, TRUE);
}

bool MainWindow::initialize() {
    if (!host_->GetIRoot() || !control(L"top_state") || !nodeTable()) return false;
    // These attributes on SOUI4's SListCtrl accept pixels, unlike XML positions.
    auto* table = nodeTable();
    const auto scale = table->GetScale();
    table->SetAttribute(L"itemHeight", std::to_wstring(MulDiv(44, scale, 100)).c_str());
    table->SetAttribute(L"headerHeight", std::to_wstring(MulDiv(38, scale, 100)).c_str());
    table->SetAttribute(L"text-x", std::to_wstring(MulDiv(10, scale, 100)).c_str());
    if (!::SetWindowSubclass(hwnd(), onWindowMessage, 1, reinterpret_cast<DWORD_PTR>(this))) return false;
    for (int i = 0; i < static_cast<int>(pages.size()); ++i)
        button(navigation[i], [this, i] { openPage(i); });
    button(L"minimize", [this] { ::ShowWindow(hwnd(), SW_MINIMIZE); });
    button(L"maximize", [this] { ::ShowWindow(hwnd(), ::IsZoomed(hwnd()) ? SW_RESTORE : SW_MAXIMIZE); });
    button(L"close", [this] { closeWindow(); });
    button(L"scan_game", [this] { backend_.scanGames(); });
    button(L"add_game", [this] { addGame(); });
    button(L"dock_add", [this] { addGame(); });
    bind(L"game_search", EventRENotify::EventID, [this](IEvtArgs* args) {
        if (static_cast<EventRENotify*>(args)->iNotify != EN_CHANGE) return;
        gameOffset_ = 0;
        refreshGames();
    });
    button(L"remove_game", [this] {
        confirmationId_ = backend_.selectedGameId();
        if (!confirmationId_.isEmpty()) showForm(Form::RemoveGame);
    });
    button(L"game_prev", [this] { gameOffset_ = std::max(0, gameOffset_ - pageSize); refreshGames(); });
    button(L"game_next", [this] { gameOffset_ += pageSize; refreshGames(); });
    for (int i = 0; i < pageSize; ++i)
        button(dockButtons[i], [this, i] {
            const auto index = gameOffset_ + i;
            if (index < games_.size()) backend_.selectGame(games_[index].toMap().value("id").toString());
        });
    button(L"accelerate", [this] {
        if (backend_.busy()) backend_.stop();
        else if (backend_.selectedGameId().isEmpty()) addGame();
        else if (backend_.selectedNodeId().isEmpty()) openPage(1);
        else backend_.startGame();
    });
    button(L"select_node", [this] { openPage(1); });
    button(L"game_route", [this] { openPage(4); });
    button(L"home_monitor", [this] { openPage(2); });
    button(L"tool_monitor", [this] { openPage(2); });
    button(L"tool_nodes", [this] { openPage(1); });
    button(L"tool_settings", [this] { openPage(4); });
    button(L"add_subscription", [this] { showForm(Form::Subscription); });
    button(L"paste_nodes", [this] { showForm(Form::ShareLinks); });
    button(L"import_file", [this] {
        const auto file = pickFile(L"导入订阅或节点文件", L"订阅与节点\0*.json;*.yaml;*.yml;*.txt\0所有文件\0*.*\0");
        if (!file.isEmpty()) backend_.importProfile(QUrl::fromLocalFile(file));
    });
    bind(L"node_search", EventRENotify::EventID, [this](IEvtArgs* args) {
        if (static_cast<EventRENotify*>(args)->iNotify == EN_CHANGE) refreshNodes();
    });
    bind(L"groups", EventLBSelChanged::EventID, [this](IEvtArgs*) {
        const auto index = list(L"groups")->GetCurSel() - 1;
        groupId_ = index >= 0 && index < groups_.size() ? groups_[index].toMap().value("id").toString() : QString{};
        refreshNodes();
    });
    bind(L"nodes", EventLCSelChanged::EventID, [this](IEvtArgs*) {
        if (syncingNodeSelection_) return;
        const auto index = nodeTable()->GetSelectedItem();
        if (index >= 0 && index < displayedNodes_.size()) {
            const auto id = displayedNodes_[index].toMap().value("id").toString();
            if (id != backend_.selectedNodeId()) backend_.selectNode(id);
        }
    });
    button(L"refresh_group", [this] { backend_.updateSubscription(groupId_); });
    button(L"remove_group", [this] {
        confirmationId_ = groupId_;
        if (!confirmationId_.isEmpty()) showForm(Form::RemoveGroup);
    });
    button(L"test_node", [this] { backend_.testNode(backend_.selectedNodeId()); });
    button(L"test_all", [this] {
        if (backend_.latencyBusy()) backend_.cancelLatencyTests();
        else backend_.testNodes(visibleNodeIds());
    });
    button(L"optimize", [this] { backend_.testAndOptimize(visibleNodeIds()); });
    button(L"connect_node", [this] { if (backend_.busy()) backend_.stop(); else backend_.start(); });
    button(L"choose_core", [this] {
        const auto file = pickFile(L"选择 sing-box.exe", L"应用程序\0*.exe\0");
        if (!file.isEmpty()) backend_.chooseCore(QUrl::fromLocalFile(file));
    });
    button(L"save_target", [this] {
        backend_.setLatencyTarget(input(L"latency_target"));
        text(L"latency_target", backend_.latencyTarget());
    });
    button(L"import_route", [this] {
        const auto file = pickFile(L"导入游戏目标地址规则", L"游戏规则\0*.txt;*.json;*.cidr\0所有文件\0*.*\0");
        if (!file.isEmpty()) backend_.importGameRoute(QUrl::fromLocalFile(file));
    });
    button(L"clear_route", [this] { backend_.clearGameRoute(); });
    button(L"prefer_rules", [this] { backend_.setPreferGameRoutes(!backend_.preferGameRoutes()); });
    button(L"platforms", [this] { backend_.setAcceleratePlatforms(!backend_.acceleratePlatforms()); });
    button(L"legacy", [this] { backend_.openLegacy(); });
    button(L"dialog_cancel", [this] { showForm(Form::None); });
    button(L"dialog_accept", [this] { submitForm(); });

    // Queue model updates so a user event finishes before rebuilding its list.
    QObject::connect(&backend_, &AppController::changed, &bindings_, [this] { refresh(); }, Qt::QueuedConnection);
    QObject::connect(&backend_, &AppController::gamesChanged, &bindings_, [this] {
        if (page_ == 0) refreshGames();
        if (page_ == 4) refreshSettings();
    }, Qt::QueuedConnection);
    QObject::connect(&backend_, &AppController::telemetryChanged, &bindings_, [this] {
        if (page_ == 0) refreshHomeTelemetry();
        if (page_ == 2) refreshMonitor();
    }, Qt::QueuedConnection);
    gameClockTick_.setInterval(1000);
    QObject::connect(&gameClockTick_, &QTimer::timeout, &bindings_, [this] {
        if (page_ == 0) refreshHomeTelemetry();
    });

    for (const auto& value : backend_.protocols()) {
        const auto protocol = value.toMap();
        const auto line = QStringLiteral("%1   ·   %2   ·   %3").arg(protocol.value("name").toString(),
            protocol.value("transport").toString(), protocol.value("optimization").toString());
        list(L"protocols")->AddString(line.toStdWString().c_str());
    }
    openPage(0);
    return true;
}

void MainWindow::openPage(int page) {
    if (page < 0 || page >= static_cast<int>(pages.size())) return;
    showForm(Form::None);
    page_ = page;
    for (int i = 0; i < static_cast<int>(pages.size()); ++i) {
        control(pages[i])->SetVisible(i == page_, TRUE);
        control(navigation[i])->SetAttribute(L"skin", i == page_ ? L"btn_selected" : L"btn_nav");
    }
    if (page_ == 4) text(L"latency_target", backend_.latencyTarget());
    refresh();
}

void MainWindow::smokeImport() {
    openPage(1);
    EventCmd paste(control(L"paste_nodes"));
    control(L"paste_nodes")->FireEvent(paste);
    text(L"dialog_links", QStringLiteral("hy2://fixture@localhost:443#SOUI4-smoke"));
    EventCmd accept(control(L"dialog_accept"));
    control(L"dialog_accept")->FireEvent(accept);
}

bool MainWindow::savePreview(IRenderFactory* render, const QString& path) {
    auto* root = static_cast<SWindow*>(host_->GetIRoot());
    root->UpdateLayout();
    root->GetContainer()->BuildWndTreeZorder();
    const auto area = root->GetWindowRect();
    SAutoRefPtr<IRenderTarget> canvas;
    render->CreateRenderTarget(&canvas, area.Width(), area.Height());
    if (!canvas) return false;
    canvas->BeginDraw();
    root->RedrawRegion(canvas, nullptr);
    canvas->EndDraw();
    auto* bitmap = static_cast<IBitmapS*>(canvas->GetCurrentObject(OT_BITMAP));
    return bitmap && SUCCEEDED(bitmap->Save2(path.toStdWString().c_str(), Img_PNG));
}

void MainWindow::refresh() {
    updateGameClock();
    text(L"top_state", backend_.captureActive() ? QStringLiteral("游戏加速中")
        : backend_.running() ? QStringLiteral("节点已连接")
        : backend_.busy() ? QStringLiteral("处理中") : QStringLiteral("未连接"));
    control(L"top_state")->SetAttribute(L"colorText", backend_.running() ? L"#6EE7B7"
        : backend_.busy() ? L"#FCD68D" : L"#A3B0CD");
    text(L"status", backend_.detail());
    switch (page_) {
    case 0: refreshGames(); break;
    case 1: refreshNodes(); break;
    case 2: refreshMonitor(); break;
    case 4: refreshSettings(); break;
    }
}

void MainWindow::refreshGames() {
    const auto allGames = backend_.games();
    const auto query = input(L"game_search").trimmed();
    games_.clear();
    for (const auto& entry : allGames) {
        const auto game = entry.toMap();
        if (game.value("name").toString().contains(query, Qt::CaseInsensitive) ||
            game.value("source").toString().contains(query, Qt::CaseInsensitive))
            games_.append(entry);
    }
    const auto game = backend_.selectedGame();
    const bool active = backend_.captureActive();
    const bool starting = backend_.gameStarting() && !active;
    const bool expanded = starting || active;
    const bool locked = expanded || backend_.gameScanBusy();
    if (expandedGameState_ != expanded) {
        expandedGameState_ = expanded;
        control(L"game_identity")->SetAttribute(L"pos", expanded ? L"64,-345,-320,@112" : L"64,-280,-320,@112");
    }
    const auto lastPage = games_.isEmpty() ? 0 : (static_cast<int>(games_.size()) - 1) / pageSize * pageSize;
    gameOffset_ = std::min(gameOffset_, lastPage);
    for (int i = 0; i < pageSize; ++i) {
        const auto index = gameOffset_ + i;
        auto* item = control(dockButtons[i]);
        if (index < games_.size()) {
            const auto value = games_[index].toMap();
            const bool selected = value.value("id").toString() == backend_.selectedGameId();
            const auto name = value.value("name").toString();
            text(dockTitles[i], name);
            text(dockSources[i], value.value("monogram").toString());
            const auto tooltip = QStringLiteral("%1 · %2").arg(name, value.value("source").toString());
            item->SetAttribute(L"tip", tooltip.toStdWString().c_str());
            item->SetAttribute(L"skin", selected ? L"btn_dock_selected" : L"btn_dock");
        }
        item->SetVisible(index < games_.size(), TRUE);
        enabled(dockButtons[i], !locked);
    }
    enabled(L"game_prev", gameOffset_ > 0);
    enabled(L"game_next", gameOffset_ < lastPage);
    text(L"games_empty", query.isEmpty() ? QStringLiteral("扫描电脑上的游戏，或手动添加游戏主程序")
        : QStringLiteral("没有匹配的游戏"));
    control(L"games_empty")->SetVisible(games_.isEmpty(), TRUE);
    enabled(L"scan_game", !locked);
    enabled(L"add_game", !locked);
    enabled(L"dock_add", !locked);
    enabled(L"remove_game", !locked && !game.isEmpty());
    text(L"game_library", query.isEmpty() ? QStringLiteral("我的游戏  ·  %1 款").arg(allGames.size())
        : QStringLiteral("搜索结果  ·  %1 / %2 款").arg(games_.size()).arg(allGames.size()));
    text(L"scan_game", backend_.gameScanBusy() ? QStringLiteral("扫描中…") : QStringLiteral("扫描游戏"));
    text(L"game_name", game.value("name", QStringLiteral("准备你的游戏库")).toString());
    text(L"game_context", game.isEmpty() ? backend_.gameStatus()
        : QStringLiteral("%1  ·  %2").arg(game.value("source").toString(), backend_.profileName()));
    const bool stopping = backend_.state() == "stopping";
    const auto action = stopping ? QStringLiteral("正在停止…")
        : active ? QStringLiteral("停止加速")
        : starting ? QStringLiteral("取消加速")
        : backend_.busy() ? QStringLiteral("停止连接")
        : game.isEmpty() ? QStringLiteral("添加游戏") : QStringLiteral("开始加速");
    text(L"accelerate_label", action);
    control(L"accelerate_icon")->SetAttribute(L"skin", backend_.busy() ? L"art_stop" : game.isEmpty() ? L"art_plus" : L"art_bolt");
    control(L"accelerate")->SetAttribute(L"tip", action.toStdWString().c_str());
    control(L"accelerate")->SetAttribute(L"skin", backend_.busy() ? L"btn_stop" : L"btn_hero");
    enabled(L"accelerate", !stopping && (backend_.busy() || !backend_.gameScanBusy()));
    control(L"game_connecting")->SetVisible(starting, TRUE);
    text(L"game_phase", stopping ? QStringLiteral("正在取消加速") : QStringLiteral("正在连接"));
    text(L"game_phase_detail", backend_.detail());
    control(L"game_metrics")->SetVisible(active, TRUE);
    control(L"game_tools")->SetVisible(expanded, TRUE);
    control(L"select_node")->SetVisible(!expanded, TRUE);
    control(L"game_route")->SetVisible(!expanded, TRUE);
    control(L"home_monitor")->SetVisible(active, TRUE);
    control(L"home_elapsed")->SetVisible(active, TRUE);
    refreshHomeTelemetry();
}

void MainWindow::updateGameClock() {
    if (backend_.captureActive() && !gameClock_.isValid()) {
        gameClock_.start();
        gameClockTick_.start();
    } else if (!backend_.captureActive() && gameClock_.isValid()) {
        gameClockTick_.stop();
        gameClock_.invalidate();
    }
}

void MainWindow::refreshHomeTelemetry() {
    if (!backend_.captureActive()) return;
    const auto probe = backend_.udpProbe();
    const auto status = probe.value("status").toString();
    text(L"home_rtt", status == "ok" ? millis(probe.value("rttMs").toDouble())
        : status == "timeout" ? QStringLiteral("超时") : dash);
    const auto completed = probe.value("completed").toInt();
    text(L"home_loss", completed > 0
        ? QStringLiteral("%1%").arg(qRound(100.0 * probe.value("missed").toInt() / completed)) : dash);
    const auto rates = backend_.liveRates();
    text(L"home_traffic", QLocale().formattedDataSize(rates.value("uploadTotal").toLongLong() +
        rates.value("downloadTotal").toLongLong()));
    const auto elapsed = gameClock_.isValid() ? gameClock_.elapsed() / 1000 : 0;
    text(L"home_elapsed", QStringLiteral("%1:%2:%3")
        .arg(elapsed / 3600, 2, 10, QLatin1Char('0'))
        .arg((elapsed / 60) % 60, 2, 10, QLatin1Char('0'))
        .arg(elapsed % 60, 2, 10, QLatin1Char('0')));
}

void MainWindow::refreshNodes() {
    groups_ = backend_.subscriptions();
    QStringList groupLabels{QStringLiteral("全部节点")};
    QVariantMap usage;
    bool remote = false;
    int groupIndex = 0;
    for (const auto& value : groups_) {
        const auto group = value.toMap();
        groupLabels.append(QStringLiteral("%1   ·   %2").arg(group.value("name").toString()).arg(group.value("count").toInt()));
        if (group.value("id").toString() == groupId_) {
            groupIndex = static_cast<int>(groupLabels.size()) - 1;
            remote = group.value("remote").toBool();
            usage = group.value("metadata").toMap().value("usage").toMap();
        }
    }
    if (groupIndex == 0) groupId_.clear();
    setRows(list(L"groups"), groupLabels, groupRows_);
    list(L"groups")->SetCurSel(groupIndex);
    const auto limit = usage.value("total").toLongLong();
    const auto expires = usage.value("expire").toLongLong();
    const auto upload = usage.value("upload").toLongLong();
    const auto download = usage.value("download").toLongLong();
    QString quota;
    if (limit > 0 && upload >= 0 && download >= 0 && upload <= std::numeric_limits<qint64>::max() - download)
        quota = QStringLiteral("%1 / %2").arg(QLocale().formattedDataSize(upload + download), QLocale().formattedDataSize(limit));
    text(L"group_usage", quota);
    text(L"group_expiry", expires > 0 && expires < 92233720368LL
        ? QStringLiteral("%1 到期").arg(QDateTime::fromSecsSinceEpoch(expires).toLocalTime().toString("yyyy-MM-dd")) : QString{});

    const auto search = input(L"node_search").trimmed();
    const auto selectedId = backend_.selectedNodeId();
    int selection = -1;
    QStringList ids;
    QList<QStringList> rows;
    displayedNodes_.clear();
    for (const auto& value : backend_.nodes()) {
        const auto node = value.toMap();
        if (!groupId_.isEmpty() && node.value("groupId").toString() != groupId_) continue;
        QStringList row{node.value("name").toString(), node.value("protocol").toString().toUpper(), node.value("group").toString()};
        if (!row.join(' ').contains(search, Qt::CaseInsensitive)) continue;
        const auto id = node.value("id").toString();
        if (id == selectedId) selection = static_cast<int>(rows.size());
        row.append(latencyLabel(node.value("latency").toMap()));
        rows.append(row);
        ids.append(id);
        displayedNodes_.append(value);
    }
    auto* table = nodeTable();
    const QScopedValueRollback syncing(syncingNodeSelection_, true);
    if (ids != nodeIds_) {
        table->DeleteAllItems();
        nodeRows_.clear();
        for (int i = 0; i < rows.size(); ++i) table->InsertItem(i, L"");
        nodeIds_ = ids;
    }
    if (rows != nodeRows_) {
        for (int row = 0; row < rows.size(); ++row)
            for (int col = 0; col < rows[row].size(); ++col)
                if (row >= nodeRows_.size() || rows[row][col] != nodeRows_[row][col])
                    table->SetSubItemText(row, col, rows[row][col].toStdWString().c_str());
        nodeRows_ = rows;
        table->Invalidate();
    }
    table->SetSelectedItem(selection);
    text(L"node_count", QStringLiteral("节点列表   %1 / %2").arg(rows.size()).arg(backend_.nodeCount()));
    text(L"nodes_empty", backend_.nodeCount() ? QStringLiteral("没有匹配的节点") : QStringLiteral("添加订阅、粘贴分享链接或导入文件"));
    control(L"nodes_empty")->SetVisible(rows.isEmpty(), TRUE);
    const auto node = selection < 0 ? QVariantMap{} : displayedNodes_[selection].toMap();
    const auto failure = node.value("latency").toMap().value("detail").toString();
    text(L"node_info", failure.isEmpty() ? node.value("summary").toString() : failure);
    text(L"node_status", backend_.subscriptionStatus() + QStringLiteral("   ·   ") + backend_.latencyStatus());
    text(L"connect_node", backend_.busy() ? QStringLiteral("停止连接") : QStringLiteral("连接节点"));
    text(L"test_all", backend_.latencyBusy() ? QStringLiteral("取消测试") : QStringLiteral("测试列表"));
    const bool editable = !backend_.busy() && !backend_.subscriptionBusy() && !backend_.latencyBusy();
    for (const auto* controlName : {L"add_subscription", L"paste_nodes", L"import_file"})
        enabled(controlName, editable);
    enabled(L"refresh_group", editable && remote);
    enabled(L"remove_group", editable && groupIndex > 0);
    enabled(L"optimize", editable && !rows.isEmpty());
    enabled(L"test_node", editable && selection >= 0);
    enabled(L"test_all", backend_.latencyBusy() || (editable && !rows.isEmpty()));
    enabled(L"connect_node", backend_.busy() || (editable && !selectedId.isEmpty()));
}

QStringList MainWindow::visibleNodeIds() const {
    QStringList ids;
    for (const auto& node : displayedNodes_) ids.append(node.toMap().value("id").toString());
    return ids;
}

void MainWindow::refreshMonitor() {
    const auto probe = backend_.udpProbe();
    const auto active = backend_.captureActive();
    const auto state = probe.value("status").toString();
    text(L"rtt", !active ? dash : state == "ok" ? millis(probe.value("rttMs").toDouble())
        : state == "timeout" ? QStringLiteral("超时") : state == "unavailable" ? QStringLiteral("不可用") : QStringLiteral("探测中…"));
    const auto completed = probe.value("completed").toInt();
    text(L"loss", active && completed > 0 ? QStringLiteral("%1%").arg(qRound(100.0 * probe.value("missed").toInt() / completed)) : dash);
    text(L"rtt_note", active && state == "ok" && probe.contains("jitterMs")
        ? QStringLiteral("抖动 %1").arg(millis(probe.value("jitterMs").toDouble()))
        : QStringLiteral("STUN · 每 10 秒刷新"));
    text(L"loss_note", active && completed > 0
        ? QStringLiteral("%1 / %2 次探测超时").arg(probe.value("missed").toInt()).arg(completed)
        : active && probe.value("lossUnavailable").toBool() ? QStringLiteral("探测不可用")
        : QStringLiteral("每次加速测量一轮"));
    text(L"mapping", active ? probe.value("mapping", dash).toString() : dash);
    text(L"priority", active && backend_.udpPrioritySent() >= 0 ? QStringLiteral("%1 包").arg(backend_.udpPrioritySent()) : dash);
    const auto rates = backend_.liveRates();
    text(L"rate", active ? QStringLiteral("上传 %1    下载 %2").arg(speed(rates.value("uploadBps").toDouble()),
        speed(rates.value("downloadBps").toDouble())) : QStringLiteral("当前无游戏加速会话"));
    text(L"traffic", active ? backend_.captureTraffic() : QString{});
    setRows(list(L"events"), backend_.logs(), eventRows_);
    control(L"events_empty")->SetVisible(eventRows_.isEmpty(), TRUE);
}

void MainWindow::refreshSettings() {
    text(L"core_path", backend_.corePath().isEmpty() ? QStringLiteral("尚未设置") : backend_.corePath());
    text(L"route_name", backend_.gameRouteName());
    text(L"settings_feedback", backend_.latencyStatus());
    const bool preferRules = backend_.preferGameRoutes();
    const bool platforms = backend_.acceleratePlatforms();
    text(L"prefer_rules", preferRules ? QStringLiteral("游戏规则优先 · 开") : QStringLiteral("游戏规则优先 · 关"));
    text(L"platforms", platforms ? QStringLiteral("关联平台联动 · 开") : QStringLiteral("关联平台联动 · 关"));
    control(L"prefer_rules")->SetAttribute(L"skin", preferRules ? L"btn_selected" : L"btn_quiet");
    control(L"platforms")->SetAttribute(L"skin", platforms ? L"btn_selected" : L"btn_quiet");
    enabled(L"clear_route", !backend_.busy() && backend_.hasCustomGameRoute());
    for (const auto* name : {L"choose_core", L"import_route", L"prefer_rules", L"platforms"})
        enabled(name, !backend_.busy());
}

void MainWindow::showForm(Form form) {
    control(L"dialog_shade")->SetVisible(form != Form::None, TRUE);
    if (form == Form::None) {
        if (form_ != Form::None) {
            for (const auto* field : {L"dialog_name", L"dialog_input", L"dialog_ua", L"dialog_links"}) text(field, {});
            const auto* trigger = form_ == Form::RemoveGame ? L"remove_game" : form_ == Form::RemoveGroup ? L"remove_group"
                : form_ == Form::ShareLinks ? L"paste_nodes" : L"add_subscription";
            control(trigger)->SetFocus();
        }
        confirmationId_.clear();
        form_ = form;
        return;
    }
    form_ = form;
    const bool removal = form == Form::RemoveGame || form == Form::RemoveGroup;
    const bool paste = form == Form::ShareLinks;
    control(L"dialog_panel")->SetAttribute(L"pos", removal ? L"|-278,|-94,@556,@188" : L"|-278,|-177,@556,@354");
    control(L"dialog_accept")->SetAttribute(L"skin", removal ? L"btn_remove" : L"btn_primary");
    text(L"dialog_error", {});
    for (const auto* field : {L"dialog_name", L"dialog_input", L"dialog_ua"}) control(field)->SetVisible(!paste && !removal, TRUE);
    control(L"dialog_links")->SetVisible(paste, TRUE);
    if (removal) {
        const bool game = form == Form::RemoveGame;
        text(L"dialog_title", game ? QStringLiteral("移除游戏") : QStringLiteral("移除分组"));
        text(L"dialog_hint", game ? QStringLiteral("从游戏库移除该游戏，磁盘上的游戏文件会保留。")
            : QStringLiteral("移除后，该分组内的节点也会从本地列表删除。"));
        text(L"dialog_accept", QStringLiteral("确认移除"));
        control(L"dialog_cancel")->SetFocus();
        return;
    }
    text(L"dialog_title", paste ? QStringLiteral("粘贴节点") : QStringLiteral("添加订阅"));
    text(L"dialog_accept", paste ? QStringLiteral("导入节点") : QStringLiteral("添加订阅"));
    text(L"dialog_hint", paste ? QStringLiteral("每行一个分享链接，导入到「手动节点」分组")
        : QStringLiteral("输入机场订阅链接，分组名称和 User-Agent 选填"));
    control(paste ? L"dialog_links" : L"dialog_input")->SetFocus();
}

void MainWindow::submitForm() {
    if (form_ == Form::RemoveGame || form_ == Form::RemoveGroup) {
        const auto id = confirmationId_;
        const bool game = form_ == Form::RemoveGame;
        showForm(Form::None);
        if (game) backend_.removeGame(id);
        else backend_.removeSubscription(id);
        return;
    }
    const bool paste = form_ == Form::ShareLinks;
    const auto payload = input(paste ? L"dialog_links" : L"dialog_input").trimmed();
    if (payload.isEmpty()) {
        text(L"dialog_error", paste ? QStringLiteral("请先粘贴分享链接") : QStringLiteral("请填写订阅链接"));
        return;
    }
    const QUrl url(payload, QUrl::StrictMode);
    if (!paste && (!url.isValid() || url.host().isEmpty() || (url.scheme() != "http" && url.scheme() != "https"))) {
        text(L"dialog_error", QStringLiteral("请输入有效的 HTTP(S) 订阅链接"));
        return;
    }
    if (paste && payload.toUtf8().size() > 256 * 1024) {
        text(L"dialog_error", QStringLiteral("分享链接超过 256 KiB，请分批导入"));
        return;
    }
    if (paste) {
        groupId_.clear();
        text(L"node_search", {});
        backend_.importNodeLinks(payload);
    } else backend_.addSubscription(input(L"dialog_name"), payload, input(L"dialog_ua"));
    showForm(Form::None);
}

void MainWindow::addGame() {
    const auto file = pickFile(L"选择游戏主程序", L"游戏主程序\0*.exe\0");
    if (!file.isEmpty()) backend_.addGame(QUrl::fromLocalFile(file), {});
}

QString MainWindow::pickFile(const wchar_t* title, const wchar_t* types) {
    std::array<wchar_t, 32768> path{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = hwnd();
    dialog.lpstrTitle = title;
    dialog.lpstrFilter = types;
    dialog.lpstrFile = path.data();
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&dialog) ? QString::fromWCharArray(path.data()) : QString{};
}

void MainWindow::closeWindow() { backend_.shutdown(); }

LRESULT CALLBACK MainWindow::onWindowMessage(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    auto* self = reinterpret_cast<MainWindow*>(data);
    if (message == WM_KEYDOWN && wp == VK_ESCAPE && self->form_ != Form::None) {
        self->showForm(Form::None);
        return 0;
    }
    if (message == WM_CLOSE) {
        self->closeWindow();
        return 0;
    }
    if (message == WM_NCDESTROY) ::RemoveWindowSubclass(window, onWindowMessage, id);
    return ::DefSubclassProc(window, message, wp, lp);
}
}
