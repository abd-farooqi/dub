import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Rectangle {
    id: root

    property var peaks: []
    property bool loading: false
    property real duration: 0
    property real startOffset: 0
    property real windowDuration: 0
    property real playheadSeconds: -1
    property bool interactive: true
    property color accentColor: "#FFD60A"

    signal scrubTo(real seconds)

    radius: Math.min(6, theme.radius)
    color: "#0b0b0d"
    border.color: dragArea.pressed ? root.accentColor : "#262630"
    border.width: 1
    clip: true

    onPeaksChanged: waveCanvas.requestPaint()
    onDurationChanged: waveCanvas.requestPaint()
    onStartOffsetChanged: waveCanvas.requestPaint()
    onWindowDurationChanged: waveCanvas.requestPaint()
    onPlayheadSecondsChanged: waveCanvas.requestPaint()
    onAccentColorChanged: waveCanvas.requestPaint()
    onWidthChanged: waveCanvas.requestPaint()
    onHeightChanged: waveCanvas.requestPaint()

    Canvas {
        id: waveCanvas
        anchors.fill: parent
        anchors.margins: 4

        onPaint: {
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)

            var w = width
            var h = height
            if (w <= 2 || h <= 2)
                return

            var dur = root.duration > 0 ? root.duration : 1
            var startRatio = Math.max(0, Math.min(1, root.startOffset / dur))
            var winLen = root.windowDuration > 0 ? root.windowDuration : 0
            var endRatio = winLen > 0 ? Math.min(1, (root.startOffset + winLen) / dur) : startRatio

            // Highlight active clip window that will be mapped onto the target video.
            if (winLen > 0) {
                var wx = startRatio * w
                var ww = Math.max(2, (endRatio - startRatio) * w)
                ctx.fillStyle = Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.14)
                ctx.fillRect(wx, 0, ww, h)
            }

            // Center baseline
            ctx.fillStyle = "#1f1f27"
            ctx.fillRect(0, Math.floor(h / 2), w, 1)

            // Draw waveform peak bars
            var list = root.peaks
            var count = list ? list.length : 0
            if (count > 0) {
                var step = w / count
                var barW = Math.max(1.5, step - 1.2)
                for (var i = 0; i < count; i++) {
                    var amp = Number(list[i])
                    if (isNaN(amp)) amp = 0.05
                    var barH = Math.max(3, amp * (h - 10))
                    var x = i * step
                    var y = (h - barH) * 0.5
                    var barRatio = (i + 0.5) / count

                    var inWindow = winLen > 0
                        ? (barRatio >= startRatio && barRatio <= endRatio)
                        : (barRatio >= startRatio)

                    ctx.fillStyle = inWindow ? root.accentColor : "#424250"
                    ctx.fillRect(x, y, barW, barH)
                }
            }

            // Start offset marker line
            var startX = Math.max(1, Math.min(w - 2, startRatio * w))
            ctx.fillStyle = root.accentColor
            ctx.fillRect(startX - 1, 0, 2, h)

            // Live playback head
            if (root.playheadSeconds >= 0 && root.duration > 0) {
                var playRatio = Math.max(0, Math.min(1, root.playheadSeconds / dur))
                var playX = playRatio * w
                ctx.fillStyle = "#ffffff"
                ctx.fillRect(playX - 1, 0, 2, h)
            }
        }
    }

    Label {
        anchors.centerIn: parent
        visible: root.loading || (!root.peaks || root.peaks.length === 0)
        text: root.loading ? qsTr("Analyzing waveform…") : qsTr("Click or drag to set audio start")
        font.pixelSize: 11
        color: "#6f6f7b"
    }

    MouseArea {
        id: dragArea
        anchors.fill: parent
        enabled: root.interactive && root.duration > 0.5
        preventStealing: true
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

        function emitForX(mx) {
            if (width <= 0 || root.duration <= 0)
                return
            var ratio = Math.max(0, Math.min(1, (mx - 4) / Math.max(1, width - 8)))
            root.scrubTo(ratio * root.duration)
        }

        onPressed: function(mouse) { emitForX(mouse.x) }
        onPositionChanged: function(mouse) {
            if (pressed)
                emitForX(mouse.x)
        }
    }
}
