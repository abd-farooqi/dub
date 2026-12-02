import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtMultimedia

ApplicationWindow {
    id: win
    width: 1220
    height: 820
    minimumWidth: 960
    minimumHeight: 700
    visible: true
    title: qsTr("Dub")
    color: "#0c0c0f"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property bool libraryOpen: false
    property bool urlDialogOpen: false
    property string urlDialogTarget: "video"
    property bool bookmarkDialogOpen: false
    property bool maskMode: false
    property string selectedMaskId: ""
    property bool fxRegionMode: false
    property string selectedFxLayerId: ""
    property bool videoHasFrame: false
    property bool safeZonesVisible: false
    property real previewPositionSec: 0.0
    property bool compareHold: false
    property bool compareToggle: false
    property bool montagePlaying: false
    property double montageLastMs: 0
    property string lastAudioPath: ""
    Component.onCompleted: lastAudioPath = backend.audioPath

    readonly property bool comparingOriginal: (compareHold || compareToggle) && !maskMode && !fxRegionMode
    readonly property bool usingRenderedPreview: backend.previewCacheReady && !comparingOriginal && !maskMode && !fxRegionMode
    readonly property bool livePhotoMode: backend.hasPhotos && !win.usingRenderedPreview

    property bool modalOpen: helpVisible || libraryOpen || urlDialogOpen || bookmarkDialogOpen
    property bool previewPlaying: montagePlaying ||
                                  videoPlayer.playbackState === MediaPlayer.PlayingState ||
                                  audioPreview.playbackState === MediaPlayer.PlayingState

    function activeTimelineDuration() {
        if (win.usingRenderedPreview)
            return Math.max(0.2, backend.effectiveDuration)
        return Math.max(0.2, backend.videoDuration)
    }

    function currentFrameTimestamp() {
        if (win.usingRenderedPreview)
            return Math.min(backend.videoDuration, backend.videoTrimStart + win.previewPositionSec)
        return Math.max(0.0, Math.min(backend.videoDuration, win.previewPositionSec))
    }

    function seekVideoTo(seconds) {
        if (!backend.hasVideo)
            return
        var dur = win.activeTimelineDuration()
        var clamped = Math.max(0.0, Math.min(dur, seconds))
        win.previewPositionSec = clamped
        if (!win.livePhotoMode) {
            var targetSrc = win.usingRenderedPreview ? backend.previewCacheUrl : backend.videoUrl
            if (videoPlayer.source !== targetSrc)
                videoPlayer.source = targetSrc
            var targetMs = Math.round(clamped * 1000)
            if (videoPlayer.playbackState === MediaPlayer.StoppedState) {
                videoPlayer.pause()
                win.videoHasFrame = true
            }
            videoPlayer.position = targetMs
        }
        if (audioPreview.playbackState === MediaPlayer.PlayingState && backend.hasAudio) {
            var relSec = (win.usingRenderedPreview || win.livePhotoMode)
                ? clamped
                : Math.max(0.0, clamped - backend.videoTrimStart)
            audioPreview.position = Math.round((backend.audioStart + relSec / Math.max(0.25, backend.playbackSpeed)) * 1000)
        }
    }

    function stepFrame(deltaSeconds) {
        if (!backend.hasVideo)
            return
        if (win.previewPlaying)
            win.stopPreview()
        win.seekVideoTo(win.previewPositionSec + deltaSeconds)
    }

    function typingInField() {
        var f = win.activeFocusItem
        return f !== null && f.cursorPosition !== undefined
    }

    function shortcutAllowed() {
        return !win.modalOpen && !win.typingInField()
    }

    function selectedMaskObj() {
        if (selectedMaskId === "") return null
        var list = backend.masks
        for (var i = 0; i < list.length; i++) {
            if (list[i].id === selectedMaskId) return list[i]
        }
        return null
    }

    function selectedFxLayerObj() {
        if (selectedFxLayerId === "") return null
        var list = backend.effectLayers
        for (var i = 0; i < list.length; i++) {
            if (list[i].id === selectedFxLayerId) return list[i]
        }
        return null
    }

    function toggleMaskMode() {
        win.maskMode = !win.maskMode
        if (win.maskMode) {
            win.fxRegionMode = false
            win.selectedFxLayerId = ""
            win.compareToggle = false
        } else {
            win.selectedMaskId = ""
        }
    }

    function toggleFxRegionMode() {
        win.fxRegionMode = !win.fxRegionMode
        if (win.fxRegionMode) {
            win.maskMode = false
            win.selectedMaskId = ""
            win.compareToggle = false
        }
    }

    function openUrlDialog(target) {
        urlDialogTarget = target
        urlInput.text = ""
        urlDialogOpen = true
        urlInput.forceActiveFocus()
    }

    function openBookmarkDialog() {
        if (!backend.hasAudio) return
        bookmarkLabelInput.text = backend.audioName.replace(/\.[^.]+$/, "")
        bookmarkDialogOpen = true
        bookmarkLabelInput.forceActiveFocus()
        bookmarkLabelInput.selectAll()
    }

    function startSyncedPreview() {
        if (!backend.hasVideo && !backend.hasAudio)
            return
        var dur = win.activeTimelineDuration()
        if (win.livePhotoMode) {
            if (win.previewPositionSec >= dur - 0.08)
                win.previewPositionSec = 0.0
            win.montageLastMs = Date.now()
            win.montagePlaying = true
        } else if (backend.hasVideo) {
            if (win.usingRenderedPreview) {
                videoPlayer.source = backend.previewCacheUrl
                var startR = (win.previewPositionSec > 0.05 && win.previewPositionSec < dur - 0.15)
                    ? win.previewPositionSec : 0.0
                videoPlayer.position = Math.round(startR * 1000)
                win.previewPositionSec = startR
            } else {
                videoPlayer.source = backend.videoUrl
                var trimEnd = backend.videoTrimEnd > backend.videoTrimStart ? backend.videoTrimEnd : backend.videoDuration
                var startV = (win.previewPositionSec >= backend.videoTrimStart && win.previewPositionSec < trimEnd - 0.15)
                    ? win.previewPositionSec : backend.videoTrimStart
                videoPlayer.position = Math.round(startV * 1000)
                win.previewPositionSec = startV
            }
            videoPlayer.play()
        }
        if (backend.hasAudio) {
            audioPreview.source = backend.audioUrl
            var relA = (win.usingRenderedPreview || win.livePhotoMode)
                ? win.previewPositionSec
                : Math.max(0.0, win.previewPositionSec - backend.videoTrimStart)
            audioPreview.position = Math.round((backend.audioStart + relA / Math.max(0.25, backend.playbackSpeed)) * 1000)
            audioPreview.play()
        }
    }

    function togglePreview() {
        if (!backend.hasVideo && !backend.hasAudio)
            return
        if (previewPlaying)
            stopPreview()
        else
            startSyncedPreview()
    }

    function stopPreview() {
        win.montagePlaying = false
        if (videoPlayer.playbackState !== MediaPlayer.StoppedState)
            videoPlayer.stop()
        if (audioPreview.playbackState !== MediaPlayer.StoppedState)
            audioPreview.stop()
    }

    // 60fps real-time clock for instant WYSIWYG photo montage playback (no FFmpeg render wait!)
    Timer {
        id: montageClock
        interval: 16
        repeat: true
        running: win.montagePlaying && win.livePhotoMode
        onTriggered: {
            var now = Date.now()
            var dt = Math.max(0.0, Math.min(0.1, (now - win.montageLastMs) / 1000.0))
            win.montageLastMs = now
            var dur = win.activeTimelineDuration()
            var nextPos = win.previewPositionSec + dt
            if (backend.hasAudio && audioPreview.playbackState === MediaPlayer.PlayingState && backend.audioDuration > 0.2) {
                var relFromAudio = (audioPreview.position / 1000.0) - backend.audioStart
                if (relFromAudio >= 0 && relFromAudio <= dur + 0.15)
                    nextPos = relFromAudio
            }
            if (nextPos >= dur) {
                win.previewPositionSec = 0.0
                win.stopPreview()
            } else {
                win.previewPositionSec = nextPos
            }
        }
    }

    MediaPlayer {
        id: videoPlayer
        videoOutput: videoCanvas.videoOutput
        property real livePlaybackRate: {
            if (win.usingRenderedPreview) return 1.0
            if (backend.speedRampEnabled && playbackState === MediaPlayer.PlayingState) {
                var relSec = (position / 1000.0) - backend.videoTrimStart
                if (relSec >= backend.rampStart && relSec <= backend.rampEnd)
                    return backend.rampSpeed
            }
            return backend.playbackSpeed
        }
        playbackRate: livePlaybackRate
        audioOutput: AudioOutput {
            volume: backend.hasAudio ? backend.originalVolume : 1.0
            muted: backend.hasAudio && backend.originalVolume <= 0.001
        }
        onPlaybackStateChanged: {
            if (playbackState === MediaPlayer.PlayingState)
                win.videoHasFrame = true
        }
        onPositionChanged: function(pos) {
            if (playbackState === MediaPlayer.PlayingState)
                win.previewPositionSec = pos / 1000.0
            if (playbackState !== MediaPlayer.PlayingState || win.usingRenderedPreview)
                return
            var trimEndMs = Math.round((backend.videoTrimEnd > backend.videoTrimStart
                                        ? backend.videoTrimEnd : backend.videoDuration) * 1000)
            if (trimEndMs > 500 && pos >= trimEndMs)
                win.stopPreview()
        }
        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.EndOfMedia)
                win.stopPreview()
        }
    }

    MediaPlayer {
        id: audioPreview
        audioOutput: AudioOutput {
            volume: Math.min(1.0, backend.newAudioVolume)
            muted: backend.newAudioVolume <= 0.001
        }
        onPositionChanged: function(pos) {
            if (playbackState !== MediaPlayer.PlayingState || !backend.hasVideo)
                return
            if (win.montagePlaying)
                return
            var dur = backend.effectiveDuration
            if (videoPlayer.playbackState !== MediaPlayer.PlayingState && dur > 0.5 &&
                pos >= Math.round((backend.audioStart + dur) * 1000)) {
                win.stopPreview()
            }
        }
        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.EndOfMedia &&
                (videoPlayer.playbackState === MediaPlayer.PlayingState || win.montagePlaying)) {
                audioPreview.position = 0
                audioPreview.play()
            }
        }
    }

    Connections {
        target: backend
        function onStateChanged() {
            if (backend.exporting || (!backend.hasVideo && !backend.hasAudio))
                win.stopPreview()
            if (backend.audioPath !== win.lastAudioPath) {
                win.lastAudioPath = backend.audioPath
            }
            if (!backend.hasVideo) {
                win.maskMode = false
                win.selectedMaskId = ""
                win.fxRegionMode = false
                win.selectedFxLayerId = ""
                win.videoHasFrame = false
                win.safeZonesVisible = false
                win.previewPositionSec = 0.0
                win.compareHold = false
                win.compareToggle = false
                win.montagePlaying = false
            }
        }
        function onAudioStartChanged() {
            if (win.previewPlaying && backend.hasAudio) {
                var rel = (win.usingRenderedPreview || win.livePhotoMode)
                    ? win.previewPositionSec
                    : Math.max(0.0, win.previewPositionSec - backend.videoTrimStart)
                audioPreview.position = Math.round((backend.audioStart + rel) * 1000)
            }
        }
        function onTrimChanged() {
            if (backend.hasVideo) {
                var endT = backend.videoTrimEnd > backend.videoTrimStart ? backend.videoTrimEnd : backend.videoDuration
                if (win.previewPositionSec < backend.videoTrimStart || win.previewPositionSec > endT)
                    win.previewPositionSec = backend.videoTrimStart
            }
        }
        function onMasksChanged() {
            if (win.selectedMaskId !== "" && win.selectedMaskObj() === null)
                win.selectedMaskId = ""
        }
        function onEffectLayersChanged() {
            if (win.selectedFxLayerId !== "" && win.selectedFxLayerObj() === null)
                win.selectedFxLayerId = ""
        }
        function onPreviewRenderFinished(ok, previewUrl) {
            if (ok) {
                win.stopPreview()
                win.compareToggle = false
                win.startSyncedPreview()
            }
        }
    }

    // Keyboard-first shortcuts (Space = Play/Pause, D = Beat Drop, Ctrl+E = Export)
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: { if (!win.typingInField()) win.helpVisible = !win.helpVisible } }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.helpVisible) win.helpVisible = false
            else if (win.urlDialogOpen) win.urlDialogOpen = false
            else if (win.bookmarkDialogOpen) win.bookmarkDialogOpen = false
            else if (win.libraryOpen) win.libraryOpen = false
            else if (win.maskMode) { win.maskMode = false; win.selectedMaskId = "" }
            else if (win.fxRegionMode) { win.fxRegionMode = false; win.selectedFxLayerId = "" }
            else if (win.compareToggle) win.compareToggle = false
            else win.stopPreview()
        }
    }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) { win.stopPreview(); Qt.quit() } } }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) win.togglePreview() } }
    Shortcut { sequence: "P"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) win.togglePreview() } }
    Shortcut {
        sequence: "D"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.shortcutAllowed() && (backend.hasPhotos || backend.clipCount > 1) && win.previewPositionSec >= 0.5)
                backend.setBeatDropAtPlayhead(win.previewPositionSec)
        }
    }
    Shortcut { sequence: "Ctrl+E"; context: Qt.ApplicationShortcut; onActivated: { if (backend.canExport) backend.exportDefault() } }
    Shortcut { sequences: [StandardKey.Save]; context: Qt.ApplicationShortcut; onActivated: { if (backend.canExport) backend.exportAs() } }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; onActivated: { if (!win.typingInField() && !backend.exporting && backend.canUndo) backend.undo() } }
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; onActivated: { if (!win.typingInField() && !backend.exporting && backend.canRedo) backend.redo() } }
    Shortcut { sequence: "V"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) backend.pickVideo() } }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) { inspector.selectTab(2); backend.pickAudio() } } }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) backend.loadLatestDownload() } }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) win.openUrlDialog(backend.hasVideo ? "audio" : "video") } }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; onActivated: { if (!win.typingInField() && !win.helpVisible && !win.urlDialogOpen && !win.bookmarkDialogOpen) win.libraryOpen = !win.libraryOpen } }
    Shortcut { sequence: "E"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) inspector.cycleTab(1) } }
    Shortcut { sequence: "M"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.toggleMaskMode() } }
    Shortcut { sequence: "F"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.toggleFxRegionMode() } }
    Shortcut { sequence: "G"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.safeZonesVisible = !win.safeZonesVisible } }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo && !backend.exporting) backend.saveCurrentFrame(win.currentFrameTimestamp()) } }
    Shortcut { sequence: "\\"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo && (backend.hasVideoEdits || backend.previewCacheReady)) win.compareToggle = !win.compareToggle } }
    Shortcut { sequence: "Left"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.stepFrame(-1.0 / 30.0) } }
    Shortcut { sequence: "Right"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.stepFrame(1.0 / 30.0) } }
    Shortcut { sequence: "Shift+Left"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.stepFrame(-1.0) } }
    Shortcut { sequence: "Shift+Right"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.stepFrame(1.0) } }
    Shortcut { sequence: "["; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasAudio) backend.nudgeAudioStart(-1) } }
    Shortcut { sequence: "]"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasAudio) backend.nudgeAudioStart(1) } }
    Shortcut { sequence: "O"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.outputPath !== "") backend.openOutputFile() } }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) { win.stopPreview(); backend.clearAll() } } }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // Full-window DropArea when empty so dropping anywhere just works
        DropArea {
            id: globalDrop
            anchors.fill: parent
            enabled: !backend.hasVideo
            onDropped: function(drop) {
                if (drop.hasUrls && drop.urls.length > 0) {
                    var list = []
                    for (var i = 0; i < drop.urls.length; i++)
                        list.push(drop.urls[i].toString())
                    backend.setMediaPaths(list)
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10

            // ================================================================
            // CLEAN MINIMAL TOP BAR (40px — zero clutter, no coach bar!)
            // ================================================================
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                spacing: 8

                Label {
                    text: qsTr("Dub")
                    font.pixelSize: 20
                    font.weight: Font.Bold
                    color: "#f4f4f8"
                }

                Rectangle {
                    visible: backend.hasVideo
                    radius: Math.min(4, theme.radius)
                    color: backend.losslessVideo ? "#16261d" : "#1c1c26"
                    border.color: backend.losslessVideo ? "#2f6b47" : "#2c2c38"
                    border.width: 1
                    implicitWidth: metaChipLbl.implicitWidth + 12
                    implicitHeight: 22
                    Label {
                        id: metaChipLbl
                        anchors.centerIn: parent
                        text: {
                            var _ = translator.language
                            if (backend.losslessVideo)
                                return qsTr("Lossless")
                            var ar = backend.aspectRatio !== "original" ? backend.aspectRatio : backend.videoResolution
                            return ar + " · " + backend.effectiveDuration.toLocaleString(Qt.locale(), 'f', 1) + "s"
                        }
                        font.pixelSize: 11
                        font.family: "monospace"
                        color: backend.losslessVideo ? "#86efac" : "#b8b8c6"
                    }
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Latest")
                    flat: true
                    enabled: !backend.exporting && !backend.downloading && backend.toolsAvailable
                    onClicked: backend.loadLatestDownload()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Load newest video from Downloads (L)")
                }

                Button {
                    text: qsTr("URL")
                    flat: true
                    enabled: !backend.exporting && !backend.downloading
                    onClicked: win.openUrlDialog(backend.hasVideo ? "audio" : "video")
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Download video or audio via yt-dlp (U)")
                }

                Button {
                    text: qsTr("Library")
                    flat: true
                    enabled: !backend.exporting
                    onClicked: win.libraryOpen = true
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Saved audio timestamps & pinned folder (S)")
                }

                Button {
                    text: qsTr("New")
                    flat: true
                    visible: backend.hasVideo || backend.hasAudio
                    enabled: !backend.exporting && !backend.downloading
                    onClicked: { win.stopPreview(); backend.clearAll() }
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Clear project and start fresh (R)")
                }

                Button {
                    text: "?"
                    flat: true
                    implicitWidth: 32
                    onClicked: win.helpVisible = !win.helpVisible
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Keyboard shortcuts (?)")
                }
            }

            // Missing ffmpeg/ffprobe warning banner
            Rectangle {
                Layout.fillWidth: true
                visible: !backend.toolsAvailable
                implicitHeight: missingLabel.implicitHeight + 16
                radius: theme.radius
                color: "#2b1619"
                border.color: "#7f2d36"
                border.width: 1
                Label {
                    id: missingLabel
                    anchors.fill: parent; anchors.margins: 8
                    text: backend.errorText; color: "#ff9aa2"; font.pixelSize: 12; wrapMode: Text.WordWrap
                }
            }

            // Active URL download banner
            Rectangle {
                Layout.fillWidth: true
                visible: backend.downloading
                implicitHeight: 38
                radius: theme.radius
                color: "#181d27"
                border.color: theme.accent
                border.width: 1
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 8; spacing: 8
                    BusyIndicator { running: backend.downloading; implicitWidth: 18; implicitHeight: 18 }
                    Label { Layout.fillWidth: true; text: backend.statusText; font.pixelSize: 12; color: "#e6e6eb"; elide: Text.ElideRight }
                    Button { text: qsTr("Cancel"); flat: true; onClicked: backend.cancelDownload() }
                }
            }

            // ================================================================
            // EMPTY STATE: CALM, DIRECT START SCREEN (Full Canvas!)
            // ================================================================
            Rectangle {
                visible: !backend.hasVideo
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: theme.radius
                color: "#121216"
                border.color: globalDrop.containsDrag ? theme.accent : "#22222c"
                border.width: globalDrop.containsDrag ? 2 : 1

                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 48, 780)
                    spacing: 20

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: qsTr("What are you making?")
                            font.pixelSize: 24
                            font.weight: Font.DemiBold
                            color: "#f4f4f8"
                        }
                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: qsTr("Pick a workflow or drop photos, a video, or a song anywhere.")
                            font.pixelSize: 13
                            color: "#888896"
                        }
                    }

                    // 3 Clear Horizontal Entry Cards
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        // Card 1: Hook + Beat-Drop Edit (Hero Flow!)
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            implicitHeight: 158
                            radius: Math.min(8, theme.radius + 2)
                            color: startCard1.containsMouse ? "#201d15" : "#17171e"
                            border.color: startCard1.containsMouse ? theme.accent : Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.45)
                            border.width: 1

                            MouseArea {
                                id: startCard1
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !backend.exporting && !backend.downloading && backend.toolsAvailable
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    inspector.selectTab(0)
                                    backend.pickHookEditPhotos()
                                }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    Rectangle {
                                        width: 34; height: 34; radius: Math.min(6, theme.radius)
                                        color: "#282214"
                                        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.55)
                                        border.width: 1
                                        Label { anchors.centerIn: parent; text: "✦"; font.pixelSize: 16; color: theme.accent }
                                    }
                                    Item { Layout.fillWidth: true }
                                    Rectangle {
                                        radius: 3; color: "#282214"
                                        implicitWidth: tag1.implicitWidth + 10; implicitHeight: 18
                                        Label { id: tag1; anchors.centerIn: parent; text: "3:4 · Phonk"; font.pixelSize: 9; font.weight: Font.Bold; color: theme.accent }
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Hook + Beat-Drop Edit")
                                    font.pixelSize: 14; font.weight: Font.DemiBold; color: "#f6f6fa"
                                }

                                Label {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    text: qsTr("Hold a hero intro shot with title & flag until the beat drops, then cut photos on every beat.")
                                    font.pixelSize: 11; color: "#9494a4"; wrapMode: Text.WordWrap
                                }
                            }
                        }

                        // Card 2: Swap Video Audio
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            implicitHeight: 158
                            radius: Math.min(8, theme.radius + 2)
                            color: startCard2.containsMouse ? "#1e1e28" : "#17171e"
                            border.color: startCard2.containsMouse ? theme.accent : "#2a2a36"
                            border.width: 1

                            MouseArea {
                                id: startCard2
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !backend.exporting && !backend.downloading && backend.toolsAvailable
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    inspector.selectTab(2)
                                    backend.pickVideo()
                                }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 8

                                Rectangle {
                                    width: 34; height: 34; radius: Math.min(6, theme.radius)
                                    color: "#1e1e28"; border.color: "#323242"; border.width: 1
                                    Label { anchors.centerIn: parent; text: "♫"; font.pixelSize: 16; color: theme.accent }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Swap Video Audio")
                                    font.pixelSize: 14; font.weight: Font.DemiBold; color: "#f6f6fa"
                                }

                                Label {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    text: qsTr("Replace or mix a video's soundtrack cleanly and scrub the exact drop point.")
                                    font.pixelSize: 11; color: "#9494a4"; wrapMode: Text.WordWrap
                                }
                            }
                        }

                        // Card 3: Quick Video Edit
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            implicitHeight: 158
                            radius: Math.min(8, theme.radius + 2)
                            color: startCard3.containsMouse ? "#1e1e28" : "#17171e"
                            border.color: startCard3.containsMouse ? theme.accent : "#2a2a36"
                            border.width: 1

                            MouseArea {
                                id: startCard3
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !backend.exporting && !backend.downloading && backend.toolsAvailable
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    inspector.selectTab(0)
                                    backend.pickVideo()
                                }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 8

                                Rectangle {
                                    width: 34; height: 34; radius: Math.min(6, theme.radius)
                                    color: "#1e1e28"; border.color: "#323242"; border.width: 1
                                    Label { anchors.centerIn: parent; text: "▶"; font.pixelSize: 14; color: theme.accent }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Edit a Video")
                                    font.pixelSize: 14; font.weight: Font.DemiBold; color: "#f6f6fa"
                                }

                                Label {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    text: qsTr("Trim on the timeline, reframe 9:16 or 3:4, color grade, add titles, or mask logos.")
                                    font.pixelSize: 11; color: "#9494a4"; wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }

                    // Bottom example CTA
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 10

                        Button {
                            id: tryExampleBtn
                            text: qsTr("▶ Try Hook + Beat-Drop Example")
                            enabled: !backend.exporting && !backend.downloading && backend.toolsAvailable
                            implicitHeight: 36
                            leftPadding: 16; rightPadding: 16; topPadding: 0; bottomPadding: 0
                            onClicked: {
                                backend.loadDemoProject()
                                inspector.selectTab(0)
                            }
                            contentItem: Label {
                                text: tryExampleBtn.text
                                font.pixelSize: 12; font.weight: Font.DemiBold
                                horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                                color: tryExampleBtn.enabled ? theme.accentForeground : "#6e6e7a"
                            }
                            background: Rectangle {
                                radius: Math.min(5, theme.radius)
                                color: !tryExampleBtn.enabled ? "#25252d"
                                     : tryExampleBtn.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent
                            }
                        }
                    }
                }
            }

            // ================================================================
            // ACTIVE EDITOR STUDIO (Preview + 4-Tab Inspector + Unified Timeline)
            // ================================================================
            ColumnLayout {
                visible: backend.hasVideo
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 10

                // Top Split: Preview Canvas (left) + 4-Tab Visual Inspector (right)
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 10

                    // LEFT: Calm Preview Stage + Minimal Transport Bar
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 62
                        Layout.minimumWidth: 460
                        radius: theme.radius
                        color: "#121216"
                        border.color: "#24242e"
                        border.width: 1
                        clip: true

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8

                            VideoPreviewCanvas {
                                id: videoCanvas
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                thumbUrl: backend.videoThumbUrl
                                previewThumbUrl: backend.previewThumbUrl
                                previewCacheReady: backend.previewCacheReady
                                compareOriginal: win.comparingOriginal
                                videoWidth: backend.videoWidth
                                videoHeight: backend.videoHeight
                                masks: backend.masks
                                maskMode: win.maskMode
                                selectedMaskId: win.selectedMaskId
                                effectLayers: backend.effectLayers
                                fxRegionMode: win.fxRegionMode
                                selectedFxLayerId: win.selectedFxLayerId
                                playing: win.previewPlaying
                                hasVideoFrame: win.videoHasFrame
                                currentSeconds: win.previewPositionSec
                                trimStart: backend.videoTrimStart
                                trimEnd: backend.videoTrimEnd > 0 ? backend.videoTrimEnd : backend.videoDuration
                                playbackSpeed: backend.playbackSpeed
                                effectiveDuration: backend.effectiveDuration
                                interactive: !backend.exporting
                                accentColor: theme.accent
                                flipHorizontal: backend.flipHorizontal
                                rotateDegrees: backend.rotateDegrees
                                aspectRatio: backend.aspectRatio
                                reframeMode: backend.reframeMode
                                reframeOffset: backend.reframeOffset
                                colorPreset: backend.colorPreset
                                colorBrightness: backend.colorBrightness
                                colorContrast: backend.colorContrast
                                colorSaturation: backend.colorSaturation
                                colorWarmth: backend.colorWarmth
                                colorGamma: backend.colorGamma
                                sharpenAmount: backend.sharpenAmount
                                vignette: backend.vignette
                                videoEffect: backend.videoEffect
                                filmGrain: backend.filmGrain
                                chromaShift: backend.chromaShift
                                bloomAmount: backend.bloomAmount
                                blurAmount: backend.blurAmount
                                cinemaBars: backend.cinemaBars
                                frameStyle: backend.frameStyle
                                zoomLevel: backend.zoomLevel
                                videoFadeIn: backend.videoFadeIn
                                videoFadeOut: backend.videoFadeOut
                                overlayText: backend.overlayText
                                overlayPosition: backend.overlayPosition
                                overlayStyle: backend.overlayStyle
                                overlaySize: backend.overlaySize
                                overlayTiming: backend.overlayTiming
                                safeZonesVisible: win.safeZonesVisible
                                clips: backend.clips
                                hasPhotos: backend.hasPhotos
                                hookEnabled: backend.hookEnabled
                                beatDropSec: backend.beatDropSec
                                clipTransition: backend.clipTransition
                                transitionDuration: backend.transitionDuration
                                photoMotion: backend.photoMotion
                                hookImageUrl: backend.hookImageUrl
                                hookImageScale: backend.hookImageScale
                                hookImageY: backend.hookImageY
                                emblemUrl: backend.emblemUrl
                                emblemOpacity: backend.emblemOpacity
                                emblemScale: backend.emblemScale
                                emblemTiming: backend.emblemTiming
                                onTogglePlayback: win.togglePreview()
                                onMaskCreated: function(x, y, w, h) {
                                    var id = backend.addMask(x, y, w, h)
                                    if (id !== "") win.selectedMaskId = id
                                }
                                onMaskSelected: function(maskId) { win.selectedMaskId = maskId }
                                onMaskRemoveRequested: function(maskId) {
                                    backend.removeMask(maskId)
                                    if (win.selectedMaskId === maskId) win.selectedMaskId = ""
                                }
                                onFxRegionCreated: function(x, y, w, h) {
                                    var id = backend.addEffectLayer("blur", 0.7, true, x, y, w, h, false, 0, 0)
                                    if (id !== "") win.selectedFxLayerId = id
                                }
                                onFxLayerSelected: function(layerId) { win.selectedFxLayerId = layerId }
                                onFxLayerRemoveRequested: function(layerId) {
                                    backend.removeEffectLayer(layerId)
                                    if (win.selectedFxLayerId === layerId) win.selectedFxLayerId = ""
                                }
                                onReframeOffsetDragged: function(off) { backend.reframeOffset = off }
                            }

                            // Minimal, calm transport row
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Button {
                                    id: playBtn
                                    text: win.previewPlaying ? qsTr("■ Pause") : qsTr("▶ Play")
                                    enabled: !backend.exporting
                                    implicitHeight: 28
                                    leftPadding: 11; rightPadding: 11; topPadding: 0; bottomPadding: 0
                                    onClicked: win.togglePreview()
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Play / Pause live preview (Space)")
                                    contentItem: Label {
                                        text: playBtn.text
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        color: win.previewPlaying ? theme.accentForeground : "#f0f0f6"
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: win.previewPlaying ? theme.accent : (playBtn.hovered ? "#262632" : "#1d1d26")
                                        border.color: win.previewPlaying ? theme.accent : "#323240"
                                        border.width: 1
                                    }
                                }

                                // Quick "Mark Drop (D)" button right beside Play when in Hook mode!
                                Button {
                                    id: markDropBtn
                                    visible: (backend.hasPhotos || backend.clipCount > 1) && backend.hookEnabled
                                    text: qsTr("▼ Drop Here (D)")
                                    enabled: !backend.exporting && win.previewPositionSec >= 0.5
                                    implicitHeight: 28
                                    leftPadding: 9; rightPadding: 9; topPadding: 0; bottomPadding: 0
                                    onClicked: backend.setBeatDropAtPlayhead(win.previewPositionSec)
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Snap Beat Drop to current playhead (D)")
                                    contentItem: Label {
                                        text: markDropBtn.text
                                        font.pixelSize: 11
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        color: markDropBtn.enabled ? theme.accent : "#5c5c6a"
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: markDropBtn.hovered ? "#262115" : "#1b1914"
                                        border.color: markDropBtn.enabled ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.45) : "#2a2a36"
                                        border.width: 1
                                    }
                                }

                                Item { Layout.fillWidth: true }

                                // Optional FFmpeg 720p render button ONLY when previewing heavy video FX
                                Button {
                                    id: renderPrevBtn
                                    visible: backend.renderingPreview || backend.previewCacheReady ||
                                             (backend.hasHeavyEffects && !backend.hasPhotos)
                                    text: backend.renderingPreview
                                        ? qsTr("Rendering %1%").arg(Math.round(backend.previewProgress * 100))
                                        : (backend.previewCacheReady ? qsTr("HD Preview ✓") : qsTr("Render HD Preview"))
                                    enabled: !backend.exporting && !backend.downloading
                                    implicitHeight: 28
                                    leftPadding: 9; rightPadding: 9; topPadding: 0; bottomPadding: 0
                                    onClicked: backend.renderingPreview ? backend.cancelPreviewRender() : backend.renderPreview()
                                    contentItem: Label {
                                        text: renderPrevBtn.text; font.pixelSize: 11
                                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                                        color: backend.previewCacheReady ? "#86efac" : "#d0d0dc"
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: backend.previewCacheReady ? "#14241c" : (renderPrevBtn.hovered ? "#252531" : "#1c1c25")
                                        border.color: backend.previewCacheReady ? "#34d399" : "#30303e"
                                        border.width: 1
                                    }
                                }

                                Button {
                                    id: cmpBtn
                                    visible: backend.hasVideoEdits || backend.previewCacheReady
                                    text: qsTr("Before / After")
                                    enabled: !backend.exporting && !win.maskMode && !win.fxRegionMode
                                    implicitHeight: 28
                                    leftPadding: 9; rightPadding: 9; topPadding: 0; bottomPadding: 0
                                    onPressed: win.compareHold = true
                                    onReleased: win.compareHold = false
                                    onCanceled: win.compareHold = false
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Hold to view original (\\ to toggle)")
                                    contentItem: Label {
                                        text: cmpBtn.text; font.pixelSize: 11
                                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                                        color: win.comparingOriginal ? theme.accentForeground : "#d0d0dc"
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: win.comparingOriginal ? theme.accent : (cmpBtn.hovered ? "#252531" : "#1c1c25")
                                        border.color: win.comparingOriginal ? theme.accent : "#30303e"
                                        border.width: 1
                                    }
                                }

                                Button {
                                    text: "↶"; flat: true
                                    visible: backend.canUndo || backend.canRedo
                                    enabled: !backend.exporting && backend.canUndo
                                    implicitWidth: 28; implicitHeight: 28
                                    leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                    onClicked: backend.undo()
                                    ToolTip.visible: hovered; ToolTip.text: qsTr("Undo (Ctrl+Z)")
                                }

                                Button {
                                    text: "↷"; flat: true
                                    visible: backend.canRedo
                                    enabled: !backend.exporting && backend.canRedo
                                    implicitWidth: 28; implicitHeight: 28
                                    leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                    onClicked: backend.redo()
                                    ToolTip.visible: hovered; ToolTip.text: qsTr("Redo (Ctrl+Shift+Z)")
                                }
                            }
                        }
                    }

                    // RIGHT: Calm 4-Tab Contextual Inspector
                    EditorInspector {
                        id: inspector
                        objectName: "editorInspector"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 38
                        Layout.minimumWidth: 360
                        Layout.maximumWidth: 440
                        currentPlayheadSec: win.currentFrameTimestamp()
                        selectedFxLayerId: win.selectedFxLayerId
                        audioPreviewPosSec: audioPreview.playbackState === MediaPlayer.PlayingState
                            ? (audioPreview.position / 1000.0) : -1.0
                        previewPlaying: win.previewPlaying
                        maskMode: win.maskMode
                        fxRegionMode: win.fxRegionMode
                        safeZonesVisible: win.safeZonesVisible
                        onDrawFxRegionRequested: win.toggleFxRegionMode()
                        onToggleMaskRequested: win.toggleMaskMode()
                        onToggleSafeZonesRequested: win.safeZonesVisible = !win.safeZonesVisible
                        onSaveFrameRequested: backend.saveCurrentFrame(win.currentFrameTimestamp())
                        onSelectFxLayerRequested: function(layerId) { win.selectedFxLayerId = layerId }
                        onOpenLibraryRequested: win.libraryOpen = true
                        onOpenUrlAudioRequested: win.openUrlDialog("audio")
                        onOpenBookmarkRequested: win.openBookmarkDialog()
                        onTogglePreviewRequested: win.togglePreview()
                    }
                }

                // BOTTOM: Unified Full-Width Timeline (Visual Clips + Beat Drop + Aligned Audio Waveform!)
                TimelineDock {
                    id: timelineDock
                    objectName: "timelineDock"
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: 180
                    Layout.minimumHeight: 180
                    Layout.maximumHeight: 180
                    playheadSec: win.previewPositionSec
                    totalDuration: win.activeTimelineDuration()
                    usingRenderedPreview: win.usingRenderedPreview
                    selectedFxLayerId: win.selectedFxLayerId
                    onSeekRequested: function(sec) { win.seekVideoTo(sec) }
                    onAddMusicRequested: {
                        inspector.selectTab(2)
                        backend.pickAudio()
                    }
                    onOpenAudioTabRequested: inspector.selectTab(2)
                }
            }

            // ================================================================
            // BOTTOM EXPORT BAR (52px)
            // ================================================================
            Rectangle {
                id: bottomBar
                Layout.fillWidth: true
                implicitHeight: 52
                radius: theme.radius
                color: "#141418"
                border.color: backend.errorText !== "" ? "#7f2d36" : "#262630"
                border.width: 1
                clip: true

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 12
                    spacing: 8

                    BusyIndicator {
                        visible: backend.exporting
                        running: backend.exporting
                        implicitWidth: 18; implicitHeight: 18
                    }

                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: 12
                        color: backend.errorText !== "" ? "#ff9aa2"
                             : backend.outputPath !== "" && !backend.exporting ? "#86efac"
                             : "#9494a4"
                        text: {
                            var _ = translator.language
                            if (backend.exporting) {
                                var base = backend.statusText !== "" ? backend.statusText : qsTr("Exporting…")
                                var pct = Math.round(backend.exportProgress * 100)
                                if (pct > 0) {
                                    var etaPart = backend.exportEta !== "" ? (" (" + backend.exportEta + ")") : ""
                                    return base + " " + pct + "%" + etaPart
                                }
                                return base
                            }
                            if (backend.errorText !== "") return backend.errorText
                            if (backend.statusText !== "") return backend.statusText
                            if (backend.canExport)
                                return qsTr("Ready · Space to play · Ctrl+E to export %1").arg(backend.defaultOutputName)
                            if (backend.hasVideo)
                                return qsTr("Add music or apply an edit to export")
                            return qsTr("Ready — Dub never modifies your original files")
                        }
                    }

                    Button {
                        text: qsTr("Play File")
                        flat: true
                        visible: backend.outputPath !== "" && !backend.exporting
                        onClicked: backend.openOutputFile()
                    }

                    Button {
                        text: qsTr("Folder")
                        flat: true
                        visible: backend.outputPath !== "" && !backend.exporting
                        onClicked: backend.openOutputFolder()
                    }

                    ComboBox {
                        id: formatCombo
                        visible: backend.hasVideo && !backend.exporting
                        enabled: !backend.exporting && !backend.downloading
                        implicitWidth: 106
                        implicitHeight: 32
                        font.pixelSize: 12
                        Material.roundedScale: theme.radius
                        textRole: "label"
                        valueRole: "id"
                        model: {
                            var _ = translator.language
                            return [
                                { id: "mp4", label: "MP4" },
                                { id: "target10", label: "10 MB" },
                                { id: "target16", label: "16 MB" },
                                { id: "target25", label: "25 MB" },
                                { id: "gif", label: "GIF" },
                                { id: "audio", label: qsTr("Audio Only") }
                            ]
                        }
                        currentIndex: {
                            for (var i = 0; i < model.length; i++) {
                                if (model[i].id === backend.exportFormat) return i
                            }
                            return 0
                        }
                        onActivated: function(idx) {
                            if (idx >= 0 && idx < model.length)
                                backend.exportFormat = model[idx].id
                        }
                    }

                    Button {
                        text: qsTr("Cancel")
                        flat: true
                        visible: backend.exporting
                        onClicked: backend.cancelExport()
                    }

                    Button {
                        text: qsTr("Save As…")
                        flat: true
                        visible: !backend.exporting && backend.hasVideo
                        enabled: backend.canExport
                        onClicked: backend.exportAs()
                    }

                    Button {
                        id: exportBtn
                        text: {
                            var _ = translator.language
                            if (backend.exporting) return qsTr("Exporting…")
                            if (backend.exportFormat === "gif") return qsTr("Export GIF")
                            if (backend.exportFormat === "audio") return qsTr("Extract Audio")
                            if (backend.exportFormat === "target10") return qsTr("Export 10 MB")
                            if (backend.exportFormat === "target16") return qsTr("Export 16 MB")
                            if (backend.exportFormat === "target25") return qsTr("Export 25 MB")
                            if (!backend.hasAudio) return qsTr("Export Video")
                            return backend.losslessVideo ? qsTr("Swap Audio") : qsTr("Export Video")
                        }
                        enabled: backend.canExport
                        leftPadding: 16; rightPadding: 16
                        implicitHeight: 34
                        onClicked: backend.exportDefault()
                        contentItem: Label {
                            text: exportBtn.text
                            font.pixelSize: 12; font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                            color: exportBtn.enabled ? theme.accentForeground : "#6a6a78"
                        }
                        background: Rectangle {
                            radius: theme.radius
                            color: !exportBtn.enabled ? "#24242d"
                                 : exportBtn.down ? Qt.darker(theme.accent, 1.15)
                                 : exportBtn.hovered ? Qt.lighter(theme.accent, 1.08)
                                 : theme.accent
                        }
                    }
                }

                Rectangle {
                    visible: backend.exporting
                    anchors.left: parent.left; anchors.bottom: parent.bottom
                    height: 3
                    width: parent.width * Math.max(0.03, Math.min(1.0, backend.exportProgress))
                    color: theme.accent
                    Behavior on width { NumberAnimation { duration: 120 } }
                }
            }
        }

        // Slide-over Audio Library Drawer (S)
        LibraryDrawer {
            drawerOpen: win.libraryOpen
            onCloseRequested: win.libraryOpen = false
            onBookmarkCurrentRequested: {
                win.libraryOpen = false
                win.openBookmarkDialog()
            }
            onLoadBookmarkRequested: function(path, startSeconds) {
                backend.loadAudioBookmark(path, startSeconds)
                inspector.selectTab(2)
            }
            onLoadFileRequested: function(path) {
                backend.setAudioPath(path)
                inspector.selectTab(2)
            }
        }

        // Paste URL Dialog (U)
        Rectangle {
            anchors.fill: parent
            visible: win.urlDialogOpen
            color: "#cc09090b"
            z: 50
            MouseArea { anchors.fill: parent; onClicked: win.urlDialogOpen = false }
            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 460)
                implicitHeight: urlCol.implicitHeight + 36
                radius: theme.radius; color: "#16161b"; border.color: "#2f2f39"; border.width: 1
                MouseArea { anchors.fill: parent }
                ColumnLayout {
                    id: urlCol
                    anchors.fill: parent; anchors.margins: 20; spacing: 12
                    Label { text: qsTr("Download from URL"); font.pixelSize: 16; font.weight: Font.DemiBold; color: "#f4f4f6" }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 8
                        Button {
                            id: targetVidBtn; Layout.fillWidth: true; text: qsTr("Video")
                            onClicked: win.urlDialogTarget = "video"
                            contentItem: Label { text: targetVidBtn.text; font.pixelSize: 12; font.weight: win.urlDialogTarget === "video" ? Font.DemiBold : Font.Normal; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; color: win.urlDialogTarget === "video" ? theme.accentForeground : "#c8c8d2" }
                            background: Rectangle { radius: Math.min(4, theme.radius); color: win.urlDialogTarget === "video" ? theme.accent : "#202028"; border.color: "#32323e"; border.width: 1 }
                        }
                        Button {
                            id: targetAudBtn; Layout.fillWidth: true; text: qsTr("Music / Audio")
                            onClicked: win.urlDialogTarget = "audio"
                            contentItem: Label { text: targetAudBtn.text; font.pixelSize: 12; font.weight: win.urlDialogTarget === "audio" ? Font.DemiBold : Font.Normal; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; color: win.urlDialogTarget === "audio" ? theme.accentForeground : "#c8c8d2" }
                            background: Rectangle { radius: Math.min(4, theme.radius); color: win.urlDialogTarget === "audio" ? theme.accent : "#202028"; border.color: "#32323e"; border.width: 1 }
                        }
                    }
                    TextField {
                        id: urlInput; Layout.fillWidth: true
                        placeholderText: qsTr("Paste YouTube, Instagram, TikTok, or direct URL")
                        onAccepted: {
                            if (text.trim() !== "" && backend.ytDlpAvailable) {
                                backend.downloadFromUrl(text, win.urlDialogTarget)
                                win.urlDialogOpen = false
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true; visible: !backend.ytDlpAvailable
                        text: qsTr("yt-dlp is not installed. Install yt-dlp to download URLs.")
                        font.pixelSize: 12; color: "#ff9aa2"; wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        Button { text: qsTr("Cancel"); flat: true; onClicked: win.urlDialogOpen = false }
                        Button {
                            id: dlConfirmBtn; text: qsTr("Download")
                            enabled: backend.ytDlpAvailable && urlInput.text.trim() !== ""
                            onClicked: { backend.downloadFromUrl(urlInput.text, win.urlDialogTarget); win.urlDialogOpen = false }
                            contentItem: Label { text: dlConfirmBtn.text; font.pixelSize: 13; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; color: dlConfirmBtn.enabled ? theme.accentForeground : "#6e6e7a" }
                            background: Rectangle { radius: theme.radius; color: dlConfirmBtn.enabled ? theme.accent : "#25252d" }
                        }
                    }
                }
            }
        }

        // Bookmark Current Audio Dialog (B)
        Rectangle {
            anchors.fill: parent
            visible: win.bookmarkDialogOpen
            color: "#cc09090b"
            z: 50
            MouseArea { anchors.fill: parent; onClicked: win.bookmarkDialogOpen = false }
            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 420)
                implicitHeight: bmCol.implicitHeight + 36
                radius: theme.radius; color: "#16161b"; border.color: "#2f2f39"; border.width: 1
                MouseArea { anchors.fill: parent }
                ColumnLayout {
                    id: bmCol
                    anchors.fill: parent; anchors.margins: 20; spacing: 12
                    Label { text: qsTr("Bookmark Audio Timestamp"); font.pixelSize: 16; font.weight: Font.DemiBold; color: "#f4f4f6" }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Saves %1 starting at %2").arg(backend.audioName).arg(backend.formatTime(backend.audioStart))
                        font.pixelSize: 12; color: "#9a9aa6"; elide: Text.ElideMiddle
                    }
                    TextField {
                        id: bookmarkLabelInput; Layout.fillWidth: true
                        placeholderText: qsTr("Bookmark label")
                        onAccepted: { library.addBookmark(text, backend.audioPath, backend.audioStart, backend.audioDuration); win.bookmarkDialogOpen = false }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        Button { text: qsTr("Cancel"); flat: true; onClicked: win.bookmarkDialogOpen = false }
                        Button {
                            id: saveBmBtn; text: qsTr("Save Bookmark")
                            onClicked: { library.addBookmark(bookmarkLabelInput.text, backend.audioPath, backend.audioStart, backend.audioDuration); win.bookmarkDialogOpen = false }
                            contentItem: Label { text: saveBmBtn.text; font.pixelSize: 13; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; color: theme.accentForeground }
                            background: Rectangle { radius: theme.radius; color: theme.accent }
                        }
                    }
                }
            }
        }

        // Keyboard Shortcuts Overlay (?)
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#cc09090b"
            z: 60
            MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }
            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 520)
                implicitHeight: helpCol.implicitHeight + 36
                radius: theme.radius; color: "#16161b"; border.color: "#2f2f39"; border.width: 1
                MouseArea { anchors.fill: parent }
                ColumnLayout {
                    id: helpCol
                    anchors.fill: parent; anchors.margins: 20; spacing: 12
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: qsTr("Keyboard Shortcuts"); font.pixelSize: 16; font.weight: Font.DemiBold; color: "#f4f4f6" }
                        Item { Layout.fillWidth: true }
                        Button { text: "×"; flat: true; implicitWidth: 30; implicitHeight: 30; onClicked: win.helpVisible = false }
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 16
                        rowSpacing: 6
                        Repeater {
                            model: {
                                var _ = translator.language
                                return [
                                    { k: "Space", d: qsTr("Play / Pause live preview") },
                                    { k: "D", d: qsTr("Set Beat Drop at playhead") },
                                    { k: "Ctrl+E", d: qsTr("Export video") },
                                    { k: "Ctrl+S", d: qsTr("Save As…") },
                                    { k: "← / →", d: qsTr("Step frame (Shift for 1s)") },
                                    { k: "[ / ]", d: qsTr("Nudge music start −1s / +1s") },
                                    { k: "V / A", d: qsTr("Pick video / Pick music") },
                                    { k: "L / U / S", d: qsTr("Latest download / URL / Library") },
                                    { k: "E", d: qsTr("Switch Inspector tab") },
                                    { k: "\\", d: qsTr("Toggle Before / After compare") },
                                    { k: "M / F / G", d: qsTr("Mask logo / FX area / Safe zones") },
                                    { k: "Ctrl+Z", d: qsTr("Undo / Ctrl+Shift+Z Redo") },
                                    { k: "R / Q", d: qsTr("New project / Quit") }
                                ]
                            }
                            delegate: RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Rectangle {
                                    radius: 3; color: "#22222c"; border.color: "#343444"; border.width: 1
                                    implicitWidth: Math.max(52, keyLbl.implicitWidth + 10); implicitHeight: 22
                                    Label { id: keyLbl; anchors.centerIn: parent; text: modelData.k; font.pixelSize: 10; font.family: "monospace"; font.weight: Font.DemiBold; color: theme.accent }
                                }
                                Label { Layout.fillWidth: true; text: modelData.d; font.pixelSize: 11; color: "#d0d0dc"; elide: Text.ElideRight }
                            }
                        }
                    }
                }
            }
        }
    }
}
