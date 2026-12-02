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

    // Computes the exact PreserveAspectFit rectangle inside the container so
    // drawn masks map 1:1 to source video pixels regardless of letterboxing.
    function videoDisplayRect() {
        var cw = Math.max(1, contentArea.width)
        var ch = Math.max(1, contentArea.height)
        var vw = root.videoWidth > 0 ? root.videoWidth : cw
        var vh = root.videoHeight > 0 ? root.videoHeight : ch
        var scale = Math.min(cw / vw, ch / vh)
        var dw = vw * scale
        var dh = vh * scale
        return {
            x: (cw - dw) * 0.5,
            y: (ch - dh) * 0.5,
            w: dw,
            h: dh,
            scale: scale
        }
    }

    Item {
        id: contentArea
        anchors.fill: parent
        anchors.margins: 4

        Image {
            id: posterImage
            anchors.fill: parent
            source: root.thumbUrl
            fillMode: Image.PreserveAspectFit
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

        // Existing delogo masks projected into display coordinates
        Repeater {
            model: root.masks
            delegate: Rectangle {
                id: maskRect
                property var r: {
                    var _w = contentArea.width
                    var _h = contentArea.height
                    return root.videoDisplayRect()
                }
                property bool isSelected: modelData.id === root.selectedMaskId
                property bool activeAtPlayhead: {
                    if (!modelData.hasTimeRange)
                        return true
                    if (!root.playing)
                        return true
                    return root.currentSeconds >= modelData.start && root.currentSeconds <= modelData.end
                }

                x: r.x + modelData.x * r.scale
                y: r.y + modelData.y * r.scale
                width: Math.max(8, modelData.w * r.scale)
                height: Math.max(8, modelData.h * r.scale)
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
            z: 5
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
                var r = root.videoDisplayRect()
                startX = Math.max(r.x, Math.min(r.x + r.w, mouse.x))
                startY = Math.max(r.y, Math.min(r.y + r.h, mouse.y))
                curX = startX
                curY = startY
                dragging = true
            }

            onPositionChanged: function(mouse) {
                if (!dragging)
                    return
                var r = root.videoDisplayRect()
                curX = Math.max(r.x, Math.min(r.x + r.w, mouse.x))
                curY = Math.max(r.y, Math.min(r.y + r.h, mouse.y))
            }

            onReleased: {
                if (!root.maskMode) {
                    root.togglePlayback()
                    return
                }
                if (!dragging)
                    return
                dragging = false

                var rx = Math.min(startX, curX)
                var ry = Math.min(startY, curY)
                var rw = Math.abs(curX - startX)
                var rh = Math.abs(curY - startY)
                if (rw < 6 || rh < 6) {
                    root.maskSelected("")
                    return
                }

                var r = root.videoDisplayRect()
                if (r.scale <= 0)
                    return

                var px = Math.round((rx - r.x) / r.scale)
                var py = Math.round((ry - r.y) / r.scale)
                var pw = Math.round(rw / r.scale)
                var ph = Math.round(rh / r.scale)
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
