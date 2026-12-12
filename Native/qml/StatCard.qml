pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: card
    property string label: ""
    property string value: "—"
    property string note: "未采集"
    property string badgeText: ""
    property color surface: "#121620"
    property color ink: "#f3f4f6"
    property color muted: "#8e96a8"
    property color line: "#1d2332"
    property color accent: "#7c5cff"
    property color badgeColor: accent

    implicitHeight: 112
    color: surface
    radius: 14
    border.color: cardHover.hovered ? Qt.alpha(card.accent, 0.45) : Qt.alpha(line, 0.85)
    Behavior on border.color { ColorAnimation { duration: 150 } }
    Behavior on color { ColorAnimation { duration: 180 } }

    HoverHandler { id: cardHover }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 6
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: card.label
                textFormat: Text.PlainText
                font.pixelSize: 11
                font.weight: Font.Medium
                color: card.muted
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Rectangle {
                visible: card.badgeText.length > 0
                implicitWidth: badgeLbl.implicitWidth + 10
                implicitHeight: 18
                radius: 9
                color: Qt.alpha(card.badgeColor, 0.16)
                Text {
                    id: badgeLbl
                    anchors.centerIn: parent
                    text: card.badgeText
                    textFormat: Text.PlainText
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                    color: card.badgeColor
                }
            }
        }
        Text {
            text: card.value
            textFormat: Text.PlainText
            Layout.fillWidth: true
            elide: Text.ElideRight
            font.pixelSize: card.value.length > 15 ? 16 : 24
            font.weight: Font.Bold
            color: card.ink
        }
        Text {
            text: card.note
            textFormat: Text.PlainText
            font.pixelSize: 11
            color: card.muted
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
    }
}
