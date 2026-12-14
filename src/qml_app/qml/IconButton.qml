import QtQuick
import QtQuick.Controls

// Toolbar button with a drawn icon: "play", "stop" or "clear" (broom).
ToolButton {
    id: control
    property string kind: "play"
    property string tip: ""
    implicitWidth: 40
    implicitHeight: 36
    ToolTip.visible: hovered && tip.length > 0
    ToolTip.text: tip

    contentItem: Canvas {
        id: canvas
        property bool active: control.enabled
        onActiveChanged: requestPaint()
        Component.onCompleted: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const w = width, h = height, s = Math.min(w, h) * 0.62
            const x0 = (w - s) / 2, y0 = (h - s) / 2
            if (control.kind === "play") {
                ctx.fillStyle = active ? "#606060" : "#b8b8b8"
                ctx.beginPath()
                ctx.moveTo(x0 + s * 0.12, y0)
                ctx.lineTo(x0 + s, y0 + s / 2)
                ctx.lineTo(x0 + s * 0.12, y0 + s)
                ctx.closePath()
                ctx.fill()
            } else if (control.kind === "stop") {
                ctx.fillStyle = active ? "#111111" : "#b8b8b8"
                ctx.fillRect(x0 + s * 0.1, y0 + s * 0.1, s * 0.8, s * 0.8)
            } else {
                // broom: wooden handle, metal band, yellow bristles
                const cx = w / 2, b = Math.min(w, h) * 0.9, top = (h - b) / 2
                ctx.fillStyle = active ? "#b07a3c" : "#c9b59c"
                ctx.fillRect(cx - b * 0.06, top, b * 0.12, b * 0.5)
                ctx.fillStyle = "#8f8f8f"
                ctx.fillRect(cx - b * 0.18, top + b * 0.48, b * 0.36, b * 0.09)
                ctx.fillStyle = active ? "#f2c230" : "#ecdca0"
                ctx.beginPath()
                ctx.moveTo(cx - b * 0.18, top + b * 0.57)
                ctx.lineTo(cx + b * 0.18, top + b * 0.57)
                ctx.lineTo(cx + b * 0.27, top + b)
                ctx.lineTo(cx - b * 0.27, top + b)
                ctx.closePath()
                ctx.fill()
                ctx.strokeStyle = "#c99a12"
                ctx.lineWidth = 1
                for (let i = -2; i <= 2; ++i) {
                    ctx.beginPath()
                    ctx.moveTo(cx + i * b * 0.06, top + b * 0.62)
                    ctx.lineTo(cx + i * b * 0.1, top + b * 0.98)
                    ctx.stroke()
                }
            }
        }
    }
}
