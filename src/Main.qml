import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtMultimedia

ApplicationWindow {
    id: win
    width: 1080
    height: 740
    minimumWidth: 860
    minimumHeight: 650
    visible: true
    title: qsTr("Dub")
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property bool libraryOpen: false
    property bool editDrawerOpen: false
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
    readonly property bool comparingOriginal: (compareHold || compareToggle) && !maskMode && !fxRegionMode
    readonly property bool usingRenderedPreview: backend.previewCacheReady && !comparingOriginal && !maskMode && !fxRegionMode

    property bool modalOpen: helpVisible || libraryOpen || editDrawerOpen || urlDialogOpen || bookmarkDialogOpen
    property bool previewPlaying: videoPlayer.playbackState === MediaPlayer.PlayingState ||
                                  audioPreview.playbackState === MediaPlayer.PlayingState

    function activeTimelineDuration() {
        if (win.usingRenderedPreview)
            return Math.max(0.1, backend.effectiveDuration)
        return Math.max(0.1, backend.videoDuration)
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
        if (!(backend.firstClipIsImage && !win.usingRenderedPreview)) {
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
            var relSec = win.usingRenderedPreview ? clamped : Math.max(0.0, clamped - backend.videoTrimStart)
            audioPreview.position = Math.round((backend.audioStart + relSec / Math.max(0.25, backend.playbackSpeed)) * 1000)
        }
    }

    function stepFrame(deltaSeconds) {
        if (!backend.hasVideo)
            return
        if (win.previewPlaying) {
            videoPlayer.pause()
            if (audioPreview.playbackState === MediaPlayer.PlayingState)
                audioPreview.pause()
        }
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
        if (selectedMaskId === "")
            return null
        var list = backend.masks
        for (var i = 0; i < list.length; i++) {
            if (list[i].id === selectedMaskId)
                return list[i]
        }
        return null
    }

    function selectedFxLayerObj() {
        if (selectedFxLayerId === "")
            return null
        var list = backend.effectLayers
        for (var i = 0; i < list.length; i++) {
            if (list[i].id === selectedFxLayerId)
                return list[i]
        }
        return null
    }

    function selectedFxLayerIndex() {
        if (selectedFxLayerId === "")
            return -1
        var list = backend.effectLayers
        for (var i = 0; i < list.length; i++) {
            if (list[i].id === selectedFxLayerId)
                return i
        }
        return -1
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
        if (!backend.hasAudio)
            return
        bookmarkLabelInput.text = backend.audioName.replace(/\.[^.]+$/, "")
        bookmarkDialogOpen = true
        bookmarkLabelInput.forceActiveFocus()
        bookmarkLabelInput.selectAll()
    }

    function startSyncedPreview() {
        if (!backend.hasVideo && !backend.hasAudio)
            return
        if (backend.hasVideo && !(backend.firstClipIsImage && !win.usingRenderedPreview)) {
            if (win.usingRenderedPreview) {
                videoPlayer.source = backend.previewCacheUrl
                var startR = (win.previewPositionSec > 0.05 && win.previewPositionSec < backend.effectiveDuration - 0.15)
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
            var relA = win.usingRenderedPreview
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
        if (videoPlayer.playbackState !== MediaPlayer.StoppedState)
            videoPlayer.stop()
        if (audioPreview.playbackState !== MediaPlayer.StoppedState)
            audioPreview.stop()
    }

    MediaPlayer {
        id: videoPlayer
        videoOutput: videoCanvas.videoOutput
        property real livePlaybackRate: {
            if (win.usingRenderedPreview)
                return 1.0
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
            if (playbackState !== MediaPlayer.PlayingState)
                return
            if (win.usingRenderedPreview)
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
            if (playbackState !== MediaPlayer.PlayingState)
                return
            // When previewing audio alone, stop after effective video duration if a video is loaded.
            if (!backend.hasVideo)
                return
            var dur = backend.effectiveDuration
            if (videoPlayer.playbackState !== MediaPlayer.PlayingState && dur > 0.5 &&
                pos >= Math.round((backend.audioStart + dur) * 1000)) {
                win.stopPreview()
            }
        }
        onMediaStatusChanged: {
            // Loop replacement audio seamlessly while target video is still playing.
            if (mediaStatus === MediaPlayer.EndOfMedia &&
                videoPlayer.playbackState === MediaPlayer.PlayingState) {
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
            }
        }
        function onAudioStartChanged() {
            if (win.previewPlaying && backend.hasAudio) {
                audioPreview.position = Math.round(backend.audioStart * 1000)
                if (backend.hasVideo && videoPlayer.playbackState === MediaPlayer.PlayingState)
                    videoPlayer.position = win.usingRenderedPreview ? 0 : Math.round(backend.videoTrimStart * 1000)
            }
        }
        function onTrimChanged() {
            if (backend.hasVideo) {
                var endT = backend.videoTrimEnd > backend.videoTrimStart ? backend.videoTrimEnd : backend.videoDuration
                if (win.previewPositionSec < backend.videoTrimStart || win.previewPositionSec > endT)
                    win.previewPositionSec = backend.videoTrimStart
            }
            if (win.previewPlaying && backend.hasVideo) {
                videoPlayer.position = Math.round(backend.videoTrimStart * 1000)
                if (backend.hasAudio)
                    audioPreview.position = Math.round(backend.audioStart * 1000)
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
        function onPreviewCacheChanged() {
            if (!backend.previewCacheReady && videoPlayer.playbackState === MediaPlayer.PlayingState &&
                videoPlayer.source.toString().indexOf("preview_") >= 0) {
                win.stopPreview()
            }
        }
        function onPreviewRenderFinished(ok, previewUrl) {
            if (ok) {
                win.stopPreview()
                win.compareToggle = false
                win.startSyncedPreview()
            }
        }
    }

    // Keyboard-first shortcuts (Omarchy convention)
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: { if (!win.typingInField()) win.helpVisible = !win.helpVisible } }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.helpVisible) win.helpVisible = false
            else if (win.urlDialogOpen) win.urlDialogOpen = false
            else if (win.bookmarkDialogOpen) win.bookmarkDialogOpen = false
            else if (win.editDrawerOpen) win.editDrawerOpen = false
            else if (win.libraryOpen) win.libraryOpen = false
            else if (win.maskMode) { win.maskMode = false; win.selectedMaskId = "" }
            else if (win.fxRegionMode) { win.fxRegionMode = false; win.selectedFxLayerId = "" }
            else if (win.selectedFxLayerId !== "") win.selectedFxLayerId = ""
            else if (win.compareToggle) win.compareToggle = false
            else win.stopPreview()
        }
    }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) { win.stopPreview(); Qt.quit() } } }
    Shortcut { sequence: "V"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) backend.pickVideo() } }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) backend.pickAudio() } }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) backend.loadLatestDownload() } }
    Shortcut { sequence: "P"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) win.togglePreview() } }
    Shortcut {
        sequence: "Shift+P"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.shortcutAllowed() && backend.hasVideo && backend.hasHeavyEffects &&
                !backend.renderingPreview && !backend.exporting) {
                backend.renderPreview()
            }
        }
    }
    Shortcut {
        sequence: "\\"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.shortcutAllowed() && backend.hasVideo && !win.maskMode && !win.fxRegionMode &&
                (backend.hasVideoEdits || backend.previewCacheReady)) {
                win.compareToggle = !win.compareToggle
            }
        }
    }
    Shortcut {
        sequence: "M"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.shortcutAllowed() && backend.hasVideo)
                win.toggleMaskMode()
        }
    }
    Shortcut {
        sequence: "F"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.shortcutAllowed() && backend.hasVideo)
                win.toggleFxRegionMode()
        }
    }
    Shortcut { sequence: "E"; context: Qt.ApplicationShortcut; onActivated: { if (!win.typingInField() && !win.helpVisible && !win.urlDialogOpen && !win.bookmarkDialogOpen) { win.libraryOpen = false; win.editDrawerOpen = !win.editDrawerOpen } } }
    Shortcut { sequence: "B"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasAudio) win.openBookmarkDialog() } }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; onActivated: { if (!win.typingInField() && !win.helpVisible && !win.urlDialogOpen && !win.bookmarkDialogOpen) { win.editDrawerOpen = false; win.libraryOpen = !win.libraryOpen } } }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) win.openUrlDialog(backend.hasVideo ? "audio" : "video") } }
    Shortcut { sequence: "G"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo && !win.maskMode && !win.fxRegionMode) win.safeZonesVisible = !win.safeZonesVisible } }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo && !backend.exporting) backend.saveCurrentFrame(win.currentFrameTimestamp()) } }
    Shortcut { sequence: ","; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.stepFrame(-1.0 / 30.0) } }
    Shortcut { sequence: "."; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.stepFrame(1.0 / 30.0) } }
    Shortcut { sequence: "Left"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.stepFrame(-1.0 / 30.0) } }
    Shortcut { sequence: "Right"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.stepFrame(1.0 / 30.0) } }
    Shortcut { sequence: "Shift+Left"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.stepFrame(-1.0) } }
    Shortcut { sequence: "Shift+Right"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasVideo) win.stepFrame(1.0) } }
    Shortcut { sequence: "["; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasAudio) backend.nudgeAudioStart(-1) } }
    Shortcut { sequence: "]"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasAudio) backend.nudgeAudioStart(1) } }
    Shortcut { sequence: "Shift+["; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasAudio) backend.nudgeAudioStart(-5) } }
    Shortcut { sequence: "Shift+]"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.hasAudio) backend.nudgeAudioStart(5) } }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.canExport) backend.exportDefault() } }
    Shortcut { sequences: [StandardKey.Save]; context: Qt.ApplicationShortcut; onActivated: { if (backend.canExport) backend.exportAs() } }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; onActivated: { if (!win.typingInField() && !backend.exporting && backend.canUndo) backend.undo() } }
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; onActivated: { if (!win.typingInField() && !backend.exporting && backend.canRedo) backend.redo() } }
    Shortcut { sequence: "O"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed() && backend.outputPath !== "") backend.openOutputFile() } }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; onActivated: { if (win.shortcutAllowed()) { win.stopPreview(); backend.clearAll() } } }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            // Top bar
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ColumnLayout {
                    spacing: 2
                    Label {
                        text: qsTr("Dub")
                        font.pixelSize: 22
                        font.weight: Font.DemiBold
                        color: "#f4f4f6"
                    }
                    Label {
                        text: qsTr("Instant video edits & audio swapping")
                        font.pixelSize: 12
                        color: "#8e8e98"
                    }
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Library")
                    flat: true
                    enabled: !backend.exporting
                    onClicked: {
                        win.editDrawerOpen = false
                        win.libraryOpen = true
                    }
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Saved audio timestamps & pinned folder (S)")
                }

                Button {
                    text: qsTr("Paste URL")
                    flat: true
                    enabled: !backend.exporting && !backend.downloading
                    onClicked: win.openUrlDialog(backend.hasVideo ? "audio" : "video")
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Download video or audio via yt-dlp (U)")
                }

                Button {
                    text: qsTr("Latest Download")
                    flat: true
                    enabled: !backend.exporting && !backend.downloading && backend.toolsAvailable
                    onClicked: backend.loadLatestDownload()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Load newest video from Downloads (L)")
                }

                Button {
                    text: qsTr("Reset")
                    flat: true
                    visible: backend.hasVideo || backend.hasAudio
                    enabled: !backend.exporting && !backend.downloading
                    onClicked: { win.stopPreview(); backend.clearAll() }
                }

                Button {
                    text: "?"
                    flat: true
                    implicitWidth: 36
                    onClicked: win.helpVisible = !win.helpVisible
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Keyboard shortcuts (?)")
                }
            }

            // Missing ffmpeg/ffprobe warning banner
            Rectangle {
                Layout.fillWidth: true
                visible: !backend.toolsAvailable
                implicitHeight: missingLabel.implicitHeight + 18
                radius: theme.radius
                color: "#2b1619"
                border.color: "#7f2d36"
                border.width: 1

                Label {
                    id: missingLabel
                    anchors.fill: parent
                    anchors.margins: 9
                    text: backend.errorText
                    color: "#ff9aa2"
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }
            }

            // Active URL download banner
            Rectangle {
                Layout.fillWidth: true
                visible: backend.downloading
                implicitHeight: 40
                radius: theme.radius
                color: "#181d27"
                border.color: theme.accent
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 8
                    spacing: 10

                    BusyIndicator {
                        running: backend.downloading
                        implicitWidth: 20
                        implicitHeight: 20
                    }

                    Label {
                        Layout.fillWidth: true
                        text: backend.statusText
                        font.pixelSize: 12
                        color: "#e6e6eb"
                        elide: Text.ElideRight
                    }

                    Button {
                        text: qsTr("Cancel")
                        flat: true
                        onClicked: backend.cancelDownload()
                    }
                }
            }

            // Main two-pane workspace
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 16

                // LEFT CARD: Target Video
                Rectangle {
                    id: videoCard
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    radius: theme.radius
                    color: "#151519"
                    border.width: videoDrop.containsDrag ? 2 : 1
                    border.color: videoDrop.containsDrag ? theme.accent : "#27272f"

                    DropArea {
                        id: videoDrop
                        anchors.fill: parent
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
                        anchors.margins: 16
                        spacing: 10

                        // Video header + badges
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Label {
                                text: backend.hasPhotos
                                    ? qsTr("1. PHOTO MONTAGE")
                                    : qsTr("1. TARGET VIDEO / PHOTOS")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }

                            Item { Layout.fillWidth: true }

                            Rectangle {
                                visible: backend.hasVideo
                                radius: Math.min(4, theme.radius)
                                color: backend.losslessVideo ? "#16261d" : "#242015"
                                implicitWidth: codecTag.implicitWidth + 12
                                implicitHeight: 22
                                Label {
                                    id: codecTag
                                    anchors.centerIn: parent
                                    text: backend.losslessVideo ? qsTr("Lossless copy") : qsTr("Re-encode")
                                    font.pixelSize: 11
                                    color: backend.losslessVideo ? "#86efac" : theme.accent
                                }
                            }

                            Rectangle {
                                visible: backend.hasVideo
                                radius: Math.min(4, theme.radius)
                                color: !backend.hasAudio
                                    ? (backend.videoHasAudio ? "#1c2432" : "#22222b")
                                    : (backend.originalVolume <= 0.001 ? "#271b1d" : "#1c2432")
                                implicitWidth: origTag.implicitWidth + 12
                                implicitHeight: 22
                                Label {
                                    id: origTag
                                    anchors.centerIn: parent
                                    text: {
                                        var _ = translator.language
                                        if (!backend.hasAudio)
                                            return backend.videoHasAudio ? qsTr("Original audio") : qsTr("Silent video")
                                        if (backend.originalVolume <= 0.001)
                                            return qsTr("Audio muted")
                                        var pct = Math.round(backend.originalVolume * 100)
                                        return backend.isolateVocals
                                            ? qsTr("Speech %1%").arg(pct)
                                            : qsTr("Original %1%").arg(pct)
                                    }
                                    font.pixelSize: 11
                                    color: !backend.hasAudio
                                        ? (backend.videoHasAudio ? "#93c5fd" : "#9a9aa6")
                                        : (backend.originalVolume <= 0.001 ? "#f28b82" : "#93c5fd")
                                }
                            }
                        }

                        // Empty video state
                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: !backend.hasVideo

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 24, 300)
                                spacing: 10

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    width: 54
                                    height: 54
                                    radius: Math.min(12, theme.radius + 4)
                                    color: "#1f1f26"
                                    border.color: "#2e2e38"
                                    border.width: 1
                                    Label {
                                        anchors.centerIn: parent
                                        text: "▶"
                                        font.pixelSize: 22
                                        color: theme.accent
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Drop video or photos here")
                                    font.pixelSize: 15
                                    font.weight: Font.Medium
                                    color: "#e6e6eb"
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Edit videos, build beat-synced photo montages with viral transitions, or swap audio.")
                                    font.pixelSize: 12
                                    color: "#7f7f8a"
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 4
                                    spacing: 6

                                    Button {
                                        id: chooseVideoBtn
                                        text: qsTr("Choose Video / Photos")
                                        enabled: !backend.exporting && !backend.downloading && backend.toolsAvailable
                                        onClicked: backend.pickVideo()
                                        leftPadding: 14
                                        rightPadding: 14
                                        background: Rectangle {
                                            radius: theme.radius
                                            color: chooseVideoBtn.down ? "#2f2f3b" : chooseVideoBtn.hovered ? "#282832" : "#21212a"
                                            border.color: "#343440"
                                            border.width: 1
                                        }
                                    }

                                    Button {
                                        text: qsTr("Latest")
                                        flat: true
                                        enabled: !backend.exporting && !backend.downloading && backend.toolsAvailable
                                        onClicked: backend.loadLatestDownload()
                                    }

                                    Button {
                                        text: qsTr("URL")
                                        flat: true
                                        enabled: !backend.exporting && !backend.downloading
                                        onClicked: win.openUrlDialog("video")
                                    }
                                }
                            }
                        }

                        // Loaded video workspace
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: backend.hasVideo
                            spacing: 8

                            VideoPreviewCanvas {
                                id: videoCanvas
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.minimumHeight: (backend.clipCount > 1 || backend.hasPhotos) ? 128 : 175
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
                                playing: videoPlayer.playbackState === MediaPlayer.PlayingState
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
                                safeZonesVisible: win.safeZonesVisible
                                onTogglePlayback: win.togglePreview()
                                onMaskCreated: function(x, y, w, h) {
                                    var id = backend.addMask(x, y, w, h)
                                    if (id !== "")
                                        win.selectedMaskId = id
                                }
                                onMaskSelected: function(maskId) { win.selectedMaskId = maskId }
                                onMaskRemoveRequested: function(maskId) {
                                    backend.removeMask(maskId)
                                    if (win.selectedMaskId === maskId)
                                        win.selectedMaskId = ""
                                }
                                onFxRegionCreated: function(x, y, w, h) {
                                    var id = backend.addEffectLayer("blur", 0.7, true, x, y, w, h, false, 0, 0)
                                    if (id !== "")
                                        win.selectedFxLayerId = id
                                }
                                onFxLayerSelected: function(layerId) { win.selectedFxLayerId = layerId }
                                onFxLayerRemoveRequested: function(layerId) {
                                    backend.removeEffectLayer(layerId)
                                    if (win.selectedFxLayerId === layerId)
                                        win.selectedFxLayerId = ""
                                }
                                onReframeOffsetDragged: function(off) { backend.reframeOffset = off }
                            }

                            // Scrubbable video playhead timeline bar
                            Item {
                                id: playheadBar
                                Layout.fillWidth: true
                                Layout.preferredHeight: 22
                                readonly property real totalDur: win.activeTimelineDuration()
                                readonly property real frac: Math.max(0.0, Math.min(1.0, win.previewPositionSec / totalDur))
                                readonly property real trimStartFrac: win.usingRenderedPreview ? 0.0 : Math.max(0.0, Math.min(1.0, backend.videoTrimStart / totalDur))
                                readonly property real trimEndFrac: win.usingRenderedPreview ? 1.0 : Math.max(trimStartFrac, Math.min(1.0, (backend.videoTrimEnd > 0 ? backend.videoTrimEnd : totalDur) / totalDur))

                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width
                                    height: 6
                                    radius: 3
                                    color: "#22222c"

                                    // Highlighted active trim span
                                    Rectangle {
                                        x: parent.width * playheadBar.trimStartFrac
                                        width: Math.max(2, parent.width * (playheadBar.trimEndFrac - playheadBar.trimStartFrac))
                                        height: parent.height
                                        radius: 3
                                        color: "#363645"
                                    }

                                    // Progress fill up to playhead
                                    Rectangle {
                                        x: parent.width * playheadBar.trimStartFrac
                                        width: Math.max(0, Math.min(parent.width - x, parent.width * (playheadBar.frac - playheadBar.trimStartFrac)))
                                        height: parent.height
                                        radius: 3
                                        color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.72)
                                    }

                                    // Timed FX layer span markers on the timeline
                                    Repeater {
                                        model: backend.effectLayers
                                        delegate: Rectangle {
                                            visible: modelData.hasTimeRange && playheadBar.totalDur > 0.05
                                            property real sFrac: Math.max(0.0, Math.min(1.0, modelData.start / playheadBar.totalDur))
                                            property real eFrac: Math.max(sFrac, Math.min(1.0, modelData.end / playheadBar.totalDur))
                                            x: parent.width * sFrac
                                            y: -3
                                            width: Math.max(4, parent.width * (eFrac - sFrac))
                                            height: modelData.id === win.selectedFxLayerId ? 4 : 3
                                            radius: 2
                                            color: modelData.id === win.selectedFxLayerId ? "#38bdf8" : Qt.rgba(56 / 255, 189 / 255, 248 / 255, 0.72)
                                        }
                                    }

                                    // Detected audio beat tick marks
                                    Repeater {
                                        model: backend.beatTimestamps
                                        delegate: Rectangle {
                                            visible: playheadBar.totalDur > 0.05 && modelData >= 0 && modelData <= playheadBar.totalDur
                                            x: Math.max(0, Math.min(parent.width - 1, parent.width * (modelData / playheadBar.totalDur)))
                                            y: -1
                                            width: 1
                                            height: parent.height + 2
                                            color: Qt.rgba(1.0, 1.0, 1.0, 0.28)
                                        }
                                    }

                                    // Timed SFX hit markers on the timeline
                                    Repeater {
                                        model: backend.sfxHits
                                        delegate: Rectangle {
                                            visible: playheadBar.totalDur > 0.05
                                            property real tFrac: Math.max(0.0, Math.min(1.0, modelData.timestamp / playheadBar.totalDur))
                                            x: Math.max(0, Math.min(parent.width - 4, parent.width * tFrac - 2))
                                            y: parent.height
                                            width: 4
                                            height: 5
                                            radius: 2
                                            color: "#fb923c"
                                        }
                                    }
                                }

                                // Crisp playhead thumb
                                Rectangle {
                                    width: 10
                                    height: 14
                                    radius: Math.min(3, theme.radius)
                                    anchors.verticalCenter: parent.verticalCenter
                                    x: Math.max(0, Math.min(parent.width - width, parent.width * playheadBar.frac - width * 0.5))
                                    color: theme.accent
                                    border.color: "#0e0e10"
                                    border.width: 1
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    enabled: !backend.exporting && backend.hasVideo
                                    cursorShape: Qt.PointingHandCursor
                                    preventStealing: true
                                    function scrub(mx) {
                                        var r = Math.max(0.0, Math.min(1.0, mx / Math.max(1, width)))
                                        win.seekVideoTo(r * playheadBar.totalDur)
                                    }
                                    onPressed: function(mouse) { scrub(mouse.x) }
                                    onPositionChanged: function(mouse) { if (pressed) scrub(mouse.x) }
                                }
                            }

                            // Video preview bar: Play/Stop + Timestamp + Render Preview + Guides (G) + Frame (C) + Compare (\)
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5

                                Button {
                                    id: previewPlayBtn
                                    text: win.previewPlaying ? qsTr("■ Stop") : qsTr("▶ Preview")
                                    enabled: !backend.exporting
                                    implicitHeight: 28
                                    leftPadding: 9
                                    rightPadding: 9
                                    topPadding: 0
                                    bottomPadding: 0
                                    onClicked: win.togglePreview()
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Play / stop preview (P)")
                                    contentItem: Label {
                                        text: previewPlayBtn.text
                                        font.pixelSize: 11
                                        font.weight: win.previewPlaying ? Font.DemiBold : Font.Normal
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        color: win.previewPlaying ? theme.accent : "#d6d6de"
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: previewPlayBtn.hovered ? "#252530" : "#1d1d25"
                                        border.color: win.previewPlaying ? theme.accent : "#32323e"
                                        border.width: 1
                                    }
                                }

                                Label {
                                    text: {
                                        var _ = translator.language
                                        return backend.formatTime(win.previewPositionSec) + " / " + backend.formatTime(backend.effectiveDuration)
                                    }
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    color: "#8e8e98"
                                }

                                Item { Layout.fillWidth: true }

                                // Render Preview button for heavy FFmpeg-only effects
                                Button {
                                    id: renderPreviewBtn
                                    visible: backend.hasHeavyEffects || backend.renderingPreview
                                    text: backend.renderingPreview
                                        ? qsTr("Cancel %1%").arg(Math.round(backend.previewProgress * 100))
                                        : (backend.previewCacheReady ? qsTr("Preview Ready") : qsTr("Render Preview"))
                                    enabled: !backend.exporting && !backend.downloading
                                    implicitHeight: 28
                                    leftPadding: 8
                                    rightPadding: 8
                                    topPadding: 0
                                    bottomPadding: 0
                                    onClicked: {
                                        if (backend.renderingPreview)
                                            backend.cancelPreviewRender()
                                        else
                                            backend.renderPreview()
                                    }
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Render fast 720p preview for heavy effects (Shift+P)")
                                    contentItem: RowLayout {
                                        spacing: 5
                                        BusyIndicator {
                                            visible: backend.renderingPreview
                                            running: backend.renderingPreview
                                            implicitWidth: 14
                                            implicitHeight: 14
                                            Layout.alignment: Qt.AlignVCenter
                                        }
                                        Label {
                                            text: renderPreviewBtn.text
                                            font.pixelSize: 11
                                            font.weight: backend.previewCacheReady ? Font.DemiBold : Font.Normal
                                            verticalAlignment: Text.AlignVCenter
                                            Layout.alignment: Qt.AlignVCenter
                                            color: backend.renderingPreview ? theme.accent
                                                 : backend.previewCacheReady ? "#86efac"
                                                 : "#d6d6de"
                                        }
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: backend.previewCacheReady ? "#14241c" : (renderPreviewBtn.hovered ? "#252530" : "#1d1d25")
                                        border.color: backend.renderingPreview ? theme.accent
                                                    : backend.previewCacheReady ? "#34d399"
                                                    : "#32323e"
                                        border.width: 1
                                    }
                                }

                                // Safe-Zone Guides toggle (G)
                                Button {
                                    id: guidesBtn
                                    text: qsTr("Guides")
                                    enabled: !backend.exporting && !win.maskMode && !win.fxRegionMode
                                    implicitHeight: 28
                                    leftPadding: 8
                                    rightPadding: 8
                                    topPadding: 0
                                    bottomPadding: 0
                                    onClicked: win.safeZonesVisible = !win.safeZonesVisible
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Toggle Reels / TikTok / Shorts safe-zone guides (G)")
                                    contentItem: Label {
                                        text: guidesBtn.text
                                        font.pixelSize: 11
                                        font.weight: win.safeZonesVisible ? Font.DemiBold : Font.Normal
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        color: !guidesBtn.enabled ? "#5e5e6a"
                                             : win.safeZonesVisible ? theme.accentForeground
                                             : "#d6d6de"
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: !guidesBtn.enabled ? "#17171d"
                                             : win.safeZonesVisible ? theme.accent
                                             : (guidesBtn.hovered ? "#252530" : "#1d1d25")
                                        border.color: win.safeZonesVisible ? theme.accent : "#32323e"
                                        border.width: 1
                                    }
                                }

                                // Save Current Frame PNG button (C)
                                Button {
                                    id: saveFrameBtn
                                    text: qsTr("Frame")
                                    enabled: !backend.exporting && backend.hasVideo
                                    implicitHeight: 28
                                    leftPadding: 8
                                    rightPadding: 8
                                    topPadding: 0
                                    bottomPadding: 0
                                    onClicked: backend.saveCurrentFrame(win.currentFrameTimestamp())
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Save current frame as PNG beside video (C)")
                                    contentItem: Label {
                                        text: saveFrameBtn.text
                                        font.pixelSize: 11
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        color: !saveFrameBtn.enabled ? "#5e5e6a" : "#d6d6de"
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: !saveFrameBtn.enabled ? "#17171d" : (saveFrameBtn.hovered ? "#252530" : "#1d1d25")
                                        border.color: "#32323e"
                                        border.width: 1
                                    }
                                }

                                // Hold-to-Compare (Before / After) button
                                Button {
                                    id: compareBtn
                                    text: qsTr("Compare")
                                    enabled: !backend.exporting && !win.maskMode && !win.fxRegionMode && (backend.hasVideoEdits || backend.previewCacheReady)
                                    implicitHeight: 28
                                    leftPadding: 8
                                    rightPadding: 8
                                    topPadding: 0
                                    bottomPadding: 0
                                    onPressed: win.compareHold = true
                                    onReleased: win.compareHold = false
                                    onCanceled: win.compareHold = false
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Hold to see original unedited video (\\ to toggle)")
                                    contentItem: Label {
                                        text: compareBtn.text
                                        font.pixelSize: 11
                                        font.weight: win.comparingOriginal ? Font.DemiBold : Font.Normal
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        color: !compareBtn.enabled ? "#5e5e6a"
                                             : win.comparingOriginal ? theme.accentForeground
                                             : "#d6d6de"
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: !compareBtn.enabled ? "#17171d"
                                             : win.comparingOriginal ? theme.accent
                                             : (compareBtn.hovered ? "#252530" : "#1d1d25")
                                        border.color: win.comparingOriginal ? theme.accent : "#32323e"
                                        border.width: 1
                                    }
                                }
                            }

                            // Quick video trim slider
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Label {
                                    text: qsTr("Trim")
                                    font.pixelSize: 11
                                    color: "#8e8e98"
                                }

                                RangeSlider {
                                    id: trimSlider
                                    Layout.fillWidth: true
                                    implicitHeight: 30
                                    from: 0
                                    to: Math.max(0.5, backend.videoDuration)
                                    first.value: backend.videoTrimStart
                                    second.value: backend.videoTrimEnd > 0 ? backend.videoTrimEnd : backend.videoDuration
                                    enabled: !backend.exporting && backend.videoDuration > 0.6
                                    first.onMoved: backend.setVideoTrim(first.value, second.value)
                                    second.onMoved: backend.setVideoTrim(first.value, second.value)
                                }

                                Label {
                                    text: {
                                        var _ = translator.language
                                        return qsTr("%1 – %2")
                                            .arg(backend.formatTime(backend.videoTrimStart))
                                            .arg(backend.formatTime(backend.videoTrimEnd > 0 ? backend.videoTrimEnd : backend.videoDuration))
                                    }
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    color: backend.hasVideoTrim ? theme.accent : "#8e8e98"
                                }

                                Button {
                                    text: qsTr("Reset")
                                    flat: true
                                    visible: backend.hasVideoTrim
                                    implicitHeight: 28
                                    leftPadding: 8
                                    rightPadding: 8
                                    enabled: !backend.exporting
                                    onClicked: backend.resetVideoTrim()
                                }
                            }

                            // Selected mask timing strip (shown only when a mask is selected)
                            Rectangle {
                                id: maskTimingBar
                                property var activeMask: {
                                    var _ = backend.masks
                                    return win.selectedMaskObj()
                                }
                                Layout.fillWidth: true
                                visible: activeMask !== null
                                implicitHeight: 38
                                radius: Math.min(4, theme.radius)
                                color: "#1c1c24"
                                border.color: "#323240"
                                border.width: 1

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 6
                                    spacing: 6

                                    Label {
                                        text: maskTimingBar.activeMask
                                            ? qsTr("Mask %1×%2").arg(maskTimingBar.activeMask.w).arg(maskTimingBar.activeMask.h)
                                            : ""
                                        font.pixelSize: 11
                                        font.weight: Font.Medium
                                        color: theme.accent
                                    }

                                    CheckBox {
                                        id: maskTimedCheck
                                        text: qsTr("Time range")
                                        checked: maskTimingBar.activeMask ? maskTimingBar.activeMask.hasTimeRange : false
                                        font.pixelSize: 11
                                        onToggled: {
                                            if (!maskTimingBar.activeMask) return
                                            var s = checked ? backend.videoTrimStart : 0
                                            var e = checked ? Math.min(backend.videoDuration, s + Math.min(3.0, backend.effectiveDuration)) : 0
                                            backend.updateMaskTime(maskTimingBar.activeMask.id, checked, s, e)
                                        }
                                    }

                                    TextField {
                                        id: maskStartField
                                        visible: maskTimedCheck.checked
                                        Layout.preferredWidth: 58
                                        implicitHeight: 28
                                        font.pixelSize: 11
                                        text: maskTimingBar.activeMask ? backend.formatTime(maskTimingBar.activeMask.start) : "0:00"
                                        onEditingFinished: {
                                            if (!maskTimingBar.activeMask) return
                                            var parsedS = win.parseSimpleTime(text, maskTimingBar.activeMask.start)
                                            var parsedE = win.parseSimpleTime(maskEndField.text, maskTimingBar.activeMask.end)
                                            backend.updateMaskTime(maskTimingBar.activeMask.id, true, parsedS, Math.max(parsedS + 0.2, parsedE))
                                        }
                                    }

                                    Label {
                                        visible: maskTimedCheck.checked
                                        text: "–"
                                        font.pixelSize: 11
                                        color: "#8e8e98"
                                    }

                                    TextField {
                                        id: maskEndField
                                        visible: maskTimedCheck.checked
                                        Layout.preferredWidth: 58
                                        implicitHeight: 28
                                        font.pixelSize: 11
                                        text: maskTimingBar.activeMask ? backend.formatTime(maskTimingBar.activeMask.end) : "0:00"
                                        onEditingFinished: {
                                            if (!maskTimingBar.activeMask) return
                                            var parsedS = win.parseSimpleTime(maskStartField.text, maskTimingBar.activeMask.start)
                                            var parsedE = win.parseSimpleTime(text, maskTimingBar.activeMask.end)
                                            backend.updateMaskTime(maskTimingBar.activeMask.id, true, parsedS, Math.max(parsedS + 0.2, parsedE))
                                        }
                                    }

                                    Item { Layout.fillWidth: true }

                                    Button {
                                        text: qsTr("Remove")
                                        flat: true
                                        implicitHeight: 28
                                        onClicked: {
                                            if (maskTimingBar.activeMask)
                                                backend.removeMask(maskTimingBar.activeMask.id)
                                        }
                                    }
                                }
                            }

                            // Selected Per-Pixel / Per-Second FX Layer strip (shown only when an FX layer is selected)
                            Rectangle {
                                id: fxLayerBar
                                property var activeLayer: {
                                    var _ = backend.effectLayers
                                    return win.selectedFxLayerObj()
                                }
                                property var fxOptions: {
                                    var _ = translator.language
                                    return [
                                        { id: "blur", label: qsTr("Blur") },
                                        { id: "pixel", label: qsTr("Pixelate") },
                                        { id: "glitch", label: qsTr("Glitch") },
                                        { id: "vhs", label: "VHS" },
                                        { id: "bw", label: qsTr("B&W") },
                                        { id: "warm", label: qsTr("Warm") },
                                        { id: "cyberpunk", label: qsTr("Cyberpunk") },
                                        { id: "sepia", label: qsTr("Sepia") },
                                        { id: "negative", label: qsTr("Invert") },
                                        { id: "sketch", label: qsTr("Sketch") },
                                        { id: "vivid", label: qsTr("Vivid") },
                                        { id: "brighten", label: qsTr("Brighten") },
                                        { id: "darken", label: qsTr("Darken") },
                                        { id: "grain", label: qsTr("Grain") },
                                        { id: "chroma", label: qsTr("RGB Shift") },
                                        { id: "bloom", label: qsTr("Bloom") }
                                    ]
                                }
                                function applyLayerPatch(patch) {
                                    var l = activeLayer
                                    if (!l) return
                                    backend.updateEffectLayer(
                                        l.id,
                                        patch.effect !== undefined ? patch.effect : l.effect,
                                        patch.intensity !== undefined ? patch.intensity : l.intensity,
                                        patch.hasRegion !== undefined ? patch.hasRegion : l.hasRegion,
                                        patch.x !== undefined ? patch.x : l.x,
                                        patch.y !== undefined ? patch.y : l.y,
                                        patch.w !== undefined ? patch.w : l.w,
                                        patch.h !== undefined ? patch.h : l.h,
                                        patch.hasTimeRange !== undefined ? patch.hasTimeRange : l.hasTimeRange,
                                        patch.start !== undefined ? patch.start : l.start,
                                        patch.end !== undefined ? patch.end : l.end
                                    )
                                }

                                Layout.fillWidth: true
                                visible: activeLayer !== null
                                implicitHeight: fxLayerCol.implicitHeight + 14
                                radius: Math.min(4, theme.radius)
                                color: "#151d24"
                                border.color: "#38bdf8"
                                border.width: 1

                                ColumnLayout {
                                    id: fxLayerCol
                                    anchors.fill: parent
                                    anchors.margins: 7
                                    spacing: 6

                                    // Row 1: Layer # + Effect picker + Strength slider + Remove + Done
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Label {
                                            text: "FX #" + (win.selectedFxLayerIndex() + 1)
                                            font.pixelSize: 11
                                            font.weight: Font.Bold
                                            font.family: "monospace"
                                            color: "#38bdf8"
                                        }

                                        ComboBox {
                                            id: fxTypeCombo
                                            Layout.preferredWidth: 118
                                            implicitHeight: 28
                                            font.pixelSize: 11
                                            model: fxLayerBar.fxOptions
                                            textRole: "label"
                                            valueRole: "id"
                                            currentIndex: {
                                                if (!fxLayerBar.activeLayer) return 0
                                                for (var i = 0; i < fxLayerBar.fxOptions.length; i++) {
                                                    if (fxLayerBar.fxOptions[i].id === fxLayerBar.activeLayer.effect)
                                                        return i
                                                }
                                                return 0
                                            }
                                            onActivated: function(idx) {
                                                if (idx >= 0 && idx < fxLayerBar.fxOptions.length)
                                                    fxLayerBar.applyLayerPatch({ effect: fxLayerBar.fxOptions[idx].id })
                                            }
                                        }

                                        Slider {
                                            Layout.fillWidth: true
                                            implicitHeight: 24
                                            from: 0.1
                                            to: 1.0
                                            stepSize: 0.05
                                            value: fxLayerBar.activeLayer ? fxLayerBar.activeLayer.intensity : 0.7
                                            onMoved: fxLayerBar.applyLayerPatch({ intensity: value })
                                        }

                                        Label {
                                            Layout.preferredWidth: 32
                                            horizontalAlignment: Text.AlignRight
                                            font.pixelSize: 10
                                            font.family: "monospace"
                                            color: "#9a9aa6"
                                            text: fxLayerBar.activeLayer ? Math.round(fxLayerBar.activeLayer.intensity * 100) + "%" : ""
                                        }

                                        Button {
                                            text: qsTr("Remove")
                                            flat: true
                                            implicitHeight: 26
                                            leftPadding: 6
                                            rightPadding: 6
                                            topPadding: 0
                                            bottomPadding: 0
                                            font.pixelSize: 11
                                            onClicked: {
                                                if (fxLayerBar.activeLayer) {
                                                    var id = fxLayerBar.activeLayer.id
                                                    backend.removeEffectLayer(id)
                                                    if (win.selectedFxLayerId === id)
                                                        win.selectedFxLayerId = ""
                                                }
                                            }
                                        }

                                        Button {
                                            text: "×"
                                            flat: true
                                            implicitWidth: 26
                                            implicitHeight: 26
                                            leftPadding: 0
                                            rightPadding: 0
                                            topPadding: 0
                                            bottomPadding: 0
                                            font.pixelSize: 14
                                            onClicked: { win.selectedFxLayerId = ""; win.fxRegionMode = false }
                                            ToolTip.visible: hovered
                                            ToolTip.text: qsTr("Done editing layer")
                                        }
                                    }

                                    // Row 2: Where (Pixel Box vs Full Frame)
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 5

                                        CheckBox {
                                            id: fxPxCheck
                                            text: qsTr("Pixels")
                                            checked: fxLayerBar.activeLayer ? fxLayerBar.activeLayer.hasRegion : false
                                            font.pixelSize: 11
                                            implicitHeight: 26
                                            padding: 0
                                            onToggled: fxLayerBar.applyLayerPatch({ hasRegion: checked })
                                        }

                                        RowLayout {
                                            visible: fxPxCheck.checked
                                            spacing: 4
                                            Label { text: "X"; font.pixelSize: 10; color: "#8e8e98" }
                                            TextField {
                                                Layout.preferredWidth: 46; implicitHeight: 24; font.pixelSize: 11; font.family: "monospace"
                                                leftPadding: 4; rightPadding: 4; topPadding: 0; bottomPadding: 0; horizontalAlignment: Text.AlignHCenter
                                                text: fxLayerBar.activeLayer ? String(fxLayerBar.activeLayer.x) : "0"
                                                onEditingFinished: { var v = parseInt(text, 10); if (!isNaN(v)) fxLayerBar.applyLayerPatch({ hasRegion: true, x: v }) }
                                            }
                                            Label { text: "Y"; font.pixelSize: 10; color: "#8e8e98" }
                                            TextField {
                                                Layout.preferredWidth: 46; implicitHeight: 24; font.pixelSize: 11; font.family: "monospace"
                                                leftPadding: 4; rightPadding: 4; topPadding: 0; bottomPadding: 0; horizontalAlignment: Text.AlignHCenter
                                                text: fxLayerBar.activeLayer ? String(fxLayerBar.activeLayer.y) : "0"
                                                onEditingFinished: { var v = parseInt(text, 10); if (!isNaN(v)) fxLayerBar.applyLayerPatch({ hasRegion: true, y: v }) }
                                            }
                                            Label { text: "W"; font.pixelSize: 10; color: "#8e8e98" }
                                            TextField {
                                                Layout.preferredWidth: 46; implicitHeight: 24; font.pixelSize: 11; font.family: "monospace"
                                                leftPadding: 4; rightPadding: 4; topPadding: 0; bottomPadding: 0; horizontalAlignment: Text.AlignHCenter
                                                text: fxLayerBar.activeLayer ? String(fxLayerBar.activeLayer.w) : "100"
                                                onEditingFinished: { var v = parseInt(text, 10); if (!isNaN(v) && v >= 1) fxLayerBar.applyLayerPatch({ hasRegion: true, w: v }) }
                                            }
                                            Label { text: "H"; font.pixelSize: 10; color: "#8e8e98" }
                                            TextField {
                                                Layout.preferredWidth: 46; implicitHeight: 24; font.pixelSize: 11; font.family: "monospace"
                                                leftPadding: 4; rightPadding: 4; topPadding: 0; bottomPadding: 0; horizontalAlignment: Text.AlignHCenter
                                                text: fxLayerBar.activeLayer ? String(fxLayerBar.activeLayer.h) : "100"
                                                onEditingFinished: { var v = parseInt(text, 10); if (!isNaN(v) && v >= 1) fxLayerBar.applyLayerPatch({ hasRegion: true, h: v }) }
                                            }
                                        }

                                        Item { Layout.fillWidth: true }
                                    }

                                    // Row 3: When (Timed Seconds + In/Out playhead capture)
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 5

                                        CheckBox {
                                            id: fxTimeCheck
                                            text: qsTr("Seconds")
                                            checked: fxLayerBar.activeLayer ? fxLayerBar.activeLayer.hasTimeRange : false
                                            font.pixelSize: 11
                                            implicitHeight: 26
                                            padding: 0
                                            onToggled: {
                                                if (!fxLayerBar.activeLayer) return
                                                var dur = Math.max(0.2, backend.videoDuration)
                                                var s = checked ? Math.min(Math.max(0, win.currentFrameTimestamp()), Math.max(0, dur - 0.2)) : 0
                                                var e = checked ? Math.min(dur, s + Math.min(2.0, dur)) : 0
                                                fxLayerBar.applyLayerPatch({ hasTimeRange: checked, start: s, end: Math.max(s + 0.1, e) })
                                            }
                                        }

                                        RowLayout {
                                            visible: fxTimeCheck.checked
                                            spacing: 4
                                            TextField {
                                                id: fxStartField
                                                Layout.preferredWidth: 50; implicitHeight: 24; font.pixelSize: 11; font.family: "monospace"
                                                leftPadding: 4; rightPadding: 4; topPadding: 0; bottomPadding: 0; horizontalAlignment: Text.AlignHCenter
                                                text: fxLayerBar.activeLayer ? Number(fxLayerBar.activeLayer.start).toFixed(1) : "0.0"
                                                onEditingFinished: {
                                                    if (!fxLayerBar.activeLayer) return
                                                    var s = win.parseSimpleTime(text, fxLayerBar.activeLayer.start)
                                                    var e = win.parseSimpleTime(fxEndField.text, fxLayerBar.activeLayer.end)
                                                    fxLayerBar.applyLayerPatch({ hasTimeRange: true, start: s, end: Math.max(s + 0.1, e) })
                                                }
                                            }
                                            Label { text: "–"; font.pixelSize: 10; color: "#8e8e98" }
                                            TextField {
                                                id: fxEndField
                                                Layout.preferredWidth: 50; implicitHeight: 24; font.pixelSize: 11; font.family: "monospace"
                                                leftPadding: 4; rightPadding: 4; topPadding: 0; bottomPadding: 0; horizontalAlignment: Text.AlignHCenter
                                                text: fxLayerBar.activeLayer ? Number(fxLayerBar.activeLayer.end).toFixed(1) : "2.0"
                                                onEditingFinished: {
                                                    if (!fxLayerBar.activeLayer) return
                                                    var s = win.parseSimpleTime(fxStartField.text, fxLayerBar.activeLayer.start)
                                                    var e = win.parseSimpleTime(text, fxLayerBar.activeLayer.end)
                                                    fxLayerBar.applyLayerPatch({ hasTimeRange: true, start: s, end: Math.max(s + 0.1, e) })
                                                }
                                            }
                                            Button {
                                                id: fxInBtn
                                                text: qsTr("In")
                                                implicitHeight: 24
                                                leftPadding: 8; rightPadding: 8; topPadding: 0; bottomPadding: 0
                                                ToolTip.visible: hovered
                                                ToolTip.text: qsTr("Set start to current playhead second")
                                                onClicked: {
                                                    if (!fxLayerBar.activeLayer) return
                                                    var s = win.currentFrameTimestamp()
                                                    var e = Math.max(s + 0.2, fxLayerBar.activeLayer.end)
                                                    fxLayerBar.applyLayerPatch({ hasTimeRange: true, start: s, end: Math.min(Math.max(s + 0.1, e), Math.max(0.2, backend.videoDuration)) })
                                                }
                                                contentItem: Label {
                                                    text: fxInBtn.text; font.pixelSize: 11; color: "#d6d6de"
                                                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                                                }
                                                background: Rectangle {
                                                    radius: 3; color: fxInBtn.hovered ? "#273340" : "#1d2732"
                                                    border.color: "#33475b"; border.width: 1
                                                }
                                            }
                                            Button {
                                                id: fxOutBtn
                                                text: qsTr("Out")
                                                implicitHeight: 24
                                                leftPadding: 8; rightPadding: 8; topPadding: 0; bottomPadding: 0
                                                ToolTip.visible: hovered
                                                ToolTip.text: qsTr("Set end to current playhead second")
                                                onClicked: {
                                                    if (!fxLayerBar.activeLayer) return
                                                    var e = Math.max(0.1, win.currentFrameTimestamp())
                                                    var s = Math.min(fxLayerBar.activeLayer.start, Math.max(0.0, e - 0.1))
                                                    fxLayerBar.applyLayerPatch({ hasTimeRange: true, start: s, end: Math.max(s + 0.1, e) })
                                                }
                                                contentItem: Label {
                                                    text: fxOutBtn.text; font.pixelSize: 11; color: "#d6d6de"
                                                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                                                }
                                                background: Rectangle {
                                                    radius: 3; color: fxOutBtn.hovered ? "#273340" : "#1d2732"
                                                    border.color: "#33475b"; border.width: 1
                                                }
                                            }
                                        }

                                        Item { Layout.fillWidth: true }
                                    }
                                }
                            }

                            // Video tools row: Mask Logo + FX Area + Undo/Redo + Enhance 1080p + Effects
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Button {
                                    id: maskToggleBtn
                                    text: backend.masks.length > 0
                                        ? qsTr("Mask Logo (%1)").arg(backend.masks.length)
                                        : qsTr("Mask Logo")
                                    enabled: !backend.exporting
                                    implicitHeight: 32
                                    leftPadding: 9
                                    rightPadding: 9
                                    onClicked: win.toggleMaskMode()
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Draw rectangles to remove logos or captions (M)")
                                    contentItem: Label {
                                        text: maskToggleBtn.text
                                        font.pixelSize: 12
                                        font.weight: win.maskMode ? Font.DemiBold : Font.Normal
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        color: win.maskMode ? theme.accentForeground : "#d6d6de"
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: win.maskMode ? theme.accent : (maskToggleBtn.hovered ? "#252530" : "#1d1d25")
                                        border.color: win.maskMode ? theme.accent : "#32323e"
                                        border.width: 1
                                    }
                                }

                                Button {
                                    id: fxRegionBtn
                                    text: backend.effectLayers.length > 0
                                        ? qsTr("FX Area (%1)").arg(backend.effectLayers.length)
                                        : qsTr("FX Area")
                                    enabled: !backend.exporting
                                    implicitHeight: 32
                                    leftPadding: 9
                                    rightPadding: 9
                                    onClicked: win.toggleFxRegionMode()
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Draw any pixel region & second range for targeted FX (F)")
                                    contentItem: Label {
                                        text: fxRegionBtn.text
                                        font.pixelSize: 12
                                        font.weight: win.fxRegionMode ? Font.DemiBold : Font.Normal
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        color: win.fxRegionMode ? "#0b1117" : (backend.effectLayers.length > 0 ? "#38bdf8" : "#d6d6de")
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: win.fxRegionMode ? "#38bdf8" : (fxRegionBtn.hovered ? "#252530" : "#1d1d25")
                                        border.color: (win.fxRegionMode || backend.effectLayers.length > 0) ? "#38bdf8" : "#32323e"
                                        border.width: 1
                                    }
                                }

                                Button {
                                    text: "↶"
                                    flat: true
                                    visible: backend.canUndo || backend.canRedo
                                    enabled: !backend.exporting && backend.canUndo
                                    implicitWidth: 32
                                    implicitHeight: 32
                                    onClicked: backend.undo()
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Undo (Ctrl+Z)")
                                }

                                Button {
                                    text: "↷"
                                    flat: true
                                    visible: backend.canRedo
                                    enabled: !backend.exporting && backend.canRedo
                                    implicitWidth: 32
                                    implicitHeight: 32
                                    onClicked: backend.redo()
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Redo (Ctrl+Shift+Z)")
                                }

                                CheckBox {
                                    text: qsTr("Enhance & 1080p")
                                    checked: backend.enhanceVideo
                                    enabled: !backend.exporting
                                    font.pixelSize: 12
                                    onToggled: backend.enhanceVideo = checked
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Denoise, Lanczos 1080p upscale, sharpen, and clarity boost")
                                }

                                Item { Layout.fillWidth: true }

                                Button {
                                    id: editDrawerBtn
                                    text: backend.activeEditCount > 0
                                        ? qsTr("Effects (%1)").arg(backend.activeEditCount)
                                        : qsTr("Effects")
                                    enabled: !backend.exporting
                                    implicitHeight: 32
                                    leftPadding: 10
                                    rightPadding: 10
                                    onClicked: {
                                        win.libraryOpen = false
                                        win.editDrawerOpen = true
                                    }
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Recipes, color, visual FX, motion, audio FX & text (E)")
                                    contentItem: Label {
                                        text: editDrawerBtn.text
                                        font.pixelSize: 12
                                        font.weight: backend.activeEditCount > 0 ? Font.DemiBold : Font.Normal
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        color: backend.activeEditCount > 0 ? theme.accent : "#d6d6de"
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: editDrawerBtn.hovered ? "#252530" : "#1d1d25"
                                        border.color: backend.activeEditCount > 0 ? theme.accent : "#32323e"
                                        border.width: 1
                                    }
                                }
                            }

                            // Compact active-edit chips (click any chip to jump directly to its Edit Drawer tab)
                            Flow {
                                id: activeChipsFlow
                                Layout.fillWidth: true
                                spacing: 5
                                property color accentCol: theme.accent
                                property var chipList: {
                                    var _ = translator.language
                                    var list = []
                                    if (Math.abs(backend.playbackSpeed - 1.0) > 0.005) {
                                        var spdStr = Number(backend.playbackSpeed.toFixed(2)) + "×"
                                        if (backend.playbackSpeed < 0.99 && backend.smoothSlowMo !== "off")
                                            spdStr += backend.smoothSlowMo === "optical" ? " · " + qsTr("Flow") : " · 60fps"
                                        list.push({ label: spdStr, tab: 3 })
                                    }
                                    if (backend.speedRampEnabled)
                                        list.push({ label: qsTr("Ramp %1×").arg(Number(backend.rampSpeed.toFixed(2))), tab: 3 })
                                    if (backend.zoomLevel > 1.01)
                                        list.push({ label: qsTr("Zoom %1×").arg(Number(backend.zoomLevel.toFixed(2))), tab: 3 })
                                    if (backend.cameraMotion !== "none")
                                        list.push({ label: qsTr("Motion"), tab: 3 })
                                    if (backend.clipCount >= 2 && backend.clipTransition !== "cut") {
                                        var trNames = {
                                            "crossfade": qsTr("Crossfade"), "flash": qsTr("Flash"),
                                            "fadeblack": qsTr("Dip Black"), "zoom": qsTr("Zoom"),
                                            "whip_left": qsTr("Whip Left"), "whip_right": qsTr("Whip Right"),
                                            "glitch": qsTr("Glitch")
                                        }
                                        list.push({ label: trNames[backend.clipTransition] || backend.clipTransition, tab: 3 })
                                    }
                                    if (backend.hasPhotos && backend.photoMotion !== "none") {
                                        var pmNames = {
                                            "ken_burns": qsTr("Ken Burns"), "zoom_punch": qsTr("Zoom Punch"),
                                            "alternating_pan": qsTr("Alt Pan")
                                        }
                                        list.push({ label: pmNames[backend.photoMotion] || backend.photoMotion, tab: 3 })
                                    }
                                    if (backend.clipCount >= 2 && backend.transitionSfx !== "none")
                                        list.push({ label: qsTr("Cut SFX"), tab: 4 })
                                    if (backend.sfxHits.length > 0)
                                        list.push({ label: qsTr("SFX (%1)").arg(backend.sfxHits.length), tab: 4 })
                                    if (backend.aspectRatio !== "original")
                                        list.push({ label: backend.reframeMode === "blur" ? qsTr("%1 Blur").arg(backend.aspectRatio) : backend.aspectRatio, tab: 3 })
                                    if (backend.flipHorizontal)
                                        list.push({ label: qsTr("Flip"), tab: 3 })
                                    if (backend.rotateDegrees !== 0)
                                        list.push({ label: backend.rotateDegrees + "°", tab: 3 })
                                    if (backend.colorPreset !== "none") {
                                        var presets = {
                                            "warm": qsTr("Warm"), "moody": qsTr("Moody"), "vivid": qsTr("Vivid"),
                                            "crisp": qsTr("Crisp"), "bw": qsTr("B&W"), "teal_orange": qsTr("Teal & Orange"),
                                            "vintage": qsTr("Vintage"), "cyberpunk": qsTr("Cyberpunk"), "noir": qsTr("Noir"),
                                            "sepia": qsTr("Sepia"), "pastel": qsTr("Pastel"), "golden": qsTr("Golden Hour")
                                        }
                                        list.push({ label: presets[backend.colorPreset] || backend.colorPreset, tab: 1 })
                                    }
                                    if (backend.vignette)
                                        list.push({ label: qsTr("Vignette"), tab: 1 })
                                    if (Math.abs(backend.colorBrightness) > 0.005 || Math.abs(backend.colorContrast) > 0.005 ||
                                        Math.abs(backend.colorSaturation) > 0.005 || Math.abs(backend.colorWarmth) > 0.005 ||
                                        Math.abs(backend.colorGamma) > 0.005 || Math.abs(backend.sharpenAmount) > 0.01)
                                        list.push({ label: qsTr("Color"), tab: 1 })
                                    if (backend.lutPath !== "")
                                        list.push({ label: "LUT", tab: 1 })
                                    if (backend.videoEffect !== "none") {
                                        var fxNames = {
                                            "vhs": "VHS", "glitch": qsTr("Glitch"), "dreamy": qsTr("Dreamy"),
                                            "pixel": qsTr("Pixel"), "sketch": qsTr("Sketch"), "trails": qsTr("Trails"),
                                            "mirror": qsTr("Mirror"), "negative": qsTr("Invert")
                                        }
                                        list.push({ label: fxNames[backend.videoEffect] || backend.videoEffect, tab: 2 })
                                    }
                                    if (backend.effectLayers.length > 0)
                                        list.push({ label: qsTr("FX Layers (%1)").arg(backend.effectLayers.length), tab: 2 })
                                    if (backend.filmGrain > 0.01) list.push({ label: qsTr("Grain"), tab: 2 })
                                    if (backend.chromaShift > 0.01) list.push({ label: qsTr("RGB Shift"), tab: 2 })
                                    if (backend.bloomAmount > 0.01) list.push({ label: qsTr("Bloom"), tab: 2 })
                                    if (backend.blurAmount > 0.01) list.push({ label: qsTr("Blur"), tab: 2 })
                                    if (backend.cinemaBars) list.push({ label: qsTr("2.35:1 Bars"), tab: 2 })
                                    if (backend.frameStyle !== "none") list.push({ label: qsTr("Frame"), tab: 2 })
                                    if (backend.removeSilence) list.push({ label: qsTr("Jump-Cut"), tab: 4 })
                                    if (backend.cleanSpeech) list.push({ label: qsTr("Clean Speech"), tab: 4 })
                                    if (backend.autoDuck) list.push({ label: qsTr("Auto-Duck"), tab: 4 })
                                    if (backend.audioEffect !== "none") {
                                        var afxNames = {
                                            "reverb": qsTr("Reverb"), "hall": qsTr("Hall"), "slowed_reverb": qsTr("Slowed+Reverb"),
                                            "lofi": qsTr("Lo-Fi"), "telephone": qsTr("Phone"), "bass_boost": qsTr("Bass Boost"),
                                            "wide": qsTr("Wide"), "underwater": qsTr("Underwater"), "robot": qsTr("Flanger")
                                        }
                                        list.push({ label: afxNames[backend.audioEffect] || backend.audioEffect, tab: 4 })
                                    }
                                    if (backend.audioPitch !== 0)
                                        list.push({ label: (backend.audioPitch > 0 ? "+" : "") + backend.audioPitch + "st", tab: 4 })
                                    if (backend.videoFadeIn || backend.videoFadeOut)
                                        list.push({ label: qsTr("Fade"), tab: 1 })
                                    if (backend.playbackMode === "reverse")
                                        list.push({ label: qsTr("Reverse"), tab: 3 })
                                    else if (backend.playbackMode === "boomerang")
                                        list.push({ label: qsTr("Boomerang"), tab: 3 })
                                    if (backend.freezeStartSec > 0.01 || backend.freezeEndSec > 0.01)
                                        list.push({ label: qsTr("Freeze"), tab: 3 })
                                    if (backend.stabilizeVideo)
                                        list.push({ label: qsTr("Stab"), tab: 3 })
                                    if (backend.overlayText.trim() !== "")
                                        list.push({ label: qsTr("Text"), tab: 5 })
                                    if (backend.subtitlePath !== "")
                                        list.push({ label: qsTr("Subs"), tab: 5 })
                                    if (backend.useHardwareEncode && backend.hwEncoderAvailable)
                                        list.push({ label: "GPU", tab: 5 })
                                    return list
                                }
                                visible: chipList.length > 0 && !fxLayerBar.visible && !maskTimingBar.visible

                                Repeater {
                                    model: activeChipsFlow.chipList
                                    delegate: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: chipHover.containsMouse ? "#2c281c" : "#201e17"
                                        border.color: Qt.rgba(activeChipsFlow.accentCol.r, activeChipsFlow.accentCol.g, activeChipsFlow.accentCol.b, 0.55)
                                        border.width: 1
                                        implicitWidth: chipLbl.implicitWidth + 12
                                        implicitHeight: 20

                                        Label {
                                            id: chipLbl
                                            anchors.centerIn: parent
                                            text: modelData.label
                                            font.pixelSize: 10
                                            font.weight: Font.Medium
                                            color: theme.accent
                                        }

                                        MouseArea {
                                            id: chipHover
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                win.libraryOpen = false
                                                editDrawer.activeTab = modelData.tab
                                                win.editDrawerOpen = true
                                            }
                                        }
                                    }
                                }
                            }

                            // Video filename + actions row
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Label {
                                        Layout.fillWidth: true
                                        text: backend.clipCount > 1
                                            ? qsTr("%1 (+%2 more)").arg(backend.videoName).arg(backend.clipCount - 1)
                                            : backend.videoName
                                        font.pixelSize: 13
                                        font.weight: Font.Medium
                                        color: "#f4f4f6"
                                        elide: Text.ElideMiddle
                                    }
                                    Label {
                                        text: (backend.videoResolution !== "" ? backend.videoResolution + "  ·  " : "") +
                                              backend.formatTime(backend.effectiveDuration)
                                        font.pixelSize: 11
                                        color: "#8e8e98"
                                    }
                                }

                                Button {
                                    text: qsTr("+ Photos")
                                    flat: true
                                    implicitHeight: 30
                                    leftPadding: 7
                                    rightPadding: 7
                                    enabled: !backend.exporting && !backend.downloading
                                    onClicked: backend.pickPhotos()
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Add multiple photos to build a montage")
                                }

                                Button {
                                    text: qsTr("+ Clip")
                                    flat: true
                                    implicitHeight: 30
                                    leftPadding: 7
                                    rightPadding: 7
                                    enabled: !backend.exporting && !backend.downloading
                                    onClicked: backend.pickAdditionalClip()
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Add more videos or photos in sequence")
                                }

                                Button {
                                    text: qsTr("Change")
                                    flat: true
                                    implicitHeight: 30
                                    leftPadding: 7
                                    rightPadding: 7
                                    enabled: !backend.exporting && !backend.downloading
                                    onClicked: backend.pickVideo()
                                }
                            }

                            // Compact Photo / Multi-Clip Montage Strip (visible when 2+ clips or any photo is loaded)
                            Rectangle {
                                visible: backend.clipCount > 1 || backend.hasPhotos
                                Layout.fillWidth: true
                                implicitHeight: clipQueueCol.implicitHeight + 12
                                radius: Math.min(4, theme.radius)
                                color: "#111116"
                                border.color: "#282834"
                                border.width: 1

                                ColumnLayout {
                                    id: clipQueueCol
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    spacing: 5

                                    // Row 1: Count badge + Transition picker + Photo Motion + Sync to Beat
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 5

                                        Label {
                                            text: {
                                                var _ = translator.language
                                                if (backend.photoCount > 0 && backend.photoCount === backend.clipCount)
                                                    return qsTr("%n photos", "", backend.clipCount)
                                                return qsTr("%n clips", "", backend.clipCount)
                                            }
                                            font.pixelSize: 10
                                            font.weight: Font.Bold
                                            color: theme.accent
                                        }

                                        ComboBox {
                                            id: stripTransitionCombo
                                            visible: backend.clipCount > 1
                                            Layout.preferredWidth: 110
                                            implicitHeight: 26
                                            topPadding: 0
                                            bottomPadding: 0
                                            font.pixelSize: 10
                                            enabled: !backend.exporting
                                            Material.roundedScale: theme.radius
                                            textRole: "label"
                                            valueRole: "id"
                                            model: {
                                                var _ = translator.language
                                                return [
                                                    { id: "cut", label: qsTr("Hard Cut") },
                                                    { id: "crossfade", label: qsTr("Crossfade") },
                                                    { id: "flash", label: qsTr("Flash") },
                                                    { id: "fadeblack", label: qsTr("Dip Black") },
                                                    { id: "zoom", label: qsTr("Zoom") },
                                                    { id: "whip_left", label: qsTr("Whip Left") },
                                                    { id: "whip_right", label: qsTr("Whip Right") },
                                                    { id: "glitch", label: qsTr("Glitch") }
                                                ]
                                            }
                                            currentIndex: {
                                                for (var i = 0; i < model.length; i++) {
                                                    if (model[i].id === backend.clipTransition)
                                                        return i
                                                }
                                                return 0
                                            }
                                            onActivated: function(idx) {
                                                if (idx >= 0 && idx < model.length)
                                                    backend.clipTransition = model[idx].id
                                            }
                                        }

                                        ComboBox {
                                            id: stripMotionCombo
                                            visible: backend.hasPhotos
                                            Layout.preferredWidth: 120
                                            implicitHeight: 26
                                            topPadding: 0
                                            bottomPadding: 0
                                            font.pixelSize: 10
                                            enabled: !backend.exporting
                                            Material.roundedScale: theme.radius
                                            textRole: "label"
                                            valueRole: "id"
                                            model: {
                                                var _ = translator.language
                                                return [
                                                    { id: "none", label: qsTr("Static") },
                                                    { id: "ken_burns", label: qsTr("Ken Burns") },
                                                    { id: "zoom_punch", label: qsTr("Zoom Punch") },
                                                    { id: "alternating_pan", label: qsTr("Alt Pan") }
                                                ]
                                            }
                                            currentIndex: {
                                                for (var i = 0; i < model.length; i++) {
                                                    if (model[i].id === backend.photoMotion)
                                                        return i
                                                }
                                                return 0
                                            }
                                            onActivated: function(idx) {
                                                if (idx >= 0 && idx < model.length)
                                                    backend.photoMotion = model[idx].id
                                            }
                                        }

                                        Item { Layout.fillWidth: true }

                                        Button {
                                            id: beatSyncBtn
                                            visible: backend.clipCount > 1
                                            text: backend.detectingBeats ? qsTr("Syncing…") : qsTr("Sync to Beat")
                                            implicitHeight: 26
                                            leftPadding: 8
                                            rightPadding: 8
                                            topPadding: 0
                                            bottomPadding: 0
                                            enabled: !backend.exporting && !backend.detectingBeats && backend.hasAudio && backend.hasPhotos
                                            onClicked: backend.syncClipsToBeats()
                                            ToolTip.visible: hovered
                                            ToolTip.text: backend.hasAudio
                                                ? qsTr("Analyze audio beats and auto-time photo cuts")
                                                : qsTr("Add an audio track to sync photo cuts to beats")
                                            contentItem: Label {
                                                text: beatSyncBtn.text
                                                font.pixelSize: 10
                                                font.weight: beatSyncBtn.enabled ? Font.DemiBold : Font.Normal
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                                color: !beatSyncBtn.enabled ? "#5e5e6a"
                                                     : (backend.beatTimestamps.length > 0 ? theme.accentForeground : theme.accent)
                                            }
                                            background: Rectangle {
                                                radius: Math.min(3, theme.radius)
                                                color: !beatSyncBtn.enabled ? "#17171d"
                                                     : (backend.beatTimestamps.length > 0 ? theme.accent : (beatSyncBtn.hovered ? "#282419" : "#1d1b15"))
                                                border.color: beatSyncBtn.enabled ? theme.accent : "#2c2c38"
                                                border.width: 1
                                            }
                                        }
                                    }

                                    // Row 2: Quick tempo presets (when photos loaded) + Cut SFX selector
                                    RowLayout {
                                        Layout.fillWidth: true
                                        visible: backend.hasPhotos || backend.clipCount > 1
                                        spacing: 4

                                        Label {
                                            visible: backend.hasPhotos
                                            text: qsTr("Pace")
                                            font.pixelSize: 10
                                            color: "#8e8e98"
                                        }

                                        Repeater {
                                            model: backend.hasPhotos ? [
                                                { sec: 0.3, tip: qsTr("Fast") },
                                                { sec: 0.5, tip: qsTr("Beat") },
                                                { sec: 1.0, tip: qsTr("Snap") },
                                                { sec: 1.5, tip: qsTr("Chill") },
                                                { sec: 2.5, tip: qsTr("Story") }
                                            ] : []
                                            delegate: Button {
                                                id: paceChip
                                                property bool isActive: Math.abs(backend.defaultPhotoDuration - modelData.sec) < 0.04
                                                text: {
                                                    var _ = translator.language
                                                    return modelData.sec.toLocaleString(Qt.locale(), 'f', 1) + "s"
                                                }
                                                implicitHeight: 22
                                                leftPadding: 6
                                                rightPadding: 6
                                                topPadding: 0
                                                bottomPadding: 0
                                                enabled: !backend.exporting
                                                onClicked: backend.applyUniformPhotoDuration(modelData.sec)
                                                ToolTip.visible: hovered
                                                ToolTip.text: modelData.tip
                                                contentItem: Label {
                                                    text: paceChip.text
                                                    font.pixelSize: 10
                                                    font.family: "monospace"
                                                    font.weight: paceChip.isActive ? Font.DemiBold : Font.Normal
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                    color: paceChip.isActive ? theme.accentForeground : "#c4c4ce"
                                                }
                                                background: Rectangle {
                                                    radius: Math.min(3, theme.radius)
                                                    color: paceChip.isActive ? theme.accent : (paceChip.hovered ? "#252530" : "#1b1b24")
                                                    border.color: paceChip.isActive ? theme.accent : "#2e2e3a"
                                                    border.width: 1
                                                }
                                            }
                                        }

                                        Item { Layout.fillWidth: true }

                                        ComboBox {
                                            id: stripSfxCombo
                                            visible: backend.clipCount > 1
                                            Layout.preferredWidth: 112
                                            implicitHeight: 26
                                            topPadding: 0
                                            bottomPadding: 0
                                            font.pixelSize: 10
                                            enabled: !backend.exporting
                                            Material.roundedScale: theme.radius
                                            textRole: "label"
                                            valueRole: "id"
                                            model: {
                                                var _ = translator.language
                                                return [
                                                    { id: "none", label: qsTr("No SFX") },
                                                    { id: "whoosh", label: qsTr("Whoosh") },
                                                    { id: "bass_drop", label: qsTr("Bass Drop") },
                                                    { id: "flash_pop", label: qsTr("Flash Pop") },
                                                    { id: "shutter", label: qsTr("Shutter") },
                                                    { id: "riser", label: qsTr("Riser") }
                                                ]
                                            }
                                            currentIndex: {
                                                for (var i = 0; i < model.length; i++) {
                                                    if (model[i].id === backend.transitionSfx)
                                                        return i
                                                }
                                                return 0
                                            }
                                            onActivated: function(idx) {
                                                if (idx >= 0 && idx < model.length)
                                                    backend.transitionSfx = model[idx].id
                                            }
                                        }
                                    }

                                    // Row 3: Horizontally scrollable thumbnail filmstrip (handles 10-30+ photos cleanly)
                                    ListView {
                                        id: clipStripView
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 42
                                        orientation: ListView.Horizontal
                                        spacing: 5
                                        clip: true
                                        boundsBehavior: Flickable.StopAtBounds
                                        model: backend.clips

                                        delegate: Rectangle {
                                            height: 40
                                            width: Math.min(205, Math.max(122, clipChipRow.implicitWidth + 12))
                                            radius: Math.min(4, theme.radius)
                                            color: "#1a1a22"
                                            border.color: modelData.isImage ? "#323242" : "#282834"
                                            border.width: 1

                                            RowLayout {
                                                id: clipChipRow
                                                anchors.fill: parent
                                                anchors.leftMargin: 5
                                                anchors.rightMargin: 4
                                                spacing: 5

                                                Rectangle {
                                                    width: 28
                                                    height: 28
                                                    radius: Math.min(3, theme.radius)
                                                    color: "#111116"
                                                    clip: true
                                                    Image {
                                                        anchors.fill: parent
                                                        visible: modelData.isImage && modelData.thumbUrl.toString() !== ""
                                                        source: modelData.isImage ? modelData.thumbUrl : ""
                                                        fillMode: Image.PreserveAspectCrop
                                                        sourceSize: Qt.size(56, 56)
                                                        asynchronous: true
                                                    }
                                                    Label {
                                                        anchors.centerIn: parent
                                                        visible: !modelData.isImage
                                                        text: String(index + 1)
                                                        font.pixelSize: 10
                                                        font.family: "monospace"
                                                        font.weight: Font.Bold
                                                        color: theme.accent
                                                    }
                                                }

                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 1
                                                    Label {
                                                        Layout.fillWidth: true
                                                        Layout.maximumWidth: 92
                                                        text: modelData.name
                                                        font.pixelSize: 10
                                                        color: "#e0e0e8"
                                                        elide: Text.ElideMiddle
                                                    }
                                                    RowLayout {
                                                        spacing: 2
                                                        Label {
                                                            text: {
                                                                var _ = translator.language
                                                                return modelData.duration.toLocaleString(Qt.locale(), 'f', 2) + "s"
                                                            }
                                                            font.pixelSize: 9
                                                            font.family: "monospace"
                                                            color: modelData.isImage ? theme.accent : "#8e8e98"
                                                        }
                                                        Button {
                                                            text: "−"
                                                            flat: true
                                                            visible: modelData.isImage
                                                            implicitWidth: 14
                                                            implicitHeight: 14
                                                            leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                                            font.pixelSize: 10
                                                            enabled: !backend.exporting && modelData.duration > 0.20
                                                            onClicked: backend.setClipDuration(index, Math.max(0.15, modelData.duration - 0.25))
                                                        }
                                                        Button {
                                                            text: "+"
                                                            flat: true
                                                            visible: modelData.isImage
                                                            implicitWidth: 14
                                                            implicitHeight: 14
                                                            leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                                            font.pixelSize: 10
                                                            enabled: !backend.exporting && modelData.duration < 15.0
                                                            onClicked: backend.setClipDuration(index, Math.min(15.0, modelData.duration + 0.25))
                                                        }
                                                    }
                                                }

                                                RowLayout {
                                                    spacing: 0
                                                    Button {
                                                        text: "‹"
                                                        flat: true
                                                        visible: index > 0
                                                        implicitWidth: 15
                                                        implicitHeight: 20
                                                        leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                                        enabled: !backend.exporting
                                                        onClicked: backend.moveClip(index, index - 1)
                                                    }
                                                    Button {
                                                        text: "›"
                                                        flat: true
                                                        visible: index + 1 < backend.clipCount
                                                        implicitWidth: 15
                                                        implicitHeight: 20
                                                        leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                                        enabled: !backend.exporting
                                                        onClicked: backend.moveClip(index, index + 1)
                                                    }
                                                    Button {
                                                        text: "×"
                                                        flat: true
                                                        implicitWidth: 15
                                                        implicitHeight: 20
                                                        leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                                        enabled: !backend.exporting
                                                        onClicked: backend.removeClip(index)
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // RIGHT CARD: Audio Source & Mix
                Rectangle {
                    id: audioCard
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    radius: theme.radius
                    color: "#151519"
                    border.width: audioDrop.containsDrag ? 2 : 1
                    border.color: audioDrop.containsDrag ? theme.accent : "#27272f"

                    DropArea {
                        id: audioDrop
                        anchors.fill: parent
                        onDropped: function(drop) {
                            if (drop.hasUrls && drop.urls.length > 0)
                                backend.setAudioPath(drop.urls[0].toString())
                        }
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 10

                        // Audio header + loop badge
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Label {
                                text: qsTr("2. NEW AUDIO SOURCE")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }

                            Item { Layout.fillWidth: true }

                            Rectangle {
                                visible: backend.hasVideo && !backend.hasAudio
                                radius: Math.min(4, theme.radius)
                                color: "#1d1d25"
                                implicitWidth: optAudioTag.implicitWidth + 12
                                implicitHeight: 22
                                Label {
                                    id: optAudioTag
                                    anchors.centerIn: parent
                                    text: qsTr("Optional")
                                    font.pixelSize: 11
                                    color: "#8e8e98"
                                }
                            }

                            Rectangle {
                                visible: backend.hasAudio && backend.hasVideo && backend.audioDuration > 0 &&
                                         (backend.audioDuration - backend.audioStart) < backend.effectiveDuration
                                radius: Math.min(4, theme.radius)
                                color: "#1d2430"
                                implicitWidth: loopTag.implicitWidth + 12
                                implicitHeight: 22
                                Label {
                                    id: loopTag
                                    anchors.centerIn: parent
                                    text: qsTr("Loops to fit")
                                    font.pixelSize: 11
                                    color: theme.accent
                                }
                            }
                        }

                        // Empty audio state (+ compact Original Audio Polish strip when video has audio)
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: !backend.hasAudio
                            spacing: 10

                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true

                                ColumnLayout {
                                    anchors.centerIn: parent
                                    width: Math.min(parent.width - 24, 300)
                                    spacing: 10

                                    Rectangle {
                                        Layout.alignment: Qt.AlignHCenter
                                        width: 54
                                        height: 54
                                        radius: Math.min(12, theme.radius + 4)
                                        color: "#1f1f26"
                                        border.color: "#2e2e38"
                                        border.width: 1
                                        Label {
                                            anchors.centerIn: parent
                                            text: "♫"
                                            font.pixelSize: 24
                                            color: theme.accent
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignHCenter
                                        text: qsTr("Drop a video or audio file")
                                        font.pixelSize: 15
                                        font.weight: Font.Medium
                                        color: "#e6e6eb"
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignHCenter
                                        text: qsTr("Optional — leave empty to export video edits with original audio, or drop a track to swap/mix.")
                                        font.pixelSize: 12
                                        color: "#7f7f8a"
                                        wrapMode: Text.WordWrap
                                    }

                                    RowLayout {
                                        Layout.alignment: Qt.AlignHCenter
                                        Layout.topMargin: 4
                                        spacing: 6

                                        Button {
                                            id: chooseAudioBtn
                                            text: qsTr("Choose Audio")
                                            enabled: !backend.exporting && !backend.downloading && backend.toolsAvailable
                                            onClicked: backend.pickAudio()
                                            leftPadding: 14
                                            rightPadding: 14
                                            background: Rectangle {
                                                radius: theme.radius
                                                color: chooseAudioBtn.down ? "#2f2f3b" : chooseAudioBtn.hovered ? "#282832" : "#21212a"
                                                border.color: "#343440"
                                                border.width: 1
                                            }
                                        }

                                        Button {
                                            text: qsTr("Library")
                                            flat: true
                                            enabled: !backend.exporting
                                            onClicked: win.libraryOpen = true
                                        }

                                        Button {
                                            text: qsTr("URL")
                                            flat: true
                                            enabled: !backend.exporting && !backend.downloading
                                            onClicked: win.openUrlDialog("audio")
                                        }
                                    }
                                }
                            }

                            // Video-only Original Audio Polish quick toggles
                            Rectangle {
                                visible: backend.hasVideo && backend.videoHasAudio
                                Layout.fillWidth: true
                                implicitHeight: origAudioPolishCol.implicitHeight + 18
                                radius: Math.min(6, theme.radius)
                                color: "#111116"
                                border.color: "#25252f"
                                border.width: 1

                                ColumnLayout {
                                    id: origAudioPolishCol
                                    anchors.fill: parent
                                    anchors.margins: 9
                                    spacing: 4

                                    Label {
                                        text: qsTr("ORIGINAL AUDIO POLISH")
                                        font.pixelSize: 10
                                        font.weight: Font.Bold
                                        font.letterSpacing: 0.7
                                        color: "#8e8e98"
                                    }

                                    Flow {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        CheckBox {
                                            text: qsTr("Clean speech")
                                            checked: backend.cleanSpeech
                                            enabled: !backend.exporting
                                            implicitHeight: 28
                                            font.pixelSize: 12
                                            onToggled: backend.cleanSpeech = checked
                                            ToolTip.visible: hovered
                                            ToolTip.text: qsTr("Strip room hiss/hum and level speaking volume")
                                        }

                                        CheckBox {
                                            text: qsTr("Remove silences")
                                            checked: backend.removeSilence
                                            enabled: !backend.exporting
                                            implicitHeight: 28
                                            font.pixelSize: 12
                                            onToggled: backend.removeSilence = checked
                                            ToolTip.visible: hovered
                                            ToolTip.text: qsTr("Detect & auto jump-cut dead air pauses")
                                        }

                                        CheckBox {
                                            text: qsTr("Normalize (-14 LUFS)")
                                            checked: backend.normalizeLoudness
                                            enabled: !backend.exporting
                                            implicitHeight: 28
                                            font.pixelSize: 12
                                            onToggled: backend.normalizeLoudness = checked
                                        }

                                        CheckBox {
                                            text: qsTr("Fade out")
                                            checked: backend.fadeOut
                                            enabled: !backend.exporting
                                            implicitHeight: 28
                                            font.pixelSize: 12
                                            onToggled: backend.fadeOut = checked
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: backend.removeSilence && (backend.silenceAnalyzed || backend.detectingSilence)
                                        text: {
                                            var _ = translator.language
                                            if (backend.detectingSilence)
                                                return qsTr("Scanning audio for silent pauses…")
                                            if (backend.silencePauseCount > 0)
                                                return qsTr("Found %n pause(s) — cuts %1s", "", backend.silencePauseCount)
                                                    .arg(backend.silenceSavedSec.toLocaleString(Qt.locale(), 'f', 1))
                                            return qsTr("No long silences detected")
                                        }
                                        font.pixelSize: 11
                                        color: backend.silencePauseCount > 0 ? theme.accent : "#8e8e98"
                                    }
                                }
                            }
                        }

                        // Loaded audio state
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: backend.hasAudio
                            spacing: 10

                            // Audio file badge
                            Rectangle {
                                Layout.fillWidth: true
                                radius: Math.min(6, theme.radius)
                                color: "#1c1c22"
                                border.color: "#2a2a33"
                                border.width: 1
                                implicitHeight: audioMetaRow.implicitHeight + 18

                                RowLayout {
                                    id: audioMetaRow
                                    anchors.fill: parent
                                    anchors.margins: 9
                                    spacing: 8

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Label {
                                            Layout.fillWidth: true
                                            text: backend.audioName
                                            font.pixelSize: 13
                                            font.weight: Font.Medium
                                            color: "#f4f4f6"
                                            elide: Text.ElideMiddle
                                        }
                                        Label {
                                            text: (backend.audioInfo !== "" ? backend.audioInfo + "  ·  " : "") +
                                                  backend.formatTime(backend.audioDuration)
                                            font.pixelSize: 11
                                            color: "#8e8e98"
                                        }
                                    }

                                    Button {
                                        text: qsTr("★ Save")
                                        flat: true
                                        enabled: !backend.exporting
                                        onClicked: win.openBookmarkDialog()
                                        ToolTip.visible: hovered
                                        ToolTip.text: qsTr("Bookmark audio & start timestamp (B)")
                                    }

                                    Button {
                                        text: qsTr("Change")
                                        flat: true
                                        enabled: !backend.exporting && !backend.downloading
                                        onClicked: backend.pickAudio()
                                    }
                                }
                            }

                            // Interactive Waveform Scrubber
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true
                                    Label {
                                        text: qsTr("Start offset")
                                        font.pixelSize: 12
                                        color: "#b4b4be"
                                    }
                                    Item { Layout.fillWidth: true }
                                    Label {
                                        text: {
                                            var _ = translator.language
                                            var startStr = backend.formatTime(backend.audioStart)
                                            if (backend.hasVideo && backend.effectiveDuration > 0) {
                                                var endSec = Math.min(backend.audioDuration, backend.audioStart + backend.effectiveDuration)
                                                return qsTr("%1 → %2").arg(startStr).arg(backend.formatTime(endSec))
                                            }
                                            return startStr
                                        }
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                        color: theme.accent
                                    }
                                }

                                WaveformScrubber {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 66
                                    peaks: backend.audioPeaks
                                    loading: backend.waveformLoading
                                    duration: backend.audioDuration
                                    startOffset: backend.audioStart
                                    windowDuration: backend.hasVideo ? backend.effectiveDuration : 0
                                    playheadSeconds: audioPreview.playbackState === MediaPlayer.PlayingState
                                        ? (audioPreview.position / 1000.0) : -1
                                    interactive: !backend.exporting
                                    accentColor: theme.accent
                                    onScrubTo: function(sec) { backend.audioStart = sec }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    TextField {
                                        id: startInput
                                        Layout.preferredWidth: 78
                                        implicitHeight: 40
                                        topPadding: 6
                                        bottomPadding: 6
                                        placeholderText: qsTr("Start")
                                        text: backend.formatTime(backend.audioStart)
                                        enabled: !backend.exporting
                                        onAccepted: {
                                            backend.setAudioStartFromText(text)
                                            focus = false
                                        }
                                        onEditingFinished: backend.setAudioStartFromText(text)
                                    }

                                    Button {
                                        text: "-1s"
                                        flat: true
                                        implicitHeight: 34
                                        leftPadding: 8
                                        rightPadding: 8
                                        enabled: !backend.exporting && backend.audioStart > 0
                                        onClicked: backend.nudgeAudioStart(-1)
                                    }

                                    Button {
                                        text: "+1s"
                                        flat: true
                                        implicitHeight: 34
                                        leftPadding: 8
                                        rightPadding: 8
                                        enabled: !backend.exporting
                                        onClicked: backend.nudgeAudioStart(1)
                                    }

                                    Item { Layout.fillWidth: true }

                                    Button {
                                        text: win.previewPlaying ? qsTr("Stop") : qsTr("Preview")
                                        flat: true
                                        implicitHeight: 34
                                        enabled: !backend.exporting
                                        onClicked: win.togglePreview()
                                        ToolTip.visible: hovered
                                        ToolTip.text: qsTr("Synced video & audio preview (P)")
                                    }
                                }
                            }

                            // Audio Mix, Fade, Loudness & AI Vocal Isolation panel
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.minimumHeight: mixCol.implicitHeight + 20
                                radius: Math.min(6, theme.radius)
                                color: "#111116"
                                border.color: "#25252f"
                                border.width: 1

                                ColumnLayout {
                                    id: mixCol
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 6

                                    // Original video audio level
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Label {
                                            Layout.preferredWidth: 74
                                            text: qsTr("Original")
                                            font.pixelSize: 12
                                            color: (backend.hasVideo && !backend.videoHasAudio) ? "#5e5e6a" : "#b4b4be"
                                        }

                                        Slider {
                                            Layout.fillWidth: true
                                            implicitHeight: 28
                                            from: 0.0
                                            to: 1.0
                                            value: backend.originalVolume
                                            enabled: !backend.exporting && (!backend.hasVideo || backend.videoHasAudio)
                                            onMoved: backend.originalVolume = value
                                        }

                                        Label {
                                            Layout.preferredWidth: 46
                                            horizontalAlignment: Text.AlignRight
                                            text: {
                                                var _ = translator.language
                                                return backend.originalVolume <= 0.001
                                                    ? qsTr("Muted")
                                                    : qsTr("%1%").arg(Math.round(backend.originalVolume * 100))
                                            }
                                            font.pixelSize: 11
                                            font.family: "monospace"
                                            color: backend.originalVolume > 0.001 ? theme.accent : "#7a7a86"
                                        }
                                    }

                                    // New audio level (0–150%)
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Label {
                                            Layout.preferredWidth: 74
                                            text: qsTr("New audio")
                                            font.pixelSize: 12
                                            color: "#b4b4be"
                                        }

                                        Slider {
                                            Layout.fillWidth: true
                                            implicitHeight: 28
                                            from: 0.0
                                            to: 1.5
                                            value: backend.newAudioVolume
                                            enabled: !backend.exporting
                                            onMoved: backend.newAudioVolume = value
                                        }

                                        Label {
                                            Layout.preferredWidth: 46
                                            horizontalAlignment: Text.AlignRight
                                            text: {
                                                var _ = translator.language
                                                return qsTr("%1%").arg(Math.round(backend.newAudioVolume * 100))
                                            }
                                            font.pixelSize: 11
                                            font.family: "monospace"
                                            color: "#d4d4dc"
                                        }
                                    }

                                    // Fade in, Fade out, Normalize, Clean speech & Auto-duck toggles
                                    Flow {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        CheckBox {
                                            text: qsTr("Fade in")
                                            checked: backend.fadeIn
                                            enabled: !backend.exporting
                                            implicitHeight: 28
                                            font.pixelSize: 12
                                            onToggled: backend.fadeIn = checked
                                        }

                                        CheckBox {
                                            text: qsTr("Fade out")
                                            checked: backend.fadeOut
                                            enabled: !backend.exporting
                                            implicitHeight: 28
                                            font.pixelSize: 12
                                            onToggled: backend.fadeOut = checked
                                        }

                                        CheckBox {
                                            text: qsTr("Normalize (-14 LUFS)")
                                            checked: backend.normalizeLoudness
                                            enabled: !backend.exporting
                                            implicitHeight: 28
                                            font.pixelSize: 12
                                            onToggled: backend.normalizeLoudness = checked
                                        }

                                        CheckBox {
                                            text: qsTr("Clean speech")
                                            checked: backend.cleanSpeech
                                            enabled: !backend.exporting
                                            implicitHeight: 28
                                            font.pixelSize: 12
                                            onToggled: backend.cleanSpeech = checked
                                            ToolTip.visible: hovered
                                            ToolTip.text: qsTr("Strip room hiss/hum and level speaking volume")
                                        }

                                        CheckBox {
                                            text: qsTr("Auto-duck music")
                                            checked: backend.autoDuck
                                            enabled: !backend.exporting && (!backend.hasVideo || backend.videoHasAudio)
                                            implicitHeight: 28
                                            font.pixelSize: 12
                                            onToggled: backend.autoDuck = checked
                                            ToolTip.visible: hovered
                                            ToolTip.text: qsTr("Smoothly lower music whenever speech is detected")
                                        }
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        height: 1
                                        color: "#22222c"
                                    }

                                    // AI Music Removal (Keep Speech)
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            CheckBox {
                                                text: qsTr("Keep speech (AI remove music)")
                                                checked: backend.isolateVocals
                                                enabled: !backend.exporting && backend.vocalSeparatorAvailable && (!backend.hasVideo || backend.videoHasAudio)
                                                implicitHeight: 30
                                                font.pixelSize: 12
                                                onToggled: backend.isolateVocals = checked
                                            }

                                            Item { Layout.fillWidth: true }

                                            Rectangle {
                                                visible: backend.vocalSeparatorAvailable
                                                radius: Math.min(4, theme.radius)
                                                color: "#1b2820"
                                                implicitWidth: sepToolLbl.implicitWidth + 10
                                                implicitHeight: 20
                                                Label {
                                                    id: sepToolLbl
                                                    anchors.centerIn: parent
                                                    text: backend.vocalSeparatorTool
                                                    font.pixelSize: 10
                                                    font.family: "monospace"
                                                    color: "#86efac"
                                                }
                                            }
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            Layout.leftMargin: 32
                                            visible: !backend.vocalSeparatorAvailable
                                            text: qsTr("Not installed — run: uv tool install demucs")
                                            font.pixelSize: 11
                                            font.family: "monospace"
                                            color: "#8f8f9c"
                                            wrapMode: Text.WordWrap
                                        }
                                    }

                                    Item { Layout.fillHeight: true }
                                }
                            }
                        }
                    }
                }
            }

            // Bottom status + export bar (with thin live progress bar, Cancel, and multi-format selector)
            Rectangle {
                id: bottomBar
                Layout.fillWidth: true
                implicitHeight: 58
                radius: theme.radius
                color: "#151519"
                border.color: backend.errorText !== "" ? "#7f2d36" : "#27272f"
                border.width: 1
                clip: true

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 14
                    spacing: 8

                    BusyIndicator {
                        visible: backend.exporting
                        running: backend.exporting
                        implicitWidth: 20
                        implicitHeight: 20
                    }

                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: 13
                        color: backend.errorText !== "" ? "#ff9aa2"
                             : backend.outputPath !== "" && !backend.exporting ? "#86efac"
                             : "#9a9aa6"
                        text: {
                            var _ = translator.language
                            if (backend.exporting) {
                                var base = backend.statusText !== "" ? backend.statusText : qsTr("Working…")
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
                                return qsTr("Ready — press Space to save %1").arg(backend.defaultOutputName)
                            if (backend.hasVideo)
                                return qsTr("Add a video edit (E) or choose an audio source to export")
                            return qsTr("Select a target video to edit or swap its audio")
                        }
                    }

                    Button {
                        text: qsTr("Play")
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

                    // Export Format selector (MP4, 10 MB, 16 MB, 25 MB, GIF, Audio)
                    ComboBox {
                        id: formatCombo
                        visible: backend.hasVideo && !backend.exporting
                        enabled: !backend.exporting && !backend.downloading
                        implicitWidth: 112
                        implicitHeight: 34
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
                                if (model[i].id === backend.exportFormat)
                                    return i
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
                        visible: !backend.exporting
                        enabled: backend.canExport
                        onClicked: backend.exportAs()
                    }

                    Button {
                        id: exportBtn
                        text: {
                            var _ = translator.language
                            if (backend.exporting) return qsTr("Working…")
                            if (backend.exportFormat === "gif") return qsTr("Export GIF")
                            if (backend.exportFormat === "audio") return qsTr("Extract Audio")
                            if (backend.exportFormat === "target10") return qsTr("Export 10 MB")
                            if (backend.exportFormat === "target16") return qsTr("Export 16 MB")
                            if (backend.exportFormat === "target25") return qsTr("Export 25 MB")
                            if (!backend.hasAudio) return qsTr("Export Video")
                            return backend.losslessVideo ? qsTr("Swap Audio") : qsTr("Render Video")
                        }
                        enabled: backend.canExport
                        leftPadding: 16
                        rightPadding: 16
                        implicitHeight: 36
                        onClicked: backend.exportDefault()
                        contentItem: Label {
                            text: exportBtn.text
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: exportBtn.enabled ? theme.accentForeground : "#6e6e7a"
                        }
                        background: Rectangle {
                            radius: theme.radius
                            color: !exportBtn.enabled ? "#25252d"
                                 : exportBtn.down ? Qt.darker(theme.accent, 1.15)
                                 : exportBtn.hovered ? Qt.lighter(theme.accent, 1.08)
                                 : theme.accent
                        }
                    }
                }

                // Thin accent progress bar along the bottom edge during export
                Rectangle {
                    visible: backend.exporting
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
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
            }
            onLoadFileRequested: function(path) {
                backend.setAudioPath(path)
            }
        }

        // Slide-over Video Edits & Effects Drawer (E)
        EditDrawer {
            id: editDrawer
            objectName: "editDrawer"
            drawerOpen: win.editDrawerOpen
            currentPlayheadSec: win.currentFrameTimestamp()
            selectedFxLayerId: win.selectedFxLayerId
            onCloseRequested: win.editDrawerOpen = false
            onDrawFxRegionRequested: {
                win.editDrawerOpen = false
                if (!win.fxRegionMode)
                    win.toggleFxRegionMode()
            }
            onSelectFxLayerRequested: function(layerId) {
                win.selectedFxLayerId = layerId
                win.editDrawerOpen = false
            }
        }

        // Paste URL Dialog (U)
        Rectangle {
            anchors.fill: parent
            visible: win.urlDialogOpen
            color: "#cc09090b"
            z: 50

            MouseArea {
                anchors.fill: parent
                onClicked: win.urlDialogOpen = false
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 480)
                implicitHeight: urlCol.implicitHeight + 36
                radius: theme.radius
                color: "#16161b"
                border.color: "#2f2f39"
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: urlCol
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 12

                    Label {
                        text: qsTr("Download from URL")
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        color: "#f4f4f6"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Button {
                            id: targetVidBtn
                            Layout.fillWidth: true
                            text: qsTr("Target Video")
                            onClicked: win.urlDialogTarget = "video"
                            contentItem: Label {
                                text: targetVidBtn.text
                                font.pixelSize: 12
                                font.weight: win.urlDialogTarget === "video" ? Font.DemiBold : Font.Normal
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: win.urlDialogTarget === "video" ? theme.accentForeground : "#c8c8d2"
                            }
                            background: Rectangle {
                                radius: Math.min(4, theme.radius)
                                color: win.urlDialogTarget === "video" ? theme.accent : "#202028"
                                border.color: "#32323e"
                                border.width: 1
                            }
                        }

                        Button {
                            id: targetAudBtn
                            Layout.fillWidth: true
                            text: qsTr("Audio Source")
                            onClicked: win.urlDialogTarget = "audio"
                            contentItem: Label {
                                text: targetAudBtn.text
                                font.pixelSize: 12
                                font.weight: win.urlDialogTarget === "audio" ? Font.DemiBold : Font.Normal
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: win.urlDialogTarget === "audio" ? theme.accentForeground : "#c8c8d2"
                            }
                            background: Rectangle {
                                radius: Math.min(4, theme.radius)
                                color: win.urlDialogTarget === "audio" ? theme.accent : "#202028"
                                border.color: "#32323e"
                                border.width: 1
                            }
                        }
                    }

                    TextField {
                        id: urlInput
                        Layout.fillWidth: true
                        placeholderText: qsTr("Paste YouTube, Instagram, TikTok, or direct URL")
                        onAccepted: {
                            if (text.trim() !== "" && backend.ytDlpAvailable) {
                                backend.downloadFromUrl(text, win.urlDialogTarget)
                                win.urlDialogOpen = false
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !backend.ytDlpAvailable
                        text: qsTr("yt-dlp is not installed. Install yt-dlp to download URLs.")
                        font.pixelSize: 12
                        color: "#ff9aa2"
                        wrapMode: Text.WordWrap
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        Button {
                            text: qsTr("Cancel")
                            flat: true
                            onClicked: win.urlDialogOpen = false
                        }
                        Button {
                            id: dlConfirmBtn
                            text: qsTr("Download")
                            enabled: backend.ytDlpAvailable && urlInput.text.trim() !== ""
                            onClicked: {
                                backend.downloadFromUrl(urlInput.text, win.urlDialogTarget)
                                win.urlDialogOpen = false
                            }
                            contentItem: Label {
                                text: dlConfirmBtn.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: dlConfirmBtn.enabled ? theme.accentForeground : "#6e6e7a"
                            }
                            background: Rectangle {
                                radius: theme.radius
                                color: dlConfirmBtn.enabled ? theme.accent : "#25252d"
                            }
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

            MouseArea {
                anchors.fill: parent
                onClicked: win.bookmarkDialogOpen = false
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 420)
                implicitHeight: bmCol.implicitHeight + 36
                radius: theme.radius
                color: "#16161b"
                border.color: "#2f2f39"
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: bmCol
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 12

                    Label {
                        text: qsTr("Bookmark Audio Timestamp")
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        color: "#f4f4f6"
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Saves %1 starting at %2")
                            .arg(backend.audioName)
                            .arg(backend.formatTime(backend.audioStart))
                        font.pixelSize: 12
                        color: "#9a9aa6"
                        elide: Text.ElideMiddle
                    }

                    TextField {
                        id: bookmarkLabelInput
                        Layout.fillWidth: true
                        placeholderText: qsTr("Bookmark label")
                        onAccepted: {
                            library.addBookmark(text, backend.audioPath, backend.audioStart, backend.audioDuration)
                            win.bookmarkDialogOpen = false
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        Button {
                            text: qsTr("Cancel")
                            flat: true
                            onClicked: win.bookmarkDialogOpen = false
                        }
                        Button {
                            id: saveBmBtn
                            text: qsTr("Save Bookmark")
                            onClicked: {
                                library.addBookmark(bookmarkLabelInput.text, backend.audioPath, backend.audioStart, backend.audioDuration)
                                win.bookmarkDialogOpen = false
                            }
                            contentItem: Label {
                                text: saveBmBtn.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: theme.accentForeground
                            }
                            background: Rectangle {
                                radius: theme.radius
                                color: theme.accent
                            }
                        }
                    }
                }
            }
        }

        // Keyboard shortcuts help overlay (?)
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#cc09090b"
            z: 60

            MouseArea {
                anchors.fill: parent
                onClicked: win.helpVisible = false
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 480)
                implicitHeight: Math.min(parent.height - 48, helpCol.implicitHeight + 36)
                radius: theme.radius
                color: "#16161b"
                border.color: "#2f2f39"
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: helpCol
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("Keyboard Shortcuts")
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                            color: "#f4f4f6"
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: "Esc"
                            font.pixelSize: 12
                            color: "#8e8e98"
                        }
                    }

                    Flickable {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(win.height - 130, helpListCol.implicitHeight)
                        contentWidth: width
                        contentHeight: helpListCol.implicitHeight
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        ColumnLayout {
                            id: helpListCol
                            width: parent.width - 6
                            spacing: 6

                            Repeater {
                                model: [
                                    { k: "V", d: qsTr("Choose target video or photos") },
                                    { k: "L", d: qsTr("Load latest video from Downloads") },
                                    { k: "A", d: qsTr("Choose audio or video source") },
                                    { k: "U", d: qsTr("Download video or audio from URL") },
                                    { k: "P", d: qsTr("Play / stop synced video & audio preview") },
                                    { k: ", / . / ← / →", d: qsTr("Step video frame-by-frame (Shift: ±1s)") },
                                    { k: "G", d: qsTr("Toggle 9:16 Reels / TikTok / Shorts safe-zone guides") },
                                    { k: "C", d: qsTr("Save current frame as PNG beside video") },
                                    { k: "Shift+P", d: qsTr("Render quick 720p preview for heavy effects") },
                                    { k: "\\", d: qsTr("Compare before / after (toggle original)") },
                                    { k: "[ / ]", d: qsTr("Nudge audio start by 1s (Shift: 5s)") },
                                    { k: "M", d: qsTr("Toggle logo / caption mask drawing mode") },
                                    { k: "F", d: qsTr("Draw pixel region & second range for targeted FX") },
                                    { k: "E", d: qsTr("Toggle video edits & recipes drawer") },
                                    { k: "Ctrl+Z", d: qsTr("Undo edit (Ctrl+Shift+Z: redo)") },
                                    { k: "B", d: qsTr("Bookmark current audio & start timestamp") },
                                    { k: "S", d: qsTr("Toggle saved audio library drawer") },
                                    { k: "Space", d: qsTr("Export video / swap audio beside source") },
                                    { k: "Ctrl+S", d: qsTr("Save output to custom location") },
                                    { k: "O", d: qsTr("Open exported video") },
                                    { k: "R", d: qsTr("Reset both slots") },
                                    { k: "?", d: qsTr("Toggle this shortcut guide") },
                                    { k: "Q", d: qsTr("Quit") }
                                ]
                                delegate: RowLayout {
                                    Layout.fillWidth: true
                                    Label {
                                        Layout.fillWidth: true
                                        text: modelData.d
                                        font.pixelSize: 12
                                        color: "#c9c9d1"
                                    }
                                    Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: "#23232b"
                                        border.color: "#32323e"
                                        border.width: 1
                                        implicitWidth: keyLbl.implicitWidth + 12
                                        implicitHeight: 22
                                        Label {
                                            id: keyLbl
                                            anchors.centerIn: parent
                                            text: modelData.k
                                            font.pixelSize: 11
                                            font.family: "monospace"
                                            color: theme.accent
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    function parseSimpleTime(str, fallback) {
        var s = str.trim()
        if (s === "") return fallback
        var parts = s.split(":")
        if (parts.length === 1) {
            var v = Number(parts[0])
            return isNaN(v) ? fallback : Math.max(0, v)
        }
        if (parts.length === 2) {
            var m = Number(parts[0]), sec = Number(parts[1])
            return (isNaN(m) || isNaN(sec)) ? fallback : Math.max(0, m * 60 + sec)
        }
        if (parts.length === 3) {
            var h = Number(parts[0]), m3 = Number(parts[1]), s3 = Number(parts[2])
            return (isNaN(h) || isNaN(m3) || isNaN(s3)) ? fallback : Math.max(0, h * 3600 + m3 * 60 + s3)
        }
        return fallback
    }
}
