import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A round, flat button with a small vector glyph, drawn here so it looks the
// same with any font: play, pause, star, starOutline, dice, speaker, muted, list, pin, gear.
RoundButton {
    id: control
    property string glyph: "play"
    property color glyphColor: Material.foreground
    property real glyphSize: 16
    property string tip: ""

    flat: true
    implicitWidth: 40
    implicitHeight: 40
    padding: 0
    focusPolicy: Qt.NoFocus

    ToolTip.visible: tip !== "" && hovered
    ToolTip.text: tip
    ToolTip.delay: 500

    contentItem: Item {
        Canvas {
            id: canvas
            anchors.centerIn: parent
            width: control.glyphSize
            height: control.glyphSize
            property string glyph: control.glyph
            property color color: control.glyphColor
            onGlyphChanged: requestPaint()
            onColorChanged: requestPaint()
            onPaint: {
                var ctx = getContext("2d")
                ctx.reset()
                var w = width, h = height
                ctx.fillStyle = color
                ctx.strokeStyle = color
                ctx.lineWidth = Math.max(1.4, w * 0.09)
                ctx.lineJoin = "round"
                ctx.lineCap = "round"
                function star(fill) {
                    ctx.beginPath()
                    for (var i = 0; i < 10; i++) {
                        var r = i % 2 === 0 ? w * 0.48 : w * 0.2
                        var a = -Math.PI / 2 + i * Math.PI / 5
                        var x = w / 2 + r * Math.cos(a), y = h * 0.54 + r * Math.sin(a)
                        if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y)
                    }
                    ctx.closePath()
                    if (fill) ctx.fill(); else ctx.stroke()
                }
                function speaker() {
                    ctx.beginPath()
                    ctx.moveTo(w * 0.08, h * 0.36); ctx.lineTo(w * 0.3, h * 0.36); ctx.lineTo(w * 0.55, h * 0.12)
                    ctx.lineTo(w * 0.55, h * 0.88); ctx.lineTo(w * 0.3, h * 0.64); ctx.lineTo(w * 0.08, h * 0.64)
                    ctx.closePath(); ctx.fill()
                }
                switch (glyph) {
                case "play":
                    ctx.beginPath(); ctx.moveTo(w * 0.22, h * 0.1); ctx.lineTo(w * 0.9, h * 0.5); ctx.lineTo(w * 0.22, h * 0.9)
                    ctx.closePath(); ctx.fill(); break
                case "pause":
                    ctx.fillRect(w * 0.18, h * 0.12, w * 0.22, h * 0.76); ctx.fillRect(w * 0.6, h * 0.12, w * 0.22, h * 0.76); break
                case "star": star(true); break
                case "starOutline": star(false); break
                case "dice":
                    ctx.beginPath(); ctx.roundedRect(w * 0.08, h * 0.08, w * 0.84, h * 0.84, w * 0.18, w * 0.18); ctx.stroke()
                    var dots = [[0.32, 0.32], [0.68, 0.68], [0.5, 0.5], [0.68, 0.32], [0.32, 0.68]]
                    for (var d = 0; d < dots.length; d++) { ctx.beginPath(); ctx.arc(w * dots[d][0], h * dots[d][1], w * 0.07, 0, Math.PI * 2); ctx.fill() }
                    break
                case "speaker":
                    speaker()
                    ctx.beginPath(); ctx.arc(w * 0.55, h * 0.5, w * 0.24, -0.9, 0.9); ctx.stroke()
                    ctx.beginPath(); ctx.arc(w * 0.55, h * 0.5, w * 0.4, -0.9, 0.9); ctx.stroke()
                    break
                case "list":
                    for (var l = 0; l < 3; l++) {
                        var ly = h * (0.2 + l * 0.3)
                        ctx.beginPath(); ctx.arc(w * 0.12, ly, w * 0.07, 0, Math.PI * 2); ctx.fill()
                        ctx.beginPath(); ctx.moveTo(w * 0.32, ly); ctx.lineTo(w * 0.92, ly); ctx.stroke()
                    }
                    break
                case "pin":
                    ctx.beginPath()
                    ctx.arc(w * 0.5, h * 0.38, w * 0.3, Math.PI * 0.85, Math.PI * 2.15)
                    ctx.lineTo(w * 0.5, h * 0.95)
                    ctx.closePath(); ctx.stroke()
                    ctx.beginPath(); ctx.arc(w * 0.5, h * 0.38, w * 0.1, 0, Math.PI * 2); ctx.fill()
                    break
                case "gear":
                    ctx.beginPath()
                    for (var t = 0; t < 8; t++) {
                        var a0 = t * Math.PI / 4
                        ctx.moveTo(w / 2 + Math.cos(a0) * w * 0.3, h / 2 + Math.sin(a0) * h * 0.3)
                        ctx.lineTo(w / 2 + Math.cos(a0) * w * 0.46, h / 2 + Math.sin(a0) * h * 0.46)
                    }
                    ctx.stroke()
                    ctx.beginPath(); ctx.arc(w / 2, h / 2, w * 0.3, 0, Math.PI * 2); ctx.stroke()
                    ctx.beginPath(); ctx.arc(w / 2, h / 2, w * 0.1, 0, Math.PI * 2); ctx.fill()
                    break
                case "muted":
                    speaker()
                    ctx.beginPath(); ctx.moveTo(w * 0.68, h * 0.34); ctx.lineTo(w * 0.94, h * 0.66)
                    ctx.moveTo(w * 0.94, h * 0.34); ctx.lineTo(w * 0.68, h * 0.66); ctx.stroke()
                    break
                }
            }
        }
    }
}
