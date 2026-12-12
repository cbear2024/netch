pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Button {
    id: control
    property bool selected: false
    property string iconName: "games"
    property string badge: ""
    property color foreground: "#8e96a8"
    property color textHover: "#f3f4f6"
    property color accent: "#7c5cff"
    property color accentCyan: "#22d3ee"
    property color surface: "#121620"
    property color borderLine: "#1e2433"

    implicitHeight: 40
    leftPadding: 14
    rightPadding: 12
    scale: control.down ? 0.98 : 1.0
    Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutCubic } }

    contentItem: Item {
        implicitHeight: 22
        Row {
            anchors.left: parent.left
            anchors.right: badgeBox.visible ? badgeBox.left : parent.right
            anchors.rightMargin: badgeBox.visible ? 8 : 0
            anchors.verticalCenter: parent.verticalCenter
            spacing: 11
            AppIcon {
                name: control.iconName
                size: 16
                strokeWidth: control.selected ? 2.0 : 1.65
                color: control.selected ? control.accentCyan : control.hovered ? control.textHover : control.foreground
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                text: control.text
                textFormat: Text.PlainText
                color: control.selected ? control.textHover : control.hovered ? control.textHover : control.foreground
                font.pixelSize: 13
                font.weight: control.selected ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
                anchors.verticalCenter: parent.verticalCenter
                Behavior on color { ColorAnimation { duration: 140 } }
            }
        }
        Rectangle {
            id: badgeBox
            visible: control.badge.length > 0
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            implicitWidth: badgeText.implicitWidth + 10
            implicitHeight: 18
            radius: 9
            color: control.selected ? Qt.alpha(control.accent, 0.25) : Qt.alpha(control.foreground, 0.14)
            Text {
                id: badgeText
                anchors.centerIn: parent
                text: control.badge
                textFormat: Text.PlainText
                font.pixelSize: 10
                font.weight: Font.DemiBold
                color: control.selected ? control.accentCyan : control.foreground
            }
        }
    }

    background: Rectangle {
        radius: 10
        color: control.selected ? Qt.alpha(control.accent, 0.15)
            : control.hovered ? Qt.alpha(control.textHover, 0.05) : "transparent"
        Behavior on color { ColorAnimation { duration: 140 } }

        Rectangle {
            width: 3
            height: control.selected ? 18 : 6
            radius: 1.5
            anchors.left: parent.left
            anchors.leftMargin: 3
            anchors.verticalCenter: parent.verticalCenter
            color: control.accentCyan
            opacity: control.selected ? 1.0 : 0.0
            Behavior on height { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
            Behavior on opacity { NumberAnimation { duration: 130 } }
        }
    }
}
