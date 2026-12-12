pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

ApplicationWindow {
    id: window
    required property AppController backend
    width: 1200
    height: 760
    minimumWidth: 1000
    minimumHeight: 680
    visible: true
    title: "Netch 游戏加速工作台"

    property bool dark: true
    property bool lastBackendDark: true
    property int page: 0
    property int gameSubTab: 0
    property int settingsSubTab: 0
    property string nodeGroup: ""
    property string nodeProtocolFilter: ""
    property string nodeRegionFilter: ""
    property bool nodeFavoritesOnly: false
    property string nodeSortMode: "default"
    property string gamePlatformFilter: ""
    property string logFilter: "all"
    property int sessionSeconds: 0
    property bool failureBannerDismissed: false
    property string lastFailureDetail: ""

    // Netch obsidian dark + crisp light palette
    readonly property color canvas: dark ? "#0B0C0F" : "#F6F7F8"
    readonly property color surface: dark ? "#16181D" : "#FFFFFF"
    readonly property color surface2: dark ? "#20232A" : "#F1F2F3"
    readonly property color glass: dark ? "#1A1D24" : "#FFFFFF"
    readonly property color ink: dark ? "#F2F4F8" : "#18191C"
    readonly property color muted: dark ? "#8A909B" : "#61666D"
    readonly property color line: dark ? "#252830" : "#E3E5E7"
    readonly property color lineStrong: dark ? "#383D49" : "#C9CCD0"
    readonly property color brandBlue: "#009FE8"
    readonly property color speedCyan: "#38CBFF"
    readonly property color tabActive: dark ? "#FFFFFF" : "#009FE8"
    readonly property color good: "#2AC864"
    readonly property color warn: "#FFB027"
    readonly property color danger: "#F85A54"

    font.family: "Microsoft YaHei UI"
    color: window.canvas
    Behavior on color { ColorAnimation { duration: 180 } }

    palette.window: window.canvas
    palette.base: window.surface
    palette.text: window.ink
    palette.buttonText: window.ink
    palette.windowText: window.ink
    palette.button: window.surface
    palette.highlight: window.brandBlue
    palette.placeholderText: window.muted
    palette.toolTipBase: window.surface2
    palette.toolTipText: window.ink

    Component.onCompleted: {
        window.lastBackendDark = window.backend.darkMode
        if (window.page === 4 && window.backend.diagnostics.length === 0) {
            window.backend.runDiagnostics()
        }
    }

    onClosing: function(close) {
        close.accepted = !window.backend.busy
        window.backend.shutdown()
    }

    onPageChanged: {
        pageSlideIn.restart()
        if (window.page === 4 && window.backend.diagnostics.length === 0) {
            window.backend.runDiagnostics()
        }
    }

    Connections {
        target: window.backend
        function onChanged() {
            if (!window.backend.captureActive) window.sessionSeconds = 0
            if (window.backend.darkMode !== window.lastBackendDark) {
                window.lastBackendDark = window.backend.darkMode
                window.dark = window.lastBackendDark
            }
            if (window.backend.state === "failed") {
                if (window.backend.detail !== window.lastFailureDetail) {
                    window.lastFailureDetail = window.backend.detail
                    window.failureBannerDismissed = false
                }
            } else {
                window.lastFailureDetail = ""
            }
        }
        function onActionNotice(level, title, message) {
            toastBanner.showNotice(level, title, message)
        }
    }

    Timer {
        interval: 1000
        repeat: true
        running: window.backend.captureActive
        onTriggered: window.sessionSeconds += 1
    }

    ParallelAnimation {
        id: pageSlideIn
        running: false
        NumberAnimation { target: pageStage; property: "opacity"; from: 0.0; to: 1.0; duration: 150; easing.type: Easing.OutCubic }
        NumberAnimation { target: pageStageTransform; property: "y"; from: 6; to: 0; duration: 160; easing.type: Easing.OutCubic }
    }

    // ================= Modals & Dialogs =================
    FileDialog {
        id: profileDialog
        title: "导入订阅或节点文件"
        nameFilters: ["订阅与节点 (*.json *.yaml *.yml *.txt)", "所有文件 (*)"]
        onAccepted: window.backend.importProfile(selectedFile)
    }

    AppDialog {
        id: pasteNodeDialog
        title: "粘贴节点"
        width: 560
        acceptText: "导入节点"
        rejectText: "取消"
        autoAccept: false
        property string errorText: ""
        property string pendingText: ""
        onOpened: {
            errorText = ""
            pendingText = ""
            pasteNodeText.forceActiveFocus()
        }
        onClosed: {
            errorText = ""
            pasteNodeText.clear()
        }
        onAcceptAttempt: {
            if (pasteNodeText.text.trim().length === 0) {
                errorText = "请至少粘贴一条节点分享链接、Base64 订阅或 Clash 配置"
                return
            }
            pendingText = pasteNodeText.text
            accept()
        }
        onAccepted: {
            const payload = pendingText
            pendingText = ""
            window.nodeGroup = ""
            window.nodeProtocolFilter = ""
            window.nodeRegionFilter = ""
            window.nodeFavoritesOnly = false
            topSearchInput.clear()
            window.backend.importNodeLinks(payload)
        }
        ColumnLayout {
            width: parent.width
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                SmallText { text: "每行一个分享链接，或直接粘贴 Base64 订阅 / Clash YAML"; Layout.fillWidth: true }
                SecondaryButton {
                    text: "从剪贴板粘贴"
                    enabled: pasteNodeText.canPaste
                    onClicked: pasteNodeText.paste()
                }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: 150
                contentWidth: availableWidth
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ScrollBar.vertical: ThinScrollBar {}
                TextArea {
                    id: pasteNodeText
                    textFormat: TextEdit.PlainText
                    placeholderText: "vmess://…\nhy2://…\nvless://…\ntuic://…\nss://…"
                    wrapMode: TextEdit.WrapAnywhere
                    selectByMouse: true
                    font.pixelSize: 13
                    color: window.ink
                    placeholderTextColor: window.muted
                    onTextChanged: if (pasteNodeDialog.errorText.length > 0) pasteNodeDialog.errorText = ""
                    background: Rectangle { radius: 8; color: window.surface2; border.color: window.line }
                }
            }
            Text {
                visible: pasteNodeDialog.errorText.length > 0
                text: pasteNodeDialog.errorText
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: window.danger
                Layout.fillWidth: true
            }
            SmallText { text: "导入后可在「手动节点」分组查看与测速。"; Layout.fillWidth: true }
        }
    }

    FileDialog {
        id: coreDialog
        title: "选择 sing-box.exe"
        nameFilters: ["核心程序 (*.exe)"]
        onAccepted: window.backend.chooseCore(selectedFile)
    }

    FileDialog {
        id: gameRouteDialog
        title: "导入当前游戏的分流规则"
        nameFilters: ["分流规则 (*.json)"]
        onAccepted: window.backend.importGameRoute(selectedFile)
    }

    FileDialog {
        id: gameFileDialog
        title: "选择游戏主程序"
        nameFilters: ["Windows 游戏程序 (*.exe)"]
        onAccepted: {
            addGameDialog.executable = selectedFile
            const parts = selectedFile.toString().split("/")
            gameName.text = decodeURIComponent(parts[parts.length - 1]).replace(/\.exe$/i, "")
            addGameDialog.open()
        }
    }

    FileDialog {
        id: editGameExeDialog
        title: "重新选择游戏主程序"
        nameFilters: ["Windows 游戏程序 (*.exe)"]
        onAccepted: {
            gameSettingsDialog.pendingExeUrl = selectedFile
            gameSettingsDialog.pendingExeText = decodeURIComponent(selectedFile.toString().replace(/^file:\/\/\//i, "").replace(/\//g, "\\"))
        }
    }

    AppDialog {
        id: addGameDialog
        property url executable
        property string errorText: ""
        title: "手动添加游戏"
        width: 520
        acceptText: "添加游戏"
        rejectText: "取消"
        autoAccept: false
        onOpened: {
            errorText = ""
            gameName.forceActiveFocus()
        }
        onClosed: {
            errorText = ""
            gameName.clear()
        }
        onAcceptAttempt: {
            if (gameName.text.trim().length === 0) {
                errorText = "请输入游戏名称"
                return
            }
            accept()
        }
        onAccepted: window.backend.addGame(executable, gameName.text.trim())
        ColumnLayout {
            width: parent.width
            spacing: 10
            SmallText { text: "游戏名称" }
            AppField {
                id: gameName
                Layout.fillWidth: true
                maximumLength: 256
                placeholderText: "例如：绝地求生 / CS2"
                onTextChanged: if (addGameDialog.errorText.length > 0) addGameDialog.errorText = ""
            }
            Text {
                visible: addGameDialog.errorText.length > 0
                text: addGameDialog.errorText
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: window.danger
                Layout.fillWidth: true
            }
            SmallText { text: "游戏主程序" }
            SmallText { text: addGameDialog.executable.toString(); Layout.fillWidth: true; wrapMode: Text.WrapAnywhere }
            SmallText { text: "添加后将保存至游戏库，点击「开始加速」后自动接管进程。"; Layout.fillWidth: true; wrapMode: Text.WordWrap }
        }
    }

    AppDialog {
        id: removeGameDialog
        property string gameId: ""
        property string gameTitle: ""
        title: "移除游戏"
        width: 420
        acceptText: "移除"
        rejectText: "取消"
        destructive: true
        onAccepted: window.backend.removeGame(gameId)
        contentItem: SmallText {
            text: "将“" + removeGameDialog.gameTitle + "”从列表移除？\n本地游戏文件不会被删除。"
            wrapMode: Text.WordWrap
        }
    }

    AppDialog {
        id: gameSettingsDialog
        title: "游戏编辑与分流规则"
        width: 540
        acceptText: "关闭"
        showReject: false
        property url pendingExeUrl
        property string pendingExeText: ""
        property string editErrorText: ""
        onOpened: {
            editErrorText = ""
            pendingExeUrl = Qt.url("")
            pendingExeText = window.backend.selectedGame.executable || ""
            editGameNameField.text = window.backend.selectedGame.name || ""
        }
        ColumnLayout {
            width: parent.width
            spacing: 12

            ColumnLayout {
                visible: window.backend.selectedGameId.length > 0
                Layout.fillWidth: true
                spacing: 8

                SectionTitle { text: "编辑游戏信息"; font.pixelSize: 15 }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    AppField {
                        id: editGameNameField
                        Layout.fillWidth: true
                        maximumLength: 256
                        placeholderText: "游戏名称"
                        enabled: !window.backend.gameScanBusy && !window.backend.captureActive && !window.backend.gameStarting
                        onTextChanged: if (gameSettingsDialog.editErrorText.length > 0) gameSettingsDialog.editErrorText = ""
                    }
                    SecondaryButton {
                        text: "更换 .exe"
                        enabled: !window.backend.gameScanBusy && !window.backend.captureActive && !window.backend.gameStarting
                        onClicked: editGameExeDialog.open()
                    }
                    PrimaryButton {
                        implicitHeight: 36
                        text: "保存修改"
                        enabled: !window.backend.gameScanBusy && !window.backend.captureActive && !window.backend.gameStarting
                        onClicked: {
                            const trimmed = editGameNameField.text.trim()
                            if (trimmed.length === 0) {
                                gameSettingsDialog.editErrorText = "游戏名称不能为空"
                                return
                            }
                            if (window.backend.updateGame(window.backend.selectedGameId, trimmed, gameSettingsDialog.pendingExeUrl)) {
                                gameSettingsDialog.editErrorText = ""
                                gameSettingsDialog.pendingExeUrl = Qt.url("")
                            }
                        }
                    }
                }

                SmallText {
                    text: gameSettingsDialog.pendingExeText || window.backend.selectedGame.installDir || "尚未找到游戏程序"
                    Layout.fillWidth: true
                    wrapMode: Text.WrapAnywhere
                }

                Text {
                    visible: gameSettingsDialog.editErrorText.length > 0
                    text: gameSettingsDialog.editErrorText
                    textFormat: Text.PlainText
                    font.pixelSize: 12
                    color: window.danger
                    Layout.fillWidth: true
                }
            }

            SectionTitle {
                visible: window.backend.selectedGameId.length === 0
                text: "全平台游戏加速"
                Layout.fillWidth: true
                font.pixelSize: 17
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: window.line; visible: window.backend.selectedGameId.length > 0 }

            AppSwitch {
                text: "同时加速游戏平台（Steam / Epic / EA / 育碧 / 战网）"
                checked: window.backend.acceleratePlatforms
                enabled: !window.backend.busy
                onToggled: window.backend.acceleratePlatforms = checked
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: window.line; visible: window.backend.selectedGameId.length > 0 }

            SectionTitle { text: "分流规则"; font.pixelSize: 15; visible: window.backend.selectedGameId.length > 0 }
            SmallText {
                visible: window.backend.selectedGameId.length > 0
                text: window.backend.customGameRoute ? "自定义规则按目标网段、端口和协议匹配。"
                    : window.backend.acceleratePlatforms ? "联合加速模式下游戏与平台流量均走节点，保障商店/好友/联机同时加速。"
                    : window.backend.gameRouteName.length ? "命中游戏专用网段走节点，其余本地流量直连。"
                    : "当前游戏按进程转发，可导入自定义 JSON 规则。"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
            AppSwitch {
                visible: window.backend.selectedGameId.length > 0 && window.backend.gameRouteName.length > 0 && (!window.backend.acceleratePlatforms || window.backend.customGameRoute)
                text: window.backend.customGameRoute ? "使用自定义规则" : "使用内置游戏网段"
                checked: window.backend.preferGameRoutes
                enabled: !window.backend.busy
                onToggled: window.backend.preferGameRoutes = checked
            }
            SmallText { text: window.backend.gameStatus; Layout.fillWidth: true; wrapMode: Text.WordWrap }
            RowLayout {
                visible: window.backend.selectedGameId.length > 0
                Layout.fillWidth: true
                SecondaryButton { text: "导入规则"; enabled: !window.backend.busy; onClicked: gameRouteDialog.open() }
                SecondaryButton {
                    text: "恢复默认"
                    visible: window.backend.customGameRoute
                    enabled: !window.backend.busy
                    onClicked: window.backend.clearGameRoute()
                }
                Item { Layout.fillWidth: true }
                SecondaryButton {
                    text: "移除游戏"
                    enabled: !window.backend.gameScanBusy && !window.backend.captureActive && !window.backend.gameStarting
                    onClicked: {
                        removeGameDialog.gameId = window.backend.selectedGameId
                        removeGameDialog.gameTitle = window.backend.selectedGame.name
                        gameSettingsDialog.close()
                        removeGameDialog.open()
                    }
                }
            }
        }
    }

    AppDialog {
        id: subscriptionDialog
        title: "添加机场订阅"
        width: 540
        acceptText: "添加并更新"
        rejectText: "取消"
        autoAccept: false
        property string errorText: ""
        onOpened: {
            errorText = ""
            subscriptionName.clear()
            subscriptionUrl.clear()
            subscriptionAgent.clear()
            subscriptionUrl.forceActiveFocus()
        }
        onClosed: errorText = ""
        onAcceptAttempt: {
            const raw = subscriptionUrl.text.trim()
            if (raw.length === 0) {
                errorText = "请输入有效的订阅链接（支持 http:// 或 https://）"
                return
            }
            if (!/^https?:\/\/\S+/i.test(raw)) {
                errorText = "订阅链接须以 http:// 或 https:// 开头"
                return
            }
            accept()
        }
        onAccepted: window.backend.addSubscription(subscriptionName.text.trim(), subscriptionUrl.text.trim(), subscriptionAgent.text.trim())
        ColumnLayout {
            width: parent.width
            spacing: 10
            SmallText { text: "订阅地址" }
            AppField {
                id: subscriptionUrl
                Layout.fillWidth: true
                placeholderText: "https://example.com/subscribe?token=…"
                echoMode: TextInput.PasswordEchoOnEdit
                maximumLength: 4096
                onTextChanged: if (subscriptionDialog.errorText.length > 0) subscriptionDialog.errorText = ""
            }
            Text {
                visible: subscriptionDialog.errorText.length > 0
                text: subscriptionDialog.errorText
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: window.danger
                Layout.fillWidth: true
            }
            SmallText { text: "名称（可选，留空自动识别）" }
            AppField { id: subscriptionName; Layout.fillWidth: true; placeholderText: "我的订阅"; maximumLength: 128 }
            SmallText { text: "User-Agent（可选）" }
            AppField { id: subscriptionAgent; Layout.fillWidth: true; placeholderText: "自动（优先 Clash.Meta）"; maximumLength: 256 }
            SmallText { text: "支持 Base64 / 分享链接 / Clash YAML / sing-box JSON。"; Layout.fillWidth: true }
        }
    }

    AppDialog {
        id: removeDialog
        property string groupId: ""
        property string groupName: ""
        title: "移除订阅分组"
        width: 420
        acceptText: "移除"
        rejectText: "取消"
        destructive: true
        onAccepted: {
            if (window.nodeGroup === groupId) window.nodeGroup = ""
            window.backend.removeSubscription(groupId)
        }
        contentItem: SmallText { text: "移除“" + removeDialog.groupName + "”及其本地节点？"; wrapMode: Text.WordWrap; width: 370 }
    }

    AppDialog {
        id: latencySettingsDialog
        title: "测速目标设置"
        width: 480
        acceptText: "保存"
        rejectText: "取消"
        autoAccept: false
        property string errorText: ""
        onOpened: {
            errorText = ""
            latencyTargetField.forceActiveFocus()
        }
        onClosed: errorText = ""
        onAcceptAttempt: {
            const raw = latencyTargetField.text.trim()
            if (!window.isValidHttpUrl(raw)) {
                errorText = "请输入有效的 HTTP(S) 测速 URL（例如 https://www.gstatic.com/generate_204）"
                return
            }
            accept()
        }
        onAccepted: window.backend.latencyTarget = latencyTargetField.text.trim()
        ColumnLayout {
            width: parent.width
            spacing: 10
            SmallText { text: "HTTP(S) 测速 URL" }
            AppField {
                id: latencyTargetField
                Layout.fillWidth: true
                placeholderText: "https://www.gstatic.com/generate_204"
                onTextChanged: if (latencySettingsDialog.errorText.length > 0) latencySettingsDialog.errorText = ""
            }
            Text {
                visible: latencySettingsDialog.errorText.length > 0
                text: latencySettingsDialog.errorText
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: window.danger
                Layout.fillWidth: true
            }
            SmallText {
                text: "用于测量经由节点到目标的握手与响应耗时；游戏内实时 UDP 延迟由 STUN 探测提供。"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
        }
    }

    AppMenu {
        id: modeMenu
        AppMenuItem {
            text: (window.backend.acceleratePlatforms ? "✓ " : "   ") + "游戏 + 平台联合"
            onTriggered: {
                window.backend.acceleratePlatforms = true
                window.backend.preferGameRoutes = true
            }
        }
        AppMenuItem {
            text: (!window.backend.acceleratePlatforms && window.backend.preferGameRoutes ? "✓ " : "   ") + "游戏规则分流"
            onTriggered: {
                window.backend.acceleratePlatforms = false
                window.backend.preferGameRoutes = true
            }
        }
        AppMenuItem {
            text: (!window.backend.acceleratePlatforms && !window.backend.preferGameRoutes ? "✓ " : "   ") + "纯进程模式"
            onTriggered: {
                window.backend.acceleratePlatforms = false
                window.backend.preferGameRoutes = false
            }
        }
    }

    // ================= Shared JS Logic =================
    readonly property bool canManageNodes: !backend.busy && !backend.subscriptionBusy && !backend.latencyBusy

    function setThemeDark(enabled: bool) {
        window.dark = enabled
        window.lastBackendDark = enabled
        window.backend.darkMode = enabled
    }

    function isValidHttpUrl(text: string): bool {
        return /^https?:\/\/[^\/\s]+(\/.*)?$/i.test((text || "").trim())
    }

    function pad2(n: int): string { return n < 10 ? ("0" + n) : String(n) }

    function elapsedClock(): string {
        const s = window.sessionSeconds
        const h = Math.floor(s / 3600)
        const m = Math.floor((s % 3600) / 60)
        const sec = s % 60
        return pad2(h) + ":" + pad2(m) + ":" + pad2(sec)
    }

    function currentModeLabel(): string {
        if (window.backend.acceleratePlatforms) return "游戏 + 平台联合"
        if (window.backend.preferGameRoutes) return "游戏规则分流"
        return "纯进程模式"
    }

    function latencyLabel(result: var): string {
        if (!result) return "未测速"
        const state = result.category || "untested"
        if (result.stale) return "已过期"
        if (state === "success") return result.latencyMs < 1 ? "< 1 ms" : Math.round(result.latencyMs) + " ms"
        const labels = {
            untested: "未测速", queued: "排队中", testing: "测速中", timeout: "超时",
            cancelled: "已取消", http_status: "HTTP " + (result.httpStatus || "异常"),
            tls_error: "TLS 失败", core_error: "核心异常", connection_failed: "连接失败",
            proxy_error: "代理失败", invalid_response: "响应异常", worker_error: "组件缺失", local_error: "本地错误"
        }
        return labels[state] || "异常"
    }

    function latencyColor(result: var): color {
        if (!result || result.stale) return window.muted
        const state = result.category || "untested"
        if (state === "success") {
            if (result.latencyMs > 260) return window.danger
            if (result.latencyMs >= 120) return window.warn
            return window.good
        }
        if (state === "testing" || state === "queued") return window.speedCyan
        if (state === "untested" || state === "cancelled") return window.muted
        return window.danger
    }

    function protocolBadgeText(protocol: string): string {
        const p = (protocol || "").toLowerCase()
        if (p === "shadowsocks2022") return "SS 2022"
        if (p === "shadowsocks") return "SS"
        if (p === "hysteria2") return "HY2"
        if (p === "hysteria") return "HY1"
        return p.toUpperCase()
    }

    function protocolColor(protocol: string): color {
        const p = (protocol || "").toLowerCase()
        if (p.indexOf("hy") >= 0) return "#FF7F24"
        if (p.indexOf("vless") >= 0) return "#00AEEC"
        if (p.indexOf("vmess") >= 0) return "#14C4BF"
        if (p.indexOf("trojan") >= 0) return "#AC6DFF"
        if (p.indexOf("anytls") >= 0) return "#6188FF"
        if (p.indexOf("tuic") >= 0) return "#38CBFF"
        if (p.indexOf("ss") >= 0 || p.indexOf("shadow") >= 0) return "#FF6699"
        if (p.indexOf("wg") >= 0 || p.indexOf("wire") >= 0) return "#2AC864"
        return window.muted
    }

    function resetNodeFilters() {
        window.nodeGroup = ""
        window.nodeProtocolFilter = ""
        window.nodeRegionFilter = ""
        window.nodeFavoritesOnly = false
        if (window.page === 1) topSearchInput.clear()
    }

    function filteredNodes(): var {
        const q = (window.page === 1 ? topSearchInput.text : "").trim().toLowerCase()
        const pf = window.nodeProtocolFilter
        const rf = window.nodeRegionFilter
        const favOnly = window.nodeFavoritesOnly
        const majorRegions = { HK: true, JP: true, SG: true, TW: true, KR: true, US: true }
        const list = window.backend.nodes.filter(function(node) {
            if (window.nodeGroup && node.groupId !== window.nodeGroup) return false
            if (pf && node.filterGroup !== pf) return false
            if (rf) {
                const rc = node.regionCode || "OTHER"
                if (rf === "OTHER") {
                    if (majorRegions[rc]) return false
                } else if (rc !== rf) {
                    return false
                }
            }
            if (favOnly && !node.favorite) return false
            if (!q) return true
            return (node.name + " " + node.group + " " + node.protocol + " " + (node.summary || "") + " " + (node.region || "")).toLowerCase().includes(q)
        })
        if (window.nodeSortMode === "default") return list
        return list.slice().sort(function(a, b) {
            if (window.nodeSortMode === "tier") {
                const ta = a.connectionError ? -1 : (a.gameTier || 0)
                const tb = b.connectionError ? -1 : (b.gameTier || 0)
                if (ta !== tb) return tb - ta
            }
            const la = a.latency && a.latency.ok ? a.latency.latencyMs : 999999
            const lb = b.latency && b.latency.ok ? b.latency.latencyMs : 999999
            if (la !== lb) return la - lb
            return a.name.localeCompare(b.name)
        })
    }

    function filteredGames(): var {
        const q = (window.page === 0 || window.page === 3) ? topSearchInput.text.trim().toLowerCase() : ""
        const pf = window.gamePlatformFilter.toLowerCase()
        return window.backend.games.filter(function(game) {
            if (window.page === 3 && window.gameSubTab === 1 && !game.hasRule) return false
            if (pf) {
                const src = (game.source || "").toLowerCase()
                if (pf === "manual") {
                    if (src.indexOf("手动") < 0 && src.indexOf("manual") < 0) return false
                } else if (src.indexOf(pf) < 0) {
                    return false
                }
            }
            if (!q) return true
            return (game.name + " " + game.source + " " + (game.ruleName || "")).toLowerCase().includes(q)
        })
    }

    function filteredLogs(): var {
        const q = (window.page === 2 ? topSearchInput.text : "").trim().toLowerCase()
        const lf = window.logFilter
        return window.backend.logs.filter(function(line) {
            if (lf === "error") {
                const lower = line.toLowerCase()
                if (line.indexOf("错误") < 0 && line.indexOf("失败") < 0 && line.indexOf("异常") < 0
                    && line.indexOf("超时") < 0 && lower.indexOf("fail") < 0 && lower.indexOf("error") < 0
                    && lower.indexOf("timeout") < 0) {
                    return false
                }
            } else if (lf === "stun") {
                const upper = line.toUpperCase()
                if (upper.indexOf("STUN") < 0 && upper.indexOf("UDP") < 0 && upper.indexOf("NAT") < 0
                    && line.indexOf("节点") < 0 && line.indexOf("探测") < 0) {
                    return false
                }
            }
            if (q && line.toLowerCase().indexOf(q) < 0) return false
            return true
        })
    }

    function activeNodeLatencyText(): string {
        const id = window.backend.selectedNodeId
        if (!id) return ""
        const list = window.backend.nodes
        for (let i = 0; i < list.length; i++) {
            if (list[i].id === id) {
                const l = list[i].latency
                if (l && l.ok) return Math.round(l.latencyMs) + " ms"
                return ""
            }
        }
        return ""
    }

    function activeGameDisplayLatency(): string {
        if (window.backend.captureActive && window.backend.udpProbe && window.backend.udpProbe.rttMs > 0) {
            return Math.round(window.backend.udpProbe.rttMs) + " ms"
        }
        return activeNodeLatencyText()
    }

    function natMappingHint(mapping: string): string {
        const m = (mapping || "").toLowerCase()
        if (!m) return window.backend.captureActive ? "正在探测 NAT 映射类型..." : "开启加速后自动探测 NAT"
        if (m.indexOf("endpoint-independent") >= 0 || m.indexOf("full cone") >= 0 || m.indexOf("open") >= 0)
            return "NAT1 全锥形 · P2P 联机/语音最佳"
        if (m.indexOf("address and port") >= 0 || m.indexOf("symmetric") >= 0)
            return "NAT3 对称型 · 部分 P2P 联机可能受限"
        if (m.indexOf("port-restricted") >= 0)
            return "NAT2 端口受限 · 常规联机可用"
        if (m.indexOf("address-dependent") >= 0 || m.indexOf("restricted") >= 0)
            return "NAT2 受限锥形 · 联机体验良好"
        return "NAT: " + mapping
    }

    function udpDegradationHint(): string {
        if (!window.backend.captureActive) return ""
        const probe = window.backend.udpProbe
        if (!probe) return ""
        const status = probe.status || ""
        const timeouts = probe.consecutiveTimeouts || 0
        if (status === "timeout" || status === "unavailable" || timeouts >= 2) {
            if (window.backend.selectedNodeMeta && window.backend.selectedNodeMeta.filterGroup === "quic") {
                return "UDP/QUIC 探测超时，运营商可能对 UDP QoS 限速；建议切换 UoT SS/2022 或 VLESS Reality 节点。"
            }
            return "UDP 探测未通畅响应，建议检查节点 UDP 转发或在节点页「一键选优」切换更低延迟节点。"
        }
        if ((probe.jitterMs !== undefined && probe.jitterMs >= 35) || (probe.completed > 0 && probe.missed >= 3)) {
            return "检测到 UDP 抖动或丢包偏高，建议使用「一键选优」切换更稳链路。"
        }
        return ""
    }

    function diagnosticsSummary(): var {
        const list = window.backend.diagnostics
        let okCount = 0
        for (let i = 0; i < list.length; i++) {
            if (list[i].ok) okCount++
        }
        return { total: list.length, okCount: okCount, warnCount: list.length - okCount }
    }

    function bytes(value: real): string {
        if (value < 1024) return value.toFixed(0) + " B"
        if (value < 1048576) return (value / 1024).toFixed(1) + " KB"
        if (value < 1073741824) return (value / 1048576).toFixed(1) + " MB"
        return (value / 1073741824).toFixed(2) + " GB"
    }

    function rateText(bps: real): string {
        if (bps < 1024) return bps.toFixed(0) + " B/s"
        if (bps < 1048576) return (bps / 1024).toFixed(1) + " KB/s"
        return (bps / 1048576).toFixed(2) + " MB/s"
    }

    function usageInfo(metadata: var): string {
        if (!metadata) return "本地分组"
        const usage = metadata.usage
        if (!usage) return "本地或未提供流量信息"
        let result = "已用 " + bytes(usage.upload + usage.download)
        result += usage.total > 0 ? " / " + bytes(usage.total) : " · 不限"
        if (usage.expire > 0 && usage.expire < 92233720368) {
            result += " · " + new Date(usage.expire * 1000).toLocaleDateString(Qt.locale(), "MM-dd") + "到期"
        }
        return result
    }

    function statusSummaryText(): string {
        if (window.backend.state === "idle" && window.backend.selectedNodeId.length > 0 && window.backend.detail === "导入节点，开始连接") {
            return "节点已就绪，点击「开始加速」即可接管流量"
        }
        return window.backend.detail
    }

    function activeNodeBottomSummary(): string {
        if (window.backend.selectedNodeId.length === 0) {
            return "尚未选择节点 · 请在上方列表点击选用"
        }
        let parts = ["当前节点：" + window.backend.profileName]
        const latText = activeNodeLatencyText()
        if (latText.length > 0) parts.push(latText)
        if (window.backend.selectedNodeMeta && window.backend.selectedNodeMeta.summary) {
            parts.push(window.backend.selectedNodeMeta.summary)
        }
        return parts.join(" · ")
    }

    function dismissToast() {
        toastTimer.stop()
        toastBanner.suppressed = true
        toastBanner.shown = false
        toastBanner.opacity = 0.0
    }

    function triggerBoostForSelected() {
        if (window.backend.captureActive) {
            window.backend.stop()
        } else {
            if (window.backend.selectedGameId.length > 0) {
                window.backend.startGame()
            } else {
                window.backend.start()
            }
            window.page = 2
        }
    }

    // ================= Reusable Desktop Controls =================
    component ThinScrollBar: ScrollBar {
        id: sb
        policy: ScrollBar.AsNeeded
        visible: sb.policy === ScrollBar.AlwaysOn || sb.size < 1.0
        implicitWidth: 6
        implicitHeight: 6
        contentItem: Rectangle {
            implicitWidth: 6
            implicitHeight: 6
            radius: 3
            opacity: sb.pressed || sb.hovered || sb.active ? 1.0 : 0.45
            Behavior on opacity { NumberAnimation { duration: 150 } }
            color: sb.pressed ? window.muted : sb.hovered ? Qt.alpha(window.muted, 0.75) : Qt.alpha(window.muted, 0.4)
        }
        background: Item {}
    }

    component AppToolTip: ToolTip {
        id: tip
        delay: 320
        timeout: 4500
        contentItem: Text {
            text: tip.text
            textFormat: Text.PlainText
            font.pixelSize: 12
            color: window.ink
            wrapMode: Text.WordWrap
        }
        background: Rectangle {
            radius: 6
            color: window.surface2
            border.color: window.lineStrong
        }
    }

    component AppMenuItem: MenuItem {
        id: mItem
        implicitHeight: 34
        leftPadding: 12
        rightPadding: 12
        contentItem: Text {
            text: mItem.text
            textFormat: Text.PlainText
            font.pixelSize: 12
            font.weight: mItem.highlighted ? Font.DemiBold : Font.Normal
            color: !mItem.enabled ? window.muted : mItem.highlighted ? (window.dark ? "#FFFFFF" : window.brandBlue) : window.ink
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: mItem.highlighted && mItem.enabled ? Qt.alpha(window.brandBlue, window.dark ? 0.22 : 0.12) : "transparent"
        }
    }

    component AppMenu: Menu {
        padding: 6
        background: Rectangle {
            implicitWidth: 184
            radius: 10
            color: window.surface
            border.color: window.lineStrong
        }
    }

    component AppDialog: Dialog {
        id: dlg
        property string acceptText: "确定"
        property string rejectText: "取消"
        property bool showReject: true
        property bool acceptEnabled: true
        property bool destructive: false
        property bool autoAccept: true
        signal acceptAttempt()

        modal: true
        anchors.centerIn: Overlay.overlay
        padding: 20
        topPadding: 14
        bottomPadding: 14

        Overlay.modal: Rectangle {
            color: Qt.alpha("#000000", window.dark ? 0.65 : 0.42)
        }

        background: Rectangle {
            radius: 12
            color: window.surface
            border.color: window.lineStrong
            border.width: 1
        }

        header: Item {
            implicitHeight: 52
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 14
                spacing: 10
                Text {
                    text: dlg.title
                    textFormat: Text.PlainText
                    font.pixelSize: 16
                    font.weight: Font.Bold
                    color: window.ink
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                ToolButton {
                    id: dlgCloseBtn
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                    padding: 0
                    onClicked: dlg.reject()
                    background: Rectangle {
                        radius: 6
                        color: dlgCloseBtn.hovered ? window.surface2 : "transparent"
                    }
                    contentItem: Text {
                        text: "×"
                        textFormat: Text.PlainText
                        font.pixelSize: 16
                        color: window.muted
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: window.line
            }
        }

        footer: Item {
            implicitHeight: 62
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: window.line
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                spacing: 10
                Item { Layout.fillWidth: true }
                SecondaryButton {
                    visible: dlg.showReject
                    text: dlg.rejectText
                    implicitHeight: 34
                    leftPadding: 16
                    rightPadding: 16
                    onClicked: dlg.reject()
                }
                Button {
                    id: dlgAcceptBtn
                    enabled: dlg.acceptEnabled
                    implicitHeight: 34
                    leftPadding: 18
                    rightPadding: 18
                    text: dlg.acceptText
                    onClicked: {
                        if (dlg.autoAccept) dlg.accept()
                        else dlg.acceptAttempt()
                    }
                    contentItem: Text {
                        text: dlgAcceptBtn.text
                        textFormat: Text.PlainText
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        color: dlgAcceptBtn.enabled ? "#FFFFFF" : Qt.alpha("#FFFFFF", 0.45)
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: 6
                        readonly property color baseCol: dlg.destructive ? window.danger : window.brandBlue
                        color: !dlgAcceptBtn.enabled ? window.lineStrong
                            : dlgAcceptBtn.down ? Qt.darker(baseCol, 1.15)
                            : dlgAcceptBtn.hovered ? (dlg.destructive ? Qt.lighter(window.danger, 1.1) : window.speedCyan)
                            : baseCol
                    }
                }
            }
        }
    }

    component PrimaryButton: Button {
        id: pBtn
        implicitHeight: 38
        leftPadding: 20
        rightPadding: 20
        scale: pBtn.down && pBtn.enabled ? 0.97 : 1.0
        Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutCubic } }
        contentItem: Text {
            text: pBtn.text
            textFormat: Text.PlainText
            color: pBtn.enabled ? "#FFFFFF" : Qt.alpha("#FFFFFF", 0.45)
            font.pixelSize: 13
            font.weight: Font.Bold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: !pBtn.enabled ? window.lineStrong
                : pBtn.down ? Qt.darker(window.brandBlue, 1.15)
                : pBtn.hovered ? window.speedCyan : window.brandBlue
            Behavior on color { ColorAnimation { duration: 120 } }
        }
    }

    component SecondaryButton: Button {
        id: sBtn
        implicitHeight: 34
        leftPadding: 12
        rightPadding: 12
        scale: sBtn.down && sBtn.enabled ? 0.98 : 1.0
        Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutCubic } }
        contentItem: Text {
            text: sBtn.text
            textFormat: Text.PlainText
            color: sBtn.highlighted ? (window.dark ? "#FFFFFF" : window.brandBlue)
                : sBtn.enabled ? window.ink : window.muted
            font.pixelSize: 12
            font.weight: sBtn.highlighted ? Font.DemiBold : Font.Medium
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: sBtn.highlighted ? Qt.alpha(window.brandBlue, window.dark ? 0.25 : 0.13)
                : sBtn.hovered && sBtn.enabled ? window.surface2 : window.surface
            border.color: sBtn.highlighted ? window.brandBlue
                : sBtn.hovered && sBtn.enabled ? window.lineStrong : Qt.alpha(window.line, 0.85)
            Behavior on color { ColorAnimation { duration: 120 } }
        }
    }

    component SegmentedNavTab: Button {
        id: segTab
        property bool active: false
        implicitHeight: 32
        leftPadding: 15
        rightPadding: 15
        hoverEnabled: true
        scale: segTab.down ? 0.97 : 1.0
        Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
        contentItem: RowLayout {
            spacing: 6
            Rectangle {
                visible: segTab.active
                Layout.preferredWidth: 6
                Layout.preferredHeight: 6
                radius: 3
                color: window.dark ? window.speedCyan : window.brandBlue
            }
            Text {
                text: segTab.text
                textFormat: Text.PlainText
                font.pixelSize: 13
                font.weight: segTab.active ? Font.Bold : Font.Medium
                color: segTab.active ? (window.dark ? "#FFFFFF" : window.brandBlue)
                    : segTab.hovered ? window.ink : window.muted
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: Text.AlignHCenter
                Behavior on color { ColorAnimation { duration: 120 } }
            }
        }
        background: Rectangle {
            radius: 8
            color: segTab.active ? (window.dark ? "#262B36" : "#FFFFFF")
                : segTab.hovered ? Qt.alpha(window.ink, window.dark ? 0.07 : 0.05) : "transparent"
            border.color: segTab.active ? (window.dark ? Qt.alpha(window.brandBlue, 0.45) : Qt.alpha(window.brandBlue, 0.35)) : "transparent"
            border.width: 1
            Behavior on color { ColorAnimation { duration: 140 } }
        }
    }

    component SubNavTab: Button {
        id: subTab
        property bool active: false
        implicitHeight: 32
        leftPadding: 14
        rightPadding: 14
        hoverEnabled: true
        contentItem: Text {
            text: subTab.text
            textFormat: Text.PlainText
            font.pixelSize: 13
            font.weight: subTab.active ? Font.DemiBold : Font.Medium
            color: subTab.active ? (window.dark ? "#FFFFFF" : window.brandBlue)
                : subTab.hovered ? window.ink : window.muted
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
        }
        background: Rectangle {
            radius: 7
            color: subTab.active ? Qt.alpha(window.brandBlue, window.dark ? 0.22 : 0.12)
                : subTab.hovered ? window.surface2 : "transparent"
            border.color: subTab.active ? Qt.alpha(window.brandBlue, 0.5) : "transparent"
        }
    }

    component AppField: TextField {
        id: field
        implicitHeight: 36
        selectByMouse: true
        leftPadding: 12
        rightPadding: 12
        font.pixelSize: 13
        color: window.ink
        placeholderTextColor: window.muted
        background: Rectangle {
            radius: 6
            color: field.activeFocus ? window.surface : window.surface2
            border.color: field.activeFocus ? window.brandBlue : field.hovered ? window.lineStrong : window.line
        }
    }

    component AppSwitch: Switch {
        id: sw
        indicator: Rectangle {
            implicitWidth: 40
            implicitHeight: 22
            x: sw.leftPadding
            y: parent.height / 2 - height / 2
            radius: 11
            color: sw.checked ? window.brandBlue : window.surface2
            border.color: sw.checked ? window.brandBlue : window.lineStrong
            Behavior on color { ColorAnimation { duration: 140 } }
            Rectangle {
                x: sw.checked ? parent.width - width - 3 : 3
                anchors.verticalCenter: parent.verticalCenter
                width: 16
                height: 16
                radius: 8
                color: sw.checked ? "#FFFFFF" : window.muted
                Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
            }
        }
        contentItem: Text {
            text: sw.text
            textFormat: Text.PlainText
            font.pixelSize: 13
            color: sw.enabled ? window.ink : window.muted
            verticalAlignment: Text.AlignVCenter
            leftPadding: sw.indicator.width + sw.spacing
        }
    }

    component Panel: Rectangle {
        id: pnl
        default property alias body: pnlLayout.data
        implicitHeight: pnlLayout.implicitHeight + 32
        implicitWidth: pnlLayout.implicitWidth + 32
        radius: 10
        color: window.surface
        border.color: window.line
        ColumnLayout {
            id: pnlLayout
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12
        }
    }

    component SectionTitle: Text {
        textFormat: Text.PlainText
        font.pixelSize: 17
        font.weight: Font.DemiBold
        color: window.ink
    }

    component SmallText: Text {
        textFormat: Text.PlainText
        color: window.muted
        font.pixelSize: 12
    }

    // ================= Atmospheric Horizon Glow Backdrop =================
    Canvas {
        anchors.fill: parent
        readonly property bool isDark: window.dark
        onIsDarkChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (!isDark || width <= 0 || height <= 0) return
            const rad = ctx.createRadialGradient(width * 0.52, height * 1.18, 20, width * 0.52, height * 1.18, height * 0.85)
            rad.addColorStop(0.0, "#33144B8A")
            rad.addColorStop(0.55, "#160D2A4D")
            rad.addColorStop(1.0, "transparent")
            ctx.fillStyle = rad
            ctx.fillRect(0, 0, width, height)
        }
    }

    // ================= Main Window Shell =================
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top Navigation Header
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 64
            color: window.dark ? Qt.alpha("#0F1117", 0.72) : Qt.alpha("#FFFFFF", 0.88)
            z: 20

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Qt.alpha(window.line, 0.75)
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                spacing: 14

                // Netch App Brand Mark
                RowLayout {
                    spacing: 10
                    Layout.alignment: Qt.AlignVCenter

                    Canvas {
                        Layout.preferredWidth: 34
                        Layout.preferredHeight: 34
                        readonly property bool isDark: window.dark
                        onIsDarkChanged: requestPaint()
                        onPaint: {
                            const ctx = getContext("2d")
                            ctx.reset()
                            const bg = ctx.createLinearGradient(2, 2, 32, 32)
                            bg.addColorStop(0.0, "#14223D")
                            bg.addColorStop(1.0, "#07090F")
                            ctx.beginPath()
                            ctx.roundedRect(1.5, 1.5, 31, 31, 8, 8)
                            ctx.fillStyle = bg
                            ctx.fill()
                            ctx.strokeStyle = "#48D4FF"
                            ctx.lineWidth = 1.1
                            ctx.stroke()

                            const arcGrad = ctx.createLinearGradient(5, 25, 29, 7)
                            arcGrad.addColorStop(0.0, "#0088DD")
                            arcGrad.addColorStop(1.0, "#6EE7FF")
                            ctx.beginPath()
                            ctx.arc(17, 17, 11, Math.PI * 0.72, Math.PI * 2.28, false)
                            ctx.strokeStyle = arcGrad
                            ctx.lineWidth = 2.0
                            ctx.lineCap = "round"
                            ctx.stroke()

                            ctx.beginPath()
                            ctx.moveTo(10.5, 12.0)
                            ctx.lineTo(16.2, 14.6)
                            ctx.lineTo(12.6, 17.8)
                            ctx.lineTo(9.6, 14.1)
                            ctx.closePath()
                            ctx.fillStyle = "#38CBFF"
                            ctx.fill()

                            ctx.beginPath()
                            ctx.moveTo(19.4, 7.5)
                            ctx.lineTo(12.0, 17.8)
                            ctx.lineTo(17.0, 17.8)
                            ctx.lineTo(14.8, 25.8)
                            ctx.lineTo(22.8, 15.2)
                            ctx.lineTo(17.8, 15.2)
                            ctx.closePath()
                            ctx.fillStyle = "#FFFFFF"
                            ctx.fill()
                        }
                    }

                    Text {
                        text: "Netch"
                        textFormat: Text.PlainText
                        font.pixelSize: 16
                        font.weight: Font.Bold
                        color: window.ink
                    }
                }

                // Segmented Pill Navigation Tabs
                Rectangle {
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: navTabRow.implicitWidth + 8
                    implicitHeight: 40
                    radius: 11
                    color: window.dark ? "#13161D" : "#EFF1F4"
                    border.color: window.line

                    Row {
                        id: navTabRow
                        anchors.centerIn: parent
                        spacing: 3

                        Repeater {
                            model: [
                                { title: "首页", target: 0 },
                                { title: "节点", target: 1 },
                                { title: "加速", target: 2 },
                                { title: "游戏库", target: 3 },
                                { title: "设置", target: 4 }
                            ]
                            delegate: SegmentedNavTab {
                                id: navTab
                                required property var modelData
                                text: navTab.modelData.title
                                active: window.page === navTab.modelData.target
                                onClicked: window.page = navTab.modelData.target
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                // Right Cluster: Contextual Search + Node/Session Pill + Theme Toggle
                Rectangle {
                    visible: window.page !== 4
                    Layout.preferredWidth: window.width < 1080 ? 176 : 210
                    Layout.preferredHeight: 36
                    Layout.alignment: Qt.AlignVCenter
                    radius: 18
                    color: window.surface
                    border.color: topSearchInput.activeFocus ? window.brandBlue : window.line

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 10
                        spacing: 8

                        AppIcon { name: "search"; size: 14; color: window.muted }

                        TextInput {
                            id: topSearchInput
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            color: window.ink
                            font.pixelSize: 13
                            verticalAlignment: TextInput.AlignVCenter
                            selectByMouse: true
                            clip: true
                            Text {
                                anchors.fill: parent
                                verticalAlignment: Text.AlignVCenter
                                text: window.page === 1 ? "搜索节点 / 地区"
                                    : window.page === 2 ? "筛选运行日志"
                                    : "搜索游戏"
                                textFormat: Text.PlainText
                                font.pixelSize: 12
                                color: window.muted
                                elide: Text.ElideRight
                                visible: !topSearchInput.text && !topSearchInput.activeFocus
                            }
                        }

                        ToolButton {
                            visible: topSearchInput.text.length > 0
                            Layout.preferredWidth: 18
                            Layout.preferredHeight: 18
                            padding: 0
                            onClicked: topSearchInput.clear()
                            background: Item {}
                            contentItem: Text {
                                text: "×"
                                textFormat: Text.PlainText
                                font.pixelSize: 14
                                color: window.muted
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }

                // Compact Node / Session Status Pill
                Button {
                    id: topStatusChip
                    Layout.preferredHeight: 36
                    Layout.maximumWidth: 190
                    Layout.alignment: Qt.AlignVCenter
                    leftPadding: 13
                    rightPadding: 13
                    onClicked: window.page = window.backend.captureActive || window.backend.state === "failed" ? 2 : 1
                    AppToolTip {
                        visible: topStatusChip.hovered
                        text: window.backend.captureActive ? "点击查看实时加速监测" : "点击管理或切换代理节点"
                    }
                    background: Rectangle {
                        radius: 18
                        color: window.backend.captureActive ? Qt.alpha(window.good, 0.16)
                            : window.backend.state === "failed" ? Qt.alpha(window.danger, 0.16)
                            : topStatusChip.hovered ? window.surface2 : window.surface
                        border.color: window.backend.captureActive ? Qt.alpha(window.good, 0.45)
                            : window.backend.state === "failed" ? Qt.alpha(window.danger, 0.5)
                            : window.line
                    }
                    contentItem: RowLayout {
                        spacing: 8
                        Rectangle {
                            Layout.preferredWidth: 8
                            Layout.preferredHeight: 8
                            radius: 4
                            color: window.backend.captureActive ? window.good
                                : window.backend.state === "failed" ? window.danger
                                : window.backend.busy ? window.speedCyan
                                : window.backend.selectedNodeId.length > 0 ? window.brandBlue : window.muted
                        }
                        Text {
                            text: window.backend.captureActive
                                ? ("加速中 " + window.elapsedClock())
                                : window.backend.state === "failed" ? "加速异常"
                                : window.backend.busy ? "启动中..."
                                : window.backend.selectedNodeId.length > 0 ? window.backend.profileName : "未选择节点"
                            textFormat: Text.PlainText
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            color: window.backend.captureActive ? window.good
                                : window.backend.state === "failed" ? window.danger
                                : window.ink
                            Layout.maximumWidth: 146
                            elide: Text.ElideRight
                        }
                    }
                }

                // Theme Switch Button (synced to backend.darkMode)
                Button {
                    id: themeToggleBtn
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 36
                    Layout.alignment: Qt.AlignVCenter
                    padding: 0
                    onClicked: window.setThemeDark(!window.dark)
                    AppToolTip {
                        visible: themeToggleBtn.hovered
                        text: window.dark ? "切换浅色外观" : "切换深色外观"
                    }
                    background: Rectangle {
                        radius: 18
                        color: themeToggleBtn.hovered ? window.surface2 : window.surface
                        border.color: window.line
                    }
                    contentItem: Text {
                        text: window.dark ? "☼" : "☾"
                        textFormat: Text.PlainText
                        font.pixelSize: 15
                        color: window.ink
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }

        // ================= Stage Content =================
        Item {
            id: pageStage
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            transform: Translate { id: pageStageTransform; y: 0 }

            // ================= PAGE 0: 首页工作台 =================
            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 28
                anchors.rightMargin: 28
                anchors.topMargin: 14
                anchors.bottomMargin: 24
                spacing: 20
                visible: window.page === 0

                // Top horizontal game poster strip
                Flickable {
                    id: homePosterFlick
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 300
                    contentWidth: homePosterRow.implicitWidth + 8
                    contentHeight: height
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.horizontal: ThinScrollBar {}

                    Row {
                        id: homePosterRow
                        readonly property int posterCardHeight: Math.min(344, Math.max(296, homePosterFlick.height - 20))
                        readonly property int posterCardWidth: Math.round(posterCardHeight * 0.69)
                        readonly property int posterBoxHeight: posterCardHeight - 28
                        y: Math.max(4, Math.round((homePosterFlick.height - posterCardHeight) / 2))
                        spacing: 18
                        height: posterCardHeight

                        // Zero-games onboarding spotlight card
                        Rectangle {
                            visible: window.backend.games.length === 0 && topSearchInput.text.trim().length === 0
                            width: 320
                            height: homePosterRow.posterBoxHeight
                            radius: 8
                            clip: true
                            color: window.surface
                            border.color: scanHeroMouse.containsMouse ? window.brandBlue : Qt.alpha(window.brandBlue, 0.42)
                            border.width: 1

                            Canvas {
                                anchors.fill: parent
                                readonly property bool isDark: window.dark
                                onIsDarkChanged: requestPaint()
                                onWidthChanged: requestPaint()
                                onHeightChanged: requestPaint()
                                onPaint: {
                                    const ctx = getContext("2d")
                                    ctx.reset()
                                    if (width <= 0 || height <= 0) return
                                    const g = ctx.createLinearGradient(0, 0, width, height)
                                    g.addColorStop(0.0, isDark ? "#132338" : "#EAF6FD")
                                    g.addColorStop(0.6, isDark ? "#141923" : "#F4F9FD")
                                    g.addColorStop(1.0, isDark ? "#0F1117" : "#FFFFFF")
                                    ctx.fillStyle = g
                                    ctx.fillRect(0, 0, width, height)

                                    const rad = ctx.createRadialGradient(width * 0.85, height * 0.18, 6, width * 0.85, height * 0.18, width * 0.72)
                                    rad.addColorStop(0.0, Qt.alpha(window.brandBlue, isDark ? 0.30 : 0.18).toString())
                                    rad.addColorStop(1.0, "transparent")
                                    ctx.fillStyle = rad
                                    ctx.fillRect(0, 0, width, height)
                                }
                            }

                            MouseArea {
                                id: scanHeroMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: if (!window.backend.gameScanBusy) window.backend.scanGames()
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 22
                                spacing: 12

                                RowLayout {
                                    spacing: 10
                                    Rectangle {
                                        Layout.preferredWidth: 40
                                        Layout.preferredHeight: 40
                                        radius: 10
                                        color: Qt.alpha(window.brandBlue, 0.18)
                                        border.color: Qt.alpha(window.brandBlue, 0.45)
                                        AppIcon { anchors.centerIn: parent; name: "games"; size: 20; color: window.dark ? window.speedCyan : window.brandBlue }
                                    }
                                    Column {
                                        spacing: 2
                                        Text {
                                            text: "一键扫描本地游戏"
                                            textFormat: Text.PlainText
                                            font.pixelSize: 17
                                            font.weight: Font.Bold
                                            color: window.ink
                                        }
                                        SmallText { text: "自动导入并匹配加速专线" }
                                    }
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Repeater {
                                        model: ["Steam", "Epic", "战网", "EA", "育碧"]
                                        delegate: Rectangle {
                                            id: heroPlatChip
                                            required property string modelData
                                            width: heroPlatTxt.implicitWidth + 14
                                            height: 22
                                            radius: 11
                                            color: Qt.alpha(window.brandBlue, window.dark ? 0.16 : 0.10)
                                            border.color: Qt.alpha(window.brandBlue, 0.32)
                                            Text {
                                                id: heroPlatTxt
                                                anchors.centerIn: parent
                                                text: heroPlatChip.modelData
                                                textFormat: Text.PlainText
                                                font.pixelSize: 11
                                                color: window.dark ? window.speedCyan : window.brandBlue
                                            }
                                        }
                                    }
                                }

                                SmallText {
                                    Layout.fillWidth: true
                                    text: "点击自动扫描本机已安装的 Steam / Epic / 战网 等平台游戏，或使用右侧卡片手动添加 .exe。"
                                    wrapMode: Text.WordWrap
                                    lineHeight: 1.35
                                }

                                Item { Layout.fillHeight: true }

                                PrimaryButton {
                                    Layout.fillWidth: true
                                    implicitHeight: 38
                                    text: window.backend.gameScanBusy ? "正在扫描本地游戏..." : "扫描 Steam / Epic / 战网"
                                    enabled: !window.backend.gameScanBusy
                                    onClicked: window.backend.scanGames()
                                }
                            }
                        }

                        // Empty search state card
                        Rectangle {
                            visible: window.filteredGames().length === 0 && topSearchInput.text.trim().length > 0
                            width: 280
                            height: homePosterRow.posterBoxHeight
                            radius: 8
                            color: window.surface
                            border.color: window.line

                            Column {
                                anchors.centerIn: parent
                                width: parent.width - 36
                                spacing: 10
                                Rectangle {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 46
                                    height: 46
                                    radius: 23
                                    color: window.surface2
                                    AppIcon { anchors.centerIn: parent; name: "search"; size: 20; color: window.muted }
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: parent.width
                                    text: "未找到匹配游戏"
                                    textFormat: Text.PlainText
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                    color: window.ink
                                    horizontalAlignment: Text.AlignHCenter
                                }
                                SmallText {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: parent.width
                                    text: "没有符合“" + topSearchInput.text.trim() + "”的游戏"
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignHCenter
                                }
                                SecondaryButton {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: "清除搜索"
                                    onClicked: topSearchInput.clear()
                                }
                            }
                        }

                        Repeater {
                            model: window.page === 0 ? window.filteredGames().slice(0, 14) : []
                            delegate: GameCard {
                                id: homePoster
                                required property var modelData
                                game: homePoster.modelData
                                width: homePosterRow.posterCardWidth
                                height: homePosterRow.posterCardHeight
                                compact: false
                                dark: window.dark
                                selected: homePoster.modelData.id === window.backend.selectedGameId
                                boosting: window.backend.captureActive && homePoster.modelData.id === window.backend.selectedGameId
                                latencyText: window.activeGameDisplayLatency()
                                canQuickStart: !window.backend.busy || homePoster.modelData.id === window.backend.selectedGameId
                                surface: window.surface
                                ink: window.ink
                                muted: window.muted
                                line: window.line
                                brandBlue: window.brandBlue
                                speedCyan: window.speedCyan
                                good: window.good
                                warn: window.warn
                                onChosen: window.backend.selectGame(homePoster.modelData.id)
                                onBoostRequested: {
                                    window.backend.selectGame(homePoster.modelData.id)
                                    if (window.backend.captureActive && homePoster.modelData.id === window.backend.selectedGameId) {
                                        window.page = 2
                                    } else {
                                        window.triggerBoostForSelected()
                                    }
                                }
                                onQuickStart: {
                                    window.backend.selectGame(homePoster.modelData.id)
                                    if (window.backend.captureActive && homePoster.modelData.id === window.backend.selectedGameId) {
                                        window.page = 2
                                    } else {
                                        window.triggerBoostForSelected()
                                    }
                                }
                                onLaunchRequested: {
                                    window.backend.selectGame(homePoster.modelData.id)
                                    window.backend.launchGame()
                                }
                                onEditRequested: {
                                    window.backend.selectGame(homePoster.modelData.id)
                                    gameSettingsDialog.open()
                                }
                                onConfigureRequested: {
                                    window.backend.selectGame(homePoster.modelData.id)
                                    gameSettingsDialog.open()
                                }
                                onRemoveRequested: {
                                    removeGameDialog.gameId = homePoster.modelData.id
                                    removeGameDialog.gameTitle = homePoster.modelData.name
                                    removeGameDialog.open()
                                }
                            }
                        }

                        // Add Game Card
                        Rectangle {
                            width: homePosterRow.posterCardWidth
                            height: homePosterRow.posterBoxHeight
                            radius: 8
                            color: addPosterMouse.containsMouse ? window.surface2 : window.surface
                            border.color: addPosterMouse.containsMouse ? window.brandBlue : (window.dark ? Qt.alpha(window.line, 0.8) : window.line)
                            Behavior on color { ColorAnimation { duration: 120 } }
                            Behavior on border.color { ColorAnimation { duration: 140 } }
                            MouseArea {
                                id: addPosterMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: gameFileDialog.open()
                            }
                            Column {
                                anchors.centerIn: parent
                                width: parent.width - 28
                                spacing: 10
                                Rectangle {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 54
                                    height: 54
                                    radius: 27
                                    color: Qt.alpha(window.brandBlue, 0.16)
                                    border.color: Qt.alpha(window.brandBlue, 0.35)
                                    AppIcon { anchors.centerIn: parent; name: "plus"; size: 22; color: window.dark ? window.speedCyan : window.brandBlue }
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: "添加游戏 (.exe)"
                                    textFormat: Text.PlainText
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    color: window.ink
                                }
                                SmallText {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.WordWrap
                                    text: "手动选择可执行文件"
                                }
                            }
                        }

                        // Balanced discovery companion card when only 1 game exists
                        Rectangle {
                            visible: window.filteredGames().length === 1 && topSearchInput.text.trim().length === 0
                            width: 256
                            height: homePosterRow.posterBoxHeight
                            radius: 8
                            color: window.surface
                            border.color: quickScanMouse.containsMouse ? window.brandBlue : (window.dark ? Qt.alpha(window.line, 0.8) : window.line)
                            Behavior on border.color { ColorAnimation { duration: 140 } }

                            MouseArea {
                                id: quickScanMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: if (!window.backend.gameScanBusy) window.backend.scanGames()
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 20
                                spacing: 10

                                Rectangle {
                                    Layout.preferredWidth: 44
                                    Layout.preferredHeight: 44
                                    radius: 12
                                    color: Qt.alpha(window.brandBlue, 0.14)
                                    AppIcon { anchors.centerIn: parent; name: "games"; size: 20; color: window.dark ? window.speedCyan : window.brandBlue }
                                }

                                Text {
                                    text: "发现更多平台游戏"
                                    textFormat: Text.PlainText
                                    font.pixelSize: 15
                                    font.weight: Font.Bold
                                    color: window.ink
                                }

                                SmallText {
                                    Layout.fillWidth: true
                                    text: "自动扫描 Steam、Epic、战网、EA 与育碧游戏库并匹配专线。"
                                    wrapMode: Text.WordWrap
                                    lineHeight: 1.35
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 5
                                    Repeater {
                                        model: ["Steam", "Epic", "战网", "EA", "育碧"]
                                        delegate: Rectangle {
                                            id: miniPlatTag
                                            required property string modelData
                                            width: miniPlatTxt.implicitWidth + 12
                                            height: 20
                                            radius: 10
                                            color: window.surface2
                                            border.color: window.line
                                            Text {
                                                id: miniPlatTxt
                                                anchors.centerIn: parent
                                                text: miniPlatTag.modelData
                                                textFormat: Text.PlainText
                                                font.pixelSize: 10
                                                color: window.muted
                                            }
                                        }
                                    }
                                }

                                Item { Layout.fillHeight: true }

                                SecondaryButton {
                                    Layout.fillWidth: true
                                    text: window.backend.gameScanBusy ? "扫描中..." : "一键扫描本地游戏"
                                    enabled: !window.backend.gameScanBusy
                                    onClicked: window.backend.scanGames()
                                }
                            }
                        }
                    }
                }

                // Bottom row: Wide status card left + 2 stacked action tiles right
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 168
                    spacing: 20

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 400
                        Layout.preferredWidth: 700
                        Layout.fillHeight: true
                        radius: 10
                        color: window.surface
                        border.color: window.dark ? Qt.alpha(window.line, 0.65) : window.line

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 20
                            spacing: 12

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 4
                                    Text {
                                        text: window.backend.selectedGame.name || "未指定游戏 · 全平台通用加速"
                                        textFormat: Text.PlainText
                                        font.pixelSize: 20
                                        font.weight: Font.Bold
                                        color: window.ink
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    SmallText {
                                        text: "当前线路：" + window.backend.profileName
                                            + (window.activeNodeLatencyText() ? " · " + window.activeNodeLatencyText() : "")
                                            + " · " + window.currentModeLabel()
                                        Layout.fillWidth: true
                                        elide: Text.ElideRight
                                    }
                                }

                                SecondaryButton {
                                    text: "编辑游戏"
                                    visible: window.backend.selectedGameId.length > 0
                                    onClicked: gameSettingsDialog.open()
                                }
                                SecondaryButton {
                                    text: window.backend.gameScanBusy ? "扫描中..." : "扫描游戏"
                                    enabled: !window.backend.gameScanBusy
                                    onClicked: window.backend.scanGames()
                                }
                                SecondaryButton {
                                    text: window.backend.latencyBusy ? "选优中..." : "智能选优"
                                    enabled: window.backend.nodeCount > 0 && !window.backend.busy
                                    onClicked: window.backend.selectBestNode()
                                }
                            }

                            Item { Layout.fillHeight: true }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 14

                                AppSwitch {
                                    text: "同时加速游戏平台"
                                    checked: window.backend.acceleratePlatforms
                                    enabled: !window.backend.busy
                                    onToggled: window.backend.acceleratePlatforms = checked
                                }

                                SmallText {
                                    text: window.statusSummaryText()
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }

                                PrimaryButton {
                                    implicitWidth: 164
                                    implicitHeight: 42
                                    enabled: !window.backend.busy || window.backend.captureActive
                                    text: window.backend.captureActive ? "查看加速控制台" : window.backend.busy ? "准备中..." : "开始加速"
                                    onClicked: {
                                        if (window.backend.captureActive) {
                                            window.page = 2
                                        } else {
                                            window.triggerBoostForSelected()
                                        }
                                    }
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.preferredWidth: 276
                        Layout.minimumWidth: 276
                        Layout.maximumWidth: 276
                        Layout.fillWidth: false
                        Layout.fillHeight: true
                        spacing: 14

                        Button {
                            id: homeNodesTile
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            onClicked: window.page = 1
                            background: Rectangle {
                                radius: 10
                                color: homeNodesTile.hovered ? window.surface2 : window.surface
                                border.color: homeNodesTile.hovered ? Qt.alpha(window.brandBlue, 0.5) : (window.dark ? Qt.alpha(window.line, 0.65) : window.line)
                                Behavior on color { ColorAnimation { duration: 120 } }
                            }
                            contentItem: RowLayout {
                                spacing: 12
                                Item { Layout.preferredWidth: 4 }
                                Rectangle {
                                    Layout.preferredWidth: 38
                                    Layout.preferredHeight: 38
                                    radius: 10
                                    color: Qt.alpha(window.brandBlue, window.dark ? 0.16 : 0.10)
                                    AppIcon { anchors.centerIn: parent; name: "nodes"; size: 19; color: window.dark ? window.speedCyan : window.brandBlue }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: "节点与订阅管理"
                                        textFormat: Text.PlainText
                                        font.pixelSize: 15
                                        font.weight: Font.Bold
                                        color: window.ink
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    SmallText {
                                        text: window.backend.nodeCount + " 条线路可用"
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                                AppIcon { name: "chevronRight"; size: 16; color: window.muted }
                                Item { Layout.preferredWidth: 4 }
                            }
                        }

                        Button {
                            id: homeMonitorTile
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            onClicked: window.page = 2
                            background: Rectangle {
                                radius: 10
                                color: homeMonitorTile.hovered ? window.surface2 : window.surface
                                border.color: homeMonitorTile.hovered ? Qt.alpha(window.brandBlue, 0.5) : (window.dark ? Qt.alpha(window.line, 0.65) : window.line)
                                Behavior on color { ColorAnimation { duration: 120 } }
                            }
                            contentItem: RowLayout {
                                spacing: 12
                                Item { Layout.preferredWidth: 4 }
                                Rectangle {
                                    Layout.preferredWidth: 38
                                    Layout.preferredHeight: 38
                                    radius: 10
                                    color: window.backend.captureActive ? Qt.alpha(window.good, 0.16) : Qt.alpha(window.brandBlue, window.dark ? 0.16 : 0.10)
                                    AppIcon { anchors.centerIn: parent; name: "activity"; size: 19; color: window.backend.captureActive ? window.good : (window.dark ? window.speedCyan : window.brandBlue) }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: "连接监测与日志"
                                        textFormat: Text.PlainText
                                        font.pixelSize: 15
                                        font.weight: Font.Bold
                                        color: window.ink
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    SmallText {
                                        text: window.backend.captureActive ? "正在加速中" : "STUN 与实时吞吐"
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                                AppIcon { name: "chevronRight"; size: 16; color: window.muted }
                                Item { Layout.preferredWidth: 4 }
                            }
                        }
                    }
                }
            }

            // ================= PAGE 1: 左右分栏节点选服 =================
            RowLayout {
                anchors.fill: parent
                spacing: 0
                visible: window.page === 1

                // LEFT SIDEBAR: Group / Subscription List + Protocol Filter + Actions
                Rectangle {
                    Layout.preferredWidth: 252
                    Layout.fillHeight: true
                    color: window.dark ? "#0E1015" : "#FAFBFD"

                    Rectangle {
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.right: parent.right
                        width: 1
                        color: window.line
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            SmallText {
                                text: "节点分组"
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                            Item { Layout.fillWidth: true }
                            SmallText {
                                text: (window.backend.subscriptions.length + 1) + " 个视图"
                                font.pixelSize: 11
                            }
                        }

                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            contentWidth: availableWidth
                            clip: true
                            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                            ScrollBar.vertical: ThinScrollBar {}

                            ColumnLayout {
                                width: parent.width
                                spacing: 6

                                // "全部节点" item
                                Rectangle {
                                    id: allGroupBtn
                                    readonly property bool selected: window.nodeGroup === ""
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 46
                                    radius: 6
                                    color: selected
                                        ? (window.dark ? "#252830" : Qt.alpha(window.brandBlue, 0.12))
                                        : (allGrpMouse.containsMouse ? (window.dark ? "#171A21" : window.surface2) : "transparent")
                                    clip: true

                                    MouseArea {
                                        id: allGrpMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: window.nodeGroup = ""
                                    }

                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.left: parent.left
                                        anchors.leftMargin: 16
                                        text: "全部节点 (" + window.backend.nodeCount + ")"
                                        textFormat: Text.PlainText
                                        font.pixelSize: 15
                                        font.weight: allGroupBtn.selected ? Font.Bold : Font.Medium
                                        color: allGroupBtn.selected ? (window.dark ? "#FFFFFF" : window.brandBlue) : window.muted
                                    }

                                    Canvas {
                                        visible: allGroupBtn.selected
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        width: 22
                                        height: 22
                                        readonly property bool isDark: window.dark
                                        readonly property color accentCol: window.brandBlue
                                        onIsDarkChanged: requestPaint()
                                        onPaint: {
                                            const ctx = getContext("2d")
                                            ctx.reset()
                                            ctx.beginPath()
                                            ctx.moveTo(width, 0)
                                            ctx.lineTo(width, height)
                                            ctx.lineTo(0, height)
                                            ctx.closePath()
                                            ctx.fillStyle = isDark ? "#FFFFFF" : accentCol.toString()
                                            ctx.fill()
                                            ctx.strokeStyle = isDark ? "#181818" : "#FFFFFF"
                                            ctx.lineWidth = 1.6
                                            ctx.lineCap = "round"
                                            ctx.beginPath()
                                            ctx.moveTo(11, 15)
                                            ctx.lineTo(14, 18)
                                            ctx.lineTo(19, 11)
                                            ctx.stroke()
                                        }
                                    }
                                }

                                // Subscription groups
                                Repeater {
                                    model: window.page === 1 ? window.backend.subscriptions : []
                                    delegate: Rectangle {
                                        id: subBtn
                                        required property var modelData
                                        readonly property bool selected: window.nodeGroup === subBtn.modelData.id
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 46
                                        radius: 6
                                        color: selected
                                            ? (window.dark ? "#252830" : Qt.alpha(window.brandBlue, 0.12))
                                            : (subMouse.containsMouse ? (window.dark ? "#171A21" : window.surface2) : "transparent")
                                        clip: true

                                        MouseArea {
                                            id: subMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: window.nodeGroup = subBtn.modelData.id
                                        }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 16
                                            anchors.rightMargin: 18
                                            spacing: 4
                                            Text {
                                                text: subBtn.modelData.name + " (" + subBtn.modelData.count + ")"
                                                textFormat: Text.PlainText
                                                font.pixelSize: 14
                                                font.weight: subBtn.selected ? Font.Bold : Font.Medium
                                                color: subBtn.selected ? (window.dark ? "#FFFFFF" : window.brandBlue) : window.muted
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                            ToolButton {
                                                id: subRefreshBtn
                                                visible: Boolean(subBtn.modelData.remote) && (subMouse.containsMouse || subBtn.selected)
                                                Layout.preferredWidth: 22
                                                Layout.preferredHeight: 22
                                                padding: 0
                                                enabled: window.canManageNodes
                                                onClicked: window.backend.updateSubscription(subBtn.modelData.id)
                                                AppToolTip {
                                                    visible: subRefreshBtn.hovered
                                                    text: "刷新订阅 (" + window.usageInfo(subBtn.modelData.metadata) + ")"
                                                }
                                                background: Item {}
                                                contentItem: AppIcon { anchors.centerIn: parent; name: "refresh"; size: 12; color: window.dark ? window.speedCyan : window.brandBlue }
                                            }
                                            ToolButton {
                                                id: subRemoveBtn
                                                visible: subMouse.containsMouse || subBtn.selected
                                                Layout.preferredWidth: 22
                                                Layout.preferredHeight: 22
                                                padding: 0
                                                enabled: window.canManageNodes
                                                onClicked: {
                                                    removeDialog.groupId = subBtn.modelData.id
                                                    removeDialog.groupName = subBtn.modelData.name
                                                    removeDialog.open()
                                                }
                                                AppToolTip {
                                                    visible: subRemoveBtn.hovered
                                                    text: "移除分组"
                                                }
                                                background: Item {}
                                                contentItem: AppIcon { anchors.centerIn: parent; name: "trash"; size: 12; color: window.danger }
                                            }
                                        }

                                        Canvas {
                                            visible: subBtn.selected
                                            anchors.right: parent.right
                                            anchors.bottom: parent.bottom
                                            width: 22
                                            height: 22
                                            readonly property bool isDark: window.dark
                                            readonly property color accentCol: window.brandBlue
                                            onIsDarkChanged: requestPaint()
                                            onPaint: {
                                                const ctx = getContext("2d")
                                                ctx.reset()
                                                ctx.beginPath()
                                                ctx.moveTo(width, 0)
                                                ctx.lineTo(width, height)
                                                ctx.lineTo(0, height)
                                                ctx.closePath()
                                                ctx.fillStyle = isDark ? "#FFFFFF" : accentCol.toString()
                                                ctx.fill()
                                                ctx.strokeStyle = isDark ? "#181818" : "#FFFFFF"
                                                ctx.lineWidth = 1.6
                                                ctx.lineCap = "round"
                                                ctx.beginPath()
                                                ctx.moveTo(11, 15)
                                                ctx.lineTo(14, 18)
                                                ctx.lineTo(19, 11)
                                                ctx.stroke()
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: window.line }

                        SmallText {
                            text: "按协议筛选"
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }

                        // Protocol filter mini strip matching backend filterGroup values
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            Repeater {
                                model: [
                                    { key: "", label: "全协议" },
                                    { key: "quic", label: "HY2 / TUIC" },
                                    { key: "vless", label: "VLESS" },
                                    { key: "trojan", label: "Trojan" },
                                    { key: "ss", label: "SS / 2022" },
                                    { key: "vmess", label: "VMess" }
                                ]
                                delegate: SecondaryButton {
                                    id: pfBtn
                                    required property var modelData
                                    implicitHeight: 28
                                    leftPadding: 9
                                    rightPadding: 9
                                    text: pfBtn.modelData.label
                                    highlighted: window.nodeProtocolFilter === pfBtn.modelData.key
                                    onClicked: window.nodeProtocolFilter = pfBtn.modelData.key
                                }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: window.line }

                        SmallText {
                            text: "节点管理"
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }

                        // Import & Subscribe buttons
                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 8
                            rowSpacing: 8
                            SecondaryButton {
                                Layout.fillWidth: true
                                text: "+ 订阅"
                                enabled: window.canManageNodes
                                onClicked: subscriptionDialog.open()
                            }
                            SecondaryButton {
                                Layout.fillWidth: true
                                text: "粘贴节点"
                                enabled: window.canManageNodes
                                onClicked: pasteNodeDialog.open()
                            }
                            SecondaryButton {
                                Layout.fillWidth: true
                                text: "导入文件"
                                enabled: window.canManageNodes
                                onClicked: profileDialog.open()
                            }
                            SecondaryButton {
                                Layout.fillWidth: true
                                text: "测速目标"
                                onClicked: {
                                    latencyTargetField.text = window.backend.latencyTarget
                                    latencySettingsDialog.open()
                                }
                            }
                        }
                    }
                }

                // RIGHT AREA: Region Bar + Borderless Node Rows + Sticky Bottom Action Bar
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 0

                    // Top quick action bar (elided status + sort + test + optimize)
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        color: "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 22
                            anchors.rightMargin: 22
                            spacing: 10

                            SmallText {
                                text: window.backend.subscriptionStatus || ("已加载 " + window.backend.nodeCount + " 个节点")
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }

                            SmallText {
                                id: latStatusText
                                text: window.backend.latencyStatus
                                Layout.maximumWidth: 210
                                elide: Text.ElideRight
                                MouseArea {
                                    id: latStatusHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.NoButton
                                    AppToolTip {
                                        visible: latStatusHover.containsMouse && latStatusText.truncated
                                        text: window.backend.latencyStatus
                                    }
                                }
                            }

                            SecondaryButton {
                                implicitHeight: 30
                                text: window.nodeSortMode === "latency" ? "按延迟排序 ↓"
                                    : window.nodeSortMode === "tier" ? "按游戏评分 ↓" : "默认排序"
                                highlighted: window.nodeSortMode !== "default"
                                onClicked: {
                                    window.nodeSortMode = window.nodeSortMode === "default" ? "latency"
                                        : window.nodeSortMode === "latency" ? "tier" : "default"
                                }
                            }
                            SecondaryButton {
                                implicitHeight: 30
                                text: window.backend.latencyBusy ? "停止测速" : "全员测速"
                                enabled: window.backend.latencyBusy || (!window.backend.busy && !window.backend.subscriptionBusy && window.filteredNodes().length > 0)
                                onClicked: {
                                    if (window.backend.latencyBusy) {
                                        window.backend.cancelLatencyTests()
                                    } else {
                                        const ids = window.filteredNodes().map(function(n) { return n.id })
                                        window.backend.testNodes(ids)
                                    }
                                }
                            }
                            SecondaryButton {
                                implicitHeight: 30
                                highlighted: true
                                text: "一键选优"
                                enabled: !window.backend.busy && !window.backend.subscriptionBusy && window.filteredNodes().length > 0
                                onClicked: {
                                    const ids = window.filteredNodes().map(function(n) { return n.id })
                                    window.backend.testAndOptimize(ids)
                                }
                            }
                        }
                    }

                    // Region Filter Strip + Favorites Chip + Visible Count (responsive Flow prevents clipping)
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: regionFilterLayout.implicitHeight + 16
                        color: "transparent"

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 1
                            color: Qt.alpha(window.line, 0.55)
                        }

                        RowLayout {
                            id: regionFilterLayout
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 22
                            anchors.rightMargin: 22
                            spacing: 12

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: [
                                        { code: "", label: "全部地区" },
                                        { code: "HK", label: "香港" },
                                        { code: "JP", label: "日本" },
                                        { code: "SG", label: "新加坡" },
                                        { code: "TW", label: "台湾" },
                                        { code: "KR", label: "韩国" },
                                        { code: "US", label: "美国" },
                                        { code: "OTHER", label: "其他" }
                                    ]
                                    delegate: SecondaryButton {
                                        id: regBtn
                                        required property var modelData
                                        implicitHeight: 28
                                        leftPadding: 10
                                        rightPadding: 10
                                        text: regBtn.modelData.label
                                        highlighted: window.nodeRegionFilter === regBtn.modelData.code
                                        onClicked: window.nodeRegionFilter = regBtn.modelData.code
                                    }
                                }
                            }

                            RowLayout {
                                Layout.alignment: Qt.AlignVCenter
                                spacing: 8

                                SecondaryButton {
                                    implicitHeight: 28
                                    leftPadding: 10
                                    rightPadding: 10
                                    text: (window.nodeFavoritesOnly ? "★ " : "☆ ") + "收藏 (" + window.backend.favoriteNodes.length + ")"
                                    highlighted: window.nodeFavoritesOnly
                                    onClicked: window.nodeFavoritesOnly = !window.nodeFavoritesOnly
                                }

                                Rectangle {
                                    implicitHeight: 28
                                    implicitWidth: nodeCountTxt.implicitWidth + 16
                                    radius: 6
                                    color: window.surface2
                                    border.color: Qt.alpha(window.line, 0.7)
                                    SmallText {
                                        id: nodeCountTxt
                                        anchors.centerIn: parent
                                        text: "显示 " + window.filteredNodes().length + " / " + window.backend.nodeCount + " 个节点"
                                    }
                                }
                            }
                        }
                    }

                    // Empty node state
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: window.filteredNodes().length === 0
                        Column {
                            anchors.centerIn: parent
                            spacing: 10
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: window.backend.nodeCount === 0 ? "暂无代理节点" : "当前筛选下无匹配节点"
                                textFormat: Text.PlainText
                                font.pixelSize: 16
                                font.weight: Font.DemiBold
                                color: window.ink
                            }
                            SmallText {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: window.backend.nodeCount === 0
                                    ? "请在左下角点击「+ 订阅」或「粘贴节点」导入机场线路。"
                                    : "尝试切换地区、协议、取消「收藏」筛选，或重置筛选条件。"
                            }
                            SecondaryButton {
                                visible: window.backend.nodeCount > 0
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "重置筛选"
                                onClicked: window.resetNodeFilters()
                            }
                        }
                    }

                    // Clean borderless server rows
                    ListView {
                        id: nodeTableList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: count > 0
                        clip: true
                        model: window.page === 1 ? window.filteredNodes() : []
                        ScrollBar.vertical: ThinScrollBar {}

                        delegate: Rectangle {
                            id: nodeRow
                            required property var modelData
                            required property int index
                            readonly property bool selected: nodeRow.modelData.id === window.backend.selectedNodeId
                            readonly property var lat: nodeRow.modelData.latency
                            readonly property var hist: nodeRow.modelData.latencyHistory || []
                            width: nodeTableList.width
                            height: 54
                            color: nodeRow.selected
                                ? Qt.alpha(window.brandBlue, window.dark ? 0.14 : 0.10)
                                : nodeRowMouse.containsMouse ? Qt.alpha(window.ink, 0.05) : "transparent"

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: Qt.alpha(window.line, 0.4)
                            }

                            MouseArea {
                                id: nodeRowMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !window.backend.busy && !nodeRow.modelData.connectionError
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: window.backend.selectNode(nodeRow.modelData.id)
                                onDoubleClicked: {
                                    window.backend.selectNode(nodeRow.modelData.id)
                                    window.triggerBoostForSelected()
                                }
                                AppToolTip {
                                    visible: nodeRowMouse.containsMouse
                                    text: nodeRow.modelData.name
                                        + (nodeRow.modelData.region ? " [" + nodeRow.modelData.region + "]" : "")
                                        + (nodeRow.modelData.summary ? "\n" + nodeRow.modelData.summary : "")
                                        + (nodeRow.lat && nodeRow.lat.detail ? "\n" + nodeRow.lat.detail : "")
                                        + "\n双击立即选用并加速"
                                }
                            }

                            Rectangle {
                                visible: nodeRow.selected
                                width: 3
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                color: window.brandBlue
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 16
                                anchors.rightMargin: 20
                                spacing: 10

                                // Favorite Star Toggle
                                ToolButton {
                                    id: favBtn
                                    Layout.preferredWidth: 26
                                    Layout.preferredHeight: 26
                                    padding: 0
                                    onClicked: window.backend.toggleFavoriteNode(nodeRow.modelData.id)
                                    AppToolTip {
                                        visible: favBtn.hovered
                                        text: nodeRow.modelData.favorite ? "取消收藏" : "收藏节点"
                                    }
                                    background: Rectangle {
                                        radius: 6
                                        color: favBtn.hovered ? window.surface2 : "transparent"
                                    }
                                    contentItem: Text {
                                        text: nodeRow.modelData.favorite ? "★" : "☆"
                                        textFormat: Text.PlainText
                                        font.pixelSize: 15
                                        color: nodeRow.modelData.favorite ? window.warn : window.muted
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }

                                // Server Rack Icon
                                AppIcon {
                                    name: "nodes"
                                    size: 16
                                    color: nodeRow.selected ? (window.dark ? "#FFFFFF" : window.brandBlue) : window.muted
                                }

                                // Node Name + Subtitle
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 130
                                    Layout.preferredWidth: 240
                                    spacing: 1
                                    Text {
                                        text: nodeRow.modelData.name
                                        textFormat: Text.PlainText
                                        font.pixelSize: 14
                                        font.weight: nodeRow.selected ? Font.Bold : Font.Medium
                                        color: nodeRow.modelData.connectionError ? window.muted
                                            : nodeRow.selected ? (window.dark ? "#FFFFFF" : window.brandBlue)
                                            : window.ink
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        text: nodeRow.modelData.connectionError
                                            ? ("不可用: " + nodeRow.modelData.connectionError)
                                            : ((nodeRow.modelData.region && nodeRow.modelData.region !== "其他" ? nodeRow.modelData.region + " · " : "")
                                                + nodeRow.modelData.group
                                                + (nodeRow.modelData.summary ? " · " + nodeRow.modelData.summary : ""))
                                        textFormat: Text.PlainText
                                        font.pixelSize: 11
                                        color: nodeRow.modelData.connectionError ? window.danger : window.muted
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }

                                // Protocol Badge
                                Rectangle {
                                    Layout.preferredWidth: pBadgeTxt.implicitWidth + 14
                                    Layout.minimumWidth: pBadgeTxt.implicitWidth + 14
                                    Layout.maximumWidth: pBadgeTxt.implicitWidth + 14
                                    Layout.preferredHeight: 22
                                    radius: 4
                                    color: Qt.alpha(window.protocolColor(nodeRow.modelData.protocol), 0.16)
                                    Text {
                                        id: pBadgeTxt
                                        anchors.centerIn: parent
                                        text: window.protocolBadgeText(nodeRow.modelData.protocol)
                                        textFormat: Text.PlainText
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        color: window.protocolColor(nodeRow.modelData.protocol)
                                    }
                                }

                                // Tier / UDP Badge
                                Rectangle {
                                    Layout.preferredWidth: 94
                                    Layout.minimumWidth: 94
                                    Layout.maximumWidth: 94
                                    Layout.preferredHeight: 22
                                    radius: 4
                                    color: nodeRow.modelData.udpReady && nodeRow.modelData.gameTier >= 3
                                        ? Qt.alpha(window.good, 0.14)
                                        : nodeRow.modelData.udpReady
                                            ? Qt.alpha(window.brandBlue, 0.12)
                                            : Qt.alpha(window.warn, 0.14)
                                    RowLayout {
                                        anchors.centerIn: parent
                                        spacing: 4
                                        AppIcon {
                                            name: "shield"
                                            size: 12
                                            color: nodeRow.modelData.udpReady && nodeRow.modelData.gameTier >= 3 ? window.good
                                                : nodeRow.modelData.udpReady ? window.speedCyan : window.warn
                                        }
                                        Text {
                                            text: nodeRow.modelData.udpReady
                                                ? (nodeRow.modelData.gameTier >= 3 ? "Tier S·UDP" : nodeRow.modelData.gameTier === 2 ? "Tier A·UDP" : "UDP就绪")
                                                : "仅TCP"
                                            textFormat: Text.PlainText
                                            font.pixelSize: 11
                                            font.weight: Font.Medium
                                            color: nodeRow.modelData.udpReady && nodeRow.modelData.gameTier >= 3 ? window.good
                                                : nodeRow.modelData.udpReady ? (window.dark ? "#D0D6E0" : window.ink) : window.warn
                                        }
                                    }
                                }

                                // 5-sample Mini Latency History Sparkline
                                Canvas {
                                    Layout.preferredWidth: 44
                                    Layout.preferredHeight: 18
                                    readonly property var samples: nodeRow.hist
                                    readonly property bool isDark: window.dark
                                    onSamplesChanged: requestPaint()
                                    onIsDarkChanged: requestPaint()
                                    onPaint: {
                                        const ctx = getContext("2d")
                                        ctx.reset()
                                        const list = samples || []
                                        const slice = list.length > 5 ? list.slice(list.length - 5) : list
                                        if (slice.length === 0) {
                                            ctx.strokeStyle = isDark ? "#2F3440" : "#D6DAE0"
                                            ctx.lineWidth = 1.2
                                            ctx.beginPath()
                                            ctx.moveTo(2, height - 4)
                                            ctx.lineTo(width - 2, height - 4)
                                            ctx.stroke()
                                            return
                                        }
                                        let minV = 99999, maxV = 1
                                        for (let i = 0; i < slice.length; i++) {
                                            const v = Number(slice[i]) || 0
                                            if (v > 0 && v < minV) minV = v
                                            if (v > maxV) maxV = v
                                        }
                                        if (minV > maxV) minV = 0
                                        const span = Math.max(20, maxV - minV)
                                        ctx.strokeStyle = window.speedCyan.toString()
                                        ctx.lineWidth = 1.6
                                        ctx.lineCap = "round"
                                        ctx.lineJoin = "round"
                                        ctx.beginPath()
                                        for (let i = 0; i < slice.length; i++) {
                                            const v = Math.max(1, Number(slice[i]) || 0)
                                            const x = slice.length === 1 ? width * 0.5 : 3 + (i / (slice.length - 1)) * (width - 6)
                                            const norm = Math.max(0, Math.min(1, (v - minV) / span))
                                            const y = (height - 3) - norm * (height - 6)
                                            if (i === 0) ctx.moveTo(x, y)
                                            else ctx.lineTo(x, y)
                                        }
                                        ctx.stroke()
                                        const lastV = Math.max(1, Number(slice[slice.length - 1]) || 0)
                                        const lastNorm = Math.max(0, Math.min(1, (lastV - minV) / span))
                                        ctx.fillStyle = window.brandBlue.toString()
                                        ctx.beginPath()
                                        ctx.arc(slice.length === 1 ? width * 0.5 : width - 3, (height - 3) - lastNorm * (height - 6), 2.1, 0, Math.PI * 2)
                                        ctx.fill()
                                    }
                                }

                                // 4-bar signal icon + Elided Latency + Test button
                                RowLayout {
                                    Layout.preferredWidth: 168
                                    Layout.minimumWidth: 168
                                    Layout.maximumWidth: 168
                                    Layout.fillWidth: false
                                    spacing: 8

                                    Canvas {
                                        Layout.preferredWidth: 18
                                        Layout.preferredHeight: 14
                                        readonly property real msVal: (nodeRow.lat && nodeRow.lat.ok) ? nodeRow.lat.latencyMs : -1
                                        readonly property bool isDark: window.dark
                                        onMsValChanged: requestPaint()
                                        onIsDarkChanged: requestPaint()
                                        onPaint: {
                                            const ctx = getContext("2d")
                                            ctx.reset()
                                            const bars = 4
                                            const lit = msVal < 0 ? 2 : msVal < 90 ? 4 : msVal < 180 ? 3 : msVal < 260 ? 2 : 1
                                            const col = msVal < 0 ? "#8A909B" : msVal < 140 ? (isDark ? "#FFFFFF" : "#2AC864") : msVal < 240 ? "#FFB027" : "#F85A54"
                                            const dimCol = isDark ? "#3A3F4B" : "#D1D5DB"
                                            for (let i = 0; i < bars; i++) {
                                                const bh = 4 + i * 3
                                                ctx.fillStyle = (i < lit) ? col : dimCol
                                                ctx.fillRect(i * 4.5, 14 - bh, 2.8, bh)
                                            }
                                        }
                                    }

                                    Text {
                                        id: rowLatLabel
                                        text: window.latencyLabel(nodeRow.lat)
                                        textFormat: Text.PlainText
                                        font.pixelSize: 13
                                        font.weight: Font.Medium
                                        color: window.latencyColor(nodeRow.lat)
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                        MouseArea {
                                            id: latTxtHover
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            acceptedButtons: Qt.NoButton
                                            AppToolTip {
                                                visible: latTxtHover.containsMouse && Boolean(nodeRow.lat && nodeRow.lat.detail)
                                                text: (nodeRow.lat && nodeRow.lat.detail) ? nodeRow.lat.detail : ""
                                            }
                                        }
                                    }

                                    SecondaryButton {
                                        implicitHeight: 26
                                        leftPadding: 9
                                        rightPadding: 9
                                        text: "测速"
                                        enabled: !window.backend.busy && !window.backend.latencyBusy && !nodeRow.modelData.connectionError
                                        onClicked: window.backend.testNode(nodeRow.modelData.id)
                                    }
                                }
                            }
                        }
                    }

                    // Sticky Bottom Bar
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 72
                        color: window.dark ? "#111318" : window.surface

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            height: 1
                            color: window.line
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 24
                            anchors.rightMargin: 24
                            spacing: 14

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 3
                                Text {
                                    text: window.backend.selectedGame.name || "全平台游戏加速"
                                    textFormat: Text.PlainText
                                    font.pixelSize: 17
                                    font.weight: Font.Bold
                                    color: window.ink
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Rectangle {
                                        Layout.preferredWidth: 7
                                        Layout.preferredHeight: 7
                                        radius: 4
                                        color: window.backend.captureActive ? window.good
                                            : window.backend.selectedNodeId.length > 0 ? window.brandBlue : window.muted
                                    }
                                    Text {
                                        text: window.activeNodeBottomSummary()
                                        textFormat: Text.PlainText
                                        font.pixelSize: 12
                                        color: window.muted
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                            }

                            SecondaryButton {
                                id: modeDropBtn
                                implicitHeight: 38
                                leftPadding: 14
                                rightPadding: 14
                                text: "模式：" + window.currentModeLabel() + " ▼"
                                enabled: !window.backend.busy
                                onClicked: modeMenu.popup(modeDropBtn, 0, -modeMenu.implicitHeight - 4)
                            }

                            PrimaryButton {
                                implicitWidth: 142
                                implicitHeight: 38
                                enabled: !window.backend.busy || window.backend.captureActive
                                text: window.backend.captureActive ? "停止加速" : "开始加速"
                                onClicked: window.triggerBoostForSelected()
                            }
                        }
                    }
                }
            }

            // ================= PAGE 2: 加速控制台 & 连接监测 =================
            ScrollView {
                id: page2Scroll
                anchors.fill: parent
                contentWidth: availableWidth
                clip: true
                visible: window.page === 2
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ScrollBar.vertical: ThinScrollBar {}

                ColumnLayout {
                    width: page2Scroll.availableWidth - 56
                    height: Math.max(page2Scroll.availableHeight - 28, implicitHeight)
                    x: 28
                    y: 14
                    spacing: 14

                    // Failure Alert Banner
                    Rectangle {
                        visible: window.backend.state === "failed" && !window.failureBannerDismissed
                        Layout.fillWidth: true
                        implicitHeight: failRow.implicitHeight + 20
                        radius: 10
                        color: Qt.alpha(window.danger, window.dark ? 0.16 : 0.10)
                        border.color: window.danger
                        border.width: 1

                        RowLayout {
                            id: failRow
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 12

                            Rectangle {
                                Layout.preferredWidth: 8
                                Layout.preferredHeight: 8
                                radius: 4
                                color: window.danger
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: "加速启动或运行异常"
                                    textFormat: Text.PlainText
                                    font.pixelSize: 13
                                    font.weight: Font.Bold
                                    color: window.danger
                                }
                                Text {
                                    text: window.backend.detail || "请检查节点连通性、sing-box 核心路径或环境权限。"
                                    textFormat: Text.PlainText
                                    font.pixelSize: 12
                                    color: window.ink
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }

                            SecondaryButton {
                                implicitHeight: 30
                                text: "选择节点"
                                onClicked: window.page = 1
                            }
                            SecondaryButton {
                                implicitHeight: 30
                                text: "环境自检"
                                onClicked: {
                                    window.page = 4
                                    window.settingsSubTab = 0
                                    window.backend.runDiagnostics()
                                }
                            }
                            ToolButton {
                                Layout.preferredWidth: 26
                                Layout.preferredHeight: 26
                                padding: 0
                                onClicked: window.failureBannerDismissed = true
                                background: Item {}
                                contentItem: Text {
                                    text: "×"
                                    textFormat: Text.PlainText
                                    font.pixelSize: 15
                                    color: window.muted
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }

                    // Compact Cockpit Hero Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: heroCol.implicitHeight + 36
                        radius: 12
                        color: window.surface
                        border.color: window.backend.captureActive ? window.brandBlue : window.line
                        clip: true

                        ColumnLayout {
                            id: heroCol
                            anchors.fill: parent
                            anchors.margins: 18
                            spacing: 12

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 14

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Text {
                                        text: window.backend.selectedGame.name || "全平台游戏加速"
                                        textFormat: Text.PlainText
                                        font.pixelSize: 28
                                        font.weight: Font.Black
                                        color: window.ink
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    RowLayout {
                                        spacing: 6
                                        SmallText { text: "同时加速:"; font.pixelSize: 12 }
                                        Repeater {
                                            model: ["Steam", "Epic", "EA", "Battle.net", "Ubisoft"]
                                            delegate: Rectangle {
                                                id: platPill
                                                required property string modelData
                                                height: 22
                                                width: platPillTxt.implicitWidth + 14
                                                radius: 11
                                                color: window.backend.acceleratePlatforms ? Qt.alpha(window.brandBlue, window.dark ? 0.25 : 0.13) : window.surface2
                                                border.color: window.backend.acceleratePlatforms ? window.brandBlue : window.line
                                                MouseArea {
                                                    anchors.fill: parent
                                                    enabled: !window.backend.busy
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: window.backend.acceleratePlatforms = !window.backend.acceleratePlatforms
                                                }
                                                Text {
                                                    id: platPillTxt
                                                    anchors.centerIn: parent
                                                    text: (window.backend.acceleratePlatforms ? "✓ " : "+ ") + platPill.modelData
                                                    textFormat: Text.PlainText
                                                    font.pixelSize: 11
                                                    font.weight: window.backend.acceleratePlatforms ? Font.DemiBold : Font.Normal
                                                    color: window.backend.acceleratePlatforms ? (window.dark ? "#FFFFFF" : window.brandBlue) : window.muted
                                                }
                                            }
                                        }
                                    }
                                }

                                RowLayout {
                                    spacing: 8
                                    Button {
                                        id: cockpitBoostBtn
                                        implicitWidth: 176
                                        implicitHeight: 40
                                        enabled: !window.backend.busy || window.backend.captureActive
                                        onClicked: window.triggerBoostForSelected()
                                        background: Rectangle {
                                            radius: 6
                                            color: window.backend.captureActive
                                                ? (cockpitBoostBtn.hovered ? window.danger : Qt.alpha(window.danger, 0.14))
                                                : (cockpitBoostBtn.hovered ? window.speedCyan : window.brandBlue)
                                            border.color: window.backend.captureActive ? window.danger : window.brandBlue
                                        }
                                        contentItem: Text {
                                            text: window.backend.captureActive
                                                ? (cockpitBoostBtn.hovered ? "停止加速" : "加速中: " + window.elapsedClock())
                                                : window.backend.busy ? "正在初始化..." : "开始加速"
                                            textFormat: Text.PlainText
                                            font.pixelSize: 14
                                            font.weight: Font.Bold
                                            color: (window.backend.captureActive && !cockpitBoostBtn.hovered && !window.dark) ? window.danger : "#FFFFFF"
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                    }

                                    SecondaryButton {
                                        implicitWidth: 116
                                        implicitHeight: 40
                                        text: window.backend.gameStarting ? "启动中..." : "启动游戏"
                                        enabled: Boolean(window.backend.selectedGame.available) && !window.backend.gameStarting
                                        onClicked: window.backend.launchGame()
                                    }

                                    Button {
                                        id: cockpitGameCfgBtn
                                        implicitWidth: 40
                                        implicitHeight: 40
                                        padding: 0
                                        onClicked: gameSettingsDialog.open()
                                        AppToolTip {
                                            visible: cockpitGameCfgBtn.hovered
                                            text: "游戏路径与分流规则"
                                        }
                                        background: Rectangle {
                                            radius: 6
                                            color: cockpitGameCfgBtn.hovered ? window.surface2 : window.surface
                                            border.color: cockpitGameCfgBtn.hovered ? window.lineStrong : window.line
                                        }
                                        contentItem: AppIcon { anchors.centerIn: parent; name: "sliders"; size: 16; color: window.ink }
                                    }
                                }
                            }

                            // Active Node + NAT Badge Row
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 46
                                radius: 8
                                color: window.surface2
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 14
                                    anchors.rightMargin: 14
                                    spacing: 10
                                    AppIcon { name: "nodes"; size: 16; color: window.dark ? window.speedCyan : window.brandBlue }
                                    Text {
                                        text: window.backend.profileName
                                            + (window.backend.selectedNodeMeta.summary ? " · " + window.backend.selectedNodeMeta.summary : "")
                                        textFormat: Text.PlainText
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                        color: window.ink
                                        Layout.fillWidth: true
                                        elide: Text.ElideRight
                                    }
                                    Rectangle {
                                        Layout.preferredHeight: 24
                                        Layout.preferredWidth: natBadgeTxt.implicitWidth + 14
                                        radius: 6
                                        color: window.backend.udpProbe && window.backend.udpProbe.status === "ok"
                                            ? Qt.alpha(window.good, 0.18) : Qt.alpha(window.warn, 0.15)
                                        Text {
                                            id: natBadgeTxt
                                            anchors.centerIn: parent
                                            text: window.natMappingHint((window.backend.udpProbe && window.backend.udpProbe.mapping) ? window.backend.udpProbe.mapping : "")
                                            textFormat: Text.PlainText
                                            font.pixelSize: 11
                                            color: (window.backend.udpProbe && window.backend.udpProbe.status === "ok") ? window.good : window.warn
                                        }
                                    }
                                    SecondaryButton {
                                        implicitHeight: 28
                                        text: window.backend.selectedNodeId.length > 0 ? "切换节点" : "选择节点"
                                        onClicked: window.page = 1
                                    }
                                }
                            }

                            // Live Throughput Chart & 4 Telemetry Metrics
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 88
                                radius: 8
                                color: window.surface2
                                clip: true

                                Canvas {
                                    anchors.fill: parent
                                    readonly property var ratesHistory: (window.backend.liveRates && window.backend.liveRates.history) ? window.backend.liveRates.history : []
                                    onRatesHistoryChanged: requestPaint()
                                    onWidthChanged: requestPaint()
                                    onPaint: {
                                        const ctx = getContext("2d")
                                        ctx.reset()
                                        if (width <= 0 || height <= 0) return
                                        const hist = ratesHistory
                                        const len = hist ? hist.length : 0
                                        if (len < 2) return
                                        let peak = 1024
                                        for (let i = 0; i < len; i++) {
                                            if (hist[i] > peak) peak = hist[i]
                                        }
                                        ctx.beginPath()
                                        ctx.moveTo(0, height)
                                        for (let i = 0; i < len; i++) {
                                            const x = (i / Math.max(1, len - 1)) * width
                                            const y = height - Math.max(4, (hist[i] / peak) * (height - 14))
                                            ctx.lineTo(x, y)
                                        }
                                        ctx.lineTo(width, height)
                                        ctx.closePath()
                                        const fillGrad = ctx.createLinearGradient(0, 0, width, 0)
                                        fillGrad.addColorStop(0.0, "transparent")
                                        fillGrad.addColorStop(0.35, Qt.alpha(window.brandBlue, 0.14).toString())
                                        fillGrad.addColorStop(1.0, Qt.alpha(window.speedCyan, 0.32).toString())
                                        ctx.fillStyle = fillGrad
                                        ctx.fill()

                                        ctx.beginPath()
                                        for (let i = 0; i < len; i++) {
                                            const x = (i / Math.max(1, len - 1)) * width
                                            const y = height - Math.max(4, (hist[i] / peak) * (height - 14))
                                            if (i === 0) ctx.moveTo(x, y)
                                            else ctx.lineTo(x, y)
                                        }
                                        const strokeGrad = ctx.createLinearGradient(0, 0, width, 0)
                                        strokeGrad.addColorStop(0.0, "transparent")
                                        strokeGrad.addColorStop(1.0, window.speedCyan.toString())
                                        ctx.strokeStyle = strokeGrad
                                        ctx.lineWidth = 2
                                        ctx.stroke()
                                    }
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 20
                                    anchors.rightMargin: 20
                                    spacing: 16

                                    // 1. Game RTT & Jitter
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        spacing: 2
                                        Text {
                                            text: (window.backend.udpProbe && window.backend.udpProbe.rttMs > 0)
                                                ? Math.round(window.backend.udpProbe.rttMs) + " ms"
                                                : (window.activeNodeLatencyText() || "--")
                                            textFormat: Text.PlainText
                                            font.pixelSize: 22
                                            font.weight: Font.Bold
                                            color: window.dark ? window.speedCyan : window.brandBlue
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                        SmallText {
                                            text: (window.backend.udpProbe && window.backend.udpProbe.jitterMs >= 0)
                                                ? ("游戏延迟 · 抖动 " + Math.round(window.backend.udpProbe.jitterMs) + " ms")
                                                : "游戏延迟 · 抖动 --"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 40; color: Qt.alpha(window.line, 0.9) }

                                    // 2. UDP Packet Loss
                                    ColumnLayout {
                                        id: udpLossCol
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        spacing: 2
                                        readonly property int comp: (window.backend.udpProbe && window.backend.udpProbe.completed) ? window.backend.udpProbe.completed : 0
                                        readonly property int miss: (window.backend.udpProbe && window.backend.udpProbe.missed) ? window.backend.udpProbe.missed : 0
                                        Text {
                                            text: (udpLossCol.comp + udpLossCol.miss) > 0
                                                ? Math.round((udpLossCol.miss * 100) / (udpLossCol.comp + udpLossCol.miss)) + " %"
                                                : "0 %"
                                            textFormat: Text.PlainText
                                            font.pixelSize: 22
                                            font.weight: Font.Bold
                                            color: window.ink
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                        SmallText {
                                            text: "UDP 丢包 · " + udpLossCol.comp + " 胜 / " + udpLossCol.miss + " 丢"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 40; color: Qt.alpha(window.line, 0.9) }

                                    // 3. Split Upload / Download & Peak
                                    ColumnLayout {
                                        id: rateMetricCol
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        spacing: 2
                                        readonly property real upBps: (window.backend.liveRates && window.backend.liveRates.uploadBps) ? window.backend.liveRates.uploadBps : 0
                                        readonly property real downBps: (window.backend.liveRates && window.backend.liveRates.downloadBps) ? window.backend.liveRates.downloadBps : 0
                                        readonly property real peakBps: (window.backend.liveRates && window.backend.liveRates.peakBps) ? window.backend.liveRates.peakBps : 0
                                        Text {
                                            text: "↑ " + window.rateText(rateMetricCol.upBps) + "  ↓ " + window.rateText(rateMetricCol.downBps)
                                            textFormat: Text.PlainText
                                            font.pixelSize: 16
                                            font.weight: Font.Bold
                                            color: window.ink
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                        SmallText {
                                            text: "实时吞吐 · 峰值 " + window.rateText(rateMetricCol.peakBps)
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 40; color: Qt.alpha(window.line, 0.9) }

                                    // 4. Total Traffic & UDP Priority
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        spacing: 2
                                        Text {
                                            text: (window.backend.captureTraffic && window.backend.captureTraffic !== "—") ? window.backend.captureTraffic : "0 B"
                                            textFormat: Text.PlainText
                                            font.pixelSize: 22
                                            font.weight: Font.Bold
                                            color: window.ink
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                        SmallText {
                                            text: window.backend.udpPrioritySent >= 0
                                                ? ("UDP 优先: " + window.backend.udpPrioritySent + " 包")
                                                : "累计流量 · UDP 通道就绪"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                visible: window.udpDegradationHint().length > 0
                                Layout.fillWidth: true
                                Layout.preferredHeight: 34
                                radius: 6
                                color: Qt.alpha(window.warn, 0.16)
                                Text {
                                    anchors.centerIn: parent
                                    text: window.udpDegradationHint()
                                    textFormat: Text.PlainText
                                    font.pixelSize: 12
                                    color: window.dark ? window.warn : "#B45309"
                                    elide: Text.ElideRight
                                    width: parent.width - 24
                                }
                            }
                        }
                    }

                    // Logs Panel with Filter Chips, Copy & Clear
                    Panel {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 220
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            SectionTitle { text: "实时核心与连接监测日志"; font.pixelSize: 15 }
                            Row {
                                spacing: 4
                                Repeater {
                                    model: [
                                        { key: "all", label: "全部" },
                                        { key: "error", label: "异常" },
                                        { key: "stun", label: "STUN/节点" }
                                    ]
                                    delegate: SecondaryButton {
                                        id: logFilterChip
                                        required property var modelData
                                        implicitHeight: 26
                                        leftPadding: 10
                                        rightPadding: 10
                                        text: logFilterChip.modelData.label
                                        highlighted: window.logFilter === logFilterChip.modelData.key
                                        onClicked: window.logFilter = logFilterChip.modelData.key
                                    }
                                }
                            }
                            Item { Layout.fillWidth: true }
                            SmallText {
                                text: "状态: " + window.statusSummaryText()
                                Layout.maximumWidth: 260
                                elide: Text.ElideRight
                            }
                            SecondaryButton {
                                implicitHeight: 26
                                leftPadding: 10
                                rightPadding: 10
                                text: "复制日志"
                                enabled: window.filteredLogs().length > 0
                                onClicked: {
                                    logEditor.selectAll()
                                    logEditor.copy()
                                    logEditor.deselect()
                                }
                            }
                            SecondaryButton {
                                implicitHeight: 26
                                leftPadding: 10
                                rightPadding: 10
                                text: "清空"
                                enabled: window.backend.logs.length > 0
                                onClicked: window.backend.clearLogs()
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumHeight: 170
                            radius: 6
                            color: window.canvas
                            border.color: window.line
                            SmallText {
                                anchors.centerIn: parent
                                visible: window.filteredLogs().length === 0
                                text: window.backend.logs.length === 0
                                    ? "暂无实时核心日志 · 点击「开始加速」后将展示连接与 STUN 探测事件"
                                    : "当前日志筛选下暂无匹配条目"
                            }
                            ScrollView {
                                anchors.fill: parent
                                anchors.margins: 8
                                contentWidth: availableWidth
                                clip: true
                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                                ScrollBar.vertical: ThinScrollBar {}
                                TextEdit {
                                    id: logEditor
                                    width: parent.width
                                    readOnly: true
                                    cursorVisible: false
                                    selectByMouse: true
                                    textFormat: TextEdit.PlainText
                                    wrapMode: TextEdit.WrapAnywhere
                                    font.family: "Consolas"
                                    font.pixelSize: 12
                                    color: window.muted
                                    selectionColor: Qt.alpha(window.brandBlue, 0.35)
                                    selectedTextColor: window.ink
                                    text: window.page === 2 ? window.filteredLogs().join("\n") : ""
                                }
                            }
                        }
                    }
                }
            }

            // ================= PAGE 3: 游戏库与协议矩阵 =================
            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 28
                anchors.rightMargin: 28
                anchors.topMargin: 14
                anchors.bottomMargin: 20
                spacing: 14
                visible: window.page === 3

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    Rectangle {
                        implicitWidth: gameSubTabRow.implicitWidth + 8
                        implicitHeight: 40
                        radius: 10
                        color: window.surface2
                        border.color: window.line

                        Row {
                            id: gameSubTabRow
                            anchors.centerIn: parent
                            spacing: 4
                            Repeater {
                                model: ["全部游戏", "已配专线规则", "协议支持矩阵"]
                                delegate: SubNavTab {
                                    id: gTab
                                    required property string modelData
                                    required property int index
                                    text: gTab.modelData
                                    active: window.gameSubTab === gTab.index
                                    onClicked: window.gameSubTab = gTab.index
                                }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    SmallText {
                        visible: window.gameSubTab !== 2
                        text: "共 " + window.filteredGames().length + " 款游戏"
                    }

                    SecondaryButton {
                        visible: window.gameSubTab !== 2
                        implicitHeight: 34
                        text: window.backend.gameScanBusy ? "扫描中..." : "扫描已装游戏"
                        enabled: !window.backend.gameScanBusy
                        onClicked: window.backend.scanGames()
                    }
                    PrimaryButton {
                        visible: window.gameSubTab !== 2
                        implicitHeight: 34
                        text: "+ 添加游戏 (.exe)"
                        enabled: !window.backend.gameScanBusy
                        onClicked: gameFileDialog.open()
                    }
                }

                Flow {
                    visible: window.gameSubTab !== 2
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: [
                            { key: "", label: "全部平台" },
                            { key: "steam", label: "Steam" },
                            { key: "epic", label: "Epic" },
                            { key: "battle", label: "战网" },
                            { key: "manual", label: "手动添加" }
                        ]
                        delegate: SecondaryButton {
                            id: gPlatChip
                            required property var modelData
                            implicitHeight: 28
                            leftPadding: 11
                            rightPadding: 11
                            text: gPlatChip.modelData.label
                            highlighted: window.gamePlatformFilter === gPlatChip.modelData.key
                            onClicked: window.gamePlatformFilter = gPlatChip.modelData.key
                        }
                    }
                }

                Rectangle {
                    visible: window.gameSubTab !== 2 && window.filteredGames().length === 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 10
                    color: Qt.alpha(window.surface, 0.72)
                    border.color: window.line
                    Column {
                        anchors.centerIn: parent
                        spacing: 12
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: window.backend.games.length === 0 ? "尚未收录游戏" : "当前筛选下无匹配游戏"
                            textFormat: Text.PlainText
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                            color: window.ink
                        }
                        SmallText {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "点击右上方「扫描已装游戏」自动发现 Steam / Epic / 战网，或手动选择游戏 .exe。"
                        }
                    }
                }

                // Dynamic responsive columns filling available width without dead gutter
                GridView {
                    id: allGamesGrid
                    visible: window.gameSubTab !== 2 && window.filteredGames().length > 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    readonly property int cols: Math.max(1, Math.floor(width / 176))
                    cellWidth: Math.max(176, Math.floor(width / cols))
                    cellHeight: 256
                    model: (window.page === 3 && window.gameSubTab !== 2) ? window.filteredGames() : []
                    ScrollBar.vertical: ThinScrollBar {}

                    delegate: Item {
                        id: gridCell
                        required property var modelData
                        width: allGamesGrid.cellWidth
                        height: allGamesGrid.cellHeight
                        GameCard {
                            anchors.fill: parent
                            anchors.margins: 8
                            compact: true
                            dark: window.dark
                            game: gridCell.modelData
                            selected: gridCell.modelData.id === window.backend.selectedGameId
                            boosting: window.backend.captureActive && gridCell.modelData.id === window.backend.selectedGameId
                            latencyText: window.activeGameDisplayLatency()
                            canQuickStart: !window.backend.busy || gridCell.modelData.id === window.backend.selectedGameId
                            surface: window.surface
                            ink: window.ink
                            muted: window.muted
                            line: window.line
                            brandBlue: window.brandBlue
                            speedCyan: window.speedCyan
                            good: window.good
                            warn: window.warn
                            onChosen: window.backend.selectGame(gridCell.modelData.id)
                            onBoostRequested: {
                                window.backend.selectGame(gridCell.modelData.id)
                                if (window.backend.captureActive && gridCell.modelData.id === window.backend.selectedGameId) {
                                    window.page = 2
                                } else {
                                    window.triggerBoostForSelected()
                                }
                            }
                            onQuickStart: {
                                window.backend.selectGame(gridCell.modelData.id)
                                if (window.backend.captureActive && gridCell.modelData.id === window.backend.selectedGameId) {
                                    window.page = 2
                                } else {
                                    window.triggerBoostForSelected()
                                }
                            }
                            onLaunchRequested: {
                                window.backend.selectGame(gridCell.modelData.id)
                                window.backend.launchGame()
                            }
                            onEditRequested: {
                                window.backend.selectGame(gridCell.modelData.id)
                                gameSettingsDialog.open()
                            }
                            onConfigureRequested: {
                                window.backend.selectGame(gridCell.modelData.id)
                                gameSettingsDialog.open()
                            }
                            onRemoveRequested: {
                                removeGameDialog.gameId = gridCell.modelData.id
                                removeGameDialog.gameTitle = gridCell.modelData.name
                                removeGameDialog.open()
                            }
                        }
                    }
                }

                // Protocol Matrix
                GridView {
                    id: protoGrid
                    visible: window.gameSubTab === 2
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    readonly property int cols: Math.max(1, Math.floor(width / 310))
                    cellWidth: Math.max(300, Math.floor(width / cols))
                    cellHeight: 154
                    model: (window.page === 3 && window.gameSubTab === 2) ? window.backend.protocols : []
                    ScrollBar.vertical: ThinScrollBar {}

                    delegate: Item {
                        id: protoCardCell
                        required property var modelData
                        width: protoGrid.cellWidth
                        height: 154
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 6
                            radius: 10
                            color: window.surface
                            border.color: protoCardCell.modelData.recommended ? Qt.alpha(window.brandBlue, 0.5) : window.line

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 6
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        text: protoCardCell.modelData.name
                                        textFormat: Text.PlainText
                                        font.pixelSize: 15
                                        font.weight: Font.Bold
                                        color: window.ink
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Rectangle {
                                        Layout.preferredHeight: 20
                                        Layout.preferredWidth: pStatusTxt.implicitWidth + 12
                                        radius: 4
                                        color: protoCardCell.modelData.recommended ? Qt.alpha(window.good, 0.18) : Qt.alpha(window.brandBlue, 0.16)
                                        Text {
                                            id: pStatusTxt
                                            anchors.centerIn: parent
                                            text: protoCardCell.modelData.recommended ? "游戏推荐" : protoCardCell.modelData.status
                                            textFormat: Text.PlainText
                                            font.pixelSize: 10
                                            color: protoCardCell.modelData.recommended ? window.good : (window.dark ? window.speedCyan : window.brandBlue)
                                        }
                                    }
                                }
                                SmallText {
                                    text: "传输层: " + protoCardCell.modelData.transport + " · " + (protoCardCell.modelData.ipTunnel ? "IP 隧道模式" : "用户态代理")
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                SmallText {
                                    text: protoCardCell.modelData.optimization
                                    color: window.ink
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                }
                            }
                        }
                    }
                }
            }

            // ================= PAGE 4: 设置中心 =================
            RowLayout {
                anchors.fill: parent
                anchors.margins: 26
                spacing: 24
                visible: window.page === 4

                Rectangle {
                    Layout.preferredWidth: 204
                    Layout.fillHeight: true
                    color: "transparent"

                    ColumnLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        spacing: 6

                        SectionTitle { text: "设置中心"; font.pixelSize: 22; Layout.bottomMargin: 8 }

                        Repeater {
                            model: ["核心与环境诊断", "加速与平台策略", "网络与测速设置", "关于 Netch"]
                            delegate: Button {
                                id: setNavBtn
                                required property string modelData
                                required property int index
                                readonly property bool active: window.settingsSubTab === setNavBtn.index
                                Layout.fillWidth: true
                                implicitHeight: 42
                                onClicked: window.settingsSubTab = setNavBtn.index
                                background: Rectangle {
                                    radius: 8
                                    color: setNavBtn.active
                                        ? (window.dark ? "#252830" : Qt.alpha(window.brandBlue, 0.12))
                                        : setNavBtn.hovered ? window.surface2 : "transparent"
                                    Rectangle {
                                        visible: setNavBtn.active
                                        anchors.left: parent.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 3
                                        height: 18
                                        radius: 2
                                        color: window.brandBlue
                                    }
                                }
                                contentItem: Text {
                                    text: setNavBtn.modelData
                                    textFormat: Text.PlainText
                                    font.pixelSize: 14
                                    font.weight: setNavBtn.active ? Font.Bold : Font.Normal
                                    color: setNavBtn.active ? (window.dark ? "#FFFFFF" : window.brandBlue) : window.muted
                                    verticalAlignment: Text.AlignVCenter
                                    leftPadding: 14
                                }
                            }
                        }
                    }
                }

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical: ThinScrollBar {}

                    ColumnLayout {
                        width: Math.min(parent.width, 820)
                        spacing: 16

                        Panel {
                            visible: window.settingsSubTab === 0
                            Layout.fillWidth: true
                            SectionTitle { text: "sing-box 加速核心" }
                            SmallText { text: window.backend.corePath || "未指定核心路径"; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
                            RowLayout {
                                spacing: 10
                                PrimaryButton { text: "选择 sing-box.exe"; enabled: !window.backend.busy; onClicked: coreDialog.open() }
                                SecondaryButton { text: "打开传统 Netch 界面"; onClicked: window.backend.openLegacy() }
                            }
                            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: window.line }
                            AppSwitch {
                                text: "深色黑曜石外观（关闭将切换为极简浅色模式）"
                                checked: window.dark
                                onToggled: window.setThemeDark(checked)
                            }
                            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: window.line }
                            SmallText { text: "当前运行状态：" + window.statusSummaryText(); color: window.ink; Layout.fillWidth: true }
                            SmallText { text: "内置游戏规则：" + window.backend.legacyModeCount + " 条模式可用"; Layout.fillWidth: true }
                        }

                        // Diagnostics Panel
                        Panel {
                            id: diagPanel
                            visible: window.settingsSubTab === 0
                            Layout.fillWidth: true
                            readonly property var summary: window.diagnosticsSummary()

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                SectionTitle { text: "运行环境与组件诊断" }
                                Rectangle {
                                    visible: diagPanel.summary.total > 0
                                    Layout.preferredHeight: 24
                                    Layout.preferredWidth: diagPillTxt.implicitWidth + 16
                                    radius: 12
                                    color: diagPanel.summary.warnCount === 0
                                        ? Qt.alpha(window.good, 0.18)
                                        : Qt.alpha(window.warn, 0.18)
                                    border.color: diagPanel.summary.warnCount === 0 ? window.good : window.warn
                                    Text {
                                        id: diagPillTxt
                                        anchors.centerIn: parent
                                        text: diagPanel.summary.warnCount === 0
                                            ? ("核心健康 · 全部 " + diagPanel.summary.total + " 项就绪")
                                            : (diagPanel.summary.okCount + "/" + diagPanel.summary.total + " 正常 · " + diagPanel.summary.warnCount + " 项需关注")
                                        textFormat: Text.PlainText
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        color: diagPanel.summary.warnCount === 0 ? window.good : window.warn
                                    }
                                }
                                Item { Layout.fillWidth: true }
                                SecondaryButton {
                                    implicitHeight: 30
                                    text: "重新诊断"
                                    onClicked: window.backend.runDiagnostics()
                                }
                            }

                            SmallText {
                                visible: window.backend.diagnostics.length === 0
                                text: "点击右侧「重新诊断」检测 sing-box 核心、辅助组件、Redirector 转发库、netfilter2 驱动与管理员权限。"
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }

                            ColumnLayout {
                                visible: window.backend.diagnostics.length > 0
                                Layout.fillWidth: true
                                spacing: 8
                                Repeater {
                                    model: window.page === 4 && window.settingsSubTab === 0 ? window.backend.diagnostics : []
                                    delegate: Rectangle {
                                        id: diagItem
                                        required property var modelData
                                        Layout.fillWidth: true
                                        implicitHeight: diagCol.implicitHeight + 16
                                        radius: 8
                                        color: window.surface2
                                        border.color: diagItem.modelData.ok ? Qt.alpha(window.line, 0.9) : Qt.alpha(window.warn, 0.55)

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.margins: 10
                                            spacing: 10

                                            Rectangle {
                                                Layout.preferredWidth: 8
                                                Layout.preferredHeight: 8
                                                radius: 4
                                                color: diagItem.modelData.ok ? window.good : window.warn
                                            }

                                            ColumnLayout {
                                                id: diagCol
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Text {
                                                    text: diagItem.modelData.name
                                                    textFormat: Text.PlainText
                                                    font.pixelSize: 13
                                                    font.weight: Font.DemiBold
                                                    color: window.ink
                                                }
                                                SmallText {
                                                    text: diagItem.modelData.detail
                                                    wrapMode: Text.WrapAnywhere
                                                    Layout.fillWidth: true
                                                }
                                            }

                                            Rectangle {
                                                Layout.preferredHeight: 22
                                                Layout.preferredWidth: diagStatTxt.implicitWidth + 14
                                                radius: 4
                                                color: diagItem.modelData.ok ? Qt.alpha(window.good, 0.16) : Qt.alpha(window.warn, 0.18)
                                                Text {
                                                    id: diagStatTxt
                                                    anchors.centerIn: parent
                                                    text: diagItem.modelData.status
                                                    textFormat: Text.PlainText
                                                    font.pixelSize: 11
                                                    font.weight: Font.DemiBold
                                                    color: diagItem.modelData.ok ? window.good : window.warn
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        Panel {
                            visible: window.settingsSubTab === 1
                            Layout.fillWidth: true
                            SectionTitle { text: "加速与分流策略" }
                            AppSwitch {
                                text: "同时加速游戏平台（Steam / Epic / 战网 / EA / 育碧）"
                                checked: window.backend.acceleratePlatforms
                                enabled: !window.backend.busy
                                onToggled: window.backend.acceleratePlatforms = checked
                            }
                            SmallText {
                                text: "开启后将同步代理所属游戏平台的登录、商店及好友语音连接，避免游戏可进但平台掉线。"
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: window.line }
                            AppSwitch {
                                text: "优先命中内置/自定义游戏规则分流"
                                checked: window.backend.preferGameRoutes
                                enabled: !window.backend.busy
                                onToggled: window.backend.preferGameRoutes = checked
                            }
                            SmallText {
                                text: window.backend.selectedGameId.length > 0
                                    ? ("当前选中游戏：" + window.backend.selectedGame.name + (window.backend.customGameRoute ? "（已启用自定义规则）" : ""))
                                    : "当前未选中具体游戏，请先在首页或游戏库选择一款游戏以导入专属规则。"
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            RowLayout {
                                spacing: 10
                                SecondaryButton { text: "导入当前游戏分流规则 (.json)"; enabled: !window.backend.busy && window.backend.selectedGameId.length > 0; onClicked: gameRouteDialog.open() }
                                SecondaryButton { text: "恢复默认规则"; visible: window.backend.customGameRoute; onClicked: window.backend.clearGameRoute() }
                            }
                        }

                        Panel {
                            id: netSettingsPanel
                            visible: window.settingsSubTab === 2
                            Layout.fillWidth: true
                            property string inlineError: ""
                            property bool savedNotice: false

                            SectionTitle { text: "节点测速与 STUN 探测设置" }

                            SmallText { text: "HTTP(S) 测速探针地址" }
                            AppField {
                                id: inlineLatencyField
                                Layout.fillWidth: true
                                text: window.backend.latencyTarget
                                placeholderText: "https://www.gstatic.com/generate_204"
                                onTextChanged: {
                                    netSettingsPanel.inlineError = ""
                                    netSettingsPanel.savedNotice = false
                                }
                            }

                            SmallText { text: "UDP NAT / STUN 探测服务器（主机名或 主机:端口）" }
                            AppField {
                                id: inlineStunField
                                Layout.fillWidth: true
                                text: window.backend.stunHost
                                enabled: !window.backend.busy
                                placeholderText: "stun.cloudflare.com"
                                onTextChanged: {
                                    netSettingsPanel.inlineError = ""
                                    netSettingsPanel.savedNotice = false
                                }
                            }

                            Text {
                                visible: netSettingsPanel.inlineError.length > 0
                                text: netSettingsPanel.inlineError
                                textFormat: Text.PlainText
                                font.pixelSize: 12
                                color: window.danger
                                Layout.fillWidth: true
                            }
                            Text {
                                visible: netSettingsPanel.savedNotice && netSettingsPanel.inlineError.length === 0
                                text: "已保存测速目标与 STUN 服务器设置。"
                                textFormat: Text.PlainText
                                font.pixelSize: 12
                                color: window.good
                                Layout.fillWidth: true
                            }

                            RowLayout {
                                spacing: 10
                                PrimaryButton {
                                    implicitHeight: 34
                                    text: "保存设置"
                                    onClicked: {
                                        const latUrl = inlineLatencyField.text.trim()
                                        const stun = inlineStunField.text.trim()
                                        if (!window.isValidHttpUrl(latUrl)) {
                                            netSettingsPanel.inlineError = "请输入有效的 HTTP(S) 测速 URL"
                                            return
                                        }
                                        if (stun.length === 0) {
                                            netSettingsPanel.inlineError = "请输入 STUN 服务器主机名"
                                            return
                                        }
                                        window.backend.latencyTarget = latUrl
                                        if (!window.backend.busy) {
                                            window.backend.stunHost = stun
                                        }
                                        netSettingsPanel.inlineError = ""
                                        netSettingsPanel.savedNotice = true
                                    }
                                }
                                SecondaryButton {
                                    text: "查看运行监测与 STUN"
                                    onClicked: window.page = 2
                                }
                            }
                        }

                        Panel {
                            visible: window.settingsSubTab === 3
                            Layout.fillWidth: true
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                SectionTitle { text: "关于 Netch 游戏加速工作台" }
                                Rectangle {
                                    Layout.preferredHeight: 22
                                    Layout.preferredWidth: verBadge.implicitWidth + 14
                                    radius: 11
                                    color: Qt.alpha(window.brandBlue, 0.16)
                                    border.color: Qt.alpha(window.brandBlue, 0.4)
                                    Text {
                                        id: verBadge
                                        anchors.centerIn: parent
                                        text: "V3.0.0"
                                        textFormat: Text.PlainText
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        color: window.dark ? window.speedCyan : window.brandBlue
                                    }
                                }
                            }
                            SmallText {
                                text: "基于 Qt 6.8 Quick C++ 原生构建，集成 sing-box 转发核心、Redirector / netfilter2 进程捕获及 STUN NAT 实时探测能力。"
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: ["VLESS Reality", "Hysteria2", "TUIC v5", "AnyTLS", "Trojan", "VMess", "Shadowsocks 2022", "游戏/平台联合加速"]
                                    delegate: Rectangle {
                                        id: aboutChip
                                        required property string modelData
                                        height: 24
                                        width: aboutChipTxt.implicitWidth + 16
                                        radius: 12
                                        color: window.surface2
                                        border.color: window.line
                                        Text {
                                            id: aboutChipTxt
                                            anchors.centerIn: parent
                                            text: aboutChip.modelData
                                            textFormat: Text.PlainText
                                            font.pixelSize: 11
                                            color: window.ink
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ================= Global Floating Toast Banner =================
    Rectangle {
        id: toastBanner
        property bool shown: false
        property bool suppressed: false
        property string level: "info"
        property string titleText: ""
        property string messageText: ""

        function accentFor(lvl: string): color {
            if (lvl === "success") return window.good
            if (lvl === "warn") return window.warn
            if (lvl === "error") return window.danger
            return window.brandBlue
        }

        function showNotice(lvl: string, ttl: string, msg: string) {
            level = lvl || "info"
            titleText = ttl || "提示"
            messageText = msg || ""
            suppressed = false
            shown = true
            toastTimer.restart()
        }

        z: 100
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        anchors.bottomMargin: window.page === 1 ? 88 : 20
        anchors.rightMargin: 22
        width: Math.min(380, parent.width - 44)
        implicitHeight: toastLayout.implicitHeight + 22
        height: implicitHeight
        radius: 10
        color: window.surface
        border.color: toastBanner.accentFor(toastBanner.level)
        border.width: 1
        visible: !suppressed && opacity > 0.01
        opacity: shown ? 1.0 : 0.0
        transform: Translate {
            y: toastBanner.shown ? 0 : 10
            Behavior on y { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        }
        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

        Timer {
            id: toastTimer
            interval: 3800
            repeat: false
            onTriggered: toastBanner.shown = false
        }

        RowLayout {
            id: toastLayout
            anchors.fill: parent
            anchors.margins: 11
            spacing: 10

            Rectangle {
                Layout.preferredWidth: 4
                Layout.fillHeight: true
                Layout.minimumHeight: 28
                radius: 2
                color: toastBanner.accentFor(toastBanner.level)
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: toastBanner.titleText
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    font.weight: Font.Bold
                    color: window.ink
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    visible: toastBanner.messageText.length > 0
                    text: toastBanner.messageText
                    textFormat: Text.PlainText
                    font.pixelSize: 12
                    color: window.muted
                    wrapMode: Text.WordWrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            ToolButton {
                Layout.preferredWidth: 22
                Layout.preferredHeight: 22
                padding: 0
                onClicked: {
                    toastTimer.stop()
                    toastBanner.shown = false
                }
                background: Item {}
                contentItem: Text {
                    text: "×"
                    textFormat: Text.PlainText
                    font.pixelSize: 14
                    color: window.muted
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
