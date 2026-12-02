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

    signal seekRequested(real seconds)
    signal addMusicRequested()
    signal openAudioTabRequested()

    readonly property int headerWidth: 132
    readonly property real safeDur: Math.max(0.2, root.totalDuration)
    readonly property real playheadFrac: Math.max(0.0, Math.min(1.0, root.playheadSec / root.safeDur))
    readonly property bool multiClipMode: backend.hasPhotos || backend.clipCount > 1
    readonly property real dropFrac: Math.max(0.0, Math.min(1.0, backend.beatDropSec / root.safeDur))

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

    function activeClipAtPlayhead() {
        var list = backend.clips
        if (!list || list.length === 0)
            return -1
        var t = Math.max(0.0, root.playheadSec)
        var picked = 0
        for (var i = 0; i < list.length; i++) {
            var s = Number(list[i].startSec) || 0.0
            if (t >= s - 0.005)
                picked = i
            else
                break
        }
        return picked
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 5

        // ====================================================================
        // ROW 1: TIME RULER + DRAGGABLE BEAT-DROP MARKER
        // ====================================================================
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: false
            Layout.preferredHeight: 24
            Layout.minimumHeight: 24
            Layout.maximumHeight: 24
            spacing: 8

            // Left phase + time readout
            RowLayout {
                Layout.preferredWidth: root.headerWidth
                Layout.minimumWidth: root.headerWidth
                Layout.maximumWidth: root.headerWidth
                spacing: 5

                Rectangle {
                    visible: backend.hookEnabled && root.multiClipMode
                    radius: Math.min(3, theme.radius)
                    color: root.playheadSec < backend.beatDropSec - 0.005 ? "#2b2412" : "#16261d"
                    border.color: root.playheadSec < backend.beatDropSec - 0.005 ? theme.accent : "#34d399"
                    border.width: 1
                    implicitWidth: phaseLbl.implicitWidth + 8
                    implicitHeight: 17
                    Label {
                        id: phaseLbl
                        anchors.centerIn: parent
                        text: root.playheadSec < backend.beatDropSec - 0.005 ? qsTr("HOOK") : qsTr("DROP")
                        font.pixelSize: 9
                        font.weight: Font.Bold
                        color: root.playheadSec < backend.beatDropSec - 0.005 ? theme.accent : "#86efac"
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

            // Ruler canvas (scrubbable + draggable DROP marker)
            Item {
                id: rulerTrack
                Layout.fillWidth: true
                Layout.fillHeight: true

                Canvas {
                    id: rulerCanvas
                    anchors.fill: parent
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    Connections {
                        target: root
                        function onTotalDurationChanged() { rulerCanvas.requestPaint() }
                    }
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        if (width < 20) return
                        var dur = root.safeDur
                        var step = dur <= 6 ? 1.0 : (dur <= 18 ? 2.0 : (dur <= 45 ? 5.0 : 10.0))
                        ctx.fillStyle = "#3a3a48"
                        ctx.font = "10px monospace"
                        ctx.textBaseline = "top"
                        for (var t = 0; t <= dur + 0.001; t += step) {
                            var x = Math.round((t / dur) * width)
                            ctx.fillStyle = "#3c3c4a"
                            ctx.fillRect(x, height - 6, 1, 6)
                            if (x < width - 26) {
                                ctx.fillStyle = "#6e6e7e"
                                ctx.fillText(t.toFixed(0) + "s", x + 3, 2)
                            }
                        }
                    }
                }

                // Scrub anywhere on the ruler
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

                // Draggable BEAT DROP handle pill on the ruler
                Rectangle {
                    id: dropHandle
                    visible: backend.hookEnabled && root.multiClipMode && root.safeDur > 0.5
                    z: 6
                    implicitWidth: dropHandleLbl.implicitWidth + 12
                    implicitHeight: 20
                    radius: Math.min(4, theme.radius)
                    y: 2
                    x: Math.max(0, Math.min(rulerTrack.width - width, rulerTrack.width * root.dropFrac - width * 0.5))
                    color: dropDrag.pressed ? Qt.lighter(theme.accent, 1.1) : theme.accent

                    Label {
                        id: dropHandleLbl
                        anchors.centerIn: parent
                        text: {
                            var _ = translator.language
                            return "▼ " + qsTr("DROP") + " " + backend.beatDropSec.toLocaleString(Qt.locale(), 'f', 2) + "s"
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
                        onPositionChanged: function(mouse) {
                            if (!pressed) return
                            var mapped = mapToItem(rulerTrack, mouse.x, 0)
                            var frac = Math.max(0.04, Math.min(0.85, mapped.x / Math.max(1, rulerTrack.width)))
                            var nextSec = Math.round(frac * root.safeDur * 20.0) / 20.0
                            backend.beatDropSec = Math.max(0.5, Math.min(15.0, nextSec))
                        }
                    }
                }
            }
        }

        // ====================================================================
        // TRACKS STACK (Visual Track + Audio Waveform Track + Shared Playhead)
        // ====================================================================
        Item {
            id: tracksArea
            Layout.fillWidth: true
            Layout.fillHeight: true

            ColumnLayout {
                anchors.fill: parent
                spacing: 5

                // ------------------------------------------------------------
                // TRACK 1: VISUAL TRACK (Hook + Drop Clips OR Video Trim Bar)
                // ------------------------------------------------------------
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: 54
                    Layout.minimumHeight: 54
                    Layout.maximumHeight: 54
                    spacing: 8

                    // Track 1 Header
                    Rectangle {
                        Layout.preferredWidth: root.headerWidth
                        Layout.minimumWidth: root.headerWidth
                        Layout.maximumWidth: root.headerWidth
                        Layout.fillHeight: true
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
                                    implicitWidth: 20
                                    implicitHeight: 20
                                    leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                    onClicked: backend.hasPhotos ? backend.pickPhotos() : backend.pickAdditionalClip()
                                    ToolTip.visible: hovered
                                    ToolTip.text: backend.hasPhotos ? qsTr("Add more photos") : qsTr("Append another clip")
                                    contentItem: Label {
                                        text: addMediaMiniBtn.text
                                        font.pixelSize: 13
                                        font.weight: Font.Bold
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        color: "#f4f4f6"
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

                    // Track 1 Lane (Proportional Clips OR Single Video Trim)
                    Rectangle {
                        id: visualLane
                        Layout.fillWidth: true
                        Layout.fillHeight: true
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

                        // A. Multi-Clip / Photo Montage Proportional Blocks
                        Item {
                            anchors.fill: parent
                            anchors.margins: 3
                            visible: root.multiClipMode

                            Repeater {
                                model: backend.clips
                                delegate: Rectangle {
                                    id: clipBlock
                                    property bool isHook: backend.hookEnabled && index === 0
                                    property real cStart: Number(modelData.startSec) || 0.0
                                    property real cDur: Math.max(0.15, Number(modelData.duration) || 0.5)
                                    property bool isAtPlayhead: index === root.activeClipAtPlayhead()
                                    property bool isSelected: index === root.selectedClipIndex

                                    x: Math.round((cStart / root.safeDur) * parent.width)
                                    y: 0
                                    width: Math.max(18, Math.round((cDur / root.safeDur) * parent.width) - 2)
                                    height: parent.height
                                    radius: Math.min(4, theme.radius)
                                    color: isHook ? "#262013" : "#1a1a24"
                                    border.width: (isAtPlayhead || isSelected) ? 2 : 1
                                    border.color: isHook ? theme.accent
                                                : (isAtPlayhead ? "#ffffff" : (clipHover.containsMouse ? theme.accent : "#323240"))
                                    clip: true

                                    // Crisp thumbnail background
                                    Image {
                                        anchors.fill: parent
                                        visible: modelData.isImage && modelData.thumbUrl.toString() !== ""
                                        source: modelData.isImage ? modelData.thumbUrl : ""
                                        fillMode: Image.PreserveAspectCrop
                                        sourceSize: Qt.size(160, 96)
                                        opacity: 0.62
                                        asynchronous: true
                                    }

                                    // Readability scrim
                                    Rectangle {
                                        anchors.fill: parent
                                        gradient: Gradient {
                                            GradientStop { position: 0.0; color: "#aa0a0a0e" }
                                            GradientStop { position: 0.6; color: "#550a0a0e" }
                                            GradientStop { position: 1.0; color: "#cc0a0a0e" }
                                        }
                                    }

                                    MouseArea {
                                        id: clipHover
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            root.selectedClipIndex = index
                                            root.seekRequested(clipBlock.cStart + 0.01)
                                        }
                                    }

                                    // Top badge (HOOK or #N)
                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.margins: 4
                                        visible: clipBlock.width >= 30
                                        radius: Math.min(3, theme.radius)
                                        color: clipBlock.isHook ? theme.accent : "#aa14141c"
                                        implicitWidth: blkBadgeLbl.implicitWidth + 8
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

                                    // Bottom duration label
                                    Label {
                                        anchors.left: parent.left
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 4
                                        visible: clipBlock.width >= 36
                                        text: root.formatShortSec(clipBlock.cDur)
                                        font.pixelSize: 9
                                        font.family: "monospace"
                                        color: "#e2e2ec"
                                    }

                                    // Compact hover actions (move left/right, delete) when hovered & wide enough
                                    Row {
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 3
                                        spacing: 2
                                        visible: (clipHover.containsMouse || clipBlock.isSelected) && clipBlock.width >= 48 && !backend.exporting

                                        Rectangle {
                                            visible: index > 0 && clipBlock.width >= 76
                                            width: 16; height: 16; radius: 3
                                            color: "#cc181820"
                                            Label { anchors.centerIn: parent; text: "‹"; font.pixelSize: 11; color: "#f4f4f6" }
                                            MouseArea {
                                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                                onClicked: { backend.moveClip(index, index - 1); root.selectedClipIndex = index - 1 }
                                            }
                                        }
                                        Rectangle {
                                            visible: index + 1 < backend.clipCount && clipBlock.width >= 76
                                            width: 16; height: 16; radius: 3
                                            color: "#cc181820"
                                            Label { anchors.centerIn: parent; text: "›"; font.pixelSize: 11; color: "#f4f4f6" }
                                            MouseArea {
                                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                                onClicked: { backend.moveClip(index, index + 1); root.selectedClipIndex = index + 1 }
                                            }
                                        }
                                        Rectangle {
                                            visible: backend.clipCount > 1
                                            width: 16; height: 16; radius: 3
                                            color: "#cc2b1619"
                                            Label { anchors.centerIn: parent; text: "×"; font.pixelSize: 11; color: "#ff9aa2" }
                                            MouseArea {
                                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                                onClicked: { backend.removeClip(index); root.selectedClipIndex = -1 }
                                            }
                                        }
                                    }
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

                            // Full clip track background
                            Rectangle {
                                anchors.fill: parent
                                radius: Math.min(3, theme.radius)
                                color: "#17171f"
                            }

                            // Active trimmed span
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

                            // Timed FX layer indicators
                            Repeater {
                                model: backend.effectLayers
                                delegate: Rectangle {
                                    visible: modelData.hasTimeRange && singleVideoLane.vDur > 0.1
                                    x: parent.width * Math.max(0, Math.min(1, modelData.start / singleVideoLane.vDur))
                                    y: 2
                                    width: Math.max(4, parent.width * Math.max(0, Math.min(1, (modelData.end - modelData.start) / singleVideoLane.vDur)))
                                    height: 4
                                    radius: 2
                                    color: "#38bdf8"
                                }
                            }

                            // Scrub click inside video bar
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

                            // Left Trim In handle
                            Rectangle {
                                id: trimInHandle
                                visible: backend.videoDuration > 0.5 && !root.usingRenderedPreview
                                x: Math.max(0, parent.width * singleVideoLane.inFrac - 4)
                                width: 8
                                height: parent.height
                                radius: 2
                                color: trimInDrag.pressed ? Qt.lighter(theme.accent, 1.15) : theme.accent
                                z: 4
                                MouseArea {
                                    id: trimInDrag
                                    anchors.fill: parent
                                    enabled: !backend.exporting
                                    cursorShape: Qt.SizeHorCursor
                                    preventStealing: true
                                    onPositionChanged: function(mouse) {
                                        if (!pressed) return
                                        var p = mapToItem(singleVideoLane, mouse.x, 0)
                                        var f = Math.max(0.0, Math.min(singleVideoLane.outFrac - 0.02, p.x / Math.max(1, singleVideoLane.width)))
                                        var endVal = backend.videoTrimEnd > 0 ? backend.videoTrimEnd : backend.videoDuration
                                        backend.setVideoTrim(f * singleVideoLane.vDur, endVal)
                                    }
                                }
                            }

                            // Right Trim Out handle
                            Rectangle {
                                id: trimOutHandle
                                visible: backend.videoDuration > 0.5 && !root.usingRenderedPreview
                                x: Math.min(parent.width - width, parent.width * singleVideoLane.outFrac - 4)
                                width: 8
                                height: parent.height
                                radius: 2
                                color: trimOutDrag.pressed ? Qt.lighter(theme.accent, 1.15) : theme.accent
                                z: 4
                                MouseArea {
                                    id: trimOutDrag
                                    anchors.fill: parent
                                    enabled: !backend.exporting
                                    cursorShape: Qt.SizeHorCursor
                                    preventStealing: true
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
                }

                // ------------------------------------------------------------
                // TRACK 2: ALIGNED AUDIO WAVEFORM & BEATS TRACK
                // ------------------------------------------------------------
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: 50
                    Layout.minimumHeight: 50
                    Layout.maximumHeight: 50
                    spacing: 8

                    // Track 2 Header
                    Rectangle {
                        Layout.preferredWidth: root.headerWidth
                        Layout.minimumWidth: root.headerWidth
                        Layout.maximumWidth: root.headerWidth
                        Layout.fillHeight: true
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
                                spacing: 3

                                Label {
                                    text: "@" + backend.formatTime(backend.audioStart)
                                    font.pixelSize: 9
                                    font.family: "monospace"
                                    color: theme.accent
                                }

                                Item { Layout.fillWidth: true }

                                Rectangle {
                                    width: 18; height: 15; radius: 2
                                    color: minusOffArea.containsMouse ? "#2e2e3c" : "#22222c"
                                    Label { anchors.centerIn: parent; text: "−"; font.pixelSize: 10; color: "#d4d4de" }
                                    MouseArea {
                                        id: minusOffArea; anchors.fill: parent; hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor; enabled: !backend.exporting && backend.audioStart > 0
                                        onClicked: backend.nudgeAudioStart(-1)
                                    }
                                }
                                Rectangle {
                                    width: 18; height: 15; radius: 2
                                    color: plusOffArea.containsMouse ? "#2e2e3c" : "#22222c"
                                    Label { anchors.centerIn: parent; text: "+"; font.pixelSize: 10; color: "#d4d4de" }
                                    MouseArea {
                                        id: plusOffArea; anchors.fill: parent; hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor; enabled: !backend.exporting
                                        onClicked: backend.nudgeAudioStart(1)
                                    }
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

                    // Track 2 Lane (Zoomed 1:1 Aligned Waveform + Beat Ticks)
                    Rectangle {
                        id: audioLane
                        Layout.fillWidth: true
                        Layout.fillHeight: true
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

                        // Empty audio CTA right inside the audio track
                        RowLayout {
                            anchors.centerIn: parent
                            visible: !backend.hasAudio
                            spacing: 8

                            Label {
                                text: qsTr("Drop a song here to sync beats or swap audio")
                                font.pixelSize: 11
                                color: "#767686"
                            }

                            Button {
                                id: addMusicLaneBtn
                                text: qsTr("+ Add Music")
                                implicitHeight: 26
                                leftPadding: 10; rightPadding: 10; topPadding: 0; bottomPadding: 0
                                enabled: !backend.exporting && !backend.downloading
                                onClicked: root.addMusicRequested()
                                contentItem: Label {
                                    text: addMusicLaneBtn.text
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    color: theme.accent
                                }
                                background: Rectangle {
                                    radius: Math.min(4, theme.radius)
                                    color: addMusicLaneBtn.hovered ? "#282418" : "#1d1b14"
                                    border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.55)
                                    border.width: 1
                                }
                            }
                        }

                        // Active 1:1 Aligned Waveform Canvas
                        Canvas {
                            id: alignedWaveCanvas
                            anchors.fill: parent
                            anchors.margins: 3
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
                                target: theme
                                function onChanged() { alignedWaveCanvas.requestPaint() }
                            }

                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                var w = width
                                var h = height
                                if (w <= 4 || h <= 4) return

                                var winDur = root.safeDur
                                var dropX = backend.hookEnabled && root.multiClipMode
                                    ? Math.max(0, Math.min(w, (backend.beatDropSec / winDur) * w))
                                    : 0

                                // Subtle Hook vs Drop zone shading
                                if (dropX > 2) {
                                    ctx.fillStyle = "rgba(255, 214, 10, 0.06)"
                                    ctx.fillRect(0, 0, dropX, h)
                                    ctx.fillStyle = "rgba(52, 211, 153, 0.06)"
                                    ctx.fillRect(dropX, 0, w - dropX, h)
                                }

                                // Center baseline
                                ctx.fillStyle = "#1d1d26"
                                ctx.fillRect(0, Math.floor(h * 0.5), w, 1)

                                // Draw waveform bars sliced to the exact [audioStart, audioStart + winDur] window
                                var peaks = backend.audioPeaks
                                var pLen = peaks ? peaks.length : 0
                                var aDur = Math.max(0.2, backend.audioDuration)
                                if (pLen > 0) {
                                    var bars = Math.min(180, Math.max(40, Math.floor(w / 4)))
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

                                // Detected beat markers aligned in time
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

                                // Timed SFX hit markers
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

                        // Scrub playhead directly on the audio waveform
                        MouseArea {
                            anchors.fill: parent
                            visible: backend.hasAudio
                            enabled: !backend.exporting
                            cursorShape: Qt.PointingHandCursor
                            preventStealing: true
                            function scrub(mx) {
                                var r = Math.max(0.0, Math.min(1.0, mx / Math.max(1, width)))
                                root.seekRequested(r * root.safeDur)
                            }
                            onPressed: function(mouse) { scrub(mouse.x) }
                            onPositionChanged: function(mouse) { if (pressed) scrub(mouse.x) }
                        }

                        // Floating quick Sync to Beat pill (only when photos + audio loaded)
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
                                text: syncBeatOverlayBtn.text
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: theme.accentForeground
                            }
                            background: Rectangle {
                                radius: Math.min(4, theme.radius)
                                color: syncBeatOverlayBtn.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent
                            }
                        }
                    }
                }
            }

            // Shared vertical BEAT-DROP alignment guide slicing across BOTH tracks
            Rectangle {
                visible: backend.hookEnabled && root.multiClipMode && root.safeDur > 0.5
                x: root.headerWidth + 8 + Math.round(visualLane.width * root.dropFrac)
                y: 0
                width: 2
                height: parent.height
                color: theme.accent
                opacity: 0.85
                z: 8
            }

            // Shared continuous vertical PLAYHEAD line slicing across BOTH tracks
            Rectangle {
                visible: backend.hasVideo
                x: root.headerWidth + 8 + Math.max(0, Math.min(visualLane.width - 2, Math.round(visualLane.width * root.playheadFrac)))
                y: -6
                width: 2
                height: parent.height + 6
                color: "#ffffff"
                z: 9

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.top
                    width: 8
                    height: 8
                    radius: 4
                    color: "#ffffff"
                }
            }
        }
    }
}
