import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtMultimedia

ApplicationWindow {
    id: win
    width: 920
    height: 600
    minimumWidth: 720
    minimumHeight: 500
    visible: true
    title: qsTr("Dub")
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property bool previewPlaying: audioPreview.playbackState === MediaPlayer.PlayingState

    function togglePreview() {
        if (!backend.hasAudio)
            return
        if (previewPlaying) {
            audioPreview.stop()
        } else {
            audioPreview.source = backend.audioUrl
            audioPreview.position = Math.round(backend.audioStart * 1000)
            audioPreview.play()
        }
    }

    function stopPreview() {
        if (audioPreview.playbackState !== MediaPlayer.StoppedState)
            audioPreview.stop()
    }

    MediaPlayer {
        id: audioPreview
        audioOutput: AudioOutput { volume: 1.0 }
        onPositionChanged: {
            if (backend.hasVideo && backend.videoDuration > 0.5 &&
                position >= Math.round((backend.audioStart + backend.videoDuration) * 1000)) {
                stop()
            }
        }
    }

    Connections {
        target: backend
        function onStateChanged() {
            if (!backend.hasAudio || backend.exporting)
                win.stopPreview()
        }
        function onAudioStartChanged() {
            if (win.previewPlaying)
                audioPreview.position = Math.round(backend.audioStart * 1000)
        }
    }

    // Keyboard-first shortcuts (Omarchy convention)
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; onActivated: { if (win.helpVisible) win.helpVisible = false; else win.stopPreview() } }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus) { win.stopPreview(); Qt.quit() } } }
    Shortcut { sequence: "V"; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus) backend.pickVideo() } }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus) backend.pickAudio() } }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus) backend.loadLatestDownload() } }
    Shortcut { sequence: "P"; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus) win.togglePreview() } }
    Shortcut { sequence: "["; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus) backend.nudgeAudioStart(-1) } }
    Shortcut { sequence: "]"; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus) backend.nudgeAudioStart(1) } }
    Shortcut { sequence: "Shift+["; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus) backend.nudgeAudioStart(-5) } }
    Shortcut { sequence: "Shift+]"; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus) backend.nudgeAudioStart(5) } }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus && !win.helpVisible && backend.canExport) backend.exportDefault() } }
    Shortcut { sequences: [StandardKey.Save]; context: Qt.ApplicationShortcut; onActivated: { if (backend.canExport) backend.exportAs() } }
    Shortcut { sequence: "O"; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus && backend.outputPath !== "") backend.openOutputFile() } }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; onActivated: { if (!startInput.activeFocus) { win.stopPreview(); backend.clearAll() } } }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 18

            // Top bar
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                ColumnLayout {
                    spacing: 2
                    Label {
                        text: qsTr("Dub")
                        font.pixelSize: 22
                        font.weight: Font.DemiBold
                        color: "#f4f4f6"
                    }
                    Label {
                        text: qsTr("Replace a video's audio with another video or music file")
                        font.pixelSize: 13
                        color: "#8e8e98"
                    }
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Latest Download")
                    flat: true
                    enabled: !backend.exporting && backend.toolsAvailable
                    onClicked: backend.loadLatestDownload()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Load newest video from Downloads (L)")
                }

                Button {
                    text: qsTr("Reset")
                    flat: true
                    visible: backend.hasVideo || backend.hasAudio
                    enabled: !backend.exporting
                    onClicked: { win.stopPreview(); backend.clearAll() }
                }

                Button {
                    text: "?"
                    flat: true
                    implicitWidth: 38
                    onClicked: win.helpVisible = !win.helpVisible
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Keyboard shortcuts (?)")
                }
            }

            // Missing ffmpeg/ffprobe warning banner
            Rectangle {
                Layout.fillWidth: true
                visible: !backend.toolsAvailable
                implicitHeight: missingLabel.implicitHeight + 20
                radius: theme.radius
                color: "#2b1619"
                border.color: "#7f2d36"
                border.width: 1

                Label {
                    id: missingLabel
                    anchors.fill: parent
                    anchors.margins: 10
                    text: backend.errorText
                    color: "#ff9aa2"
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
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
                            if (drop.hasUrls && drop.urls.length > 0)
                                backend.setVideoPath(drop.urls[0].toString())
                        }
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("1. TARGET VIDEO")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }
                            Item { Layout.fillWidth: true }
                            Rectangle {
                                visible: backend.hasVideo
                                radius: Math.min(4, theme.radius)
                                color: "#271b1d"
                                implicitWidth: muteTag.implicitWidth + 14
                                implicitHeight: 22
                                Label {
                                    id: muteTag
                                    anchors.centerIn: parent
                                    text: qsTr("Audio removed")
                                    font.pixelSize: 11
                                    color: "#f28b82"
                                }
                            }
                        }

                        // Empty state
                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: !backend.hasVideo

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 24, 280)
                                spacing: 10

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    width: 56
                                    height: 56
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
                                    text: qsTr("Drop a video here")
                                    font.pixelSize: 15
                                    font.weight: Font.Medium
                                    color: "#e6e6eb"
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Its original audio will be stripped while keeping video quality lossless.")
                                    font.pixelSize: 12
                                    color: "#7f7f8a"
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    spacing: 8

                                    Button {
                                        id: chooseVideoBtn
                                        text: qsTr("Choose Video")
                                        enabled: !backend.exporting && backend.toolsAvailable
                                        onClicked: backend.pickVideo()
                                        leftPadding: 16
                                        rightPadding: 16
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
                                        enabled: !backend.exporting && backend.toolsAvailable
                                        onClicked: backend.loadLatestDownload()
                                    }
                                }
                            }
                        }

                        // Loaded video preview state
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: backend.hasVideo
                            spacing: 12

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: Math.min(6, theme.radius)
                                color: "#0b0b0d"
                                clip: true

                                Image {
                                    anchors.fill: parent
                                    anchors.margins: 4
                                    source: backend.videoThumbUrl
                                    fillMode: Image.PreserveAspectFit
                                    smooth: true
                                    cache: false
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4

                                Label {
                                    Layout.fillWidth: true
                                    text: backend.videoName
                                    font.pixelSize: 14
                                    font.weight: Font.Medium
                                    color: "#f4f4f6"
                                    elide: Text.ElideMiddle
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    Label {
                                        text: (backend.videoResolution !== "" ? backend.videoResolution + "  ·  " : "") +
                                              backend.formatTime(backend.videoDuration)
                                        font.pixelSize: 12
                                        color: "#8e8e98"
                                    }

                                    Item { Layout.fillWidth: true }

                                    Button {
                                        text: qsTr("Change")
                                        flat: true
                                        enabled: !backend.exporting
                                        onClicked: backend.pickVideo()
                                    }
                                }
                            }
                        }
                    }
                }

                // RIGHT CARD: Audio Source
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
                        anchors.margins: 18
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("2. NEW AUDIO SOURCE")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }
                            Item { Layout.fillWidth: true }
                            Rectangle {
                                visible: backend.hasAudio && backend.hasVideo && backend.audioDuration > 0 &&
                                         (backend.audioDuration - backend.audioStart) < backend.videoDuration
                                radius: Math.min(4, theme.radius)
                                color: "#1d2430"
                                implicitWidth: loopTag.implicitWidth + 14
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

                        // Empty state
                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: !backend.hasAudio

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 24, 280)
                                spacing: 10

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    width: 56
                                    height: 56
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
                                    text: qsTr("Audio is extracted from MP4, MKV, MOV, MP3, WAV, or Opus and matched to the video length.")
                                    font.pixelSize: 12
                                    color: "#7f7f8a"
                                    wrapMode: Text.WordWrap
                                }

                                Button {
                                    id: chooseAudioBtn
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    text: qsTr("Choose Audio")
                                    enabled: !backend.exporting && backend.toolsAvailable
                                    onClicked: backend.pickAudio()
                                    leftPadding: 16
                                    rightPadding: 16
                                    background: Rectangle {
                                        radius: theme.radius
                                        color: chooseAudioBtn.down ? "#2f2f3b" : chooseAudioBtn.hovered ? "#282832" : "#21212a"
                                        border.color: "#343440"
                                        border.width: 1
                                    }
                                }
                            }
                        }

                        // Loaded audio state
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: backend.hasAudio
                            spacing: 14

                            // Audio file badge
                            Rectangle {
                                Layout.fillWidth: true
                                radius: Math.min(6, theme.radius)
                                color: "#1c1c22"
                                border.color: "#2a2a33"
                                border.width: 1
                                implicitHeight: audioMetaCol.implicitHeight + 24

                                ColumnLayout {
                                    id: audioMetaCol
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 4

                                    Label {
                                        Layout.fillWidth: true
                                        text: backend.audioName
                                        font.pixelSize: 14
                                        font.weight: Font.Medium
                                        color: "#f4f4f6"
                                        elide: Text.ElideMiddle
                                    }

                                    Label {
                                        text: (backend.audioInfo !== "" ? backend.audioInfo + "  ·  " : "") +
                                              backend.formatTime(backend.audioDuration)
                                        font.pixelSize: 12
                                        color: "#8e8e98"
                                    }
                                }
                            }

                            // Start time picker + preview
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 8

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
                                            if (backend.hasVideo && backend.videoDuration > 0) {
                                                var endSec = Math.min(backend.audioDuration, backend.audioStart + backend.videoDuration)
                                                return qsTr("%1 → %2").arg(startStr).arg(backend.formatTime(endSec))
                                            }
                                            return startStr
                                        }
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                        color: theme.accent
                                    }
                                }

                                Slider {
                                    id: startSlider
                                    Layout.fillWidth: true
                                    from: 0
                                    to: Math.max(1, backend.audioDuration - 0.5)
                                    value: backend.audioStart
                                    enabled: !backend.exporting && backend.audioDuration > 1
                                    onMoved: backend.audioStart = value
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    TextField {
                                        id: startInput
                                        Layout.preferredWidth: 86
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
                                        leftPadding: 10
                                        rightPadding: 10
                                        enabled: !backend.exporting && backend.audioStart > 0
                                        onClicked: backend.nudgeAudioStart(-1)
                                    }

                                    Button {
                                        text: "+1s"
                                        flat: true
                                        leftPadding: 10
                                        rightPadding: 10
                                        enabled: !backend.exporting
                                        onClicked: backend.nudgeAudioStart(1)
                                    }

                                    Item { Layout.fillWidth: true }

                                    Button {
                                        text: win.previewPlaying ? qsTr("Stop") : qsTr("Preview")
                                        flat: true
                                        enabled: !backend.exporting
                                        onClicked: win.togglePreview()
                                    }
                                }
                            }

                            Item { Layout.fillHeight: true }

                            RowLayout {
                                Layout.fillWidth: true
                                CheckBox {
                                    text: qsTr("Fade out audio at end")
                                    checked: backend.fadeOut
                                    enabled: !backend.exporting
                                    onToggled: backend.fadeOut = checked
                                }
                                Item { Layout.fillWidth: true }
                                Button {
                                    text: qsTr("Change")
                                    flat: true
                                    enabled: !backend.exporting
                                    onClicked: backend.pickAudio()
                                }
                            }
                        }
                    }
                }
            }

            // Bottom status + export bar
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 62
                radius: theme.radius
                color: "#151519"
                border.color: backend.errorText !== "" ? "#7f2d36" : "#27272f"
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 12

                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: 13
                        color: backend.errorText !== "" ? "#ff9aa2"
                             : backend.outputPath !== "" ? "#86efac"
                             : "#9a9aa6"
                        text: {
                            if (backend.errorText !== "") return backend.errorText
                            if (backend.statusText !== "") return backend.statusText
                            if (backend.canExport)
                                return qsTr("Ready — press Space to save %1").arg(backend.videoName.replace(/\.[^.]+$/, "") + "_dubbed.mp4")
                            return qsTr("Select a target video and an audio source to begin")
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

                    Button {
                        text: qsTr("Save As…")
                        flat: true
                        enabled: backend.canExport
                        onClicked: backend.exportAs()
                    }

                    Button {
                        id: exportBtn
                        text: backend.exporting ? qsTr("Swapping…") : qsTr("Swap Audio")
                        enabled: backend.canExport
                        leftPadding: 20
                        rightPadding: 20
                        implicitHeight: 38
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
            }
        }

        // Keyboard shortcuts help overlay (?)
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#cc09090b"

            MouseArea {
                anchors.fill: parent
                onClicked: win.helpVisible = false
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 440)
                implicitHeight: helpCol.implicitHeight + 36
                radius: theme.radius
                color: "#16161b"
                border.color: "#2f2f39"
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: helpCol
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 10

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

                    Repeater {
                        model: [
                            { k: "V", d: qsTr("Choose target video") },
                            { k: "L", d: qsTr("Load latest video from Downloads") },
                            { k: "A", d: qsTr("Choose audio or video source") },
                            { k: "P", d: qsTr("Preview audio from start offset") },
                            { k: "[ / ]", d: qsTr("Nudge audio start by 1s (Shift: 5s)") },
                            { k: "Space", d: qsTr("Swap audio and save beside video") },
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
                                font.pixelSize: 13
                                color: "#c9c9d1"
                            }
                            Rectangle {
                                radius: Math.min(4, theme.radius)
                                color: "#23232b"
                                border.color: "#32323e"
                                border.width: 1
                                implicitWidth: keyLbl.implicitWidth + 14
                                implicitHeight: 24
                                Label {
                                    id: keyLbl
                                    anchors.centerIn: parent
                                    text: modelData.k
                                    font.pixelSize: 12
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
