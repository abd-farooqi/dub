import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root

    // 0=Recipes, 1=Audio, 2=Color, 3=FX, 4=Motion, 5=Text
    property int activeTab: 0
    property real currentPlayheadSec: 0.0
    property string selectedFxLayerId: ""
    property real audioPreviewPosSec: -1.0
    property bool previewPlaying: false
    readonly property bool audioDropActive: audioDrop.containsDrag

    signal drawFxRegionRequested()
    signal selectFxLayerRequested(string layerId)
    signal openLibraryRequested()
    signal openUrlAudioRequested()
    signal openBookmarkRequested()
    signal togglePreviewRequested()

    function selectTab(idx) {
        var clamped = Math.max(0, Math.min(5, idx))
        if (root.activeTab !== clamped)
            root.activeTab = clamped
        scrollArea.contentY = 0
    }

    function cycleTab(delta) {
        var step = delta === undefined ? 1 : delta
        selectTab((root.activeTab + step + 6) % 6)
    }

    radius: theme.radius
    color: "#151519"
    border.width: audioDrop.containsDrag ? 2 : 1
    border.color: audioDrop.containsDrag ? theme.accent : "#27272f"
    clip: true

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    readonly property bool hasAudioEdits: backend.hasAudio ||
                                          backend.fadeIn || backend.fadeOut ||
                                          backend.normalizeLoudness ||
                                          backend.isolateVocals ||
                                          backend.removeSilence ||
                                          backend.cleanSpeech ||
                                          backend.autoDuck ||
                                          backend.audioEffect !== "none" ||
                                          backend.audioPitch !== 0 ||
                                          Math.abs(backend.audioBass) > 0.1 ||
                                          Math.abs(backend.audioTreble) > 0.1 ||
                                          (backend.clipCount >= 2 && backend.transitionSfx !== "none") ||
                                          backend.sfxHits.length > 0
    readonly property bool hasColorEdits: backend.colorPreset !== "none" ||
                                          Math.abs(backend.colorBrightness) > 0.005 ||
                                          Math.abs(backend.colorContrast) > 0.005 ||
                                          Math.abs(backend.colorSaturation) > 0.005 ||
                                          Math.abs(backend.colorWarmth) > 0.005 ||
                                          Math.abs(backend.colorGamma) > 0.005 ||
                                          Math.abs(backend.sharpenAmount) > 0.01 ||
                                          backend.lutPath !== "" ||
                                          backend.vignette ||
                                          backend.videoFadeIn || backend.videoFadeOut
    readonly property bool hasFxEdits: backend.videoEffect !== "none" ||
                                       backend.effectLayers.length > 0 ||
                                       backend.filmGrain > 0.01 ||
                                       backend.chromaShift > 0.01 ||
                                       backend.bloomAmount > 0.01 ||
                                       backend.blurAmount > 0.01 ||
                                       backend.cinemaBars ||
                                       backend.frameStyle !== "none"
    readonly property bool hasMotionEdits: Math.abs(backend.playbackSpeed - 1.0) > 0.005 ||
                                           backend.speedRampEnabled ||
                                           backend.zoomLevel > 1.01 ||
                                           backend.cameraMotion !== "none" ||
                                           (backend.clipCount >= 2 && backend.clipTransition !== "cut") ||
                                           (backend.hasPhotos && backend.photoMotion !== "none") ||
                                           backend.aspectRatio !== "original" ||
                                           backend.flipHorizontal ||
                                           backend.rotateDegrees !== 0 ||
                                           backend.playbackMode !== "normal" ||
                                           backend.freezeStartSec > 0.01 ||
                                           backend.freezeEndSec > 0.01 ||
                                           backend.stabilizeVideo
    readonly property bool hasTextEdits: backend.overlayText.trim() !== "" ||
                                         backend.subtitlePath !== "" ||
                                         (backend.useHardwareEncode && backend.hwEncoderAvailable)

    function fxLayerLabel(effectId) {
        var _ = translator.language
        var map = {
            "blur": qsTr("Blur"), "pixel": qsTr("Pixelate"), "glitch": qsTr("Glitch"),
            "vhs": "VHS", "bw": qsTr("B&W"), "warm": qsTr("Warm"),
            "cyberpunk": qsTr("Cyberpunk"), "sepia": qsTr("Sepia"), "negative": qsTr("Invert"),
            "sketch": qsTr("Sketch"), "vivid": qsTr("Vivid"), "brighten": qsTr("Brighten"),
            "darken": qsTr("Darken"), "grain": qsTr("Grain"), "chroma": qsTr("RGB Shift"),
            "bloom": qsTr("Bloom")
        }
        return map[effectId] || effectId
    }

    // Reusable compact pill button for presets and toggles
    component PillButton: Button {
        id: pill
        property bool active: false
        implicitHeight: 28
        leftPadding: 10
        rightPadding: 10
        topPadding: 0
        bottomPadding: 0
        Material.roundedScale: theme.radius
        contentItem: Label {
            text: pill.text
            font.pixelSize: 11
            font.weight: pill.active ? Font.DemiBold : Font.Normal
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            color: !pill.enabled ? "#5e5e6a" : (pill.active ? theme.accentForeground : "#d6d6de")
        }
        background: Rectangle {
            radius: Math.min(4, theme.radius)
            color: !pill.enabled ? "#17171d"
                 : pill.active ? theme.accent
                 : (pill.hovered ? "#252530" : "#1c1c24")
            border.color: pill.active ? theme.accent : "#30303c"
            border.width: 1
        }
    }

    // Drop any audio or video file anywhere on the inspector to swap/mix audio immediately.
    DropArea {
        id: audioDrop
        anchors.fill: parent
        z: 30
        onDropped: function(drop) {
            if (drop.hasUrls && drop.urls.length > 0) {
                backend.setAudioPath(drop.urls[0].toString())
                root.selectTab(1)
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 10

        // Inspector header row (aligned with left Canvas pane header)
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Label {
                text: qsTr("STUDIO INSPECTOR")
                font.pixelSize: 11
                font.weight: Font.Bold
                font.letterSpacing: 0.8
                color: "#8e8e98"
            }

            Rectangle {
                visible: backend.activeEditCount > 0
                radius: Math.min(4, theme.radius)
                color: "#242015"
                implicitWidth: countLbl.implicitWidth + 10
                implicitHeight: 20
                Label {
                    id: countLbl
                    anchors.centerIn: parent
                    text: {
                        var _ = translator.language
                        return qsTr("%n active", "", backend.activeEditCount)
                    }
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                    color: theme.accent
                }
            }

            Item { Layout.fillWidth: true }

            Button {
                text: qsTr("Reset All")
                flat: true
                visible: backend.activeEditCount > 0
                enabled: !backend.exporting
                implicitHeight: 22
                leftPadding: 6
                rightPadding: 6
                topPadding: 0
                bottomPadding: 0
                font.pixelSize: 11
                onClicked: backend.resetVideoEdits()
            }
        }

        // 6-tab studio navigation bar with active-edit indicator dots
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 36
            radius: Math.min(6, theme.radius)
            color: "#101014"
            border.color: "#24242d"
            border.width: 1

            RowLayout {
                anchors.fill: parent
                anchors.margins: 3
                spacing: 3

                Repeater {
                    model: {
                        var _ = translator.language
                        return [
                            { id: 0, label: qsTr("Presets"), dot: false },
                            { id: 1, label: qsTr("Audio"), dot: root.hasAudioEdits },
                            { id: 2, label: qsTr("Color"), dot: root.hasColorEdits },
                            { id: 3, label: qsTr("FX"), dot: root.hasFxEdits },
                            { id: 4, label: qsTr("Motion"), dot: root.hasMotionEdits },
                            { id: 5, label: qsTr("Text"), dot: root.hasTextEdits }
                        ]
                    }
                    delegate: Button {
                        id: tabBtn
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: tabInnerRow.implicitWidth + 12
                        Layout.minimumWidth: tabInnerRow.implicitWidth + 6
                        leftPadding: 2
                        rightPadding: 2
                        topPadding: 0
                        bottomPadding: 0
                        onClicked: root.selectTab(modelData.id)
                        contentItem: Item {
                            implicitWidth: tabInnerRow.implicitWidth
                            implicitHeight: tabInnerRow.implicitHeight
                            Row {
                                id: tabInnerRow
                                anchors.centerIn: parent
                                spacing: 4
                                Label {
                                    text: modelData.label
                                    font.pixelSize: 11
                                    font.weight: root.activeTab === modelData.id ? Font.DemiBold : Font.Normal
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: root.activeTab === modelData.id ? theme.accentForeground : "#c8c8d2"
                                }
                                Rectangle {
                                    visible: modelData.dot
                                    width: 5
                                    height: 5
                                    radius: 2.5
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: root.activeTab === modelData.id ? theme.accentForeground : theme.accent
                                }
                            }
                        }
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: root.activeTab === modelData.id ? theme.accent
                                 : (tabBtn.hovered ? "#20202a" : "transparent")
                        }
                    }
                }
            }
        }

        // Plain-English 1-line helper explaining what the current tab does
        Label {
            Layout.fillWidth: true
            font.pixelSize: 11
            color: "#8e8e9c"
            wrapMode: Text.WordWrap
            text: {
                var _ = translator.language
                if (root.activeTab === 0) return qsTr("Start fast: click a 1-click preset below or jump to a quick action.")
                if (root.activeTab === 1) return qsTr("Swap music, slide the waveform to pick the drop, or add cut sound effects.")
                if (root.activeTab === 2) return qsTr("Set the visual mood with a color look, sliders, or a .cube LUT.")
                if (root.activeTab === 3) return qsTr("Stylize the whole clip or draw a box to blur/stylize a specific area.")
                if (root.activeTab === 4) return qsTr("Pick montage transitions, photo movement, slow-mo speed, and 9:16 framing.")
                return qsTr("Add an on-screen title, burn subtitles, or auto-generate captions.")
            }
        }

        // Scrollable inspector body
        Flickable {
            id: scrollArea
            objectName: "inspectorScroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: sectionsCol.implicitHeight + 8
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
            }

            ColumnLayout {
                id: sectionsCol
                width: scrollArea.width - 8
                spacing: 10

                // ================================================================
                // TAB 0: QUICK ACTIONS & 1-CLICK STARTER PRESETS
                // ================================================================
                Rectangle {
                    visible: root.activeTab === 0
                    Layout.fillWidth: true
                    implicitHeight: quickCol.implicitHeight + 20
                    radius: theme.radius
                    color: "#101014"
                    border.color: "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: quickCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 7

                        Label {
                            text: qsTr("QUICK ACTIONS")
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 0.8
                            color: "#8e8e98"
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            PillButton {
                                text: backend.hasAudio ? qsTr("♫ Edit Audio") : qsTr("♫ Add Music")
                                active: backend.hasAudio
                                enabled: !backend.exporting
                                onClicked: {
                                    root.selectTab(1)
                                    if (!backend.hasAudio)
                                        backend.pickAudio()
                                }
                            }

                            PillButton {
                                text: qsTr("9:16 Reel")
                                active: backend.aspectRatio === "9:16"
                                enabled: !backend.exporting
                                onClicked: backend.aspectRatio = (backend.aspectRatio === "9:16" ? "original" : "9:16")
                            }

                            PillButton {
                                text: qsTr("Aa Add Title")
                                active: backend.overlayText.trim() !== ""
                                enabled: !backend.exporting
                                onClicked: root.selectTab(5)
                            }

                            PillButton {
                                text: backend.detectingBeats ? qsTr("Syncing…") : qsTr("✦ Sync Beats")
                                active: backend.beatTimestamps.length > 0
                                enabled: !backend.exporting && !backend.detectingBeats
                                onClicked: {
                                    if (backend.hasAudio && backend.hasPhotos && backend.clipCount > 1)
                                        backend.syncClipsToBeats()
                                    else
                                        root.selectTab(4)
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    id: recipesCard
                    visible: root.activeTab === 0
                    property bool savingNew: false
                    Layout.fillWidth: true
                    implicitHeight: recipesCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: recipesCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Label {
                                text: qsTr("1-CLICK PRESETS")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }

                            Item { Layout.fillWidth: true }

                            PillButton {
                                text: recipesCard.savingNew ? qsTr("Cancel") : qsTr("+ Save Preset")
                                active: recipesCard.savingNew
                                enabled: !backend.exporting
                                onClicked: {
                                    recipesCard.savingNew = !recipesCard.savingNew
                                    if (recipesCard.savingNew) {
                                        recipeNameInput.text = ""
                                        recipeNameInput.forceActiveFocus()
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: recipesCard.savingNew
                            spacing: 6

                            TextField {
                                id: recipeNameInput
                                Layout.fillWidth: true
                                placeholderText: qsTr("Recipe name…")
                                enabled: !backend.exporting
                                Material.roundedScale: theme.radius
                                onAccepted: {
                                    if (text.trim() !== "") {
                                        recipes.saveFromBackend(text, backend)
                                        recipesCard.savingNew = false
                                    }
                                }
                            }

                            PillButton {
                                text: qsTr("Save")
                                active: true
                                enabled: !backend.exporting && recipeNameInput.text.trim() !== ""
                                onClicked: {
                                    recipes.saveFromBackend(recipeNameInput.text, backend)
                                    recipesCard.savingNew = false
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5

                            Repeater {
                                model: {
                                    var _ = translator.language
                                    return recipes.recipes
                                }
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: recipeRowLayout.implicitHeight + 12
                                    radius: Math.min(4, theme.radius)
                                    color: recipeClickArea.containsMouse ? "#20202a" : "#17171e"
                                    border.color: recipeClickArea.containsMouse ? theme.accent : "#292934"
                                    border.width: 1

                                    MouseArea {
                                        id: recipeClickArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        enabled: !backend.exporting
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: recipes.applyToBackend(modelData.id, backend)
                                    }

                                    RowLayout {
                                        id: recipeRowLayout
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 6
                                        anchors.topMargin: 6
                                        anchors.bottomMargin: 6
                                        spacing: 6

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                Label {
                                                    text: modelData.name
                                                    font.pixelSize: 12
                                                    font.weight: Font.Medium
                                                    color: "#f4f4f6"
                                                    elide: Text.ElideRight
                                                    Layout.maximumWidth: 240
                                                }

                                                Rectangle {
                                                    visible: modelData.builtIn
                                                    radius: Math.min(3, theme.radius)
                                                    color: "#1e222e"
                                                    implicitWidth: builtInLbl.implicitWidth + 8
                                                    implicitHeight: 16
                                                    Label {
                                                        id: builtInLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Built-in")
                                                        font.pixelSize: 9
                                                        color: "#93c5fd"
                                                    }
                                                }

                                                Item { Layout.fillWidth: true }
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                text: modelData.summary
                                                font.pixelSize: 10
                                                color: "#8e8e98"
                                                elide: Text.ElideRight
                                            }
                                        }

                                        Button {
                                            id: delRecipeBtn
                                            visible: !modelData.builtIn
                                            flat: true
                                            implicitWidth: 26
                                            implicitHeight: 26
                                            leftPadding: 0
                                            rightPadding: 0
                                            topPadding: 0
                                            bottomPadding: 0
                                            enabled: !backend.exporting
                                            onClicked: recipes.deleteRecipe(modelData.id)
                                            ToolTip.visible: hovered
                                            ToolTip.text: qsTr("Delete recipe")
                                            contentItem: Label {
                                                text: "×"
                                                font.pixelSize: 15
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                                color: delRecipeBtn.hovered ? "#ff9aa2" : "#9a9aa6"
                                            }
                                            background: Rectangle {
                                                radius: Math.min(4, theme.radius)
                                                color: delRecipeBtn.hovered ? "#2b1c20" : "transparent"
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ================================================================
                // TAB 1: AUDIO TRACK, MIX, VOICE POLISH, SFX & AUDIO FX
                // ================================================================
                // 1a. Audio Track & Waveform Scrubber
                Rectangle {
                    visible: root.activeTab === 1
                    Layout.fillWidth: true
                    implicitHeight: audioTrackCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: backend.hasAudio
                        ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.35)
                        : "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: audioTrackCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Label {
                                text: qsTr("AUDIO TRACK")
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
                                implicitWidth: optAudioTag.implicitWidth + 10
                                implicitHeight: 20
                                Label {
                                    id: optAudioTag
                                    anchors.centerIn: parent
                                    text: qsTr("Optional")
                                    font.pixelSize: 10
                                    color: "#8e8e98"
                                }
                            }

                            Rectangle {
                                visible: backend.hasAudio && backend.hasVideo && backend.audioDuration > 0 &&
                                         (backend.audioDuration - backend.audioStart) < backend.effectiveDuration
                                radius: Math.min(4, theme.radius)
                                color: "#1d2430"
                                implicitWidth: loopTag.implicitWidth + 10
                                implicitHeight: 20
                                Label {
                                    id: loopTag
                                    anchors.centerIn: parent
                                    text: qsTr("Loops to fit")
                                    font.pixelSize: 10
                                    color: theme.accent
                                }
                            }
                        }

                        // Empty audio source prompt
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: !backend.hasAudio
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                Rectangle {
                                    width: 40
                                    height: 40
                                    radius: Math.min(8, theme.radius + 2)
                                    color: "#1c1c24"
                                    border.color: "#2e2e3a"
                                    border.width: 1
                                    Label {
                                        anchors.centerIn: parent
                                        text: "♫"
                                        font.pixelSize: 18
                                        color: theme.accent
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Drop a video or audio file")
                                        font.pixelSize: 13
                                        font.weight: Font.Medium
                                        color: "#e6e6eb"
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Swap or mix a soundtrack, or polish original audio below.")
                                        font.pixelSize: 11
                                        color: "#82828e"
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6

                                Button {
                                    id: chooseAudioBtn
                                    text: qsTr("Choose Audio")
                                    enabled: !backend.exporting && !backend.downloading && backend.toolsAvailable
                                    implicitHeight: 30
                                    leftPadding: 12
                                    rightPadding: 12
                                    topPadding: 0
                                    bottomPadding: 0
                                    onClicked: backend.pickAudio()
                                    contentItem: Label {
                                        text: chooseAudioBtn.text
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        color: chooseAudioBtn.enabled ? "#f4f4f6" : "#6e6e7a"
                                    }
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: chooseAudioBtn.down ? "#2f2f3b" : chooseAudioBtn.hovered ? "#282832" : "#21212a"
                                        border.color: "#363644"
                                        border.width: 1
                                    }
                                }

                                PillButton {
                                    text: qsTr("Library")
                                    implicitHeight: 30
                                    enabled: !backend.exporting
                                    onClicked: root.openLibraryRequested()
                                }

                                PillButton {
                                    text: qsTr("URL")
                                    implicitHeight: 30
                                    enabled: !backend.exporting && !backend.downloading
                                    onClicked: root.openUrlAudioRequested()
                                }
                            }
                        }

                        // Loaded audio track controls
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: backend.hasAudio
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                radius: Math.min(5, theme.radius)
                                color: "#191920"
                                border.color: "#2a2a34"
                                border.width: 1
                                implicitHeight: audioMetaRow.implicitHeight + 14

                                RowLayout {
                                    id: audioMetaRow
                                    anchors.fill: parent
                                    anchors.margins: 7
                                    spacing: 6

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        Label {
                                            Layout.fillWidth: true
                                            text: backend.audioName
                                            font.pixelSize: 12
                                            font.weight: Font.Medium
                                            color: "#f4f4f6"
                                            elide: Text.ElideMiddle
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: (backend.audioInfo !== "" ? backend.audioInfo + "  ·  " : "") +
                                                  backend.formatTime(backend.audioDuration)
                                            font.pixelSize: 10
                                            color: "#8e8e98"
                                            elide: Text.ElideRight
                                        }
                                    }

                                    Button {
                                        text: qsTr("★ Save")
                                        flat: true
                                        implicitHeight: 26
                                        leftPadding: 6
                                        rightPadding: 6
                                        topPadding: 0
                                        bottomPadding: 0
                                        font.pixelSize: 11
                                        enabled: !backend.exporting
                                        onClicked: root.openBookmarkRequested()
                                        ToolTip.visible: hovered
                                        ToolTip.text: qsTr("Bookmark audio & start timestamp (B)")
                                    }

                                    Button {
                                        text: qsTr("Change")
                                        flat: true
                                        implicitHeight: 26
                                        leftPadding: 6
                                        rightPadding: 6
                                        topPadding: 0
                                        bottomPadding: 0
                                        font.pixelSize: 11
                                        enabled: !backend.exporting && !backend.downloading
                                        onClicked: backend.pickAudio()
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    text: qsTr("Start offset")
                                    font.pixelSize: 11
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
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    font.weight: Font.DemiBold
                                    color: theme.accent
                                }
                            }

                            WaveformScrubber {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 62
                                peaks: backend.audioPeaks
                                loading: backend.waveformLoading
                                duration: backend.audioDuration
                                startOffset: backend.audioStart
                                windowDuration: backend.hasVideo ? backend.effectiveDuration : 0
                                playheadSeconds: root.audioPreviewPosSec
                                interactive: !backend.exporting
                                accentColor: theme.accent
                                onScrubTo: function(sec) { backend.audioStart = sec }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5

                                TextField {
                                    id: startInput
                                    Layout.preferredWidth: 78
                                    implicitHeight: 40
                                    topPadding: 6
                                    bottomPadding: 6
                                    font.pixelSize: 12
                                    font.family: "monospace"
                                    placeholderText: qsTr("Start")
                                    text: backend.formatTime(backend.audioStart)
                                    enabled: !backend.exporting
                                    Material.roundedScale: theme.radius
                                    onAccepted: {
                                        backend.setAudioStartFromText(text)
                                        focus = false
                                    }
                                    onEditingFinished: backend.setAudioStartFromText(text)
                                }

                                PillButton {
                                    text: "-1s"
                                    enabled: !backend.exporting && backend.audioStart > 0
                                    onClicked: backend.nudgeAudioStart(-1)
                                }

                                PillButton {
                                    text: "+1s"
                                    enabled: !backend.exporting
                                    onClicked: backend.nudgeAudioStart(1)
                                }

                                Item { Layout.fillWidth: true }

                                PillButton {
                                    text: root.previewPlaying ? qsTr("Stop") : qsTr("Preview")
                                    active: root.previewPlaying
                                    enabled: !backend.exporting
                                    onClicked: root.togglePreviewRequested()
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Synced video & audio preview (P)")
                                }
                            }
                        }
                    }
                }

                // 1b. Mix Levels, Audio Polish, Silence Jump-Cut & AI Vocal Isolation
                Rectangle {
                    visible: root.activeTab === 1
                    Layout.fillWidth: true
                    implicitHeight: mixPolishCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: mixPolishCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 7

                        Label {
                            text: backend.hasAudio ? qsTr("MIX & AUDIO POLISH") : qsTr("ORIGINAL AUDIO POLISH")
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 0.8
                            color: "#8e8e98"
                        }

                        // Original & New audio volume sliders (visible when audio track is loaded)
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: backend.hasAudio
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Label {
                                    Layout.preferredWidth: 72
                                    text: qsTr("Original")
                                    font.pixelSize: 11
                                    color: (backend.hasVideo && !backend.videoHasAudio) ? "#5e5e6a" : "#b4b4be"
                                }

                                Slider {
                                    Layout.fillWidth: true
                                    implicitHeight: 24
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

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Label {
                                    Layout.preferredWidth: 72
                                    text: qsTr("New audio")
                                    font.pixelSize: 11
                                    color: "#b4b4be"
                                }

                                Slider {
                                    Layout.fillWidth: true
                                    implicitHeight: 24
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

                            Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }
                        }

                        // Quick audio polish toggles
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            CheckBox {
                                text: qsTr("Fade in")
                                checked: backend.fadeIn
                                enabled: !backend.exporting
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                onToggled: backend.fadeIn = checked
                            }

                            CheckBox {
                                text: qsTr("Fade out")
                                checked: backend.fadeOut
                                enabled: !backend.exporting
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                onToggled: backend.fadeOut = checked
                            }

                            CheckBox {
                                text: qsTr("Normalize (-14 LUFS)")
                                checked: backend.normalizeLoudness
                                enabled: !backend.exporting
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                onToggled: backend.normalizeLoudness = checked
                            }

                            CheckBox {
                                text: qsTr("Clean speech")
                                checked: backend.cleanSpeech
                                enabled: !backend.exporting
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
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
                                Material.roundedScale: theme.radius
                                onToggled: backend.autoDuck = checked
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Smoothly lower music whenever speech is detected")
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                        // Silence / Dead-Air Removal (Auto Jump-Cut)
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            CheckBox {
                                Layout.fillWidth: true
                                text: qsTr("Remove silences (Auto Jump-Cut)")
                                checked: backend.removeSilence
                                enabled: !backend.exporting && (!backend.hasVideo || backend.videoHasAudio)
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                onToggled: backend.removeSilence = checked
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Detect & auto jump-cut dead air pauses")
                            }

                            PillButton {
                                text: backend.detectingSilence ? qsTr("Scanning…") : qsTr("Scan")
                                active: backend.detectingSilence
                                enabled: !backend.exporting && !backend.detectingSilence && backend.hasVideo && backend.videoHasAudio
                                onClicked: backend.detectSilence()
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: backend.silenceAnalyzed || backend.detectingSilence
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

                        // AI Music Removal (Keep Speech)
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: backend.hasAudio || backend.isolateVocals
                            spacing: 2

                            Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                CheckBox {
                                    Layout.fillWidth: true
                                    text: qsTr("Keep speech (AI remove music)")
                                    checked: backend.isolateVocals
                                    enabled: !backend.exporting && backend.vocalSeparatorAvailable && (!backend.hasVideo || backend.videoHasAudio)
                                    implicitHeight: 28
                                    font.pixelSize: 12
                                    Material.roundedScale: theme.radius
                                    onToggled: backend.isolateVocals = checked
                                }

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
                                Layout.leftMargin: 30
                                visible: !backend.vocalSeparatorAvailable
                                text: qsTr("Not installed — run: uv tool install demucs")
                                font.pixelSize: 10
                                font.family: "monospace"
                                color: "#82828e"
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }

                // 1c. Transition SFX & Timed SFX Hits
                Rectangle {
                    id: sfxCard
                    property string selectedHitType: "whoosh"
                    function sfxLabel(typeId) {
                        var _ = translator.language
                        var map = {
                            "whoosh": qsTr("Whoosh"), "bass_drop": qsTr("Bass Drop"),
                            "flash_pop": qsTr("Flash Pop"), "shutter": qsTr("Shutter"),
                            "riser": qsTr("Riser"), "custom": qsTr("Custom")
                        }
                        return map[typeId] || typeId
                    }
                    visible: root.activeTab === 1
                    Layout.fillWidth: true
                    implicitHeight: sfxCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: (backend.transitionSfx !== "none" || backend.sfxHits.length > 0)
                        ? Qt.rgba(251 / 255, 146 / 255, 60 / 255, 0.50)
                        : "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: sfxCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("TRANSITION & TIMED SFX")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }
                            Item { Layout.fillWidth: true }
                            Button {
                                text: qsTr("Clear")
                                flat: true
                                visible: backend.transitionSfx !== "none" || backend.sfxHits.length > 0
                                implicitHeight: 24
                                leftPadding: 6; rightPadding: 6; topPadding: 0; bottomPadding: 0
                                font.pixelSize: 11
                                enabled: !backend.exporting
                                onClicked: {
                                    backend.clearTransitionSfx()
                                    backend.clearSfxHits()
                                }
                            }
                        }

                        Label { text: qsTr("Sound on every cut"); font.pixelSize: 11; color: "#b4b4be" }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5
                            Repeater {
                                model: {
                                    var _ = translator.language
                                    return [
                                        { id: "none", label: qsTr("None") },
                                        { id: "whoosh", label: qsTr("Whoosh") },
                                        { id: "bass_drop", label: qsTr("Bass Drop") },
                                        { id: "flash_pop", label: qsTr("Flash Pop") },
                                        { id: "shutter", label: qsTr("Shutter") },
                                        { id: "riser", label: qsTr("Riser") }
                                    ]
                                }
                                delegate: PillButton {
                                    text: modelData.label
                                    active: backend.transitionSfx === modelData.id
                                    enabled: !backend.exporting
                                    onClicked: backend.transitionSfx = modelData.id
                                }
                            }
                            PillButton {
                                text: backend.transitionSfx === "custom" && backend.transitionSfxName !== ""
                                    ? backend.transitionSfxName
                                    : qsTr("Custom File…")
                                active: backend.transitionSfx === "custom"
                                enabled: !backend.exporting
                                onClicked: backend.pickTransitionSfx()
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 74; text: qsTr("SFX volume"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: 0.0; to: 1.0; stepSize: 0.05
                                value: backend.sfxVolume; enabled: !backend.exporting
                                onMoved: backend.sfxVolume = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: Math.round(backend.sfxVolume * 100) + "%"
                                color: (backend.transitionSfx !== "none" || backend.sfxHits.length > 0) ? theme.accent : "#8e8e98"
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                        Label { text: qsTr("Timed SFX hits (at playhead)"); font.pixelSize: 11; color: "#b4b4be" }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            ComboBox {
                                id: hitTypeCombo
                                Layout.preferredWidth: 120
                                implicitHeight: 28
                                font.pixelSize: 11
                                enabled: !backend.exporting
                                Material.roundedScale: theme.radius
                                textRole: "label"
                                valueRole: "id"
                                model: {
                                    var _ = translator.language
                                    return [
                                        { id: "whoosh", label: qsTr("Whoosh") },
                                        { id: "bass_drop", label: qsTr("Bass Drop") },
                                        { id: "flash_pop", label: qsTr("Flash Pop") },
                                        { id: "shutter", label: qsTr("Shutter") },
                                        { id: "riser", label: qsTr("Riser") }
                                    ]
                                }
                                onActivated: function(idx) {
                                    if (idx >= 0 && idx < model.length)
                                        sfxCard.selectedHitType = model[idx].id
                                }
                            }

                            PillButton {
                                Layout.fillWidth: true
                                text: qsTr("+ Hit at %1").arg(backend.formatTime(root.currentPlayheadSec))
                                active: false
                                enabled: !backend.exporting && backend.hasVideo
                                onClicked: backend.addSfxHit(sfxCard.selectedHitType, root.currentPlayheadSec, backend.sfxVolume)
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: backend.sfxHits.length > 0
                            spacing: 4

                            Repeater {
                                model: backend.sfxHits
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: 28
                                    radius: Math.min(4, theme.radius)
                                    color: "#17171f"
                                    border.color: "#2c2c38"
                                    border.width: 1

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 4
                                        spacing: 6

                                        Label {
                                            text: "#" + (index + 1)
                                            font.pixelSize: 10
                                            font.family: "monospace"
                                            font.weight: Font.Bold
                                            color: "#fb923c"
                                        }
                                        Label {
                                            text: modelData.type === "custom" && modelData.customName !== ""
                                                ? modelData.customName
                                                : sfxCard.sfxLabel(modelData.type)
                                            font.pixelSize: 11
                                            color: "#e6e6ee"
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: "@ " + backend.formatTime(modelData.timestamp)
                                            font.pixelSize: 10
                                            font.family: "monospace"
                                            color: "#9a9aa6"
                                        }
                                        Button {
                                            text: "×"
                                            flat: true
                                            implicitWidth: 22; implicitHeight: 22
                                            leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                            font.pixelSize: 13
                                            enabled: !backend.exporting
                                            onClicked: backend.removeSfxHit(modelData.id)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // 1d. Audio & Voice Effects + Pitch & EQ
                Rectangle {
                    visible: root.activeTab === 1
                    Layout.fillWidth: true
                    implicitHeight: audioFxCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: audioFxCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("AUDIO & VOICE EFFECTS")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }
                            Item { Layout.fillWidth: true }
                            Button {
                                text: qsTr("Reset")
                                flat: true
                                visible: backend.audioEffect !== "none" || backend.audioPitch !== 0 ||
                                         Math.abs(backend.audioBass) > 0.1 || Math.abs(backend.audioTreble) > 0.1
                                implicitHeight: 24
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 0
                                bottomPadding: 0
                                font.pixelSize: 11
                                enabled: !backend.exporting
                                onClicked: backend.resetAudioEffects()
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5

                            Repeater {
                                model: {
                                    var _ = translator.language
                                    return [
                                        { id: "none", label: qsTr("None") },
                                        { id: "reverb", label: qsTr("Studio Reverb") },
                                        { id: "hall", label: qsTr("Concert Hall") },
                                        { id: "slowed_reverb", label: qsTr("Slowed + Reverb") },
                                        { id: "lofi", label: qsTr("Lo-Fi Radio") },
                                        { id: "telephone", label: qsTr("Telephone") },
                                        { id: "bass_boost", label: qsTr("Bass Boost") },
                                        { id: "wide", label: qsTr("Stereo Wide") },
                                        { id: "underwater", label: qsTr("Underwater") },
                                        { id: "robot", label: qsTr("Synth Flanger") }
                                    ]
                                }
                                delegate: PillButton {
                                    text: modelData.label
                                    active: backend.audioEffect === modelData.id
                                    enabled: !backend.exporting
                                    onClicked: backend.audioEffect = modelData.id
                                }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 74; text: qsTr("Pitch shift"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: -6; to: 6; stepSize: 1
                                value: backend.audioPitch; enabled: !backend.exporting
                                onMoved: backend.audioPitch = Math.round(value)
                            }
                            Label {
                                Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: (backend.audioPitch > 0 ? "+" : "") + backend.audioPitch + " st"
                                color: backend.audioPitch !== 0 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 74; text: qsTr("Bass EQ"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: -10; to: 10; stepSize: 1
                                value: backend.audioBass; enabled: !backend.exporting
                                onMoved: backend.audioBass = value
                            }
                            Label {
                                Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: (backend.audioBass > 0 ? "+" : "") + Math.round(backend.audioBass) + " dB"
                                color: Math.abs(backend.audioBass) > 0.1 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 74; text: qsTr("Treble EQ"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: -10; to: 10; stepSize: 1
                                value: backend.audioTreble; enabled: !backend.exporting
                                onMoved: backend.audioTreble = value
                            }
                            Label {
                                Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: (backend.audioTreble > 0 ? "+" : "") + Math.round(backend.audioTreble) + " dB"
                                color: Math.abs(backend.audioTreble) > 0.1 ? theme.accent : "#8e8e98"
                            }
                        }
                    }
                }

                // ================================================================
                // TAB 2: COLOR LOOKS, 6 SLIDERS, LUT, VIGNETTE & FADES
                // ================================================================
                Rectangle {
                    visible: root.activeTab === 2
                    Layout.fillWidth: true
                    implicitHeight: lookCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: lookCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        Label {
                            text: qsTr("CINEMATIC COLOR LOOKS")
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 0.8
                            color: "#8e8e98"
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5

                            Repeater {
                                model: {
                                    var _ = translator.language
                                    return [
                                        { id: "none", label: qsTr("None") },
                                        { id: "warm", label: qsTr("Warm") },
                                        { id: "moody", label: qsTr("Moody") },
                                        { id: "vivid", label: qsTr("Vivid") },
                                        { id: "crisp", label: qsTr("Crisp") },
                                        { id: "bw", label: qsTr("B&W") },
                                        { id: "teal_orange", label: qsTr("Teal & Orange") },
                                        { id: "vintage", label: qsTr("Vintage") },
                                        { id: "cyberpunk", label: qsTr("Cyberpunk") },
                                        { id: "noir", label: qsTr("Noir") },
                                        { id: "sepia", label: qsTr("Sepia") },
                                        { id: "pastel", label: qsTr("Pastel") },
                                        { id: "golden", label: qsTr("Golden Hour") }
                                    ]
                                }
                                delegate: PillButton {
                                    text: modelData.label
                                    active: backend.colorPreset === modelData.id
                                    enabled: !backend.exporting
                                    onClicked: backend.colorPreset = modelData.id
                                }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("Fine-tune color")
                                font.pixelSize: 11
                                color: "#b4b4be"
                            }
                            Item { Layout.fillWidth: true }
                            Button {
                                text: qsTr("Reset")
                                flat: true
                                visible: Math.abs(backend.colorBrightness) > 0.005 ||
                                         Math.abs(backend.colorContrast) > 0.005 ||
                                         Math.abs(backend.colorSaturation) > 0.005 ||
                                         Math.abs(backend.colorWarmth) > 0.005 ||
                                         Math.abs(backend.colorGamma) > 0.005 ||
                                         Math.abs(backend.sharpenAmount) > 0.01 ||
                                         backend.lutPath !== ""
                                implicitHeight: 24
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 0
                                bottomPadding: 0
                                font.pixelSize: 11
                                enabled: !backend.exporting
                                onClicked: backend.resetColorAdjustments()
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 78; text: qsTr("Brightness"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: -0.5; to: 0.5; stepSize: 0.02
                                value: backend.colorBrightness; enabled: !backend.exporting
                                onMoved: backend.colorBrightness = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: { var v = Math.round(backend.colorBrightness * 100); return (v > 0 ? "+" : "") + v }
                                color: Math.abs(backend.colorBrightness) > 0.005 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 78; text: qsTr("Contrast"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: -0.5; to: 0.5; stepSize: 0.02
                                value: backend.colorContrast; enabled: !backend.exporting
                                onMoved: backend.colorContrast = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: { var v = Math.round(backend.colorContrast * 100); return (v > 0 ? "+" : "") + v }
                                color: Math.abs(backend.colorContrast) > 0.005 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 78; text: qsTr("Saturation"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: -1.0; to: 1.0; stepSize: 0.04
                                value: backend.colorSaturation; enabled: !backend.exporting
                                onMoved: backend.colorSaturation = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: { var v = Math.round(backend.colorSaturation * 100); return (v > 0 ? "+" : "") + v }
                                color: Math.abs(backend.colorSaturation) > 0.005 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 78; text: qsTr("Warmth"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: -1.0; to: 1.0; stepSize: 0.04
                                value: backend.colorWarmth; enabled: !backend.exporting
                                onMoved: backend.colorWarmth = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: { var v = Math.round(backend.colorWarmth * 100); return (v > 0 ? "+" : "") + v }
                                color: Math.abs(backend.colorWarmth) > 0.005 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 78; text: qsTr("Exposure"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: -0.5; to: 0.5; stepSize: 0.02
                                value: backend.colorGamma; enabled: !backend.exporting
                                onMoved: backend.colorGamma = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: { var v = Math.round(backend.colorGamma * 100); return (v > 0 ? "+" : "") + v }
                                color: Math.abs(backend.colorGamma) > 0.005 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 78; text: qsTr("Sharpness"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: -1.0; to: 1.0; stepSize: 0.05
                                value: backend.sharpenAmount; enabled: !backend.exporting
                                onMoved: backend.sharpenAmount = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: { var v = Math.round(backend.sharpenAmount * 100); return (v > 0 ? "+" : "") + v }
                                color: Math.abs(backend.sharpenAmount) > 0.01 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            PillButton {
                                text: backend.lutPath === "" ? qsTr("Load .cube LUT…") : qsTr("Change LUT…")
                                active: backend.lutPath !== ""
                                enabled: !backend.exporting
                                onClicked: backend.pickLut()
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: backend.lutPath !== ""
                                text: backend.lutName
                                font.pixelSize: 11
                                color: "#d6d6de"
                                elide: Text.ElideMiddle
                            }

                            Button {
                                text: "×"
                                flat: true
                                visible: backend.lutPath !== ""
                                implicitWidth: 26
                                implicitHeight: 26
                                enabled: !backend.exporting
                                onClicked: backend.clearLut()
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 8

                            CheckBox {
                                text: qsTr("Vignette")
                                checked: backend.vignette
                                enabled: !backend.exporting
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                onToggled: backend.vignette = checked
                            }

                            CheckBox {
                                text: qsTr("Video fade in")
                                checked: backend.videoFadeIn
                                enabled: !backend.exporting
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                onToggled: backend.videoFadeIn = checked
                            }

                            CheckBox {
                                text: qsTr("Video fade out")
                                checked: backend.videoFadeOut
                                enabled: !backend.exporting
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                onToggled: backend.videoFadeOut = checked
                            }
                        }
                    }
                }

                // ================================================================
                // TAB 3: VISUAL FX, TARGETED LAYERS, OVERLAYS & FRAMES
                // ================================================================
                // 3a. Targeted Per-Pixel & Per-Second Effect Layers
                Rectangle {
                    visible: root.activeTab === 3
                    Layout.fillWidth: true
                    implicitHeight: layerCardCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: backend.effectLayers.length > 0 ? Qt.rgba(56 / 255, 189 / 255, 248 / 255, 0.45) : "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: layerCardCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("TARGETED FX (PIXEL & SECOND)")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }
                            Item { Layout.fillWidth: true }
                            Button {
                                text: qsTr("Clear")
                                flat: true
                                visible: backend.effectLayers.length > 0
                                implicitHeight: 24
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 0
                                bottomPadding: 0
                                font.pixelSize: 11
                                enabled: !backend.exporting
                                onClicked: backend.clearEffectLayers()
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Stack effects on any exact pixel box or second range.")
                            font.pixelSize: 11
                            color: "#8e8e98"
                            wrapMode: Text.WordWrap
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Button {
                                id: drawPxBtn
                                Layout.fillWidth: true
                                text: qsTr("Draw Pixel Area (F)")
                                enabled: !backend.exporting && backend.hasVideo
                                implicitHeight: 30
                                onClicked: root.drawFxRegionRequested()
                                contentItem: Label {
                                    text: drawPxBtn.text
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    color: drawPxBtn.enabled ? "#0b1117" : "#5e5e6a"
                                }
                                background: Rectangle {
                                    radius: Math.min(4, theme.radius)
                                    color: !drawPxBtn.enabled ? "#17171d" : (drawPxBtn.hovered ? "#7dd3fc" : "#38bdf8")
                                }
                            }

                            PillButton {
                                Layout.fillWidth: true
                                implicitHeight: 30
                                text: qsTr("+ At %1").arg(backend.formatTime(root.currentPlayheadSec))
                                enabled: !backend.exporting && backend.hasVideo
                                onClicked: {
                                    var s = Math.max(0.0, root.currentPlayheadSec)
                                    var dur = Math.max(0.2, backend.videoDuration)
                                    var e = Math.min(dur, s + Math.min(2.0, dur))
                                    if (e <= s + 0.1) { s = Math.max(0.0, dur - 1.0); e = dur }
                                    var id = backend.addEffectLayer("blur", 0.7, false, 0, 0, 0, 0, true, s, e)
                                    if (id !== "")
                                        root.selectFxLayerRequested(id)
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: backend.effectLayers.length > 0
                            spacing: 5

                            Repeater {
                                model: backend.effectLayers
                                delegate: Rectangle {
                                    id: layerRow
                                    Layout.fillWidth: true
                                    implicitHeight: 34
                                    radius: Math.min(4, theme.radius)
                                    color: modelData.id === root.selectedFxLayerId ? "#172531" : (layerRowHover.containsMouse ? "#1b1b24" : "#15151c")
                                    border.color: modelData.id === root.selectedFxLayerId ? "#38bdf8" : "#282834"
                                    border.width: 1

                                    MouseArea {
                                        id: layerRowHover
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.selectFxLayerRequested(modelData.id)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 9
                                        anchors.rightMargin: 4
                                        spacing: 6

                                        Label {
                                            text: "#" + (index + 1)
                                            font.pixelSize: 10
                                            font.weight: Font.Bold
                                            font.family: "monospace"
                                            color: "#38bdf8"
                                        }

                                        Label {
                                            text: root.fxLayerLabel(modelData.effect)
                                            font.pixelSize: 11
                                            font.weight: Font.Medium
                                            color: "#f4f4f6"
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            font.pixelSize: 10
                                            font.family: "monospace"
                                            color: "#9a9aa6"
                                            elide: Text.ElideRight
                                            text: {
                                                var where = modelData.hasRegion
                                                    ? (modelData.w + "×" + modelData.h + " @(" + modelData.x + "," + modelData.y + ")")
                                                    : qsTr("Full")
                                                var when = modelData.hasTimeRange
                                                    ? (backend.formatTime(modelData.start) + "–" + backend.formatTime(modelData.end))
                                                    : qsTr("All")
                                                return where + " · " + when
                                            }
                                        }

                                        Button {
                                            text: "×"
                                            flat: true
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            leftPadding: 0
                                            rightPadding: 0
                                            topPadding: 0
                                            bottomPadding: 0
                                            font.pixelSize: 13
                                            enabled: !backend.exporting
                                            onClicked: backend.removeEffectLayer(modelData.id)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // 3b. Full-Clip Visual Effects, Stackable Polish & Frames
                Rectangle {
                    visible: root.activeTab === 3
                    Layout.fillWidth: true
                    implicitHeight: fxCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: fxCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("VISUAL EFFECTS & STYLIZE")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }
                            Item { Layout.fillWidth: true }
                            Button {
                                text: qsTr("Reset")
                                flat: true
                                visible: backend.videoEffect !== "none" || backend.filmGrain > 0.01 ||
                                         backend.chromaShift > 0.01 || backend.bloomAmount > 0.01 ||
                                         backend.blurAmount > 0.01 || backend.cinemaBars || backend.frameStyle !== "none"
                                implicitHeight: 24
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 0
                                bottomPadding: 0
                                font.pixelSize: 11
                                enabled: !backend.exporting
                                onClicked: backend.resetVisualEffects()
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5

                            Repeater {
                                model: {
                                    var _ = translator.language
                                    return [
                                        { id: "none", label: qsTr("None") },
                                        { id: "vhs", label: qsTr("VHS Retro") },
                                        { id: "glitch", label: qsTr("RGB Glitch") },
                                        { id: "dreamy", label: qsTr("Dreamy Glow") },
                                        { id: "pixel", label: qsTr("Pixel Art") },
                                        { id: "sketch", label: qsTr("Sketch") },
                                        { id: "trails", label: qsTr("Light Trails") },
                                        { id: "mirror", label: qsTr("Mirror Split") },
                                        { id: "negative", label: qsTr("Invert") }
                                    ]
                                }
                                delegate: PillButton {
                                    text: modelData.label
                                    active: backend.videoEffect === modelData.id
                                    enabled: !backend.exporting
                                    onClicked: backend.videoEffect = modelData.id
                                }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                        Label {
                            text: qsTr("STACKABLE POLISH")
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 0.8
                            color: "#8e8e98"
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 82; text: qsTr("Film grain"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: 0.0; to: 1.0; stepSize: 0.05
                                value: backend.filmGrain; enabled: !backend.exporting
                                onMoved: backend.filmGrain = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: Math.round(backend.filmGrain * 100) + "%"
                                color: backend.filmGrain > 0.01 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 82; text: qsTr("RGB shift"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: 0.0; to: 1.0; stepSize: 0.05
                                value: backend.chromaShift; enabled: !backend.exporting
                                onMoved: backend.chromaShift = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: Math.round(backend.chromaShift * 100) + "%"
                                color: backend.chromaShift > 0.01 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 82; text: qsTr("Soft bloom"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: 0.0; to: 1.0; stepSize: 0.05
                                value: backend.bloomAmount; enabled: !backend.exporting
                                onMoved: backend.bloomAmount = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: Math.round(backend.bloomAmount * 100) + "%"
                                color: backend.bloomAmount > 0.01 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 82; text: qsTr("Focus blur"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: 0.0; to: 1.0; stepSize: 0.05
                                value: backend.blurAmount; enabled: !backend.exporting
                                onMoved: backend.blurAmount = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: Math.round(backend.blurAmount * 100) + "%"
                                color: backend.blurAmount > 0.01 ? theme.accent : "#8e8e98"
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                        CheckBox {
                            Layout.fillWidth: true
                            text: qsTr("Cinema 2.35:1 letterbox bars")
                            checked: backend.cinemaBars
                            enabled: !backend.exporting
                            implicitHeight: 28
                            font.pixelSize: 12
                            Material.roundedScale: theme.radius
                            onToggled: backend.cinemaBars = checked
                        }

                        Label {
                            text: qsTr("Border frame")
                            font.pixelSize: 11
                            color: "#b4b4be"
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5

                            Repeater {
                                model: {
                                    var _ = translator.language
                                    return [
                                        { id: "none", label: qsTr("None") },
                                        { id: "thin", label: qsTr("Thin White") },
                                        { id: "polaroid", label: qsTr("Polaroid") },
                                        { id: "film", label: qsTr("Film Strip") }
                                    ]
                                }
                                delegate: PillButton {
                                    text: modelData.label
                                    active: backend.frameStyle === modelData.id
                                    enabled: !backend.exporting
                                    onClicked: backend.frameStyle = modelData.id
                                }
                            }
                        }
                    }
                }

                // ================================================================
                // TAB 4: MONTAGE TRANSITIONS, MOTION, ZOOM, SPEED & ASPECT
                // ================================================================
                // 4a. Photo Montage, Transitions & Beat-Sync
                Rectangle {
                    visible: root.activeTab === 4
                    Layout.fillWidth: true
                    implicitHeight: montageCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: (backend.clipTransition !== "cut" || backend.photoMotion !== "none")
                        ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.45)
                        : "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: montageCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Label {
                                text: qsTr("MONTAGE TRANSITIONS & PHOTO MOTION")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Rectangle {
                                visible: backend.estimatedBpm > 0
                                radius: Math.min(4, theme.radius)
                                color: "#1d2430"
                                implicitWidth: bpmLbl.implicitWidth + 10
                                implicitHeight: 20
                                Label {
                                    id: bpmLbl
                                    anchors.centerIn: parent
                                    text: qsTr("%1 BPM").arg(backend.estimatedBpm)
                                    font.pixelSize: 10
                                    font.family: "monospace"
                                    color: theme.accent
                                }
                            }
                        }

                        // Sync to Beat + musical beat grouping (Every beat / 2 beats / 4 beats)
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 5

                            PillButton {
                                text: backend.detectingBeats ? qsTr("Syncing…") : qsTr("Sync to Beat")
                                active: backend.beatTimestamps.length > 0
                                enabled: !backend.exporting && !backend.detectingBeats && backend.hasAudio && backend.clipCount > 1 && backend.hasPhotos
                                onClicked: backend.syncClipsToBeats()
                            }

                            Item { Layout.fillWidth: true }

                            Label {
                                text: qsTr("Cut every")
                                font.pixelSize: 10
                                color: "#8e8e98"
                            }

                            Repeater {
                                model: [
                                    { count: 1, label: "1×" },
                                    { count: 2, label: "2×" },
                                    { count: 4, label: "4×" }
                                ]
                                delegate: PillButton {
                                    text: modelData.label
                                    active: backend.beatsPerCut === modelData.count
                                    implicitHeight: 24
                                    leftPadding: 7
                                    rightPadding: 7
                                    enabled: !backend.exporting
                                    onClicked: backend.beatsPerCut = modelData.count
                                    ToolTip.visible: hovered
                                    ToolTip.text: modelData.count === 1
                                        ? qsTr("Cut on every detected beat")
                                        : qsTr("Cut every %1 beats").arg(modelData.count)
                                }
                            }
                        }

                        Label { text: qsTr("Clip transition"); font.pixelSize: 11; color: "#b4b4be" }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5
                            Repeater {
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
                                delegate: PillButton {
                                    text: modelData.label
                                    active: backend.clipTransition === modelData.id
                                    enabled: !backend.exporting
                                    onClicked: backend.clipTransition = modelData.id
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: backend.clipTransition !== "cut"
                            spacing: 8
                            Label { Layout.preferredWidth: 82; text: qsTr("Transition len"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: 0.15; to: 0.60; stepSize: 0.05
                                value: backend.transitionDuration; enabled: !backend.exporting
                                onMoved: backend.transitionDuration = value
                            }
                            Label {
                                Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: { var _ = translator.language; return backend.transitionDuration.toLocaleString(Qt.locale(), 'f', 2) + "s" }
                                color: theme.accent
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                        Label { text: qsTr("Still photo motion"); font.pixelSize: 11; color: "#b4b4be" }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5
                            Repeater {
                                model: {
                                    var _ = translator.language
                                    return [
                                        { id: "none", label: qsTr("Static") },
                                        { id: "ken_burns", label: qsTr("Ken Burns") },
                                        { id: "zoom_punch", label: qsTr("Zoom Punch") },
                                        { id: "alternating_pan", label: qsTr("Alt Pan") }
                                    ]
                                }
                                delegate: PillButton {
                                    text: modelData.label
                                    active: backend.photoMotion === modelData.id
                                    enabled: !backend.exporting
                                    onClicked: backend.photoMotion = modelData.id
                                }
                            }
                        }

                        Label { text: qsTr("Photo tempo presets"); font.pixelSize: 11; color: "#b4b4be" }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5
                            Repeater {
                                model: {
                                    var _ = translator.language
                                    return [
                                        { sec: 0.3, label: qsTr("0.3s Fast") },
                                        { sec: 0.5, label: qsTr("0.5s Beat") },
                                        { sec: 1.0, label: qsTr("1.0s Snap") },
                                        { sec: 1.5, label: qsTr("1.5s Chill") },
                                        { sec: 2.5, label: qsTr("2.5s Story") }
                                    ]
                                }
                                delegate: PillButton {
                                    text: modelData.label
                                    active: Math.abs(backend.defaultPhotoDuration - modelData.sec) < 0.04
                                    enabled: !backend.exporting
                                    onClicked: backend.applyUniformPhotoDuration(modelData.sec)
                                }
                            }
                        }
                    }
                }

                // 4b. Zoom & Camera Motion
                Rectangle {
                    visible: root.activeTab === 4
                    Layout.fillWidth: true
                    implicitHeight: camCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: camCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("ZOOM & CAMERA MOTION")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }
                            Item { Layout.fillWidth: true }
                            Label {
                                text: {
                                    var _ = translator.language
                                    return backend.zoomLevel.toLocaleString(Qt.locale(), 'f', 2) + "×"
                                }
                                font.pixelSize: 11
                                font.family: "monospace"
                                color: backend.zoomLevel > 1.01 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 74; text: qsTr("Punch zoom"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 24; from: 1.0; to: 2.0; stepSize: 0.05
                                value: backend.zoomLevel; enabled: !backend.exporting
                                onMoved: backend.zoomLevel = value
                            }
                            Button {
                                text: qsTr("Reset")
                                flat: true
                                visible: backend.zoomLevel > 1.01
                                implicitHeight: 24
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 0
                                bottomPadding: 0
                                font.pixelSize: 11
                                enabled: !backend.exporting
                                onClicked: backend.zoomLevel = 1.0
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5

                            Repeater {
                                model: {
                                    var _ = translator.language
                                    return [
                                        { id: "none", label: qsTr("Static") },
                                        { id: "zoom_in", label: qsTr("Zoom In") },
                                        { id: "zoom_out", label: qsTr("Zoom Out") },
                                        { id: "pan_left", label: qsTr("Pan Left") },
                                        { id: "pan_right", label: qsTr("Pan Right") },
                                        { id: "shake", label: qsTr("Handheld Shake") },
                                        { id: "pulse", label: qsTr("Beat Pulse") }
                                    ]
                                }
                                delegate: PillButton {
                                    text: modelData.label
                                    active: backend.cameraMotion === modelData.id
                                    enabled: !backend.exporting
                                    onClicked: backend.cameraMotion = modelData.id
                                }
                            }
                        }
                    }
                }

                // 4c. Speed & Smooth Slow-Mo + Beat-Drop Ramp
                Rectangle {
                    visible: root.activeTab === 4
                    Layout.fillWidth: true
                    implicitHeight: speedCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: speedCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("SPEED & SLOW MOTION")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }
                            Item { Layout.fillWidth: true }
                            Label {
                                text: {
                                    var _ = translator.language
                                    return backend.playbackSpeed.toLocaleString(Qt.locale(), 'f', 2) + "×"
                                }
                                font.pixelSize: 11
                                font.family: "monospace"
                                color: Math.abs(backend.playbackSpeed - 1.0) > 0.005 ? theme.accent : "#8e8e98"
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5

                            Repeater {
                                model: [0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 2.0]
                                delegate: PillButton {
                                    text: modelData === 1.0 ? "1×" : (modelData + "×")
                                    active: Math.abs(backend.playbackSpeed - modelData) < 0.01
                                    enabled: !backend.exporting
                                    onClicked: backend.playbackSpeed = modelData
                                }
                            }
                        }

                        Slider {
                            Layout.fillWidth: true
                            implicitHeight: 24
                            from: 0.25
                            to: 2.0
                            stepSize: 0.05
                            value: backend.playbackSpeed
                            enabled: !backend.exporting
                            onMoved: backend.playbackSpeed = value
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: backend.playbackSpeed < 0.99 || backend.speedRampEnabled
                            spacing: 5

                            Label { text: qsTr("Smooth slow-mo"); font.pixelSize: 11; color: "#b4b4be" }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 5
                                PillButton { text: qsTr("Off"); active: backend.smoothSlowMo === "off"; enabled: !backend.exporting; onClicked: backend.smoothSlowMo = "off" }
                                PillButton { text: qsTr("Blend (60fps)"); active: backend.smoothSlowMo === "blend"; enabled: !backend.exporting; onClicked: backend.smoothSlowMo = "blend" }
                                PillButton { text: qsTr("Optical Flow"); active: backend.smoothSlowMo === "optical"; enabled: !backend.exporting; onClicked: backend.smoothSlowMo = "optical" }
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: backend.smoothSlowMo === "optical"
                                text: qsTr("Optical Flow interpolates motion frames at 60fps (CPU-intensive).")
                                font.pixelSize: 11
                                color: "#eab308"
                                wrapMode: Text.WordWrap
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                        CheckBox {
                            Layout.fillWidth: true
                            text: qsTr("Beat-drop speed ramp (1-segment slow-mo)")
                            checked: backend.speedRampEnabled
                            enabled: !backend.exporting
                            implicitHeight: 28
                            font.pixelSize: 12
                            Material.roundedScale: theme.radius
                            onToggled: backend.speedRampEnabled = checked
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: backend.speedRampEnabled
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Label { text: qsTr("Slow segment"); font.pixelSize: 11; color: "#b4b4be" }
                                Item { Layout.fillWidth: true }
                                Label {
                                    text: {
                                        var _ = translator.language
                                        return qsTr("%1 – %2").arg(backend.formatTime(backend.rampStart)).arg(backend.formatTime(backend.rampEnd))
                                    }
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    color: theme.accent
                                }
                            }

                            RangeSlider {
                                Layout.fillWidth: true
                                implicitHeight: 24
                                from: 0
                                to: Math.max(0.5, backend.trimmedDuration)
                                first.value: backend.rampStart
                                second.value: backend.rampEnd
                                enabled: !backend.exporting && backend.trimmedDuration > 0.3
                                first.onMoved: backend.setRampRange(first.value, second.value)
                                second.onMoved: backend.setRampRange(first.value, second.value)
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Label { text: qsTr("Ramp speed"); font.pixelSize: 11; color: "#b4b4be" }
                                Item { Layout.fillWidth: true }
                                Repeater {
                                    model: [0.25, 0.5, 0.75]
                                    delegate: PillButton {
                                        text: modelData + "×"
                                        active: Math.abs(backend.rampSpeed - modelData) < 0.01
                                        enabled: !backend.exporting
                                        onClicked: backend.rampSpeed = modelData
                                    }
                                }
                            }
                        }
                    }
                }

                // 4d. Aspect Ratio, Orientation, Reverse, Freeze & Stabilize
                Rectangle {
                    visible: root.activeTab === 4
                    Layout.fillWidth: true
                    implicitHeight: frameCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: frameCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        Label {
                            text: qsTr("ASPECT RATIO & ORIENTATION")
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 0.8
                            color: "#8e8e98"
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5

                            Repeater {
                                model: {
                                    var _ = translator.language
                                    return [
                                        { id: "original", label: qsTr("Original") },
                                        { id: "9:16", label: "9:16" },
                                        { id: "4:5", label: "4:5" },
                                        { id: "1:1", label: "1:1" },
                                        { id: "16:9", label: "16:9" }
                                    ]
                                }
                                delegate: PillButton {
                                    text: modelData.label
                                    active: backend.aspectRatio === modelData.id
                                    enabled: !backend.exporting
                                    onClicked: backend.aspectRatio = modelData.id
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: backend.aspectRatio !== "original"
                            spacing: 6

                            Flow {
                                Layout.fillWidth: true
                                spacing: 5
                                PillButton { text: qsTr("Crop & Fill"); active: backend.reframeMode === "crop"; enabled: !backend.exporting; onClicked: backend.reframeMode = "crop" }
                                PillButton { text: qsTr("Blur Background"); active: backend.reframeMode === "blur"; enabled: !backend.exporting; onClicked: backend.reframeMode = "blur" }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                visible: backend.reframeMode === "crop"
                                spacing: 6
                                Label { text: qsTr("Focal offset"); font.pixelSize: 11; color: "#b4b4be" }
                                Slider {
                                    Layout.fillWidth: true; implicitHeight: 24; from: -1.0; to: 1.0; stepSize: 0.05
                                    value: backend.reframeOffset; enabled: !backend.exporting
                                    onMoved: backend.reframeOffset = value
                                }
                                Button {
                                    text: qsTr("Center"); flat: true; visible: Math.abs(backend.reframeOffset) > 0.01
                                    implicitHeight: 24; leftPadding: 6; rightPadding: 6; topPadding: 0; bottomPadding: 0
                                    font.pixelSize: 11; enabled: !backend.exporting
                                    onClicked: backend.reframeOffset = 0.0
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            PillButton { text: qsTr("Flip H"); active: backend.flipHorizontal; enabled: !backend.exporting; onClicked: backend.flipHorizontal = !backend.flipHorizontal }
                            PillButton {
                                text: backend.rotateDegrees === 0 ? qsTr("Rotate 90°") : qsTr("Rotate (%1°)").arg(backend.rotateDegrees)
                                active: backend.rotateDegrees !== 0; enabled: !backend.exporting; onClicked: backend.rotateClockwise()
                            }
                            Item { Layout.fillWidth: true }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                        Label {
                            text: qsTr("TIME, FREEZE & STABILIZE")
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 0.8
                            color: "#8e8e98"
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5
                            PillButton { text: qsTr("Normal"); active: backend.playbackMode === "normal"; enabled: !backend.exporting; onClicked: backend.playbackMode = "normal" }
                            PillButton { text: qsTr("Reverse"); active: backend.playbackMode === "reverse"; enabled: !backend.exporting; onClicked: backend.playbackMode = "reverse" }
                            PillButton { text: qsTr("Boomerang"); active: backend.playbackMode === "boomerang"; enabled: !backend.exporting; onClicked: backend.playbackMode = "boomerang" }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            visible: backend.playbackMode !== "normal" && backend.trimmedDuration > 12.0
                            implicitHeight: ramWarnLbl.implicitHeight + 12
                            radius: Math.min(4, theme.radius)
                            color: "#2b2112"
                            border.color: "#926015"
                            border.width: 1
                            Label {
                                id: ramWarnLbl
                                anchors.fill: parent
                                anchors.margins: 6
                                text: qsTr("Reversing clips over 12s buffers many frames in RAM. Trim shorter for faster export.")
                                font.pixelSize: 11
                                color: "#fcd34d"
                                wrapMode: Text.WordWrap
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 80; text: qsTr("Freeze start"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider { Layout.fillWidth: true; implicitHeight: 24; from: 0.0; to: 3.0; stepSize: 0.25; value: backend.freezeStartSec; enabled: !backend.exporting; onMoved: backend.freezeStartSec = value }
                            Label {
                                Layout.preferredWidth: 36; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: { var _ = translator.language; return backend.freezeStartSec.toLocaleString(Qt.locale(), 'f', 1) + "s" }
                                color: backend.freezeStartSec > 0.01 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label { Layout.preferredWidth: 80; text: qsTr("Freeze end"); font.pixelSize: 11; color: "#b4b4be" }
                            Slider { Layout.fillWidth: true; implicitHeight: 24; from: 0.0; to: 3.0; stepSize: 0.25; value: backend.freezeEndSec; enabled: !backend.exporting; onMoved: backend.freezeEndSec = value }
                            Label {
                                Layout.preferredWidth: 36; horizontalAlignment: Text.AlignRight; font.pixelSize: 11; font.family: "monospace"
                                text: { var _ = translator.language; return backend.freezeEndSec.toLocaleString(Qt.locale(), 'f', 1) + "s" }
                                color: backend.freezeEndSec > 0.01 ? theme.accent : "#8e8e98"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            CheckBox {
                                Layout.fillWidth: true
                                text: qsTr("Stabilize video (2-pass)")
                                checked: backend.stabilizeVideo
                                enabled: !backend.exporting && backend.vidstabAvailable
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                onToggled: backend.stabilizeVideo = checked
                            }
                            Rectangle {
                                radius: Math.min(4, theme.radius)
                                color: backend.vidstabAvailable ? "#1b2820" : "#271b1d"
                                implicitWidth: stabBadge.implicitWidth + 10
                                implicitHeight: 20
                                Label {
                                    id: stabBadge
                                    anchors.centerIn: parent
                                    text: backend.vidstabAvailable ? "vidstab" : qsTr("Unavailable")
                                    font.pixelSize: 10
                                    font.family: "monospace"
                                    color: backend.vidstabAvailable ? "#86efac" : "#f28b82"
                                }
                            }
                        }
                    }
                }

                // ================================================================
                // TAB 5: TEXT STYLES, AUTO-CAPTIONS & ENCODER
                // ================================================================
                Rectangle {
                    visible: root.activeTab === 5
                    Layout.fillWidth: true
                    implicitHeight: textCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: textCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 8

                        Label {
                            text: qsTr("TEXT & SUBTITLES")
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 0.8
                            color: "#8e8e98"
                        }

                        TextField {
                            Layout.fillWidth: true
                            placeholderText: qsTr("Hook or caption text…")
                            text: backend.overlayText
                            enabled: !backend.exporting
                            Material.roundedScale: theme.radius
                            onTextChanged: backend.overlayText = text
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: backend.overlayText.trim() !== ""
                            spacing: 6

                            Label { text: qsTr("Text style"); font.pixelSize: 11; color: "#b4b4be" }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 5
                                Repeater {
                                    model: {
                                        var _ = translator.language
                                        return [
                                            { id: "pill", label: qsTr("Dark Pill") },
                                            { id: "bold", label: qsTr("Bold Outline") },
                                            { id: "neon", label: qsTr("Neon Accent") },
                                            { id: "minimal", label: qsTr("Minimal") },
                                            { id: "cinema", label: qsTr("Cinema") }
                                        ]
                                    }
                                    delegate: PillButton {
                                        text: modelData.label
                                        active: backend.overlayStyle === modelData.id
                                        enabled: !backend.exporting
                                        onClicked: backend.overlayStyle = modelData.id
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Label { text: qsTr("Size"); font.pixelSize: 11; color: "#b4b4be" }
                                Item { Layout.fillWidth: true }
                                PillButton { text: qsTr("Small"); active: backend.overlaySize === "small"; enabled: !backend.exporting; onClicked: backend.overlaySize = "small" }
                                PillButton { text: qsTr("Medium"); active: backend.overlaySize === "medium"; enabled: !backend.exporting; onClicked: backend.overlaySize = "medium" }
                                PillButton { text: qsTr("Large"); active: backend.overlaySize === "large"; enabled: !backend.exporting; onClicked: backend.overlaySize = "large" }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Label { text: qsTr("Position"); font.pixelSize: 11; color: "#b4b4be" }
                                Item { Layout.fillWidth: true }
                                PillButton { text: qsTr("Top"); active: backend.overlayPosition === "top"; enabled: !backend.exporting; onClicked: backend.overlayPosition = "top" }
                                PillButton { text: qsTr("Center"); active: backend.overlayPosition === "center"; enabled: !backend.exporting; onClicked: backend.overlayPosition = "center" }
                                PillButton { text: qsTr("Bottom"); active: backend.overlayPosition === "bottom"; enabled: !backend.exporting; onClicked: backend.overlayPosition = "bottom" }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#20202a" }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            PillButton {
                                text: backend.subtitlePath === "" ? qsTr("Burn .srt / .ass…") : qsTr("Change Subtitles…")
                                active: backend.subtitlePath !== ""
                                enabled: !backend.exporting && !backend.transcribing
                                onClicked: backend.pickSubtitle()
                            }

                            PillButton {
                                text: backend.transcribing ? qsTr("Cancel Captions") : qsTr("Auto-Captions")
                                active: backend.transcribing
                                enabled: !backend.exporting && backend.hasVideo && backend.videoHasAudio &&
                                         (backend.whisperAvailable || backend.transcribing)
                                onClicked: {
                                    if (backend.transcribing)
                                        backend.cancelAutoCaptions()
                                    else
                                        backend.generateAutoCaptions()
                                }
                                ToolTip.visible: hovered
                                ToolTip.text: backend.whisperAvailable
                                    ? qsTr("Transcribe speech locally using %1").arg(backend.whisperTool)
                                    : qsTr("Requires whisper-cli, whisper, or faster-whisper")
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: backend.subtitlePath !== ""
                            spacing: 6
                            Label { Layout.fillWidth: true; text: backend.subtitleName; font.pixelSize: 11; color: "#d6d6de"; elide: Text.ElideMiddle }
                            Button { text: "×"; flat: true; implicitWidth: 26; implicitHeight: 26; enabled: !backend.exporting; onClicked: backend.clearSubtitle() }
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: !backend.whisperAvailable
                            text: qsTr("Auto-captions: install with uv tool install openai-whisper")
                            font.pixelSize: 10
                            font.family: "monospace"
                            color: "#7f7f8c"
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                Rectangle {
                    visible: root.activeTab === 5
                    Layout.fillWidth: true
                    implicitHeight: hwCol.implicitHeight + 22
                    radius: theme.radius
                    color: "#101014"
                    border.color: "#25252e"
                    border.width: 1

                    ColumnLayout {
                        id: hwCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 6

                        Label {
                            text: qsTr("EXPORT ENCODER")
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.letterSpacing: 0.8
                            color: "#8e8e98"
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            CheckBox {
                                Layout.fillWidth: true
                                text: qsTr("Hardware encode")
                                checked: backend.useHardwareEncode
                                enabled: !backend.exporting && backend.hwEncoderAvailable
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                onToggled: backend.useHardwareEncode = checked
                            }

                            Rectangle {
                                radius: Math.min(4, theme.radius)
                                color: backend.hwEncoderAvailable ? "#1b2820" : "#22222b"
                                implicitWidth: hwLbl.implicitWidth + 10
                                implicitHeight: 20
                                Label {
                                    id: hwLbl
                                    anchors.centerIn: parent
                                    text: backend.hwEncoderAvailable ? backend.hwEncoderName : "libx264"
                                    font.pixelSize: 10
                                    font.family: "monospace"
                                    color: backend.hwEncoderAvailable ? "#86efac" : "#9a9aa6"
                                }
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: backend.hwEncoderAvailable
                                ? qsTr("Speeds up re-encodes with GPU; falls back to libx264 automatically if needed.")
                                : qsTr("No usable GPU H.264 encoder detected — using libx264.")
                            font.pixelSize: 11
                            color: "#7f7f8c"
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }
    }

    // Floating audio drag-over overlay pill
    Rectangle {
        visible: audioDrop.containsDrag
        anchors.centerIn: parent
        z: 40
        radius: Math.min(8, theme.radius + 2)
        color: "#ee141418"
        border.color: theme.accent
        border.width: 2
        implicitWidth: dropHintLbl.implicitWidth + 28
        implicitHeight: 42
        Label {
            id: dropHintLbl
            anchors.centerIn: parent
            text: qsTr("Drop audio track to swap / mix")
            font.pixelSize: 13
            font.weight: Font.DemiBold
            color: theme.accent
        }
    }
}
