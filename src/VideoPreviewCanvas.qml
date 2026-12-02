import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtMultimedia

Rectangle {
    id: root

    property url thumbUrl
    property int videoWidth: 0
    property int videoHeight: 0
    property var masks: []
    property bool maskMode: false
    property string selectedMaskId: ""
    property bool playing: false
    property bool hasVideoFrame: false
    property real currentSeconds: 0
    property bool interactive: true
    property color accentColor: "#FFD60A"

    // Live edit preview properties
    property bool flipHorizontal: false
    property int rotateDegrees: 0
    property string aspectRatio: "original"
    property string reframeMode: "crop"
    property real reframeOffset: 0.0
    property string overlayText: ""
    property string overlayPosition: "bottom"

    property alias videoOutput: liveVideoOutput

    signal togglePlayback()
    signal maskCreated(int x, int y, int w, int h)
    signal maskSelected(string maskId)
    signal maskRemoveRequested(string maskId)

    radius: Math.min(6, theme.radius)
    color: "#0b0b0d"
    border.width: root.maskMode ? 2 : 1
    border.color: root.maskMode ? root.accentColor : "#23232c"
    clip: true

    function isQuarterTurn() {
        var r = ((root.rotateDegrees % 360) + 360) % 360
        return r === 90 || r === 270
    }

    // Computes fitted stage dimensions (pre-transform) and visual bounding box (post-rotation)
    // inside contentArea so masks and aspect guides align accurately.
    function stageMetrics() {
        var cw = Math.max(1, contentArea.width)
        var ch = Math.max(1, contentArea.height)
        var vw = root.videoWidth > 0 ? root.videoWidth : cw
        var vh = root.videoHeight > 0 ? root.videoHeight : ch
        var effW = isQuarterTurn() ? vh : vw
        var effH = isQuarterTurn() ? vw : vh
        var scale = Math.min(cw / effW, ch / effH)
        var stageW = vw * scale
        var stageH = vh * scale
        var dispW = effW * scale
        var dispH = effH * scale
        return {
            stageX: (cw - stageW) * 0.5,
            stageY: (ch - stageH) * 0.5,
            stageW: stageW,
            stageH: stageH,
            dispX: (cw - dispW) * 0.5,
            dispY: (ch - dispH) * 0.5,
            dispW: dispW,
            dispH: dispH,
            scale: scale
        }
    }

    function targetAspectValue() {
        if (root.aspectRatio === "9:16") return 9.0 / 16.0
        if (root.aspectRatio === "4:5") return 4.0 / 5.0
        if (root.aspectRatio === "1:1") return 1.0
        if (root.aspectRatio === "16:9") return 16.0 / 9.0
        return 0.0
    }

    function aspectGuideRect() {
        var targetAR = targetAspectValue()
        var m = stageMetrics()
        if (targetAR <= 0 || m.dispW <= 2 || m.dispH <= 2)
            return { visible: false, x: 0, y: 0, w: 0, h: 0, dispX: m.dispX, dispY: m.dispY, dispW: m.dispW, dispH: m.dispH }

        if (root.reframeMode === "blur") {
            // Show target container proportion centered inside contentArea
            var cw = Math.max(1, contentArea.width)
            var ch = Math.max(1, contentArea.height)
            var bw, bh
            if (cw / ch > targetAR) {
                bh = ch - 8
                bw = bh * targetAR
            } else {
                bw = cw - 8
                bh = bw / targetAR
            }
            return {
                visible: true,
                x: (cw - bw) * 0.5,
                y: (ch - bh) * 0.5,
                w: bw,
                h: bh,
                dispX: m.dispX,
                dispY: m.dispY,
                dispW: m.dispW,
                dispH: m.dispH
            }
        }

        // Crop & Fill guide inside the displayed video rectangle shifted by reframeOffset
        var srcAR = m.dispW / m.dispH
        var gw = m.dispW
        var gh = m.dispH
        var gx = m.dispX
        var gy = m.dispY
        var off = Math.max(-1.0, Math.min(1.0, root.reframeOffset))
        if (srcAR > targetAR) {
            gw = m.dispH * targetAR
            gx = m.dispX + (m.dispW - gw) * (off + 1.0) * 0.5
        } else {
            gh = m.dispW / targetAR
            gy = m.dispY + (m.dispH - gh) * (off + 1.0) * 0.5
        }
        return {
            visible: true,
            x: gx,
            y: gy,
            w: gw,
            h: gh,
            dispX: m.dispX,
            dispY: m.dispY,
            dispW: m.dispW,
            dispH: m.dispH
        }
    }

    Item {
        id: contentArea
        anchors.fill: parent
        anchors.margins: 4

        // Transformed media + mask stage so flip/rotate preview matches FFmpeg order
        Item {
            id: mediaStage
            property var m: {
                var _w = contentArea.width
                var _h = contentArea.height
                var _r = root.rotateDegrees
                var _vw = root.videoWidth
                var _vh = root.videoHeight
                return root.stageMetrics()
            }
            x: m.stageX
            y: m.stageY
            width: m.stageW
            height: m.stageH

            transform: [
                Scale {
                    origin.x: mediaStage.width * 0.5
                    origin.y: mediaStage.height * 0.5
                    xScale: root.flipHorizontal ? -1 : 1
                },
                Rotation {
                    origin.x: mediaStage.width * 0.5
                    origin.y: mediaStage.height * 0.5
                    angle: root.rotateDegrees
                }
            ]

            Image {
                id: posterImage
                anchors.fill: parent
                source: root.thumbUrl
                fillMode: Image.Stretch
                smooth: true
                cache: false
                visible: !root.playing || !root.hasVideoFrame
            }

            VideoOutput {
                id: liveVideoOutput
                anchors.fill: parent
                fillMode: VideoOutput.PreserveAspectFit
                visible: root.playing || root.hasVideoFrame
            }

            // Existing delogo masks projected into source-pixel coordinates on the stage
            Repeater {
                model: root.masks
                delegate: Rectangle {
                    id: maskRect
                    property real sc: mediaStage.m.scale
                    property bool isSelected: modelData.id === root.selectedMaskId
                    property bool activeAtPlayhead: {
                        if (!modelData.hasTimeRange)
                            return true
                        if (!root.playing)
                            return true
                        return root.currentSeconds >= modelData.start && root.currentSeconds <= modelData.end
                    }

                    x: modelData.x * sc
                    y: modelData.y * sc
                    width: Math.max(8, modelData.w * sc)
                    height: Math.max(8, modelData.h * sc)
                    radius: Math.min(3, theme.radius)
                    color: isSelected
                        ? Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.30)
                        : Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, activeAtPlayhead ? 0.18 : 0.06)
                    border.width: isSelected ? 2 : 1
                    border.color: isSelected ? root.accentColor : Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, activeAtPlayhead ? 0.85 : 0.35)
                    z: isSelected ? 4 : 3

                    Label {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.margins: 3
                        text: "#" + (index + 1)
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        color: "#0e0e10"
                        padding: 2
                        background: Rectangle {
                            radius: 2
                            color: root.accentColor
                        }
                        visible: parent.width > 24 && parent.height > 18
                    }

                    MouseArea {
                        anchors.fill: parent
                        enabled: root.interactive
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(mouse) {
                            mouse.accepted = true
                            root.maskSelected(modelData.id)
                        }
                    }

                    // Quick remove handle on selected mask
                    Rectangle {
                        visible: maskRect.isSelected && root.interactive
                        width: 18
                        height: 18
                        radius: 9
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: -6
                        color: "#d93025"
                        border.color: "#0e0e10"
                        border.width: 1
                        z: 6

                        Label {
                            anchors.centerIn: parent
                            text: "×"
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            color: "#ffffff"
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: function(mouse) {
                                mouse.accepted = true
                                root.maskRemoveRequested(modelData.id)
                            }
                        }
                    }
                }
            }
        }

        // Subtle live aspect ratio reframe guide overlay
        Item {
            id: aspectGuideOverlay
            anchors.fill: parent
            z: 5
            property var g: {
                var _w = contentArea.width
                var _h = contentArea.height
                var _ar = root.aspectRatio
                var _rm = root.reframeMode
                var _ro = root.reframeOffset
                var _rot = root.rotateDegrees
                return root.aspectGuideRect()
            }
            visible: g.visible

            // Dimmed outer crop bands when in Crop & Fill mode
            Rectangle {
                visible: root.reframeMode === "crop"
                x: aspectGuideOverlay.g.dispX
                y: aspectGuideOverlay.g.dispY
                width: Math.max(0, aspectGuideOverlay.g.x - aspectGuideOverlay.g.dispX)
                height: aspectGuideOverlay.g.dispH
                color: "#8808080c"
            }
            Rectangle {
                visible: root.reframeMode === "crop"
                x: aspectGuideOverlay.g.x + aspectGuideOverlay.g.w
                y: aspectGuideOverlay.g.dispY
                width: Math.max(0, (aspectGuideOverlay.g.dispX + aspectGuideOverlay.g.dispW) - (aspectGuideOverlay.g.x + aspectGuideOverlay.g.w))
                height: aspectGuideOverlay.g.dispH
                color: "#8808080c"
            }
            Rectangle {
                visible: root.reframeMode === "crop"
                x: aspectGuideOverlay.g.x
                y: aspectGuideOverlay.g.dispY
                width: aspectGuideOverlay.g.w
                height: Math.max(0, aspectGuideOverlay.g.y - aspectGuideOverlay.g.dispY)
                color: "#8808080c"
            }
            Rectangle {
                visible: root.reframeMode === "crop"
                x: aspectGuideOverlay.g.x
                y: aspectGuideOverlay.g.y + aspectGuideOverlay.g.h
                width: aspectGuideOverlay.g.w
                height: Math.max(0, (aspectGuideOverlay.g.dispY + aspectGuideOverlay.g.dispH) - (aspectGuideOverlay.g.y + aspectGuideOverlay.g.h))
                color: "#8808080c"
            }

            // Target aspect frame border + badge
            Rectangle {
                x: aspectGuideOverlay.g.x
                y: aspectGuideOverlay.g.y
                width: aspectGuideOverlay.g.w
                height: aspectGuideOverlay.g.h
                color: "transparent"
                border.color: Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.85)
                border.width: 1.5

                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 6
                    radius: Math.min(4, theme.radius)
                    color: "#cc111116"
                    border.color: Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.6)
                    border.width: 1
                    implicitWidth: arLbl.implicitWidth + 10
                    implicitHeight: 20

                    Label {
                        id: arLbl
                        anchors.centerIn: parent
                        text: root.reframeMode === "blur"
                            ? qsTr("%1 · Blur").arg(root.aspectRatio)
                            : root.aspectRatio
                        font.pixelSize: 10
                        font.family: "monospace"
                        color: root.accentColor
                    }
                }
            }
        }

        // Live text overlay preview hint
        Rectangle {
            visible: root.overlayText.trim() !== ""
            z: 6
            anchors.horizontalCenter: parent.horizontalCenter
            y: {
                if (root.overlayPosition === "top") return 14
                if (root.overlayPosition === "center") return (contentArea.height - height) * 0.5
                return Math.max(14, contentArea.height - height - 18)
            }
            radius: Math.min(4, theme.radius)
            color: "#88000000"
            implicitWidth: Math.min(contentArea.width - 24, previewTextLbl.implicitWidth + 16)
            implicitHeight: previewTextLbl.implicitHeight + 8

            Label {
                id: previewTextLbl
                anchors.centerIn: parent
                width: Math.min(implicitWidth, contentArea.width - 40)
                horizontalAlignment: Text.AlignHCenter
                text: root.overlayText.trim()
                font.pixelSize: 13
                font.weight: Font.Bold
                color: "#ffffff"
                elide: Text.ElideRight
            }
        }

        // In-progress drag rectangle while drawing a mask
        Rectangle {
            id: draftRect
            visible: drawArea.dragging
            x: Math.min(drawArea.startX, drawArea.curX)
            y: Math.min(drawArea.startY, drawArea.curY)
            width: Math.abs(drawArea.curX - drawArea.startX)
            height: Math.abs(drawArea.curY - drawArea.startY)
            color: Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.24)
            border.width: 2
            border.color: root.accentColor
            z: 7
        }

        MouseArea {
            id: drawArea
            anchors.fill: parent
            enabled: root.interactive
            hoverEnabled: true
            preventStealing: true
            cursorShape: root.maskMode ? Qt.CrossCursor : Qt.PointingHandCursor
            z: 2

            property bool dragging: false
            property real startX: 0
            property real startY: 0
            property real curX: 0
            property real curY: 0

            onPressed: function(mouse) {
                if (!root.maskMode)
                    return
                var m = mediaStage.m
                startX = Math.max(m.dispX, Math.min(m.dispX + m.dispW, mouse.x))
                startY = Math.max(m.dispY, Math.min(m.dispY + m.dispH, mouse.y))
                curX = startX
                curY = startY
                dragging = true
            }

            onPositionChanged: function(mouse) {
                if (!dragging)
                    return
                var m = mediaStage.m
                curX = Math.max(m.dispX, Math.min(m.dispX + m.dispW, mouse.x))
                curY = Math.max(m.dispY, Math.min(m.dispY + m.dispH, mouse.y))
            }

            onReleased: {
                if (!root.maskMode) {
                    root.togglePlayback()
                    return
                }
                if (!dragging)
                    return
                dragging = false

                var rw = Math.abs(curX - startX)
                var rh = Math.abs(curY - startY)
                if (rw < 6 || rh < 6) {
                    root.maskSelected("")
                    return
                }

                // Map dragged corners into mediaStage local coordinates so masks stay exact even if flipped/rotated.
                var p1 = mediaStage.mapFromItem(drawArea, startX, startY)
                var p2 = mediaStage.mapFromItem(drawArea, curX, curY)
                var sc = mediaStage.m.scale
                if (sc <= 0)
                    return

                var px = Math.round(Math.min(p1.x, p2.x) / sc)
                var py = Math.round(Math.min(p1.y, p2.y) / sc)
                var pw = Math.round(Math.abs(p2.x - p1.x) / sc)
                var ph = Math.round(Math.abs(p2.y - p1.y) / sc)
                root.maskCreated(px, py, pw, ph)
            }
        }
    }

    // Subtle floating badge when mask drawing mode is active
    Rectangle {
        visible: root.maskMode
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: 8
        radius: Math.min(4, theme.radius)
        color: "#dd111116"
        border.color: root.accentColor
        border.width: 1
        implicitWidth: maskHint.implicitWidth + 16
        implicitHeight: 24
        z: 8

        Label {
            id: maskHint
            anchors.centerIn: parent
            text: qsTr("Drag over logo or captions to mask · Esc to exit")
            font.pixelSize: 11
            color: "#f4f4f6"
        }
    }

    // Subtle playback indicator in bottom-left corner
    Rectangle {
        visible: !root.maskMode && (root.playing || drawArea.containsMouse)
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 10
        radius: Math.min(4, theme.radius)
        color: "#cc111116"
        border.color: "#32323e"
        border.width: 1
        implicitWidth: playBadge.implicitWidth + 16
        implicitHeight: 24
        z: 7

        Label {
            id: playBadge
            anchors.centerIn: parent
            text: root.playing ? qsTr("■ Stop (P)") : qsTr("▶ Preview Synced (P)")
            font.pixelSize: 11
            color: root.playing ? root.accentColor : "#e6e6eb"
        }
    }
}
