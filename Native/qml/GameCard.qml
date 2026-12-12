pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ItemDelegate {
    id: card
    required property var game
    property bool selected: false
    property bool boosting: false
    property bool compact: false
    property bool canQuickStart: true
    property bool dark: true
    property string latencyText: ""
    property color surface: "#16181D"
    property color ink: "#FFFFFF"
    property color muted: "#8E939D"
    property color line: "#252830"
    property color brandBlue: "#00AEEC"
    property color speedCyan: "#38CBFF"
    property color good: "#2AC864"
    property color warn: "#FFB027"

    signal chosen()
    signal quickStart()
    signal boostRequested()
    signal launchRequested()
    signal editRequested()
    signal configureRequested()
    signal removeRequested()

    component CardToolTip: ToolTip {
        id: cTip
        delay: 320
        timeout: 4000
        contentItem: Text {
            text: cTip.text
            textFormat: Text.PlainText
            font.pixelSize: 12
            color: card.ink
        }
        background: Rectangle {
            radius: 6
            color: card.dark ? "#20232A" : "#FFFFFF"
            border.color: card.line
        }
    }

    component CardMenuItem: MenuItem {
        id: cmItem
        implicitHeight: 34
        leftPadding: 12
        rightPadding: 12
        contentItem: Text {
            text: cmItem.text
            textFormat: Text.PlainText
            font.pixelSize: 12
            font.weight: cmItem.highlighted ? Font.DemiBold : Font.Normal
            color: !cmItem.enabled ? card.muted : cmItem.highlighted ? (card.dark ? "#FFFFFF" : card.brandBlue) : card.ink
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: cmItem.highlighted && cmItem.enabled ? Qt.alpha(card.brandBlue, card.dark ? 0.22 : 0.12) : "transparent"
        }
    }

    function platformTint(source: string): color {
        const s = (source || "").toLowerCase()
        if (s.indexOf("steam") >= 0) return "#38CBFF"
        if (s.indexOf("epic") >= 0) return "#A1A1AA"
        if (s.indexOf("ea") >= 0) return "#FB7185"
        if (s.indexOf("riot") >= 0) return "#F43F5E"
        if (s.indexOf("ubisoft") >= 0) return "#60A5FA"
        if (s.indexOf("battle") >= 0) return "#00AEEC"
        if (s.indexOf("rockstar") >= 0) return "#FFB027"
        if (s.indexOf("gog") >= 0) return "#AC6DFF"
        return card.brandBlue
    }

    readonly property color platColor: platformTint(card.game.source || "")
    readonly property bool hasPoster: posterImg.status === Image.Ready

    text: card.game.name || ""
    implicitWidth: card.compact ? 168 : 204
    implicitHeight: card.compact ? 236 : 292
    padding: 0
    hoverEnabled: true
    onClicked: card.chosen()
    onDoubleClicked: card.boostRequested()

    background: Item {}

    Menu {
        id: contextMenu
        padding: 6
        background: Rectangle {
            implicitWidth: 176
            radius: 10
            color: card.surface
            border.color: card.dark ? "#383D49" : "#C9CCD0"
        }
        CardMenuItem {
            text: card.boosting ? "查看加速控制台" : "开始加速"
            enabled: card.boosting || (card.canQuickStart && Boolean(card.game.available))
            onTriggered: card.quickStart()
        }
        CardMenuItem {
            text: "启动游戏 (.exe)"
            enabled: Boolean(card.game.available)
            onTriggered: card.launchRequested()
        }
        MenuSeparator {
            contentItem: Rectangle {
                implicitHeight: 1
                color: card.line
            }
        }
        CardMenuItem {
            text: "编辑名称与路径"
            onTriggered: card.editRequested()
        }
        CardMenuItem {
            text: "分流规则与选项"
            onTriggered: card.configureRequested()
        }
        MenuSeparator {
            contentItem: Rectangle {
                implicitHeight: 1
                color: card.line
            }
        }
        CardMenuItem {
            text: "从列表移除"
            onTriggered: card.removeRequested()
        }
    }

    contentItem: ColumnLayout {
        spacing: 8

        Rectangle {
            id: posterBox
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 8
            clip: true
            color: card.surface
            scale: card.down && card.enabled ? 0.98 : (card.hovered && !card.boosting ? 1.012 : 1.0)
            Behavior on scale { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                onClicked: function(mouse) {
                    card.chosen()
                    contextMenu.popup()
                }
            }

            // Atmospheric poster gradient artwork fallback
            Canvas {
                anchors.fill: parent
                visible: !card.hasPoster
                readonly property color tint: card.platColor
                readonly property bool lit: card.hovered || card.selected || card.boosting
                onTintChanged: requestPaint()
                onLitChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.reset()
                    if (width <= 0 || height <= 0) return

                    const bg = ctx.createLinearGradient(0, 0, width, height)
                    bg.addColorStop(0.0, "#15181F")
                    bg.addColorStop(0.5, Qt.tint("#13161D", Qt.alpha(tint, lit ? 0.34 : 0.19)).toString())
                    bg.addColorStop(1.0, "#0A0C10")
                    ctx.fillStyle = bg
                    ctx.fillRect(0, 0, width, height)

                    // Diagonal accent light slab
                    ctx.save()
                    ctx.beginPath()
                    ctx.moveTo(width * 0.24, 0)
                    ctx.lineTo(width, 0)
                    ctx.lineTo(width, height * 0.62)
                    ctx.lineTo(width * 0.04, height * 0.40)
                    ctx.closePath()
                    const slab = ctx.createLinearGradient(0, 0, width, height * 0.65)
                    slab.addColorStop(0.0, Qt.alpha(tint, lit ? 0.28 : 0.14).toString())
                    slab.addColorStop(1.0, "transparent")
                    ctx.fillStyle = slab
                    ctx.fill()
                    ctx.restore()

                    // Subtle speed accent lines
                    ctx.save()
                    ctx.strokeStyle = Qt.alpha(tint, lit ? 0.18 : 0.08).toString()
                    ctx.lineWidth = 1.2
                    ctx.beginPath()
                    ctx.moveTo(width * 0.08, height * 0.26)
                    ctx.lineTo(width * 0.56, 0)
                    ctx.moveTo(width * 0.62, height * 0.74)
                    ctx.lineTo(width, height * 0.52)
                    ctx.stroke()
                    ctx.restore()

                    // Ambient center radial glow
                    const rad = ctx.createRadialGradient(width * 0.5, height * 0.42, 6, width * 0.5, height * 0.42, width * 0.78)
                    rad.addColorStop(0.0, Qt.alpha(tint, lit ? 0.44 : 0.22).toString())
                    rad.addColorStop(1.0, "transparent")
                    ctx.fillStyle = rad
                    ctx.fillRect(0, 0, width, height)

                    // Top edge sheen
                    const topSheen = ctx.createLinearGradient(0, 0, width, 0)
                    topSheen.addColorStop(0.0, "transparent")
                    topSheen.addColorStop(0.5, Qt.alpha("#FFFFFF", lit ? 0.22 : 0.10).toString())
                    topSheen.addColorStop(1.0, "transparent")
                    ctx.fillStyle = topSheen
                    ctx.fillRect(0, 0, width, 1.5)
                }
            }

            // Real Steam/Local cover art when coverUrl is available
            Image {
                id: posterImg
                anchors.fill: parent
                source: card.game.coverUrl || ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                smooth: true
                mipmap: true
                opacity: status === Image.Ready ? 1.0 : 0.0
                Behavior on opacity { NumberAnimation { duration: 180 } }
            }

            // Subtle bottom/top vignette for cover art legibility
            Rectangle {
                anchors.fill: parent
                visible: card.hasPoster
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#44000000" }
                    GradientStop { position: 0.35; color: "#00000000" }
                    GradientStop { position: 1.0; color: "#AA000000" }
                }
            }

            // Platform + rule pill when showing cover image
            Rectangle {
                visible: card.hasPoster
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 8
                height: 22
                width: Math.min(parent.width - 78, posterPlatRow.implicitWidth + 14)
                radius: 11
                color: Qt.alpha("#090A0D", 0.72)
                border.color: Qt.alpha(card.platColor, 0.55)
                Row {
                    id: posterPlatRow
                    anchors.centerIn: parent
                    spacing: 5
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 7
                        height: 7
                        radius: 4
                        color: card.game.available ? card.good : card.warn
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: (card.game.source || "本地游戏") + (card.game.hasRule ? " · 专线" : "")
                        textFormat: Text.PlainText
                        font.pixelSize: 10
                        color: card.game.hasRule ? card.speedCyan : "#F2F4F8"
                    }
                }
            }

            // Center emblem with .exe icon (or monogram fallback) when no cover poster is present
            Column {
                visible: !card.hasPoster
                anchors.centerIn: parent
                anchors.verticalCenterOffset: card.compact ? -10 : -14
                spacing: 8
                width: parent.width - 24

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: card.compact ? 64 : 80
                    height: card.compact ? 64 : 80
                    radius: card.compact ? 16 : 20
                    color: Qt.alpha("#090A0D", 0.72)
                    border.color: Qt.alpha(card.platColor, card.selected || card.hovered ? 0.85 : 0.42)
                    border.width: 1

                    Image {
                        id: exeIcon
                        anchors.centerIn: parent
                        width: card.compact ? 40 : 52
                        height: card.compact ? 40 : 52
                        source: card.game.iconUrl || ""
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        smooth: true
                        mipmap: true
                        visible: status === Image.Ready
                    }

                    Text {
                        visible: exeIcon.status !== Image.Ready
                        anchors.centerIn: parent
                        text: card.game.monogram || "GM"
                        textFormat: Text.PlainText
                        font.pixelSize: 24
                        font.weight: Font.Black
                        color: card.selected || card.boosting ? card.speedCyan : "#FFFFFF"
                    }

                    Rectangle {
                        width: 10
                        height: 10
                        radius: 5
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.rightMargin: -2
                        anchors.bottomMargin: -2
                        color: card.game.available ? card.good : card.warn
                        border.color: "#0E0F12"
                        border.width: 2
                    }
                }

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    height: 22
                    width: Math.min(parent.width, platTagText.implicitWidth + 16)
                    radius: 11
                    color: Qt.alpha("#000000", 0.52)
                    border.color: Qt.alpha(card.platColor, 0.35)
                    Text {
                        id: platTagText
                        anchors.centerIn: parent
                        width: Math.min(implicitWidth, parent.width - 12)
                        elide: Text.ElideRight
                        text: (card.game.source || "本地游戏") + (card.game.hasRule ? " · 专线" : "")
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        color: card.game.hasRule ? card.speedCyan : "#D5DCE6"
                    }
                }
            }

            // Top hover actions
            Rectangle {
                id: topBar
                anchors.left: parent.left
                anchors.right: parent.right
                height: 46
                y: (card.hovered || card.selected) && !card.boosting ? 0 : -50
                Behavior on y { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#CC000000" }
                    GradientStop { position: 1.0; color: "#00000000" }
                }

                Row {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 8
                    spacing: 4

                    ToolButton {
                        id: cardCfgBtn
                        width: 28
                        height: 28
                        padding: 0
                        onClicked: card.configureRequested()
                        CardToolTip {
                            visible: cardCfgBtn.hovered
                            text: "编辑游戏与分流规则"
                        }
                        background: Rectangle {
                            radius: 6
                            color: cardCfgBtn.hovered ? Qt.alpha("#FFFFFF", 0.22) : Qt.alpha("#000000", 0.56)
                        }
                        contentItem: AppIcon { anchors.centerIn: parent; name: "sliders"; size: 14; color: "#FFFFFF" }
                    }

                    ToolButton {
                        id: cardRmBtn
                        width: 28
                        height: 28
                        padding: 0
                        onClicked: card.removeRequested()
                        CardToolTip {
                            visible: cardRmBtn.hovered
                            text: "从列表移除"
                        }
                        background: Rectangle {
                            radius: 6
                            color: cardRmBtn.hovered ? "#AAFF4D4F" : Qt.alpha("#000000", 0.56)
                        }
                        contentItem: AppIcon { anchors.centerIn: parent; name: "trash"; size: 14; color: "#FFFFFF" }
                    }
                }
            }

            // Bottom hover boost bar
            Rectangle {
                id: bottomOverlay
                anchors.left: parent.left
                anchors.right: parent.right
                height: card.compact ? 90 : 106
                y: !card.boosting && (card.hovered || card.selected)
                    ? posterBox.height - height
                    : posterBox.height + 4
                Behavior on y { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#00000000" }
                    GradientStop { position: 0.9; color: "#E6000000" }
                }

                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: 12
                    spacing: 6

                    Text {
                        visible: !card.game.executable || (card.game.verified && !card.game.available)
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "可执行文件缺失"
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        color: card.warn
                    }

                    MouseArea {
                        width: parent.width
                        height: card.compact ? 34 : 38
                        cursorShape: card.canQuickStart && card.game.available ? Qt.PointingHandCursor : Qt.ArrowCursor
                        enabled: card.canQuickStart && Boolean(card.game.available)
                        onClicked: card.quickStart()

                        Rectangle {
                            anchors.fill: parent
                            radius: 6
                            color: parent.containsMouse ? card.brandBlue : Qt.alpha(card.brandBlue, 0.28)
                            border.color: card.canQuickStart && card.game.available ? card.speedCyan : "#484C53"
                            Behavior on color { ColorAnimation { duration: 120 } }
                            Text {
                                anchors.centerIn: parent
                                text: card.canQuickStart ? "开始加速" : "请先选中"
                                textFormat: Text.PlainText
                                font.pixelSize: 15
                                font.weight: Font.Bold
                                color: "#FFFFFF"
                            }
                        }
                    }
                }
            }

            // Active boost overlay
            Rectangle {
                anchors.fill: parent
                visible: card.boosting
                color: "#CC000000"

                Column {
                    anchors.centerIn: parent
                    spacing: 8
                    width: parent.width - 28

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: card.latencyText.length > 0 ? card.latencyText : "加速中"
                        textFormat: Text.PlainText
                        font.pixelSize: 28
                        font.weight: Font.Black
                        color: card.speedCyan
                    }

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        height: 22
                        width: Math.min(parent.width, boostTag.implicitWidth + 20)
                        radius: 8
                        color: "#90000000"
                        border.color: Qt.alpha(card.good, 0.6)
                        Text {
                            id: boostTag
                            anchors.centerIn: parent
                            width: Math.min(implicitWidth, parent.width - 12)
                            elide: Text.ElideRight
                            text: "正在加速 · 专线已接管"
                            textFormat: Text.PlainText
                            font.pixelSize: 11
                            color: "#2AC864"
                        }
                    }

                    Button {
                        id: enterConsoleBtn
                        anchors.horizontalCenter: parent.horizontalCenter
                        implicitHeight: 32
                        implicitWidth: Math.min(parent.width, 136)
                        onClicked: card.quickStart()
                        contentItem: Text {
                            text: "进入控制台"
                            textFormat: Text.PlainText
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            color: "#FFFFFF"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            radius: 6
                            color: enterConsoleBtn.hovered ? card.brandBlue : Qt.alpha(card.brandBlue, 0.78)
                        }
                    }
                }
            }

            // Crisp border overlay so cover images never paint over the card border
            Rectangle {
                anchors.fill: parent
                radius: 8
                color: "transparent"
                z: 8
                border.color: card.boosting ? card.speedCyan
                    : card.selected ? (card.dark ? "#FFFFFF" : card.brandBlue)
                    : card.hovered ? (card.dark ? Qt.alpha("#FFFFFF", 0.52) : Qt.alpha(card.brandBlue, 0.75))
                    : Qt.alpha(card.line, 0.78)
                border.width: (card.boosting || card.selected) ? 2 : 1
                Behavior on border.color { ColorAnimation { duration: 140 } }
            }
        }

        // Game title centered below poster
        Text {
            Layout.fillWidth: true
            text: card.game.name || ""
            textFormat: Text.PlainText
            font.pixelSize: 13
            font.weight: card.selected || card.boosting ? Font.DemiBold : Font.Normal
            color: card.boosting ? (card.dark ? card.speedCyan : card.brandBlue)
                : card.selected ? card.ink
                : Qt.alpha(card.ink, 0.85)
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }
    }
}
