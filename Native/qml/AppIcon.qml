pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root
    property string name: "bolt"
    property color color: "#9ca3af"
    property real size: 16
    property real strokeWidth: 1.7

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    onNameChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()
    onStrokeWidthChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const s = Math.min(width, height) / 24.0
            if (s <= 0) return
            ctx.scale(s, s)
            ctx.strokeStyle = root.color.toString()
            ctx.fillStyle = root.color.toString()
            ctx.lineWidth = root.strokeWidth / Math.max(0.6, s * 0.9)
            ctx.lineCap = "round"
            ctx.lineJoin = "round"

            const n = root.name
            if (n === "games") {
                ctx.beginPath()
                ctx.roundedRect(3, 3, 7.5, 7.5, 2, 2)
                ctx.roundedRect(13.5, 3, 7.5, 7.5, 2, 2)
                ctx.roundedRect(3, 13.5, 7.5, 7.5, 2, 2)
                ctx.roundedRect(13.5, 13.5, 7.5, 7.5, 2, 2)
                ctx.stroke()
            } else if (n === "nodes") {
                ctx.beginPath()
                ctx.arc(12, 12, 9, 0, Math.PI * 2)
                ctx.stroke()
                ctx.beginPath()
                ctx.moveTo(3.5, 12)
                ctx.lineTo(20.5, 12)
                ctx.moveTo(12, 3)
                ctx.bezierCurveTo(15.2, 6.5, 15.2, 17.5, 12, 21)
                ctx.moveTo(12, 3)
                ctx.bezierCurveTo(8.8, 6.5, 8.8, 17.5, 12, 21)
                ctx.stroke()
            } else if (n === "activity") {
                ctx.beginPath()
                ctx.moveTo(2.5, 12.5)
                ctx.lineTo(6.5, 12.5)
                ctx.lineTo(9.5, 5)
                ctx.lineTo(14.5, 19)
                ctx.lineTo(17.5, 12.5)
                ctx.lineTo(21.5, 12.5)
                ctx.stroke()
            } else if (n === "shield") {
                ctx.beginPath()
                ctx.moveTo(12, 2.8)
                ctx.lineTo(19.5, 6)
                ctx.lineTo(19.5, 11.5)
                ctx.bezierCurveTo(19.5, 16.5, 15.8, 19.6, 12, 21.2)
                ctx.bezierCurveTo(8.2, 19.6, 4.5, 16.5, 4.5, 11.5)
                ctx.lineTo(4.5, 6)
                ctx.closePath()
                ctx.stroke()
            } else if (n === "settings") {
                ctx.beginPath()
                ctx.moveTo(4, 7)
                ctx.lineTo(20, 7)
                ctx.moveTo(4, 17)
                ctx.lineTo(20, 17)
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(9, 7, 2.5, 0, Math.PI * 2)
                ctx.fill()
                ctx.beginPath()
                ctx.arc(15, 17, 2.5, 0, Math.PI * 2)
                ctx.fill()
            } else if (n === "bolt") {
                ctx.beginPath()
                ctx.moveTo(13.5, 2.5)
                ctx.lineTo(5.5, 13.5)
                ctx.lineTo(11.5, 13.5)
                ctx.lineTo(10.5, 21.5)
                ctx.lineTo(18.5, 10.5)
                ctx.lineTo(12.5, 10.5)
                ctx.closePath()
                ctx.fill()
            } else if (n === "stop") {
                ctx.beginPath()
                ctx.roundedRect(6, 6, 12, 12, 2.8, 2.8)
                ctx.fill()
            } else if (n === "play") {
                ctx.beginPath()
                ctx.moveTo(7, 4.8)
                ctx.lineTo(19, 12)
                ctx.lineTo(7, 19.2)
                ctx.closePath()
                ctx.fill()
            } else if (n === "search") {
                ctx.beginPath()
                ctx.arc(10.8, 10.8, 6.4, 0, Math.PI * 2)
                ctx.stroke()
                ctx.beginPath()
                ctx.moveTo(15.6, 15.6)
                ctx.lineTo(20.5, 20.5)
                ctx.stroke()
            } else if (n === "chevronRight") {
                ctx.beginPath()
                ctx.moveTo(9, 6)
                ctx.lineTo(15, 12)
                ctx.lineTo(9, 18)
                ctx.stroke()
            } else if (n === "plus") {
                ctx.beginPath()
                ctx.moveTo(12, 5)
                ctx.lineTo(12, 19)
                ctx.moveTo(5, 12)
                ctx.lineTo(19, 12)
                ctx.stroke()
            } else if (n === "refresh") {
                ctx.beginPath()
                ctx.arc(12, 12, 7.5, 0.35 * Math.PI, 1.9 * Math.PI)
                ctx.stroke()
                ctx.beginPath()
                ctx.moveTo(19.5, 5.5)
                ctx.lineTo(19.5, 10)
                ctx.lineTo(15, 10)
                ctx.stroke()
            } else if (n === "trash") {
                ctx.beginPath()
                ctx.moveTo(4.5, 7)
                ctx.lineTo(19.5, 7)
                ctx.moveTo(9.5, 4)
                ctx.lineTo(14.5, 4)
                ctx.moveTo(6.8, 7)
                ctx.lineTo(7.8, 19.5)
                ctx.lineTo(16.2, 19.5)
                ctx.lineTo(17.2, 7)
                ctx.stroke()
            } else if (n === "sliders") {
                ctx.beginPath()
                ctx.moveTo(6, 4)
                ctx.lineTo(6, 20)
                ctx.moveTo(12, 4)
                ctx.lineTo(12, 20)
                ctx.moveTo(18, 4)
                ctx.lineTo(18, 20)
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(6, 9, 2.3, 0, Math.PI * 2)
                ctx.arc(12, 15, 2.3, 0, Math.PI * 2)
                ctx.arc(18, 10, 2.3, 0, Math.PI * 2)
                ctx.fill()
            } else if (n === "arrowLeft") {
                ctx.beginPath()
                ctx.moveTo(15, 6)
                ctx.lineTo(9, 12)
                ctx.lineTo(15, 18)
                ctx.stroke()
            } else if (n === "swap") {
                ctx.beginPath()
                ctx.moveTo(4, 9)
                ctx.lineTo(20, 9)
                ctx.lineTo(16.5, 5.5)
                ctx.moveTo(20, 15)
                ctx.lineTo(4, 15)
                ctx.lineTo(7.5, 18.5)
                ctx.stroke()
            } else if (n === "bento") {
                // Four game-inspired geometric micro-glyphs for All Games dock slot
                ctx.beginPath()
                ctx.moveTo(5.5, 5.5)
                ctx.lineTo(9.5, 9.5)
                ctx.moveTo(9.5, 5.5)
                ctx.lineTo(5.5, 9.5)
                ctx.moveTo(16.5, 5.2)
                ctx.lineTo(19.2, 9.8)
                ctx.lineTo(13.8, 9.8)
                ctx.closePath()
                ctx.roundedRect(5.2, 14.2, 4.6, 4.6, 1, 1)
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(16.5, 16.5, 2.5, 0, Math.PI * 2)
                ctx.stroke()
            }
        }
    }
}
