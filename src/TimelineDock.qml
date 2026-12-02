import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root

    property real playheadSec: 0.0
    property real totalDuration: 1.0
    property bool usingRenderedPreview: false
    property string selectedFxLayerId: ""
    property int selectedClipIndex: -1

    // Zoom & direct-manipulation drag state (live preview at 60fps; commit once on release)
    property real zoomFactor: 1.0
    property bool edgeDragging: false
    property bool dropDragging: false
    property int dragClipIndex: -1
    property real dragBaseSafeDur: 1.0
    property real dragStartDur: 0.5
    property real dragStartNextDur: 0.5
    property real dragPreviewDur: 0.5
    property real dragPreviewDelta: 0.0
    property bool dragRollMode: false
    property real edgeDragSec: 0.0
    property string edgeDragLabel: ""
    property int hoveredEdgeIndex: -1
    property int hoveredClipIndex: -1
    property int reorderFromIndex: -1
    property int reorderTargetIndex: -1

    signal seekRequested(real seconds)
    signal addMusicRequested()
    signal openAudioTabRequested()

    readonly property int headerWidth: 136
    readonly property int laneInset: 3
    readonly property real safeDur: Math.max(0.2, root.totalDuration)
    readonly property bool isTimingDragging: root.edgeDragging || root.dropDragging
    readonly property real displaySafeDur: root.isTimingDragging ? Math.max(0.2, root.dragBaseSafeDur) : root.safeDur
    readonly property real playheadFrac: Math.max(0.0, Math.min(1.0, root.playheadSec / root.displaySafeDur))
    readonly property bool multiClipMode: backend.hasPhotos || backend.clipCount > 1
    readonly property real liveDropSec: {
        if (root.isTimingDragging && backend.hookEnabled && (root.dropDragging || root.dragClipIndex === 0))
            return root.dragPreviewDur
        return backend.beatDropSec
    }
    readonly property real dropFrac: Math.max(0.0, Math.min(1.0, root.liveDropSec / root.displaySafeDur))
    readonly property int effectiveClipIndex: {
        var list = backend.clips
        if (!list || list.length === 0)
            return -1
        if (root.selectedClipIndex >= 0 && root.selectedClipIndex < list.length)
            return root.selectedClipIndex
        return root.activeClipAtPlayhead()
    }
    readonly property var effectiveClipObj: {
        var list = backend.clips
        var idx = root.effectiveClipIndex
        if (!list || idx < 0 || idx >= list.length)
            return null
        return list[idx]
    }

    radius: theme.radius
    color: "#141418"
    border.color: "#262630"
    border.width: 1
    clip: true

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    function formatShortSec(sec) {
        var _ = translator.language
        if (sec < 60.0)
            return sec.toLocaleString(Qt.locale(), 'f', 1) + "s"
        return backend.formatTime(sec)
    }

    function clipVisualStart(item) {
        if (!item) return 0.0
        var vs = Number(item.visualStartSec)
        if (!isNaN(vs)) return vs
        var s = Number(item.startSec)
        return isNaN(s) ? 0.0 : s
    }

    function clipVisualEnd(item) {
        if (!item) return 0.0
        var ve = Number(item.endSec)
        if (!isNaN(ve)) return ve
        var d = Math.max(0.08, Number(item.duration) || 0.5)
        return root.clipVisualStart(item) + d
    }

    function liveClipStart(idx, item) {
        var baseStart = root.clipVisualStart(item)
        if (!root.isTimingDragging || root.dragClipIndex < 0)
            return baseStart
        if (root.dragRollMode) {
            if (idx === root.dragClipIndex + 1)
                return Math.max(0.0, baseStart + root.dragPreviewDelta)
            return baseStart
        }
        if (idx > root.dragClipIndex)
            return Math.max(0.0, baseStart + root.dragPreviewDelta)
        return baseStart
    }

    function liveClipEnd(idx, item) {
        var baseEnd = root.clipVisualEnd(item)
        if (!root.isTimingDragging || root.dragClipIndex < 0)
            return baseEnd
        if (root.dragRollMode) {
            if (idx === root.dragClipIndex)
                return Math.max(root.liveClipStart(idx, item) + 0.04, baseEnd + root.dragPreviewDelta)
            return baseEnd
        }
        if (idx >= root.dragClipIndex)
            return Math.max(root.liveClipStart(idx, item) + 0.04, baseEnd + root.dragPreviewDelta)
        return baseEnd
    }

    function liveClipDuration(idx, item) {
        var baseDur = Math.max(0.08, Number(item ? item.duration : 0.5) || 0.5)
        if (!root.isTimingDragging || root.dragClipIndex < 0)
            return baseDur
        if (idx === root.dragClipIndex)
            return Math.max(0.08, root.dragPreviewDur)
        if (root.dragRollMode && idx === root.dragClipIndex + 1)
            return Math.max(0.08, root.dragStartNextDur - root.dragPreviewDelta)
        return baseDur
    }

    function clipBadgeText(idx) {
        return (backend.hookEnabled && idx === 0) ? qsTr("HOOK") : ("#" + (idx + 1))
    }

    function activeClipAtPlayhead() {
        var list = backend.clips
        if (!list || list.length === 0)
            return -1
        var t = Math.max(0.0, root.playheadSec)
        var picked = 0
        for (var i = 0; i < list.length; i++) {
            var s = root.clipVisualStart(list[i])
            if (t >= s - 0.005)
                picked = i
            else
                break
        }
        return picked
    }

    function snapToNearestBeat(sec) {
        var beats = backend.beatTimestamps
        if (!beats || beats.length === 0)
            return sec
        var best = sec
        var bestDist = 0.06
        for (var i = 0; i < beats.length; i++) {
            var b = Number(beats[i])
            var d = Math.abs(b - sec)
            if (d < bestDist) {
                bestDist = d
                best = b
            }
        }
        return best
    }

    function dropIndexForX(xPos, trackW) {
        var list = backend.clips
        if (!list || list.length <= 1 || trackW <= 1)
            return 0
        var t = Math.max(0.0, Math.min(root.displaySafeDur, (xPos / trackW) * root.displaySafeDur))
        for (var i = 0; i < list.length; i++) {
            var s = root.clipVisualStart(list[i])
            var e = root.clipVisualEnd(list[i])
            if (t < (s + e) * 0.5)
                return i
        }
        return list.length - 1
    }

    component MiniActionBtn: Button {
        id: mbtn
        property bool accent: false
        implicitHeight: 22
        leftPadding: 7; rightPadding: 7; topPadding: 0; bottomPadding: 0
        contentItem: Label {
            text: mbtn.text
            font.pixelSize: 10
            font.weight: mbtn.accent ? Font.DemiBold : Font.Normal
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            color: !mbtn.enabled ? "#525260" : (mbtn.accent ? theme.accentForeground : "#d8d8e4")
        }
        background: Rectangle {
            radius: Math.min(3, theme.radius)
            color: !mbtn.enabled ? "#17171e"
                 : mbtn.accent ? theme.accent
                 : (mbtn.hovered ? "#2a2a38" : "#1e1e28")
            border.color: mbtn.accent ? theme.accent : "#30303e"
            border.width: 1
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 5

        // ====================================================================
        // TOP BAR: PHASE/TIME + SELECTED CLIP DIRECT CONTROLS + TIMELINE ZOOM
        // ====================================================================
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: false
            Layout.preferredHeight: 24
            Layout.minimumHeight: 24
            Layout.maximumHeight: 24
            spacing: 6

            // Left phase + time readout
            RowLayout {
                Layout.preferredWidth: root.headerWidth
                Layout.minimumWidth: root.headerWidth
                Layout.maximumWidth: root.headerWidth
                spacing: 5

                Rectangle {
                    visible: backend.hookEnabled && root.multiClipMode
                    radius: Math.min(3, theme.radius)
                    color: root.playheadSec < root.liveDropSec - 0.005 ? "#2b2412" : "#16261d"
                    border.color: root.playheadSec < root.liveDropSec - 0.005 ? theme.accent : "#34d399"
                    border.width: 1
                    implicitWidth: phaseLbl.implicitWidth + 8
                    implicitHeight: 17
                    Label {
                        id: phaseLbl
                        anchors.centerIn: parent
                        text: root.playheadSec < root.liveDropSec - 0.005 ? qsTr("HOOK") : qsTr("DROP")
                        font.pixelSize: 9
                        font.weight: Font.Bold
                        color: root.playheadSec < root.liveDropSec - 0.005 ? theme.accent : "#86efac"
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: {
                        var _ = translator.language
                        return root.playheadSec.toLocaleString(Qt.locale(), 'f', 2) + "s / " +
                               root.safeDur.toLocaleString(Qt.locale(), 'f', 1) + "s"
                    }
                    font.pixelSize: 10
                    font.family: "monospace"
                    color: "#9a9aa8"
                    elide: Text.ElideRight
                }
            }

            // Selected / active photo clip quick controls (always accessible even with 20+ photos!)
            RowLayout {
                visible: root.multiClipMode && root.effectiveClipObj !== null
                spacing: 4

                Rectangle {
                    radius: Math.min(3, theme.radius)
                    color: "#222015"
                    border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.5)
                    border.width: 1
                    implicitWidth: selClipLbl.implicitWidth + 10
                    implicitHeight: 20
                    Label {
                        id: selClipLbl
                        anchors.centerIn: parent
                        text: {
                            var _ = translator.language
                            if (!root.effectiveClipObj) return ""
                            var idx = root.effectiveClipIndex
                            var lbl = root.clipBadgeText(idx)
                            var durVal = root.liveClipDuration(idx, root.effectiveClipObj)
                            return lbl + " · " + durVal.toLocaleString(Qt.locale(), 'f', 2) + "s"
                        }
                        font.pixelSize: 10
                        font.family: "monospace"
                        font.weight: Font.DemiBold
                        color: theme.accent
                    }
                }

                MiniActionBtn {
                    text: "−0.1s"
                    enabled: !backend.exporting && root.effectiveClipObj !== null && root.effectiveClipObj.isImage && Number(root.effectiveClipObj.duration) > 0.09
                    onClicked: backend.setClipDuration(root.effectiveClipIndex, Math.max(0.08, Number(root.effectiveClipObj.duration) - 0.1))
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Shorten selected photo by 0.1s")
                }

                MiniActionBtn {
                    text: "+0.1s"
                    enabled: !backend.exporting && root.effectiveClipObj !== null && root.effectiveClipObj.isImage
                    onClicked: backend.setClipDuration(root.effectiveClipIndex, Math.min(30.0, Number(root.effectiveClipObj.duration) + 0.1))
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Extend selected photo by 0.1s")
                }

                MiniActionBtn {
                    text: qsTr("End at Playhead")
                    accent: true
                    enabled: !backend.exporting && root.effectiveClipObj !== null && root.effectiveClipObj.isImage &&
                             root.playheadSec > root.clipVisualStart(root.effectiveClipObj) + 0.05
                    onClicked: backend.setClipEndAtTime(root.effectiveClipIndex, root.playheadSec)
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Snap this photo's cut to the current playhead")
                }

                MiniActionBtn {
                    text: "‹"
                    enabled: !backend.exporting && root.effectiveClipIndex > 0
                    onClicked: {
                        var idx = root.effectiveClipIndex
                        backend.moveClip(idx, idx - 1)
                        root.selectedClipIndex = idx - 1
                    }
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Move photo earlier")
                }

                MiniActionBtn {
                    text: "›"
                    enabled: !backend.exporting && root.effectiveClipIndex >= 0 && root.effectiveClipIndex + 1 < backend.clipCount
                    onClicked: {
                        var idx = root.effectiveClipIndex
                        backend.moveClip(idx, idx + 1)
                        root.selectedClipIndex = idx + 1
                    }
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Move photo later")
                }

                MiniActionBtn {
                    visible: backend.clipCount > 1
                    text: "×"
                    enabled: !backend.exporting && root.effectiveClipIndex >= 0
                    onClicked: {
                        backend.removeClip(root.effectiveClipIndex)
                        root.selectedClipIndex = -1
                    }
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Remove selected photo")
                }

                Label {
                    visible: root.width >= 1060
                    text: qsTr("Drag any photo edge to match a beat (Shift+drag keeps later beats locked)")
                    font.pixelSize: 10
                    color: "#727282"
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Item { Layout.fillWidth: !root.multiClipMode || root.width < 1060 }

            // Timeline Zoom controls (so 17–30+ photos are wide and effortless to align!)
            RowLayout {
                spacing: 3
                MiniActionBtn {
                    text: "−"
                    enabled: root.zoomFactor > 1.05
                    onClicked: root.zoomFactor = Math.max(1.0, Math.round((root.zoomFactor / 1.5) * 10) / 10)
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Zoom out timeline")
                }
                MiniActionBtn {
                    text: root.zoomFactor <= 1.05 ? qsTr("Fit") : (root.zoomFactor.toFixed(1) + "×")
                    onClicked: root.zoomFactor = (root.zoomFactor <= 1.05 ? 2.5 : 1.0)
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Toggle timeline zoom")
                }
                MiniActionBtn {
                    text: "+"
                    enabled: root.zoomFactor < 5.9
                    onClicked: root.zoomFactor = Math.min(6.0, Math.round((root.zoomFactor * 1.5) * 10) / 10)
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Zoom in timeline to fine-tune beats")
                }
            }
        }

        // ====================================================================
        // MAIN TIMELINE BODY: FIXED LEFT HEADERS + ZOOMABLE SCROLLING LANES
        // ====================================================================
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8

            // LEFT FIXED TRACK HEADERS
            ColumnLayout {
                Layout.preferredWidth: root.headerWidth
                Layout.minimumWidth: root.headerWidth
                Layout.maximumWidth: root.headerWidth
                Layout.fillHeight: true
                spacing: 5

                // Spacer aligned with ruler row
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: 20
                    Layout.minimumHeight: 20
                    Layout.maximumHeight: 20
                }

                // Track 1 Header (Photos / Video)
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: 54
                    Layout.minimumHeight: 54
                    Layout.maximumHeight: 54
                    radius: Math.min(4, theme.radius)
                    color: "#1a1a22"
                    border.color: "#2a2a36"
                    border.width: 1

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 6
                        spacing: 2

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Label {
                                Layout.fillWidth: true
                                text: backend.hasPhotos
                                    ? qsTr("PHOTOS (%1)").arg(backend.clipCount)
                                    : qsTr("VIDEO")
                                font.pixelSize: 10
                                font.weight: Font.Bold
                                color: "#d6d6e0"
                                elide: Text.ElideRight
                            }
                            Button {
                                id: addMediaMiniBtn
                                text: "+"
                                enabled: !backend.exporting
                                implicitWidth: 20; implicitHeight: 20
                                leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                onClicked: backend.hasPhotos ? backend.pickPhotos() : backend.pickAdditionalClip()
                                ToolTip.visible: hovered
                                ToolTip.text: backend.hasPhotos ? qsTr("Add more photos") : qsTr("Append another clip")
                                contentItem: Label {
                                    text: addMediaMiniBtn.text; font.pixelSize: 13; font.weight: Font.Bold
                                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; color: "#f4f4f6"
                                }
                                background: Rectangle {
                                    radius: Math.min(3, theme.radius)
                                    color: addMediaMiniBtn.hovered ? "#30303e" : "#24242f"
                                }
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: {
                                var _ = translator.language
                                if (backend.hasPhotos && backend.clipCount > 1)
                                    return backend.aspectRatio !== "original" ? backend.aspectRatio : backend.videoResolution
                                return backend.videoName
                            }
                            font.pixelSize: 9
                            color: "#7e7e8c"
                            elide: Text.ElideMiddle
                        }
                    }
                }

                // Track 2 Header (Audio + Fine Start Offset Nudges)
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: 50
                    Layout.minimumHeight: 50
                    Layout.maximumHeight: 50
                    radius: Math.min(4, theme.radius)
                    color: "#1a1a22"
                    border.color: backend.hasAudio
                        ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.35)
                        : "#2a2a36"
                    border.width: 1

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 6
                        spacing: 2

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Label {
                                text: "♫"
                                font.pixelSize: 11
                                color: backend.hasAudio ? theme.accent : "#7e7e8c"
                            }
                            Label {
                                Layout.fillWidth: true
                                text: backend.hasAudio ? backend.audioName : qsTr("AUDIO")
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                                color: backend.hasAudio ? "#ececf4" : "#8e8e9c"
                                elide: Text.ElideMiddle
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: backend.hasAudio
                            spacing: 2

                            Label {
                                text: "@" + backend.formatTime(backend.audioStart)
                                font.pixelSize: 9
                                font.family: "monospace"
                                color: theme.accent
                            }

                            Item { Layout.fillWidth: true }

                            Rectangle {
                                width: 17; height: 15; radius: 2
                                color: minusOffArea.containsMouse ? "#2e2e3c" : "#22222c"
                                Label { anchors.centerIn: parent; text: "−"; font.pixelSize: 10; color: "#d4d4de" }
                                MouseArea {
                                    id: minusOffArea; anchors.fill: parent; hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor; enabled: !backend.exporting && backend.audioStart > 0
                                    onClicked: function(mouse) {
                                        backend.nudgeAudioStart((mouse.modifiers & Qt.ShiftModifier) ? -0.1 : -1.0)
                                    }
                                }
                                ToolTip.visible: minusOffArea.containsMouse
                                ToolTip.text: qsTr("Shift song earlier −1s (Shift: −0.1s)")
                            }
                            Rectangle {
                                width: 17; height: 15; radius: 2
                                color: plusOffArea.containsMouse ? "#2e2e3c" : "#22222c"
                                Label { anchors.centerIn: parent; text: "+"; font.pixelSize: 10; color: "#d4d4de" }
                                MouseArea {
                                    id: plusOffArea; anchors.fill: parent; hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor; enabled: !backend.exporting
                                    onClicked: function(mouse) {
                                        backend.nudgeAudioStart((mouse.modifiers & Qt.ShiftModifier) ? 0.1 : 1.0)
                                    }
                                }
                                ToolTip.visible: plusOffArea.containsMouse
                                ToolTip.text: qsTr("Shift song later +1s (Shift: +0.1s)")
                            }
                        }

                        Label {
                            visible: !backend.hasAudio
                            Layout.fillWidth: true
                            text: backend.videoHasAudio ? qsTr("Original") : qsTr("None")
                            font.pixelSize: 9
                            color: "#6f6f7d"
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            // RIGHT ZOOMABLE + SCROLLABLE TIMELINE TRACKS STACK
            Flickable {
                id: timelineScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: Math.max(width, Math.round(width * root.zoomFactor))
                contentHeight: height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                interactive: !root.isTimingDragging && root.reorderFromIndex < 0 && root.zoomFactor > 1.05

                ScrollBar.horizontal: ScrollBar {
                    policy: root.zoomFactor > 1.05 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                    height: 6
                }

                // Ctrl+Wheel zooms timeline; plain Wheel scrolls horizontally when zoomed
                WheelHandler {
                    onWheel: function(event) {
                        if (event.modifiers & Qt.ControlModifier) {
                            var factor = event.angleDelta.y > 0 ? 1.25 : 0.8
                            root.zoomFactor = Math.max(1.0, Math.min(6.0, Math.round(root.zoomFactor * factor * 10) / 10))
                            event.accepted = true
                        } else if (root.zoomFactor > 1.05) {
                            var maxX = Math.max(0, timelineScroll.contentWidth - timelineScroll.width)
                            timelineScroll.contentX = Math.max(0, Math.min(maxX, timelineScroll.contentX - event.angleDelta.y * 0.6))
                            event.accepted = true
                        }
                    }
                }

                Item {
                    id: timelineContent
                    width: timelineScroll.contentWidth
                    height: timelineScroll.height

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 5

                        // ----------------------------------------------------
                        // RULER + DRAGGABLE BEAT-DROP HANDLE
                        // ----------------------------------------------------
                        Item {
                            id: rulerTrack
                            Layout.fillWidth: true
                            Layout.fillHeight: false
                            Layout.preferredHeight: 20
                            Layout.minimumHeight: 20
                            Layout.maximumHeight: 20

                            Canvas {
                                id: rulerCanvas
                                anchors.fill: parent
                                onWidthChanged: requestPaint()
                                onHeightChanged: requestPaint()
                                Connections {
                                    target: root
                                    function onTotalDurationChanged() { rulerCanvas.requestPaint() }
                                    function onDisplaySafeDurChanged() { rulerCanvas.requestPaint() }
                                    function onZoomFactorChanged() { rulerCanvas.requestPaint() }
                                }
                                onPaint: {
                                    var ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)
                                    if (width < 20) return
                                    var inset = root.laneInset
                                    var usableW = Math.max(1, width - inset * 2)
                                    var dur = root.displaySafeDur
                                    var pxPerSec = usableW / dur
                                    var step = pxPerSec >= 120 ? 0.5 : (pxPerSec >= 45 ? 1.0 : (dur <= 20 ? 2.0 : 5.0))
                                    ctx.font = "10px monospace"
                                    ctx.textBaseline = "top"
                                    for (var t = 0; t <= dur + 0.001; t += step) {
                                        var x = Math.round(inset + (t / dur) * usableW)
                                        ctx.fillStyle = "#3c3c4a"
                                        ctx.fillRect(x, height - 6, 1, 6)
                                        if (x < width - 28) {
                                            ctx.fillStyle = "#6e6e7e"
                                            ctx.fillText((step < 1.0 ? t.toFixed(1) : t.toFixed(0)) + "s", x + 3, 2)
                                        }
                                    }
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                enabled: !backend.exporting && backend.hasVideo
                                cursorShape: Qt.PointingHandCursor
                                preventStealing: true
                                function scrub(mx) {
                                    var usableW = Math.max(1, width - root.laneInset * 2)
                                    var r = Math.max(0.0, Math.min(1.0, (mx - root.laneInset) / usableW))
                                    root.seekRequested(r * root.safeDur)
                                }
                                onPressed: function(mouse) { scrub(mouse.x) }
                                onPositionChanged: function(mouse) { if (pressed) scrub(mouse.x) }
                            }

                            // Draggable BEAT DROP handle pill on the ruler (live 60fps preview; commits once on release)
                            Rectangle {
                                id: dropHandle
                                objectName: "dropHandle"
                                visible: backend.hookEnabled && root.multiClipMode && root.safeDur > 0.2
                                z: 6
                                implicitWidth: dropHandleLbl.implicitWidth + 12
                                implicitHeight: 19
                                radius: Math.min(4, theme.radius)
                                y: 1
                                readonly property real centerX: root.laneInset + Math.max(1, rulerTrack.width - root.laneInset * 2) * root.dropFrac
                                x: Math.max(0, Math.min(rulerTrack.width - width, centerX - width * 0.5))
                                color: dropDrag.pressed ? Qt.lighter(theme.accent, 1.1) : theme.accent

                                Label {
                                    id: dropHandleLbl
                                    anchors.centerIn: parent
                                    text: {
                                        var _ = translator.language
                                        return "▼ " + qsTr("DROP") + " " + root.liveDropSec.toLocaleString(Qt.locale(), 'f', 2) + "s"
                                    }
                                    font.pixelSize: 9
                                    font.weight: Font.Bold
                                    color: theme.accentForeground
                                }

                                MouseArea {
                                    id: dropDrag
                                    anchors.fill: parent
                                    enabled: !backend.exporting
                                    cursorShape: Qt.SizeHorCursor
                                    preventStealing: true

                                    property real pressMappedX: 0.0
                                    property real startDropSec: 2.5
                                    property real pxPerSec: 100.0

                                    function resetDropDrag() {
                                        root.dropDragging = false
                                        root.dragClipIndex = -1
                                        root.dragRollMode = false
                                        root.dragPreviewDelta = 0.0
                                    }

                                    onPressed: function(mouse) {
                                        var mapped = mapToItem(rulerTrack, mouse.x, 0)
                                        var list = backend.clips
                                        var hasImgHook = list && list.length > 0 && !!list[0].isImage
                                        var nextImg = hasImgHook && list.length > 1 && !!list[1].isImage
                                        var canRoll = !!(mouse.modifiers & Qt.ShiftModifier) && nextImg
                                        var baseDur = root.safeDur
                                        var curDrop = hasImgHook
                                            ? Math.max(0.08, Number(list[0].duration) || backend.beatDropSec)
                                            : backend.beatDropSec

                                        pressMappedX = mapped.x
                                        startDropSec = curDrop
                                        pxPerSec = Math.max(12.0, Math.max(1, rulerTrack.width - root.laneInset * 2) / baseDur)

                                        if (hasImgHook)
                                            root.selectedClipIndex = 0
                                        root.dragClipIndex = hasImgHook ? 0 : -1
                                        root.dragBaseSafeDur = baseDur
                                        root.dragStartDur = curDrop
                                        root.dragStartNextDur = nextImg ? Math.max(0.08, Number(list[1].duration) || 0.5) : 0.0
                                        root.dragPreviewDur = curDrop
                                        root.dragPreviewDelta = 0.0
                                        root.dragRollMode = canRoll
                                        root.edgeDragSec = curDrop
                                        root.edgeDragLabel = ""
                                        root.dropDragging = true
                                    }

                                    onPositionChanged: function(mouse) {
                                        if (!pressed || !root.dropDragging) return
                                        var mapped = mapToItem(rulerTrack, mouse.x, 0)
                                        var deltaSec = (mapped.x - pressMappedX) / pxPerSec
                                        if (root.dragRollMode) {
                                            var minD = Math.max(0.08 - root.dragStartDur, root.dragStartNextDur - 30.0)
                                            var maxD = Math.min(30.0 - root.dragStartDur, root.dragStartNextDur - 0.08)
                                            var rawDrop = root.dragStartDur + Math.max(minD, Math.min(maxD, deltaSec))
                                            var snappedDrop = root.snapToNearestBeat(rawDrop)
                                            var d = Math.max(minD, Math.min(maxD, Math.round((snappedDrop - root.dragStartDur) * 100.0) / 100.0))
                                            root.dragPreviewDelta = d
                                            root.dragPreviewDur = root.dragStartDur + d
                                            root.edgeDragSec = root.dragPreviewDur
                                        } else {
                                            var rawNext = Math.max(0.08, Math.min(30.0, startDropSec + deltaSec))
                                            var snapped = root.snapToNearestBeat(rawNext)
                                            var nextSec = Math.max(0.08, Math.min(30.0, Math.round(snapped * 100.0) / 100.0))
                                            root.dragPreviewDur = nextSec
                                            root.dragPreviewDelta = nextSec - startDropSec
                                            root.edgeDragSec = nextSec
                                        }
                                    }

                                    onReleased: {
                                        if (!root.dropDragging) return
                                        var isRoll = root.dragRollMode
                                        var delta = root.dragPreviewDelta
                                        var nextSec = root.dragPreviewDur
                                        var origSec = startDropSec
                                        resetDropDrag()
                                        if (isRoll) {
                                            if (Math.abs(delta) >= 0.005)
                                                backend.rollClipBoundary(0, delta)
                                        } else {
                                            if (Math.abs(nextSec - origSec) >= 0.005)
                                                backend.beatDropSec = nextSec
                                        }
                                    }

                                    onCanceled: {
                                        resetDropDrag()
                                    }
                                }
                            }
                        }

                        // ----------------------------------------------------
                        // TRACK 1 LANE: DRAGGABLE CLIPS OR SINGLE VIDEO TRIM
                        // ----------------------------------------------------
                        Rectangle {
                            id: visualLane
                            Layout.fillWidth: true
                            Layout.fillHeight: false
                            Layout.preferredHeight: 54
                            Layout.minimumHeight: 54
                            Layout.maximumHeight: 54
                            radius: Math.min(4, theme.radius)
                            color: "#0e0e12"
                            border.color: visualDrop.containsDrag ? theme.accent : "#24242e"
                            border.width: 1
                            clip: true

                            DropArea {
                                id: visualDrop
                                anchors.fill: parent
                                onDropped: function(drop) {
                                    if (drop.hasUrls && drop.urls.length > 0) {
                                        var list = []
                                        for (var i = 0; i < drop.urls.length; i++)
                                            list.push(drop.urls[i].toString())
                                        backend.addClips(list)
                                    }
                                }
                            }

                            // A. Multi-Clip / Photo Montage Proportional Blocks with Persistent Cut-Edge & Reorder Overlay!
                            Item {
                                id: clipsContainer
                                anchors.fill: parent
                                anchors.margins: root.laneInset
                                visible: root.multiClipMode

                                Repeater {
                                    model: backend.clips
                                    delegate: Rectangle {
                                        id: clipBlock
                                        readonly property bool isHook: backend.hookEnabled && index === 0
                                        readonly property real cStart: root.liveClipStart(index, modelData)
                                        readonly property real cEnd: root.liveClipEnd(index, modelData)
                                        readonly property real cDur: root.liveClipDuration(index, modelData)
                                        readonly property real overlapSec: Number(modelData.overlapSec) || 0.0
                                        readonly property bool isAtPlayhead: index === root.activeClipAtPlayhead()
                                        readonly property bool isSelected: index === root.effectiveClipIndex
                                        readonly property bool isEdgeHovered: root.hoveredEdgeIndex === index
                                        readonly property bool isEdgeActive: (root.edgeDragging || root.dropDragging) && root.dragClipIndex === index
                                        readonly property bool isBodyHovered: root.hoveredClipIndex === index && root.hoveredEdgeIndex < 0
                                        readonly property real rawX: (cStart / root.displaySafeDur) * clipsContainer.width
                                        readonly property real rawEndX: (cEnd / root.displaySafeDur) * clipsContainer.width
                                        readonly property real rawSpan: Math.max(0, rawEndX - rawX)

                                        x: Math.round(rawX)
                                        y: 0
                                        width: Math.max(4, Math.round(rawEndX) - x - (rawSpan >= 10 ? 2 : 1))
                                        height: clipsContainer.height
                                        radius: Math.min(4, theme.radius)
                                        color: isHook ? "#262013" : "#1a1a24"
                                        opacity: root.reorderFromIndex === index ? 0.55 : 1.0
                                        border.width: (isSelected || isAtPlayhead || isEdgeActive) ? 2 : 1
                                        border.color: (isSelected || isEdgeActive) ? theme.accent
                                                    : (isHook ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.75)
                                                    : (isAtPlayhead ? "#ffffff" : (isBodyHovered ? theme.accent : "#323240")))
                                        clip: true

                                        // Thumbnail background
                                        Image {
                                            anchors.fill: parent
                                            visible: modelData.isImage && modelData.thumbUrl.toString() !== ""
                                            source: modelData.isImage ? modelData.thumbUrl : ""
                                            fillMode: Image.PreserveAspectCrop
                                            sourceSize: Qt.size(160, 96)
                                            opacity: 0.65
                                            asynchronous: true
                                        }

                                        Rectangle {
                                            anchors.fill: parent
                                            gradient: Gradient {
                                                GradientStop { position: 0.0; color: "#aa0a0a0e" }
                                                GradientStop { position: 0.6; color: "#550a0a0e" }
                                                GradientStop { position: 1.0; color: "#cc0a0a0e" }
                                            }
                                        }

                                        // Subtle visual transition indicator on the left edge when xfade is active (non-blocking)
                                        Rectangle {
                                            visible: clipBlock.overlapSec > 0.005 && clipBlock.width >= 16
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            width: 3
                                            color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.45)
                                        }

                                        // Top badge (HOOK or #N)
                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.margins: 3
                                            visible: clipBlock.width >= 26
                                            radius: Math.min(3, theme.radius)
                                            color: clipBlock.isHook ? theme.accent : "#aa14141c"
                                            implicitWidth: blkBadgeLbl.implicitWidth + 7
                                            implicitHeight: 15
                                            Label {
                                                id: blkBadgeLbl
                                                anchors.centerIn: parent
                                                text: clipBlock.isHook ? qsTr("HOOK") : ("#" + (index + 1))
                                                font.pixelSize: 9
                                                font.weight: Font.Bold
                                                color: clipBlock.isHook ? theme.accentForeground : "#e8e8f0"
                                            }
                                        }

                                        // Bottom duration label (live-updates at 60fps during drag)
                                        Label {
                                            anchors.left: parent.left
                                            anchors.bottom: parent.bottom
                                            anchors.margins: 3
                                            visible: clipBlock.width >= 34
                                            text: root.formatShortSec(clipBlock.cDur)
                                            font.pixelSize: 9
                                            font.family: "monospace"
                                            color: "#e2e2ec"
                                        }

                                        // Visual right cut-edge grip handle (events handled by persistent clipsInteractionArea)
                                        Rectangle {
                                            id: cutEdgeHandle
                                            visible: modelData.isImage && !backend.exporting && clipBlock.width >= 10
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            anchors.right: parent.right
                                            width: Math.min(8, Math.max(4, Math.floor(clipBlock.width * 0.3)))
                                            z: 5
                                            color: clipBlock.isEdgeActive ? theme.accent
                                                 : (clipBlock.isEdgeHovered ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.85)
                                                 : (clipBlock.isSelected ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.35) : "transparent"))

                                            Rectangle {
                                                anchors.centerIn: parent
                                                width: 2
                                                height: 18
                                                radius: 1
                                                color: (clipBlock.isEdgeActive || clipBlock.isEdgeHovered)
                                                    ? theme.accentForeground
                                                    : (clipBlock.isSelected ? theme.accent : "#66ffffff")
                                            }
                                        }
                                    }
                                }

                                // Persistent interaction overlay OUTSIDE the Repeater:
                                // never destroyed on clipsChanged(), guarantees zero mid-drag grab loss,
                                // and gives every clip's right cut-edge handle priority over adjacent clip bodies.
                                MouseArea {
                                    id: clipsInteractionArea
                                    objectName: "clipsInteractionArea"
                                    anchors.fill: parent
                                    z: 8
                                    hoverEnabled: true
                                    preventStealing: true
                                    enabled: root.multiClipMode && backend.clipCount > 0

                                    property string mode: "" // "", "edge", "body"
                                    property real pressX: 0.0
                                    property real startVisualEnd: 0.0
                                    property real pxPerSec: 100.0
                                    property bool draggingReorder: false

                                    cursorShape: {
                                        if (mode === "edge" || (!pressed && root.hoveredEdgeIndex >= 0))
                                            return Qt.SizeHorCursor
                                        if (mode === "body" && draggingReorder)
                                            return Qt.ClosedHandCursor
                                        if (root.hoveredClipIndex >= 0 || pressed)
                                            return Qt.PointingHandCursor
                                        return Qt.ArrowCursor
                                    }

                                    function hitTestEdge(mx) {
                                        if (backend.exporting)
                                            return -1
                                        var list = backend.clips
                                        var trackW = clipsContainer.width
                                        if (!list || list.length === 0 || trackW <= 1)
                                            return -1
                                        var dur = root.displaySafeDur
                                        var bestIdx = -1
                                        var bestDist = 1e9
                                        for (var i = 0; i < list.length; i++) {
                                            if (!list[i].isImage)
                                                continue
                                            var sx = (root.liveClipStart(i, list[i]) / dur) * trackW
                                            var ex = (root.liveClipEnd(i, list[i]) / dur) * trackW
                                            var w = Math.max(4, ex - sx)
                                            var leftTol = Math.min(9, Math.max(4, w * 0.42))
                                            var rightTol = 5
                                            if (i + 1 < list.length) {
                                                var nextSx = (root.liveClipStart(i + 1, list[i + 1]) / dur) * trackW
                                                var nextEx = (root.liveClipEnd(i + 1, list[i + 1]) / dur) * trackW
                                                rightTol = Math.min(5, Math.max(2, (nextEx - nextSx) * 0.25))
                                            }
                                            if (mx >= ex - leftTol && mx <= ex + rightTol) {
                                                var dist = Math.abs(mx - ex)
                                                if (dist < bestDist) {
                                                    bestDist = dist
                                                    bestIdx = i
                                                }
                                            }
                                        }
                                        return bestIdx
                                    }

                                    function hitTestClip(mx) {
                                        var list = backend.clips
                                        var trackW = clipsContainer.width
                                        if (!list || list.length === 0 || trackW <= 1)
                                            return -1
                                        var dur = root.displaySafeDur
                                        for (var i = 0; i < list.length; i++) {
                                            var sx = (root.liveClipStart(i, list[i]) / dur) * trackW
                                            var ex = (root.liveClipEnd(i, list[i]) / dur) * trackW
                                            if (mx >= sx && mx <= ex)
                                                return i
                                        }
                                        return -1
                                    }

                                    function resetDragState() {
                                        mode = ""
                                        draggingReorder = false
                                        root.edgeDragging = false
                                        root.dragClipIndex = -1
                                        root.dragRollMode = false
                                        root.dragPreviewDelta = 0.0
                                        root.reorderFromIndex = -1
                                        root.reorderTargetIndex = -1
                                    }

                                    onExited: {
                                        if (!pressed) {
                                            root.hoveredEdgeIndex = -1
                                            root.hoveredClipIndex = -1
                                        }
                                    }

                                    onPressed: function(mouse) {
                                        var list = backend.clips
                                        if (!list || list.length === 0)
                                            return
                                        var edgeIdx = hitTestEdge(mouse.x)
                                        if (edgeIdx >= 0 && edgeIdx < list.length) {
                                            var item = list[edgeIdx]
                                            var nextItem = (edgeIdx + 1 < list.length) ? list[edgeIdx + 1] : null
                                            var curDur = Math.max(0.08, Number(item.duration) || 0.5)
                                            var curEnd = root.clipVisualEnd(item)
                                            var baseDur = root.safeDur
                                            var canRoll = !!(mouse.modifiers & Qt.ShiftModifier) && nextItem !== null && !!nextItem.isImage

                                            mode = "edge"
                                            pressX = mouse.x
                                            startVisualEnd = curEnd
                                            pxPerSec = Math.max(12.0, clipsContainer.width / baseDur)
                                            draggingReorder = false

                                            root.selectedClipIndex = edgeIdx
                                            root.dragClipIndex = edgeIdx
                                            root.dragBaseSafeDur = baseDur
                                            root.dragStartDur = curDur
                                            root.dragStartNextDur = nextItem ? Math.max(0.08, Number(nextItem.duration) || 0.5) : 0.0
                                            root.dragPreviewDur = curDur
                                            root.dragPreviewDelta = 0.0
                                            root.dragRollMode = canRoll
                                            root.edgeDragSec = curEnd
                                            root.edgeDragLabel = canRoll
                                                ? (root.clipBadgeText(edgeIdx) + " ↔ " + root.clipBadgeText(edgeIdx + 1) + " · " + curEnd.toFixed(2) + "s")
                                                : (root.clipBadgeText(edgeIdx) + " · " + curDur.toFixed(2) + "s (" + curEnd.toFixed(2) + "s)")
                                            root.edgeDragging = true
                                            return
                                        }

                                        var clipIdx = hitTestClip(mouse.x)
                                        if (clipIdx >= 0 && clipIdx < list.length) {
                                            mode = "body"
                                            pressX = mouse.x
                                            draggingReorder = false
                                            root.selectedClipIndex = clipIdx
                                            root.dragClipIndex = clipIdx
                                        } else {
                                            mode = ""
                                            var r = Math.max(0.0, Math.min(1.0, mouse.x / Math.max(1, clipsContainer.width)))
                                            root.seekRequested(r * root.safeDur)
                                        }
                                    }

                                    onPositionChanged: function(mouse) {
                                        if (!pressed) {
                                            root.hoveredEdgeIndex = hitTestEdge(mouse.x)
                                            root.hoveredClipIndex = (root.hoveredEdgeIndex >= 0) ? root.hoveredEdgeIndex : hitTestClip(mouse.x)
                                            return
                                        }
                                        if (mode === "edge" && root.dragClipIndex >= 0) {
                                            var dx = mouse.x - pressX
                                            var rawDelta = dx / pxPerSec
                                            if (root.dragRollMode) {
                                                var minD = Math.max(0.08 - root.dragStartDur, root.dragStartNextDur - 30.0)
                                                var maxD = Math.min(30.0 - root.dragStartDur, root.dragStartNextDur - 0.08)
                                                var rawEnd = startVisualEnd + Math.max(minD, Math.min(maxD, rawDelta))
                                                var snappedEnd = root.snapToNearestBeat(rawEnd)
                                                var d = Math.max(minD, Math.min(maxD, Math.round((snappedEnd - startVisualEnd) * 100.0) / 100.0))
                                                root.dragPreviewDelta = d
                                                root.dragPreviewDur = root.dragStartDur + d
                                                root.edgeDragSec = Math.max(0.0, startVisualEnd + d)
                                                root.edgeDragLabel = root.clipBadgeText(root.dragClipIndex) + " ↔ " +
                                                                     root.clipBadgeText(root.dragClipIndex + 1) + " · " +
                                                                     root.edgeDragSec.toFixed(2) + "s"
                                            } else {
                                                var rawNextDur = Math.max(0.08, Math.min(30.0, root.dragStartDur + rawDelta))
                                                var rawEnd2 = startVisualEnd + (rawNextDur - root.dragStartDur)
                                                var snappedEnd2 = root.snapToNearestBeat(rawEnd2)
                                                var nextDur = Math.max(0.08, Math.min(30.0, Math.round((root.dragStartDur + (snappedEnd2 - startVisualEnd)) * 100.0) / 100.0))
                                                var delta = nextDur - root.dragStartDur
                                                root.dragPreviewDur = nextDur
                                                root.dragPreviewDelta = delta
                                                root.edgeDragSec = Math.max(0.0, startVisualEnd + delta)
                                                root.edgeDragLabel = root.clipBadgeText(root.dragClipIndex) + " · " +
                                                                     nextDur.toFixed(2) + "s (" + root.edgeDragSec.toFixed(2) + "s)"
                                            }
                                            return
                                        }
                                        if (mode === "body" && !backend.exporting && backend.clipCount >= 2 && root.dragClipIndex >= 0) {
                                            if (!draggingReorder && Math.abs(mouse.x - pressX) > 12) {
                                                draggingReorder = true
                                                root.reorderFromIndex = root.dragClipIndex
                                            }
                                            if (draggingReorder) {
                                                root.reorderTargetIndex = root.dropIndexForX(mouse.x, clipsContainer.width)
                                            }
                                        }
                                    }

                                    onReleased: {
                                        if (mode === "edge" && root.dragClipIndex >= 0) {
                                            var idx = root.dragClipIndex
                                            var isRoll = root.dragRollMode
                                            var delta = root.dragPreviewDelta
                                            var nextDur = root.dragPreviewDur
                                            var origDur = root.dragStartDur
                                            resetDragState()
                                            if (isRoll) {
                                                if (Math.abs(delta) >= 0.005)
                                                    backend.rollClipBoundary(idx, delta)
                                            } else {
                                                if (Math.abs(nextDur - origDur) >= 0.005)
                                                    backend.setClipDuration(idx, nextDur)
                                            }
                                            return
                                        }
                                        if (mode === "body" && root.dragClipIndex >= 0) {
                                            var bodyIdx = root.dragClipIndex
                                            var wasReorder = draggingReorder
                                            var fromIdx = root.reorderFromIndex
                                            var toIdx = root.reorderTargetIndex
                                            resetDragState()
                                            if (wasReorder) {
                                                if (fromIdx >= 0 && toIdx >= 0 && fromIdx !== toIdx) {
                                                    backend.moveClip(fromIdx, toIdx)
                                                    root.selectedClipIndex = toIdx
                                                }
                                            } else {
                                                var list = backend.clips
                                                if (list && bodyIdx >= 0 && bodyIdx < list.length)
                                                    root.seekRequested(root.clipVisualStart(list[bodyIdx]) + 0.01)
                                            }
                                            return
                                        }
                                        resetDragState()
                                    }

                                    onCanceled: {
                                        resetDragState()
                                    }
                                }

                                // Reorder drop indicator line
                                Rectangle {
                                    visible: root.reorderFromIndex >= 0 && root.reorderTargetIndex >= 0 && backend.clips.length > 0
                                    z: 10
                                    width: 3
                                    height: parent.height
                                    radius: 1.5
                                    color: theme.accent
                                    x: {
                                        var list = backend.clips
                                        var ti = root.reorderTargetIndex
                                        if (!list || ti < 0 || ti >= list.length) return 0
                                        var s = root.clipVisualStart(list[ti])
                                        return Math.max(0, Math.min(parent.width - 3, Math.round((s / root.displaySafeDur) * parent.width)))
                                    }
                                }
                            }

                            // B. Single Video Trim Bar (direct In/Out handles on the visual lane!)
                            Item {
                                id: singleVideoLane
                                anchors.fill: parent
                                anchors.margins: 4
                                visible: !root.multiClipMode

                                readonly property real vDur: Math.max(0.2, backend.videoDuration)
                                readonly property real inFrac: Math.max(0.0, Math.min(1.0, backend.videoTrimStart / vDur))
                                readonly property real outFrac: Math.max(inFrac, Math.min(1.0, (backend.videoTrimEnd > 0 ? backend.videoTrimEnd : vDur) / vDur))

                                Rectangle { anchors.fill: parent; radius: Math.min(3, theme.radius); color: "#17171f" }

                                Rectangle {
                                    x: parent.width * singleVideoLane.inFrac
                                    width: Math.max(8, parent.width * (singleVideoLane.outFrac - singleVideoLane.inFrac))
                                    height: parent.height
                                    radius: Math.min(3, theme.radius)
                                    color: "#222634"
                                    border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.55)
                                    border.width: 1

                                    Label {
                                        anchors.centerIn: parent
                                        visible: parent.width > 80
                                        text: backend.hasVideoTrim
                                            ? qsTr("Trimmed %1 – %2 (%3)")
                                                .arg(backend.formatTime(backend.videoTrimStart))
                                                .arg(backend.formatTime(backend.videoTrimEnd))
                                                .arg(root.formatShortSec(backend.trimmedDuration))
                                            : qsTr("%1 · Drag edges to trim").arg(backend.videoName)
                                        font.pixelSize: 10
                                        color: "#cfd0dc"
                                        elide: Text.ElideMiddle
                                        width: Math.min(implicitWidth, parent.width - 24)
                                        horizontalAlignment: Text.AlignHCenter
                                    }
                                }

                                Repeater {
                                    model: backend.effectLayers
                                    delegate: Rectangle {
                                        visible: modelData.hasTimeRange && singleVideoLane.vDur > 0.1
                                        x: parent.width * Math.max(0, Math.min(1, modelData.start / singleVideoLane.vDur))
                                        y: 2
                                        width: Math.max(4, parent.width * Math.max(0, Math.min(1, (modelData.end - modelData.start) / singleVideoLane.vDur)))
                                        height: 4; radius: 2; color: "#38bdf8"
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    enabled: !backend.exporting && backend.hasVideo
                                    cursorShape: Qt.PointingHandCursor
                                    preventStealing: true
                                    function scrub(mx) {
                                        var r = Math.max(0.0, Math.min(1.0, mx / Math.max(1, width)))
                                        root.seekRequested(r * root.safeDur)
                                    }
                                    onPressed: function(mouse) { scrub(mouse.x) }
                                    onPositionChanged: function(mouse) { if (pressed) scrub(mouse.x) }
                                }

                                Rectangle {
                                    visible: backend.videoDuration > 0.5 && !root.usingRenderedPreview
                                    x: Math.max(0, parent.width * singleVideoLane.inFrac - 4)
                                    width: 8; height: parent.height; radius: 2
                                    color: trimInDrag.pressed ? Qt.lighter(theme.accent, 1.15) : theme.accent; z: 4
                                    MouseArea {
                                        id: trimInDrag; anchors.fill: parent; enabled: !backend.exporting
                                        cursorShape: Qt.SizeHorCursor; preventStealing: true
                                        onPositionChanged: function(mouse) {
                                            if (!pressed) return
                                            var p = mapToItem(singleVideoLane, mouse.x, 0)
                                            var f = Math.max(0.0, Math.min(singleVideoLane.outFrac - 0.02, p.x / Math.max(1, singleVideoLane.width)))
                                            var endVal = backend.videoTrimEnd > 0 ? backend.videoTrimEnd : backend.videoDuration
                                            backend.setVideoTrim(f * singleVideoLane.vDur, endVal)
                                        }
                                    }
                                }

                                Rectangle {
                                    visible: backend.videoDuration > 0.5 && !root.usingRenderedPreview
                                    x: Math.min(parent.width - width, parent.width * singleVideoLane.outFrac - 4)
                                    width: 8; height: parent.height; radius: 2
                                    color: trimOutDrag.pressed ? Qt.lighter(theme.accent, 1.15) : theme.accent; z: 4
                                    MouseArea {
                                        id: trimOutDrag; anchors.fill: parent; enabled: !backend.exporting
                                        cursorShape: Qt.SizeHorCursor; preventStealing: true
                                        onPositionChanged: function(mouse) {
                                            if (!pressed) return
                                            var p = mapToItem(singleVideoLane, mouse.x, 0)
                                            var f = Math.max(singleVideoLane.inFrac + 0.02, Math.min(1.0, p.x / Math.max(1, singleVideoLane.width)))
                                            backend.setVideoTrim(backend.videoTrimStart, f * singleVideoLane.vDur)
                                        }
                                    }
                                }
                            }
                        }

                        // ----------------------------------------------------
                        // TRACK 2 LANE: 1:1 ALIGNED AUDIO WAVEFORM & BEATS
                        // ----------------------------------------------------
                        Rectangle {
                            id: audioLane
                            Layout.fillWidth: true
                            Layout.fillHeight: false
                            Layout.preferredHeight: 50
                            Layout.minimumHeight: 50
                            Layout.maximumHeight: 50
                            radius: Math.min(4, theme.radius)
                            color: "#0e0e12"
                            border.color: audioLaneDrop.containsDrag ? theme.accent : "#24242e"
                            border.width: 1
                            clip: true

                            DropArea {
                                id: audioLaneDrop
                                anchors.fill: parent
                                onDropped: function(drop) {
                                    if (drop.hasUrls && drop.urls.length > 0)
                                        backend.setAudioPath(drop.urls[0].toString())
                                }
                            }

                            RowLayout {
                                anchors.centerIn: parent
                                visible: !backend.hasAudio
                                spacing: 8
                                Label { text: qsTr("Drop a song here to sync beats or swap audio"); font.pixelSize: 11; color: "#767686" }
                                Button {
                                    id: addMusicLaneBtn
                                    text: qsTr("+ Add Music")
                                    implicitHeight: 26; leftPadding: 10; rightPadding: 10; topPadding: 0; bottomPadding: 0
                                    enabled: !backend.exporting && !backend.downloading
                                    onClicked: root.addMusicRequested()
                                    contentItem: Label {
                                        text: addMusicLaneBtn.text; font.pixelSize: 11; font.weight: Font.Medium
                                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; color: theme.accent
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: addMusicLaneBtn.hovered ? "#282418" : "#1d1b14"
                                        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.55); border.width: 1
                                    }
                                }
                            }

                            Canvas {
                                id: alignedWaveCanvas
                                anchors.fill: parent
                                anchors.margins: root.laneInset
                                visible: backend.hasAudio

                                onWidthChanged: requestPaint()
                                onHeightChanged: requestPaint()
                                Connections {
                                    target: backend
                                    function onWaveformChanged() { alignedWaveCanvas.requestPaint() }
                                    function onAudioStartChanged() { alignedWaveCanvas.requestPaint() }
                                    function onBeatsChanged() { alignedWaveCanvas.requestPaint() }
                                    function onStateChanged() { alignedWaveCanvas.requestPaint() }
                                    function onEffectiveDurationChanged() { alignedWaveCanvas.requestPaint() }
                                }
                                Connections {
                                    target: root
                                    function onZoomFactorChanged() { alignedWaveCanvas.requestPaint() }
                                    function onDisplaySafeDurChanged() { alignedWaveCanvas.requestPaint() }
                                    function onLiveDropSecChanged() { alignedWaveCanvas.requestPaint() }
                                }
                                Connections {
                                    target: theme
                                    function onChanged() { alignedWaveCanvas.requestPaint() }
                                }

                                onPaint: {
                                    var ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)
                                    var w = width
                                    var h = height
                                    if (w <= 4 || h <= 4) return

                                    var winDur = root.displaySafeDur
                                    var dropX = backend.hookEnabled && root.multiClipMode
                                        ? Math.max(0, Math.min(w, (root.liveDropSec / winDur) * w))
                                        : 0

                                    if (dropX > 2) {
                                        ctx.fillStyle = "rgba(255, 214, 10, 0.06)"
                                        ctx.fillRect(0, 0, dropX, h)
                                        ctx.fillStyle = "rgba(52, 211, 153, 0.06)"
                                        ctx.fillRect(dropX, 0, w - dropX, h)
                                    }

                                    ctx.fillStyle = "#1d1d26"
                                    ctx.fillRect(0, Math.floor(h * 0.5), w, 1)

                                    var peaks = backend.audioPeaks
                                    var pLen = peaks ? peaks.length : 0
                                    var aDur = Math.max(0.2, backend.audioDuration)
                                    if (pLen > 0) {
                                        var bars = Math.min(420, Math.max(48, Math.floor(w / 4)))
                                        var step = w / bars
                                        var barW = Math.max(1.5, step - 1.2)
                                        for (var i = 0; i < bars; i++) {
                                            var relSec = ((i + 0.5) / bars) * winDur
                                            var songSec = (backend.audioStart + relSec) % aDur
                                            var pIdx = Math.min(pLen - 1, Math.max(0, Math.floor((songSec / aDur) * pLen)))
                                            var amp = Number(peaks[pIdx])
                                            if (isNaN(amp)) amp = 0.08
                                            var barH = Math.max(3, amp * (h - 8))
                                            var bx = i * step
                                            var by = (h - barH) * 0.5
                                            var inHook = (dropX > 2 && bx < dropX)
                                            ctx.fillStyle = inHook
                                                ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.55)
                                                : theme.accent
                                            ctx.fillRect(bx, by, barW, barH)
                                        }
                                    }

                                    var beats = backend.beatTimestamps
                                    if (beats && beats.length > 0) {
                                        ctx.fillStyle = "rgba(255, 255, 255, 0.34)"
                                        for (var b = 0; b < beats.length; b++) {
                                            var bt = Number(beats[b])
                                            if (bt >= 0 && bt <= winDur) {
                                                var btx = Math.round((bt / winDur) * w)
                                                ctx.fillRect(btx, 0, 1, h)
                                            }
                                        }
                                    }

                                    var hits = backend.sfxHits
                                    if (hits && hits.length > 0) {
                                        ctx.fillStyle = "#fb923c"
                                        for (var k = 0; k < hits.length; k++) {
                                            var ht = Number(hits[k].timestamp)
                                            if (ht >= 0 && ht <= winDur) {
                                                var hx = Math.round((ht / winDur) * w)
                                                ctx.fillRect(hx - 2, h - 6, 4, 5)
                                            }
                                        }
                                    }
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                visible: backend.hasAudio
                                enabled: !backend.exporting
                                cursorShape: Qt.PointingHandCursor
                                preventStealing: true
                                function scrub(mx) {
                                    var usableW = Math.max(1, width - root.laneInset * 2)
                                    var r = Math.max(0.0, Math.min(1.0, (mx - root.laneInset) / usableW))
                                    root.seekRequested(r * root.safeDur)
                                }
                                onPressed: function(mouse) { scrub(mouse.x) }
                                onPositionChanged: function(mouse) { if (pressed) scrub(mouse.x) }
                            }

                            Button {
                                id: syncBeatOverlayBtn
                                visible: backend.hasAudio && backend.hasPhotos && backend.clipCount >= 2 && !backend.exporting
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.rightMargin: 6
                                z: 5
                                implicitHeight: 24
                                leftPadding: 9; rightPadding: 9; topPadding: 0; bottomPadding: 0
                                enabled: !backend.detectingBeats
                                text: backend.detectingBeats ? qsTr("Syncing…")
                                    : (backend.estimatedBpm > 0
                                        ? qsTr("✦ Sync %1 BPM").arg(backend.estimatedBpm)
                                        : qsTr("✦ Sync Beats"))
                                onClicked: backend.syncClipsToBeats()
                                contentItem: Label {
                                    text: syncBeatOverlayBtn.text; font.pixelSize: 10; font.weight: Font.DemiBold
                                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                                    color: theme.accentForeground
                                }
                                background: Rectangle {
                                    radius: Math.min(4, theme.radius)
                                    color: syncBeatOverlayBtn.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent
                                }
                            }
                        }
                    }

                    // Shared vertical BEAT-DROP alignment guide slicing across BOTH tracks
                    Rectangle {
                        visible: backend.hookEnabled && root.multiClipMode && root.safeDur > 0.2
                        x: Math.round(root.laneInset + Math.max(1, timelineContent.width - root.laneInset * 2) * root.dropFrac)
                        y: 20
                        width: 2
                        height: timelineContent.height - 20
                        color: theme.accent
                        opacity: 0.85
                        z: 8
                    }

                    // LIVE VERTICAL BEAT-ALIGNMENT GUIDE WHILE DRAGGING ANY PHOTO EDGE!
                    Rectangle {
                        visible: root.edgeDragging
                        x: Math.max(0, Math.min(timelineContent.width - 2,
                            Math.round(root.laneInset + (root.edgeDragSec / root.displaySafeDur) * Math.max(1, timelineContent.width - root.laneInset * 2))))
                        y: 0
                        width: 2
                        height: timelineContent.height
                        color: theme.accent
                        z: 11

                        Rectangle {
                            y: (backend.hookEnabled && root.dragClipIndex === 0) ? 22 : 1
                            x: Math.max(-parent.x + 2, Math.min(timelineContent.width - parent.x - width - 2, -width * 0.5))
                            radius: 3
                            color: theme.accent
                            implicitWidth: edgeTipLbl.implicitWidth + 10
                            implicitHeight: 18
                            Label {
                                id: edgeTipLbl
                                anchors.centerIn: parent
                                text: root.edgeDragLabel
                                font.pixelSize: 9
                                font.family: "monospace"
                                font.weight: Font.Bold
                                color: theme.accentForeground
                            }
                        }
                    }

                    // Shared continuous vertical PLAYHEAD line slicing across BOTH tracks
                    Rectangle {
                        visible: backend.hasVideo
                        x: Math.max(0, Math.min(timelineContent.width - 2,
                            Math.round(root.laneInset + Math.max(1, timelineContent.width - root.laneInset * 2) * root.playheadFrac)))
                        y: 14
                        width: 2
                        height: timelineContent.height - 14
                        color: "#ffffff"
                        z: 9

                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.top: parent.top
                            width: 8; height: 8; radius: 4; color: "#ffffff"
                        }
                    }
                }
            }
        }
    }
}
