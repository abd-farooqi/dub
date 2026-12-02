import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root

    // 0=Edit, 1=Look, 2=Audio, 3=More
    property int activeTab: 0
    property real currentPlayheadSec: 0.0
    property string selectedFxLayerId: ""
    property real audioPreviewPosSec: -1.0
    property bool previewPlaying: false
    property bool maskMode: false
    property bool fxRegionMode: false
    property bool safeZonesVisible: false
    readonly property bool audioDropActive: audioDrop.containsDrag

    signal drawFxRegionRequested()
    signal toggleMaskRequested()
    signal toggleSafeZonesRequested()
    signal saveFrameRequested()
    signal selectFxLayerRequested(string layerId)
    signal openLibraryRequested()
    signal openUrlAudioRequested()
    signal openBookmarkRequested()
    signal togglePreviewRequested()

    function selectTab(idx) {
        var clamped = Math.max(0, Math.min(3, idx))
        if (root.activeTab !== clamped)
            root.activeTab = clamped
        scrollArea.contentY = 0
    }

    function cycleTab(delta) {
        var step = delta === undefined ? 1 : delta
        selectTab((root.activeTab + step + 4) % 4)
    }

    radius: theme.radius
    color: "#141418"
    border.width: audioDrop.containsDrag ? 2 : 1
    border.color: audioDrop.containsDrag ? theme.accent : "#262630"
    clip: true

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    readonly property bool multiClipMode: backend.hasPhotos || backend.clipCount > 1
    readonly property bool hasEditActive: backend.hookEnabled ||
                                          backend.aspectRatio !== "original" ||
                                          backend.overlayText.trim() !== "" ||
                                          backend.hookImagePath !== "" ||
                                          backend.emblemPath !== "" ||
                                          (backend.clipCount >= 2 && backend.clipTransition !== "cut") ||
                                          (backend.hasPhotos && backend.photoMotion !== "none")
    readonly property bool hasLookActive: backend.colorPreset !== "none" ||
                                          backend.vignette || backend.enhanceVideo ||
                                          backend.cinemaBars || backend.videoEffect !== "none" ||
                                          backend.effectLayers.length > 0 ||
                                          Math.abs(backend.colorBrightness) > 0.005 ||
                                          Math.abs(backend.colorContrast) > 0.005 ||
                                          Math.abs(backend.colorSaturation) > 0.005 ||
                                          Math.abs(backend.colorWarmth) > 0.005 ||
                                          Math.abs(backend.sharpenAmount) > 0.01 ||
                                          backend.lutPath !== "" ||
                                          backend.filmGrain > 0.01 || backend.bloomAmount > 0.01
    readonly property bool hasAudioActive: backend.hasAudio ||
                                           backend.fadeIn || backend.fadeOut ||
                                           backend.normalizeLoudness || backend.cleanSpeech ||
                                           backend.autoDuck || backend.removeSilence ||
                                           backend.audioEffect !== "none" ||
                                           backend.audioPitch !== 0 ||
                                           (backend.clipCount >= 2 && backend.transitionSfx !== "none") ||
                                           backend.sfxHits.length > 0
    readonly property bool hasMoreActive: Math.abs(backend.playbackSpeed - 1.0) > 0.005 ||
                                          backend.speedRampEnabled ||
                                          backend.zoomLevel > 1.01 ||
                                          backend.cameraMotion !== "none" ||
                                          backend.flipHorizontal || backend.rotateDegrees !== 0 ||
                                          backend.playbackMode !== "normal" ||
                                          backend.freezeStartSec > 0.01 || backend.freezeEndSec > 0.01 ||
                                          backend.stabilizeVideo || backend.subtitlePath !== "" ||
                                          backend.masks.length > 0

    // Reusable clean compact button
    component PillButton: Button {
        id: pill
        property bool active: false
        implicitHeight: 27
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
            color: !pill.enabled ? "#5a5a66" : (pill.active ? theme.accentForeground : "#d6d6e0")
        }
        background: Rectangle {
            radius: Math.min(4, theme.radius)
            color: !pill.enabled ? "#17171d"
                 : pill.active ? theme.accent
                 : (pill.hovered ? "#252531" : "#1c1c24")
            border.color: pill.active ? theme.accent : "#2e2e3a"
            border.width: 1
        }
    }

    // Reusable calm section card
    component SectionCard: Rectangle {
        default property alias bodyData: bodyCol.data
        property string title: ""
        property bool accentBorder: false
        Layout.fillWidth: true
        implicitHeight: bodyCol.implicitHeight + 22
        radius: theme.radius
        color: "#101014"
        border.color: accentBorder ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.42) : "#23232c"
        border.width: 1

        ColumnLayout {
            id: bodyCol
            anchors.fill: parent
            anchors.margins: 11
            spacing: 8

            Label {
                visible: title !== ""
                text: title
                font.pixelSize: 10
                font.weight: Font.Bold
                font.letterSpacing: 0.9
                color: "#888896"
            }
        }
    }

    // Drop any audio file onto the inspector to load music immediately
    DropArea {
        id: audioDrop
        anchors.fill: parent
        z: 30
        onDropped: function(drop) {
            if (drop.hasUrls && drop.urls.length > 0) {
                backend.setAudioPath(drop.urls[0].toString())
                root.selectTab(2)
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        // Clean 4-tab bar + Reset button
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 34
                radius: Math.min(6, theme.radius)
                color: "#0e0e12"
                border.color: "#24242e"
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 3
                    spacing: 3

                    Repeater {
                        model: {
                            var _ = translator.language
                            return [
                                { id: 0, label: qsTr("Edit"), dot: root.hasEditActive },
                                { id: 1, label: qsTr("Look"), dot: root.hasLookActive },
                                { id: 2, label: qsTr("Audio"), dot: root.hasAudioActive },
                                { id: 3, label: qsTr("More"), dot: root.hasMoreActive }
                            ]
                        }
                        delegate: Button {
                            id: tabBtn
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            leftPadding: 4; rightPadding: 4; topPadding: 0; bottomPadding: 0
                            onClicked: root.selectTab(modelData.id)
                            contentItem: Item {
                                implicitWidth: tabRow.implicitWidth
                                implicitHeight: tabRow.implicitHeight
                                Row {
                                    id: tabRow
                                    anchors.centerIn: parent
                                    spacing: 4
                                    Label {
                                        text: modelData.label
                                        font.pixelSize: 12
                                        font.weight: root.activeTab === modelData.id ? Font.DemiBold : Font.Normal
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: root.activeTab === modelData.id ? theme.accentForeground : "#c8c8d4"
                                    }
                                    Rectangle {
                                        visible: modelData.dot
                                        width: 5; height: 5; radius: 2.5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: root.activeTab === modelData.id ? theme.accentForeground : theme.accent
                                    }
                                }
                            }
                            background: Rectangle {
                                radius: Math.min(4, theme.radius)
                                color: root.activeTab === modelData.id ? theme.accent
                                     : (tabBtn.hovered ? "#1f1f29" : "transparent")
                            }
                        }
                    }
                }
            }

            Button {
                text: qsTr("Reset")
                flat: true
                visible: backend.activeEditCount > 0
                enabled: !backend.exporting
                implicitHeight: 30
                leftPadding: 6; rightPadding: 6; topPadding: 0; bottomPadding: 0
                font.pixelSize: 11
                onClicked: backend.resetVideoEdits()
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Reset all video & audio edits")
            }
        }

        // Scrollable Inspector Body
        Flickable {
            id: scrollArea
            objectName: "inspectorScroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: sectionsCol.implicitHeight + 10
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: sectionsCol
                width: scrollArea.width - 8
                spacing: 10

                // ============================================================
                // TAB 0: EDIT (Hook & Beat Drop, Framing, Title & PNG Overlays)
                // ============================================================

                // 0a. Hook + Beat-Drop Rhythm (for photo montages & multi-clip edits)
                SectionCard {
                    visible: root.activeTab === 0 && root.multiClipMode
                    accentBorder: backend.hookEnabled

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Label {
                            text: qsTr("HOOK & BEAT DROP")
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            font.letterSpacing: 0.9
                            color: "#888896"
                        }

                        Item { Layout.fillWidth: true }

                        Switch {
                            id: hookSwitch
                            checked: backend.hookEnabled
                            enabled: !backend.exporting
                            implicitHeight: 24
                            scale: 0.82
                            onToggled: backend.hookEnabled = checked
                        }
                    }

                    // Beat Drop timestamp + Set at Playhead (D)
                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: backend.hookEnabled
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 5

                            Label {
                                text: qsTr("Drop at")
                                font.pixelSize: 11
                                color: "#b4b4c0"
                            }

                            Label {
                                text: {
                                    var _ = translator.language
                                    return backend.beatDropSec.toLocaleString(Qt.locale(), 'f', 2) + "s"
                                }
                                font.pixelSize: 12
                                font.family: "monospace"
                                font.weight: Font.DemiBold
                                color: theme.accent
                            }

                            PillButton {
                                text: "−0.1"
                                enabled: !backend.exporting && backend.beatDropSec > 0.09
                                onClicked: backend.beatDropSec = Math.max(0.08, backend.beatDropSec - 0.1)
                            }
                            PillButton {
                                text: "+0.1"
                                enabled: !backend.exporting && backend.beatDropSec < 29.95
                                onClicked: backend.beatDropSec = Math.min(30.0, backend.beatDropSec + 0.1)
                            }

                            Item { Layout.fillWidth: true }

                            PillButton {
                                visible: backend.detectedDropSec > 0.5 && Math.abs(backend.beatDropSec - backend.detectedDropSec) > 0.08
                                text: qsTr("Auto %1s").arg(backend.detectedDropSec.toFixed(2))
                                enabled: !backend.exporting
                                onClicked: backend.beatDropSec = backend.detectedDropSec
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Snap to auto-detected bass drop")
                            }

                            PillButton {
                                text: qsTr("Set Here (D)")
                                active: true
                                enabled: !backend.exporting && root.currentPlayheadSec >= 0.5
                                onClicked: backend.setBeatDropAtPlayhead(root.currentPlayheadSec)
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Set Beat Drop to current playhead position (D)")
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: "#1e1e28" }

                    // Drop Pace, Beat Sync & Fill Song
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Label {
                            text: backend.hookEnabled ? qsTr("Drop pace") : qsTr("Photo pace")
                            font.pixelSize: 11
                            color: "#b4b4c0"
                        }

                        Item { Layout.fillWidth: true }

                        PillButton {
                            visible: backend.hasAudio && backend.hasPhotos && backend.clipCount >= 2 &&
                                     backend.effectiveDuration < Math.max(0.5, backend.audioDuration - backend.audioStart) - 0.25
                            text: qsTr("Fill Song")
                            enabled: !backend.exporting
                            onClicked: backend.fillClipsToAudio()
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Loop drop photos to fill the full audio track")
                        }

                        PillButton {
                            text: backend.detectingBeats ? qsTr("Syncing…")
                                : (backend.estimatedBpm > 0 ? qsTr("Sync %1 BPM").arg(backend.estimatedBpm) : qsTr("Sync Beats"))
                            active: backend.beatTimestamps.length > 0
                            enabled: !backend.exporting && !backend.detectingBeats && backend.hasAudio && backend.clipCount >= 2
                            onClicked: backend.syncClipsToBeats()
                        }
                    }

                    // Beat grid multiplier pills (shown once synced to beats)
                    Flow {
                        visible: backend.beatTimestamps.length > 0
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: {
                                var _ = translator.language
                                return [
                                    { mult: 0.2,  label: qsTr("Strobe"), tip: qsTr("Rapid flash cuts (~0.10s)") },
                                    { mult: 0.25, label: "¼×",           tip: qsTr("Quarter-beat cuts") },
                                    { mult: 0.5,  label: "½×",           tip: qsTr("Half-beat cuts") },
                                    { mult: 1.0,  label: "1×",           tip: qsTr("Cut every beat") },
                                    { mult: 2.0,  label: "2×",           tip: qsTr("Cut every 2 beats") },
                                    { mult: 4.0,  label: "4×",           tip: qsTr("Cut every 4 beats") }
                                ]
                            }
                            delegate: PillButton {
                                implicitHeight: 22
                                leftPadding: 7; rightPadding: 7
                                text: modelData.label
                                active: Math.abs(backend.beatMultiplier - modelData.mult) < 0.02
                                enabled: !backend.exporting
                                onClicked: backend.beatMultiplier = modelData.mult
                                ToolTip.visible: hovered
                                ToolTip.text: modelData.tip
                            }
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 5
                        Repeater {
                            model: [
                                { sec: 0.10, label: "0.1s" },
                                { sec: 0.25, label: "0.25s" },
                                { sec: 0.50, label: "0.5s" },
                                { sec: 1.00, label: "1.0s" },
                                { sec: 1.50, label: "1.5s" }
                            ]
                            delegate: PillButton {
                                text: modelData.label
                                active: Math.abs(backend.defaultPhotoDuration - modelData.sec) < 0.03
                                enabled: !backend.exporting
                                onClicked: backend.applyUniformPhotoDuration(modelData.sec)
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: "#1e1e28" }

                    // Cut Transition & Motion
                    Label { text: qsTr("Cut transition"); font.pixelSize: 11; color: "#b4b4c0" }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 5
                        Repeater {
                            model: {
                                var _ = translator.language
                                return [
                                    { id: "cut", label: qsTr("Hard Cut") },
                                    { id: "flash", label: qsTr("Flash") },
                                    { id: "zoom", label: qsTr("Zoom") },
                                    { id: "whip_left", label: qsTr("Whip") },
                                    { id: "crossfade", label: qsTr("Crossfade") },
                                    { id: "fadeblack", label: qsTr("Dip Black") },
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

                    Label { text: qsTr("Photo motion"); font.pixelSize: 11; color: "#b4b4c0" }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 5
                        Repeater {
                            model: {
                                var _ = translator.language
                                return [
                                    { id: "zoom_punch", label: qsTr("Zoom Punch") },
                                    { id: "ken_burns", label: qsTr("Ken Burns") },
                                    { id: "alternating_pan", label: qsTr("Alt Pan") },
                                    { id: "none", label: qsTr("Static") }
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
                }

                // 0b. Framing / Aspect Ratio
                SectionCard {
                    visible: root.activeTab === 0
                    title: qsTr("FRAME & ASPECT")

                    Flow {
                        Layout.fillWidth: true
                        spacing: 5
                        Repeater {
                            model: {
                                var _ = translator.language
                                return [
                                    { id: "original", label: qsTr("Original") },
                                    { id: "3:4", label: "3:4" },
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

                    RowLayout {
                        Layout.fillWidth: true
                        visible: backend.aspectRatio !== "original"
                        spacing: 5
                        PillButton { text: qsTr("Crop & Fill"); active: backend.reframeMode === "crop"; enabled: !backend.exporting; onClicked: backend.reframeMode = "crop" }
                        PillButton { text: qsTr("Blur Background"); active: backend.reframeMode === "blur"; enabled: !backend.exporting; onClicked: backend.reframeMode = "blur" }
                        Item { Layout.fillWidth: true }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: backend.aspectRatio !== "original" && backend.reframeMode === "crop"
                        spacing: 6
                        Label { text: qsTr("Pan crop"); font.pixelSize: 11; color: "#b4b4c0" }
                        Slider {
                            Layout.fillWidth: true; implicitHeight: 22; from: -1.0; to: 1.0; stepSize: 0.05
                            value: backend.reframeOffset; enabled: !backend.exporting
                            onMoved: backend.reframeOffset = value
                        }
                        Button {
                            text: qsTr("Center"); flat: true; visible: Math.abs(backend.reframeOffset) > 0.01
                            implicitHeight: 22; leftPadding: 6; rightPadding: 6; topPadding: 0; bottomPadding: 0
                            font.pixelSize: 11; enabled: !backend.exporting
                            onClicked: backend.reframeOffset = 0.0
                        }
                    }
                }

                // 0c. Title & PNG Overlays (Hook Title + Hook Flag PNG + Center Drop Emblem PNG)
                SectionCard {
                    visible: root.activeTab === 0
                    title: qsTr("TITLE & PNG OVERLAYS")

                    TextField {
                        Layout.fillWidth: true
                        placeholderText: backend.hookEnabled ? qsTr("Hook title (e.g. ECHOES OF TIME)") : qsTr("Title or caption text…")
                        text: backend.overlayText
                        enabled: !backend.exporting
                        Material.roundedScale: theme.radius
                        onTextChanged: backend.overlayText = text
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: backend.overlayText.trim() !== ""
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            visible: backend.hookEnabled
                            spacing: 5
                            Label { text: qsTr("Show"); font.pixelSize: 11; color: "#b4b4c0" }
                            Item { Layout.fillWidth: true }
                            PillButton { text: qsTr("Hook Only"); active: backend.overlayTiming === "hook"; enabled: !backend.exporting; onClicked: backend.overlayTiming = "hook" }
                            PillButton { text: qsTr("Full"); active: backend.overlayTiming === "full"; enabled: !backend.exporting; onClicked: backend.overlayTiming = "full" }
                            PillButton { text: qsTr("Drop Only"); active: backend.overlayTiming === "drop"; enabled: !backend.exporting; onClicked: backend.overlayTiming = "drop" }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5
                            Repeater {
                                model: {
                                    var _ = translator.language
                                    return [
                                        { id: "bold", label: qsTr("Bold Outline") },
                                        { id: "pill", label: qsTr("Dark Pill") },
                                        { id: "minimal", label: qsTr("Minimal") },
                                        { id: "neon", label: qsTr("Neon") },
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
                            spacing: 4
                            PillButton { text: qsTr("Top"); active: backend.overlayPosition === "top"; enabled: !backend.exporting; onClicked: backend.overlayPosition = "top" }
                            PillButton { text: qsTr("Center"); active: backend.overlayPosition === "center"; enabled: !backend.exporting; onClicked: backend.overlayPosition = "center" }
                            PillButton { text: qsTr("Bottom"); active: backend.overlayPosition === "bottom"; enabled: !backend.exporting; onClicked: backend.overlayPosition = "bottom" }
                            Item { Layout.fillWidth: true }
                            PillButton { text: "S"; active: backend.overlaySize === "small"; enabled: !backend.exporting; onClicked: backend.overlaySize = "small" }
                            PillButton { text: "M"; active: backend.overlaySize === "medium"; enabled: !backend.exporting; onClicked: backend.overlaySize = "medium" }
                            PillButton { text: "L"; active: backend.overlaySize === "large"; enabled: !backend.exporting; onClicked: backend.overlaySize = "large" }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: "#1e1e28" }

                    // Hook Flag / Sticker PNG
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 5

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Rectangle {
                                visible: backend.hookImagePath !== ""
                                width: 28; height: 22; radius: 3
                                color: "#1b1b24"; border.color: "#323240"; border.width: 1; clip: true
                                Image { anchors.fill: parent; anchors.margins: 2; source: backend.hookImageUrl; fillMode: Image.PreserveAspectFit }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Label {
                                    text: qsTr("Hook Flag / Sticker PNG")
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                    color: "#e2e2ec"
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: backend.hookImagePath !== "" ? backend.hookImageName : qsTr("Shown below title during Hook")
                                    font.pixelSize: 10
                                    color: "#7e7e8c"
                                    elide: Text.ElideMiddle
                                }
                            }

                            PillButton {
                                text: backend.hookImagePath !== "" ? qsTr("Change") : qsTr("Add PNG")
                                active: backend.hookImagePath !== ""
                                enabled: !backend.exporting
                                onClicked: backend.pickHookImage()
                            }

                            Button {
                                visible: backend.hookImagePath !== ""
                                text: "×"; flat: true; implicitWidth: 24; implicitHeight: 24
                                leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                enabled: !backend.exporting
                                onClicked: backend.clearHookImage()
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: backend.hookImagePath !== ""
                            spacing: 6
                            Label { text: qsTr("Size"); font.pixelSize: 10; color: "#9a9aa8" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 20; from: 0.12; to: 0.60; stepSize: 0.02
                                value: backend.hookImageScale; enabled: !backend.exporting
                                onMoved: backend.hookImageScale = value
                            }
                            Label { text: qsTr("Y"); font.pixelSize: 10; color: "#9a9aa8" }
                            Slider {
                                Layout.fillWidth: true; implicitHeight: 20; from: 0.15; to: 0.88; stepSize: 0.02
                                value: backend.hookImageY; enabled: !backend.exporting
                                onMoved: backend.hookImageY = value
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: "#1e1e28" }

                    // Center Drop Emblem / Watermark PNG
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 5

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Rectangle {
                                visible: backend.emblemPath !== ""
                                width: 28; height: 22; radius: 3
                                color: "#1b1b24"; border.color: "#323240"; border.width: 1; clip: true
                                Image { anchors.fill: parent; anchors.margins: 2; source: backend.emblemUrl; fillMode: Image.PreserveAspectFit }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Label {
                                    text: qsTr("Drop Emblem / Watermark")
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                    color: "#e2e2ec"
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: backend.emblemPath !== "" ? backend.emblemName : qsTr("Centered crest PNG on Drop")
                                    font.pixelSize: 10
                                    color: "#7e7e8c"
                                    elide: Text.ElideMiddle
                                }
                            }

                            PillButton {
                                text: backend.emblemPath !== "" ? qsTr("Change") : qsTr("Add PNG")
                                active: backend.emblemPath !== ""
                                enabled: !backend.exporting
                                onClicked: backend.pickEmblemImage()
                            }

                            Button {
                                visible: backend.emblemPath !== ""
                                text: "×"; flat: true; implicitWidth: 24; implicitHeight: 24
                                leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                enabled: !backend.exporting
                                onClicked: backend.clearEmblemImage()
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: backend.emblemPath !== ""
                            spacing: 5

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Label { text: qsTr("Opacity"); font.pixelSize: 10; color: "#9a9aa8" }
                                Slider {
                                    Layout.fillWidth: true; implicitHeight: 20; from: 0.15; to: 1.0; stepSize: 0.05
                                    value: backend.emblemOpacity; enabled: !backend.exporting
                                    onMoved: backend.emblemOpacity = value
                                }
                                Label { text: qsTr("Size"); font.pixelSize: 10; color: "#9a9aa8" }
                                Slider {
                                    Layout.fillWidth: true; implicitHeight: 20; from: 0.14; to: 0.70; stepSize: 0.02
                                    value: backend.emblemScale; enabled: !backend.exporting
                                    onMoved: backend.emblemScale = value
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                visible: backend.hookEnabled
                                spacing: 5
                                Label { text: qsTr("Show"); font.pixelSize: 10; color: "#9a9aa8" }
                                Item { Layout.fillWidth: true }
                                PillButton { text: qsTr("Drop Only"); active: backend.emblemTiming === "drop"; enabled: !backend.exporting; onClicked: backend.emblemTiming = "drop" }
                                PillButton { text: qsTr("Full"); active: backend.emblemTiming === "full"; enabled: !backend.exporting; onClicked: backend.emblemTiming = "full" }
                            }
                        }
                    }
                }

                // ============================================================
                // TAB 1: LOOK (Visual Color Swatches, Quick Polish, Recipes, Fine-Tune)
                // ============================================================

                // 1a. Visual Color Swatch Grid
                SectionCard {
                    visible: root.activeTab === 1
                    title: qsTr("COLOR LOOK")

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 3
                        columnSpacing: 6
                        rowSpacing: 6

                        Repeater {
                            model: {
                                var _ = translator.language
                                return [
                                    { id: "none", label: qsTr("Original"), c1: "#23232c", c2: "#3c3c48", bar: "#9a9aa8" },
                                    { id: "phonk", label: qsTr("Edit HDR"), c1: "#11131a", c2: "#3b475e", bar: "#f8fafc" },
                                    { id: "moody", label: qsTr("Moody"), c1: "#0f1c2e", c2: "#2c4a6e", bar: "#7aa7d9" },
                                    { id: "crisp", label: qsTr("Crisp"), c1: "#1c222b", c2: "#48596e", bar: "#e2e8f0" },
                                    { id: "warm", label: qsTr("Warm"), c1: "#361e12", c2: "#9a5528", bar: "#fbbf24" },
                                    { id: "vivid", label: qsTr("Vivid"), c1: "#1b2845", c2: "#c23b68", bar: "#f472b6" },
                                    { id: "teal_orange", label: qsTr("Teal & Org"), c1: "#0f3d44", c2: "#b45309", bar: "#f59e0b" },
                                    { id: "noir", label: qsTr("Noir"), c1: "#09090b", c2: "#42424a", bar: "#ffffff" },
                                    { id: "bw", label: qsTr("B&W"), c1: "#1d1d22", c2: "#7a7a85", bar: "#e4e4e7" },
                                    { id: "vintage", label: qsTr("Vintage"), c1: "#33281d", c2: "#8a7052", bar: "#e7d3b0" },
                                    { id: "golden", label: qsTr("Golden"), c1: "#3b230a", c2: "#c97a16", bar: "#fde047" },
                                    { id: "cyberpunk", label: qsTr("Cyberpunk"), c1: "#1e0c3a", c2: "#a21caf", bar: "#38bdf8" }
                                ]
                            }
                            delegate: Rectangle {
                                id: swatch
                                readonly property bool selected: backend.colorPreset === modelData.id
                                Layout.fillWidth: true
                                implicitHeight: 46
                                radius: Math.min(5, theme.radius)
                                border.width: selected ? 2 : 1
                                border.color: selected ? theme.accent : (swatchArea.containsMouse ? "#525264" : "#2c2c38")
                                clip: true

                                Rectangle {
                                    anchors.fill: parent
                                    gradient: Gradient {
                                        orientation: Gradient.Horizontal
                                        GradientStop { position: 0.0; color: modelData.c1 }
                                        GradientStop { position: 1.0; color: modelData.c2 }
                                    }
                                }

                                // Subtle tone accent bar at top
                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    height: 3
                                    color: modelData.bar
                                    opacity: selected ? 1.0 : 0.72
                                }

                                // Bottom readability gradient + label
                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: 22
                                    color: "#aa0a0a0e"
                                    Label {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        font.pixelSize: 10
                                        font.weight: swatch.selected ? Font.Bold : Font.Medium
                                        color: swatch.selected ? theme.accent : "#f0f0f6"
                                    }
                                }

                                MouseArea {
                                    id: swatchArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: !backend.exporting
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.colorPreset = modelData.id
                                }
                            }
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 5
                        PillButton { text: qsTr("Vignette"); active: backend.vignette; enabled: !backend.exporting; onClicked: backend.vignette = !backend.vignette }
                        PillButton { text: qsTr("Enhance 1080p"); active: backend.enhanceVideo; enabled: !backend.exporting; onClicked: backend.enhanceVideo = !backend.enhanceVideo }
                        PillButton { text: qsTr("Cinema Bars"); active: backend.cinemaBars; enabled: !backend.exporting; onClicked: backend.cinemaBars = !backend.cinemaBars }
                        PillButton { text: qsTr("Fade In"); active: backend.videoFadeIn; enabled: !backend.exporting; onClicked: backend.videoFadeIn = !backend.videoFadeIn }
                        PillButton { text: qsTr("Fade Out"); active: backend.videoFadeOut; enabled: !backend.exporting; onClicked: backend.videoFadeOut = !backend.videoFadeOut }
                    }
                }

                // 1b. 1-Click Starter Presets (Recipes)
                SectionCard {
                    id: recipesCard
                    visible: root.activeTab === 1
                    property bool savingNew: false

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Label {
                            text: qsTr("1-CLICK PRESETS")
                            font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 0.9; color: "#888896"
                        }
                        Item { Layout.fillWidth: true }
                        PillButton {
                            implicitHeight: 22; leftPadding: 8; rightPadding: 8
                            text: recipesCard.savingNew ? qsTr("Cancel") : qsTr("+ Save")
                            active: recipesCard.savingNew
                            enabled: !backend.exporting
                            onClicked: {
                                recipesCard.savingNew = !recipesCard.savingNew
                                if (recipesCard.savingNew) { recipeNameInput.text = ""; recipeNameInput.forceActiveFocus() }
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
                            placeholderText: qsTr("Preset name…")
                            enabled: !backend.exporting
                            Material.roundedScale: theme.radius
                            onAccepted: {
                                if (text.trim() !== "") { recipes.saveFromBackend(text, backend); recipesCard.savingNew = false }
                            }
                        }
                        PillButton {
                            text: qsTr("Save"); active: true
                            enabled: !backend.exporting && recipeNameInput.text.trim() !== ""
                            onClicked: { recipes.saveFromBackend(recipeNameInput.text, backend); recipesCard.savingNew = false }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: { var _ = translator.language; return recipes.recipes }
                            delegate: Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: recRow.implicitHeight + 10
                                radius: Math.min(4, theme.radius)
                                color: recArea.containsMouse ? "#1f1f2a" : "#16161d"
                                border.color: recArea.containsMouse ? theme.accent : "#272732"
                                border.width: 1
                                MouseArea {
                                    id: recArea; anchors.fill: parent; hoverEnabled: true
                                    enabled: !backend.exporting; cursorShape: Qt.PointingHandCursor
                                    onClicked: recipes.applyToBackend(modelData.id, backend)
                                }
                                RowLayout {
                                    id: recRow
                                    anchors.fill: parent; anchors.leftMargin: 9; anchors.rightMargin: 5; anchors.topMargin: 5; anchors.bottomMargin: 5
                                    spacing: 6
                                    ColumnLayout {
                                        Layout.fillWidth: true; spacing: 1
                                        Label { Layout.fillWidth: true; text: modelData.name; font.pixelSize: 11; font.weight: Font.Medium; color: "#f2f2f6"; elide: Text.ElideRight }
                                        Label { Layout.fillWidth: true; text: modelData.summary; font.pixelSize: 9; color: "#808090"; elide: Text.ElideRight }
                                    }
                                    Button {
                                        visible: !modelData.builtIn; text: "×"; flat: true
                                        implicitWidth: 22; implicitHeight: 22; leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
                                        enabled: !backend.exporting
                                        onClicked: recipes.deleteRecipe(modelData.id)
                                    }
                                }
                            }
                        }
                    }
                }

                // 1c. Collapsible Fine-Tune Color & Creative FX (hidden until wanted!)
                SectionCard {
                    id: fineColorCard
                    visible: root.activeTab === 1
                    property bool expanded: false

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        MouseArea {
                            Layout.fillWidth: true
                            implicitHeight: 22
                            cursorShape: Qt.PointingHandCursor
                            onClicked: fineColorCard.expanded = !fineColorCard.expanded
                            RowLayout {
                                anchors.fill: parent
                                Label {
                                    text: (fineColorCard.expanded ? "▾ " : "▸ ") + qsTr("FINE-TUNE COLOR & FX")
                                    font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 0.9
                                    color: fineColorCard.expanded ? theme.accent : "#888896"
                                }
                                Item { Layout.fillWidth: true }
                            }
                        }
                        Button {
                            text: qsTr("Reset"); flat: true
                            visible: fineColorCard.expanded
                            implicitHeight: 22; leftPadding: 6; rightPadding: 6; topPadding: 0; bottomPadding: 0
                            font.pixelSize: 10; enabled: !backend.exporting
                            onClicked: { backend.resetColorAdjustments(); backend.resetVisualEffects() }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: fineColorCard.expanded
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 70; text: qsTr("Brightness"); font.pixelSize: 11; color: "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: -0.5; to: 0.5; stepSize: 0.02; value: backend.colorBrightness; enabled: !backend.exporting; onMoved: backend.colorBrightness = value }
                        }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 70; text: qsTr("Contrast"); font.pixelSize: 11; color: "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: -0.5; to: 0.5; stepSize: 0.02; value: backend.colorContrast; enabled: !backend.exporting; onMoved: backend.colorContrast = value }
                        }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 70; text: qsTr("Saturation"); font.pixelSize: 11; color: "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: -1.0; to: 1.0; stepSize: 0.05; value: backend.colorSaturation; enabled: !backend.exporting; onMoved: backend.colorSaturation = value }
                        }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 70; text: qsTr("Warmth"); font.pixelSize: 11; color: "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: -1.0; to: 1.0; stepSize: 0.05; value: backend.colorWarmth; enabled: !backend.exporting; onMoved: backend.colorWarmth = value }
                        }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 70; text: qsTr("Sharpen"); font.pixelSize: 11; color: "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: -1.0; to: 1.0; stepSize: 0.05; value: backend.sharpenAmount; enabled: !backend.exporting; onMoved: backend.sharpenAmount = value }
                        }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 70; text: qsTr("Film grain"); font.pixelSize: 11; color: "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: 0.0; to: 1.0; stepSize: 0.05; value: backend.filmGrain; enabled: !backend.exporting; onMoved: backend.filmGrain = value }
                        }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 70; text: qsTr("Bloom"); font.pixelSize: 11; color: "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: 0.0; to: 1.0; stepSize: 0.05; value: backend.bloomAmount; enabled: !backend.exporting; onMoved: backend.bloomAmount = value }
                        }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 70; text: qsTr("RGB shift"); font.pixelSize: 11; color: "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: 0.0; to: 1.0; stepSize: 0.05; value: backend.chromaShift; enabled: !backend.exporting; onMoved: backend.chromaShift = value }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#1e1e28" }

                        Label { text: qsTr("Video FX"); font.pixelSize: 11; color: "#b4b4c0" }
                        Flow {
                            Layout.fillWidth: true; spacing: 5
                            Repeater {
                                model: [
                                    { id: "none", label: qsTr("None") },
                                    { id: "vhs", label: "VHS" },
                                    { id: "glitch", label: qsTr("Glitch") },
                                    { id: "dreamy", label: qsTr("Dreamy") },
                                    { id: "pixel", label: qsTr("Pixel") },
                                    { id: "sketch", label: qsTr("Sketch") },
                                    { id: "trails", label: qsTr("Trails") },
                                    { id: "negative", label: qsTr("Invert") }
                                ]
                                delegate: PillButton {
                                    text: modelData.label; active: backend.videoEffect === modelData.id
                                    enabled: !backend.exporting; onClicked: backend.videoEffect = modelData.id
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            PillButton {
                                text: backend.lutPath !== "" ? backend.lutName : qsTr("Load .cube LUT…")
                                active: backend.lutPath !== ""; enabled: !backend.exporting
                                onClicked: backend.pickLut()
                            }
                            Button {
                                visible: backend.lutPath !== ""; text: "×"; flat: true
                                implicitWidth: 24; implicitHeight: 24; onClicked: backend.clearLut()
                            }
                            Item { Layout.fillWidth: true }
                        }
                    }
                }

                // ============================================================
                // TAB 2: AUDIO (Music Offset, Full-Song Waveform, Mix & Cut SFX)
                // ============================================================

                SectionCard {
                    visible: root.activeTab === 2
                    accentBorder: backend.hasAudio

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Label {
                            text: qsTr("MUSIC & AUDIO TRACK")
                            font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 0.9; color: "#888896"
                        }
                        Item { Layout.fillWidth: true }
                        Button {
                            visible: backend.hasAudio; text: qsTr("★ Save"); flat: true
                            implicitHeight: 22; leftPadding: 6; rightPadding: 6; topPadding: 0; bottomPadding: 0
                            font.pixelSize: 10; enabled: !backend.exporting
                            onClicked: root.openBookmarkRequested()
                        }
                        Button {
                            visible: backend.hasAudio; text: qsTr("Change"); flat: true
                            implicitHeight: 22; leftPadding: 6; rightPadding: 6; topPadding: 0; bottomPadding: 0
                            font.pixelSize: 10; enabled: !backend.exporting
                            onClicked: backend.pickAudio()
                        }
                    }

                    // Empty audio state
                    Flow {
                        Layout.fillWidth: true
                        visible: !backend.hasAudio
                        spacing: 6
                        PillButton { text: qsTr("Choose Music…"); active: true; enabled: !backend.exporting && !backend.downloading; onClicked: backend.pickAudio() }
                        PillButton { text: qsTr("Library"); enabled: !backend.exporting; onClicked: root.openLibraryRequested() }
                        PillButton { text: qsTr("Paste URL"); enabled: !backend.exporting && !backend.downloading; onClicked: root.openUrlAudioRequested() }
                    }

                    // Loaded audio track + full-song waveform overview
                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: backend.hasAudio
                        spacing: 7

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Label {
                                Layout.fillWidth: true
                                text: backend.audioName
                                font.pixelSize: 12; font.weight: Font.Medium; color: "#f2f2f6"
                                elide: Text.ElideMiddle
                            }
                            Label {
                                text: backend.formatTime(backend.audioStart) + " / " + backend.formatTime(backend.audioDuration)
                                font.pixelSize: 10; font.family: "monospace"; color: theme.accent
                            }
                        }

                        WaveformScrubber {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 54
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
                                Layout.preferredWidth: 74; implicitHeight: 34
                                topPadding: 4; bottomPadding: 4; font.pixelSize: 11; font.family: "monospace"
                                placeholderText: qsTr("Start")
                                text: backend.formatTime(backend.audioStart)
                                enabled: !backend.exporting
                                Material.roundedScale: theme.radius
                                onAccepted: { backend.setAudioStartFromText(text); focus = false }
                                onEditingFinished: backend.setAudioStartFromText(text)
                            }
                            PillButton { text: "-1s"; enabled: !backend.exporting && backend.audioStart > 0; onClicked: backend.nudgeAudioStart(-1) }
                            PillButton { text: "+1s"; enabled: !backend.exporting; onClicked: backend.nudgeAudioStart(1) }
                            Item { Layout.fillWidth: true }
                            PillButton {
                                text: root.previewPlaying ? qsTr("Pause") : qsTr("Play")
                                active: root.previewPlaying
                                enabled: !backend.exporting
                                onClicked: root.togglePreviewRequested()
                            }
                        }
                    }
                }

                // 2b. Mix Levels & Cut SFX
                SectionCard {
                    visible: root.activeTab === 2
                    title: qsTr("MIX & CUT SFX")

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: backend.hasAudio
                        spacing: 5

                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 66; text: qsTr("Original"); font.pixelSize: 11; color: (backend.hasVideo && !backend.videoHasAudio) ? "#5a5a66" : "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: 0.0; to: 1.0; value: backend.originalVolume; enabled: !backend.exporting && (!backend.hasVideo || backend.videoHasAudio); onMoved: backend.originalVolume = value }
                            Label { Layout.preferredWidth: 42; horizontalAlignment: Text.AlignRight; font.pixelSize: 10; font.family: "monospace"; color: backend.originalVolume > 0.001 ? theme.accent : "#787886"; text: backend.originalVolume <= 0.001 ? qsTr("Mute") : Math.round(backend.originalVolume * 100) + "%" }
                        }

                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 66; text: qsTr("Music"); font.pixelSize: 11; color: "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: 0.0; to: 1.5; value: backend.newAudioVolume; enabled: !backend.exporting; onMoved: backend.newAudioVolume = value }
                            Label { Layout.preferredWidth: 42; horizontalAlignment: Text.AlignRight; font.pixelSize: 10; font.family: "monospace"; color: "#d4d4de"; text: Math.round(backend.newAudioVolume * 100) + "%" }
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 5
                        PillButton { text: qsTr("Fade In"); active: backend.fadeIn; enabled: !backend.exporting; onClicked: backend.fadeIn = !backend.fadeIn }
                        PillButton { text: qsTr("Fade Out"); active: backend.fadeOut; enabled: !backend.exporting; onClicked: backend.fadeOut = !backend.fadeOut }
                        PillButton { text: qsTr("Normalize"); active: backend.normalizeLoudness; enabled: !backend.exporting; onClicked: backend.normalizeLoudness = !backend.normalizeLoudness }
                    }

                    Rectangle { visible: root.multiClipMode; Layout.fillWidth: true; height: 1; color: "#1e1e28" }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: root.multiClipMode
                        spacing: 6

                        Label { text: qsTr("Sound on every cut"); font.pixelSize: 11; color: "#b4b4c0" }
                        Flow {
                            Layout.fillWidth: true; spacing: 5
                            Repeater {
                                model: [
                                    { id: "none", label: qsTr("None") },
                                    { id: "bass_drop", label: qsTr("Bass Drop") },
                                    { id: "whoosh", label: qsTr("Whoosh") },
                                    { id: "flash_pop", label: qsTr("Flash Pop") },
                                    { id: "shutter", label: qsTr("Shutter") },
                                    { id: "riser", label: qsTr("Riser") }
                                ]
                                delegate: PillButton {
                                    text: modelData.label; active: backend.transitionSfx === modelData.id
                                    enabled: !backend.exporting; onClicked: backend.transitionSfx = modelData.id
                                }
                            }
                            PillButton {
                                text: backend.transitionSfx === "custom" && backend.transitionSfxName !== "" ? backend.transitionSfxName : qsTr("Custom…")
                                active: backend.transitionSfx === "custom"; enabled: !backend.exporting
                                onClicked: backend.pickTransitionSfx()
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: backend.transitionSfx !== "none"
                            spacing: 6
                            Label { text: qsTr("SFX vol"); font.pixelSize: 10; color: "#9a9aa8" }
                            Slider { Layout.fillWidth: true; implicitHeight: 20; from: 0.0; to: 1.0; stepSize: 0.05; value: backend.sfxVolume; enabled: !backend.exporting; onMoved: backend.sfxVolume = value }
                            Label { text: Math.round(backend.sfxVolume * 100) + "%"; font.pixelSize: 10; font.family: "monospace"; color: theme.accent }
                        }
                    }
                }

                // 2c. Collapsible Voice & Audio FX
                SectionCard {
                    id: advAudioCard
                    visible: root.activeTab === 2
                    property bool expanded: false

                    MouseArea {
                        Layout.fillWidth: true
                        implicitHeight: 22
                        cursorShape: Qt.PointingHandCursor
                        onClicked: advAudioCard.expanded = !advAudioCard.expanded
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: (advAudioCard.expanded ? "▾ " : "▸ ") + qsTr("VOICE, SILENCE & AUDIO FX")
                            font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 0.9
                            color: advAudioCard.expanded ? theme.accent : "#888896"
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: advAudioCard.expanded
                        spacing: 7

                        Flow {
                            Layout.fillWidth: true; spacing: 5
                            PillButton { text: qsTr("Clean Speech"); active: backend.cleanSpeech; enabled: !backend.exporting; onClicked: backend.cleanSpeech = !backend.cleanSpeech }
                            PillButton { text: qsTr("Auto-Duck"); active: backend.autoDuck; enabled: !backend.exporting && (!backend.hasVideo || backend.videoHasAudio); onClicked: backend.autoDuck = !backend.autoDuck }
                            PillButton { text: qsTr("Remove Silence"); active: backend.removeSilence; enabled: !backend.exporting && (!backend.hasVideo || backend.videoHasAudio); onClicked: backend.removeSilence = !backend.removeSilence }
                            PillButton {
                                text: qsTr("Keep Speech (AI)"); active: backend.isolateVocals
                                enabled: !backend.exporting && backend.vocalSeparatorAvailable && (!backend.hasVideo || backend.videoHasAudio)
                                onClicked: backend.isolateVocals = !backend.isolateVocals
                            }
                        }

                        Flow {
                            Layout.fillWidth: true; spacing: 5
                            Repeater {
                                model: [
                                    { id: "none", label: qsTr("No FX") },
                                    { id: "slowed_reverb", label: qsTr("Slowed+Reverb") },
                                    { id: "bass_boost", label: qsTr("Bass Boost") },
                                    { id: "reverb", label: qsTr("Reverb") },
                                    { id: "lofi", label: qsTr("Lo-Fi") },
                                    { id: "wide", label: qsTr("Wide") }
                                ]
                                delegate: PillButton {
                                    text: modelData.label; active: backend.audioEffect === modelData.id
                                    enabled: !backend.exporting; onClicked: backend.audioEffect = modelData.id
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 56; text: qsTr("Pitch"); font.pixelSize: 11; color: "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: -6; to: 6; stepSize: 1; value: backend.audioPitch; enabled: !backend.exporting; onMoved: backend.audioPitch = Math.round(value) }
                            Label { Layout.preferredWidth: 36; horizontalAlignment: Text.AlignRight; font.pixelSize: 10; font.family: "monospace"; color: "#9a9aa8"; text: (backend.audioPitch > 0 ? "+" : "") + backend.audioPitch + "st" }
                        }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 6
                            Label { Layout.preferredWidth: 56; text: qsTr("Bass EQ"); font.pixelSize: 11; color: "#b4b4c0" }
                            Slider { Layout.fillWidth: true; implicitHeight: 22; from: -10; to: 10; stepSize: 1; value: backend.audioBass; enabled: !backend.exporting; onMoved: backend.audioBass = value }
                            Label { Layout.preferredWidth: 36; horizontalAlignment: Text.AlignRight; font.pixelSize: 10; font.family: "monospace"; color: "#9a9aa8"; text: (backend.audioBass > 0 ? "+" : "") + Math.round(backend.audioBass) + "dB" }
                        }
                    }
                }

                // ============================================================
                // TAB 3: MORE (Speed, Camera Motion, Canvas Tools, Subtitles, GPU)
                // ============================================================

                SectionCard {
                    visible: root.activeTab === 3
                    title: qsTr("SPEED & CAMERA")

                    Flow {
                        Layout.fillWidth: true; spacing: 5
                        Repeater {
                            model: [0.5, 0.75, 1.0, 1.25, 1.5, 2.0]
                            delegate: PillButton {
                                text: modelData === 1.0 ? "1×" : (modelData + "×")
                                active: Math.abs(backend.playbackSpeed - modelData) < 0.01
                                enabled: !backend.exporting
                                onClicked: backend.playbackSpeed = modelData
                            }
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        visible: backend.playbackSpeed < 0.99 || backend.speedRampEnabled
                        spacing: 5
                        PillButton { text: qsTr("Smooth Off"); active: backend.smoothSlowMo === "off"; enabled: !backend.exporting; onClicked: backend.smoothSlowMo = "off" }
                        PillButton { text: qsTr("Blend 60fps"); active: backend.smoothSlowMo === "blend"; enabled: !backend.exporting; onClicked: backend.smoothSlowMo = "blend" }
                        PillButton { text: qsTr("Optical Flow"); active: backend.smoothSlowMo === "optical"; enabled: !backend.exporting; onClicked: backend.smoothSlowMo = "optical" }
                    }

                    Label { text: qsTr("Camera motion"); font.pixelSize: 11; color: "#b4b4c0" }
                    Flow {
                        Layout.fillWidth: true; spacing: 5
                        Repeater {
                            model: [
                                { id: "none", label: qsTr("Static") },
                                { id: "pulse", label: qsTr("Beat Pulse") },
                                { id: "shake", label: qsTr("Shake") },
                                { id: "zoom_in", label: qsTr("Zoom In") },
                                { id: "zoom_out", label: qsTr("Zoom Out") }
                            ]
                            delegate: PillButton {
                                text: modelData.label; active: backend.cameraMotion === modelData.id
                                enabled: !backend.exporting; onClicked: backend.cameraMotion = modelData.id
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true; spacing: 6
                        Label { text: qsTr("Zoom"); font.pixelSize: 11; color: "#b4b4c0" }
                        Slider { Layout.fillWidth: true; implicitHeight: 22; from: 1.0; to: 2.0; stepSize: 0.05; value: backend.zoomLevel; enabled: !backend.exporting; onMoved: backend.zoomLevel = value }
                        Label { text: backend.zoomLevel.toFixed(2) + "×"; font.pixelSize: 10; font.family: "monospace"; color: backend.zoomLevel > 1.01 ? theme.accent : "#8e8e98" }
                    }
                }

                SectionCard {
                    visible: root.activeTab === 3
                    title: qsTr("CANVAS TOOLS & ORIENTATION")

                    Flow {
                        Layout.fillWidth: true; spacing: 5
                        PillButton { text: backend.masks.length > 0 ? qsTr("Mask Logo (%1)").arg(backend.masks.length) : qsTr("Mask Logo (M)"); active: root.maskMode; enabled: !backend.exporting; onClicked: root.toggleMaskRequested() }
                        PillButton { text: backend.effectLayers.length > 0 ? qsTr("FX Area (%1)").arg(backend.effectLayers.length) : qsTr("FX Area (F)"); active: root.fxRegionMode; enabled: !backend.exporting; onClicked: root.drawFxRegionRequested() }
                        PillButton { text: qsTr("Safe Zones (G)"); active: root.safeZonesVisible; enabled: !backend.exporting; onClicked: root.toggleSafeZonesRequested() }
                        PillButton { text: qsTr("Save Frame (C)"); enabled: !backend.exporting && backend.hasVideo; onClicked: root.saveFrameRequested() }
                        PillButton { text: qsTr("Flip H"); active: backend.flipHorizontal; enabled: !backend.exporting; onClicked: backend.flipHorizontal = !backend.flipHorizontal }
                        PillButton { text: backend.rotateDegrees === 0 ? qsTr("Rotate 90°") : qsTr("Rotate %1°").arg(backend.rotateDegrees); active: backend.rotateDegrees !== 0; enabled: !backend.exporting; onClicked: backend.rotateClockwise() }
                        PillButton { text: qsTr("Reverse"); active: backend.playbackMode === "reverse"; enabled: !backend.exporting; onClicked: backend.playbackMode = (backend.playbackMode === "reverse" ? "normal" : "reverse") }
                        PillButton { text: qsTr("Boomerang"); active: backend.playbackMode === "boomerang"; enabled: !backend.exporting; onClicked: backend.playbackMode = (backend.playbackMode === "boomerang" ? "normal" : "boomerang") }
                        PillButton { text: qsTr("Stabilize"); active: backend.stabilizeVideo; enabled: !backend.exporting && backend.vidstabAvailable; onClicked: backend.stabilizeVideo = !backend.stabilizeVideo }
                    }
                }

                SectionCard {
                    visible: root.activeTab === 3
                    title: qsTr("SUBTITLES & ENCODER")

                    Flow {
                        Layout.fillWidth: true; spacing: 5
                        PillButton {
                            text: backend.subtitlePath === "" ? qsTr("Burn .srt / .ass…") : backend.subtitleName
                            active: backend.subtitlePath !== ""; enabled: !backend.exporting && !backend.transcribing
                            onClicked: backend.pickSubtitle()
                        }
                        PillButton {
                            text: backend.transcribing ? qsTr("Cancel Captions") : qsTr("Auto-Captions")
                            active: backend.transcribing
                            enabled: !backend.exporting && backend.hasVideo && backend.videoHasAudio && (backend.whisperAvailable || backend.transcribing)
                            onClicked: backend.transcribing ? backend.cancelAutoCaptions() : backend.generateAutoCaptions()
                        }
                        PillButton {
                            text: backend.hwEncoderAvailable ? qsTr("GPU (%1)").arg(backend.hwEncoderName) : qsTr("CPU libx264")
                            active: backend.useHardwareEncode && backend.hwEncoderAvailable
                            enabled: !backend.exporting && backend.hwEncoderAvailable
                            onClicked: backend.useHardwareEncode = !backend.useHardwareEncode
                        }
                    }
                }
            }
        }
    }

    // Floating drag-over overlay
    Rectangle {
        visible: audioDrop.containsDrag
        anchors.centerIn: parent
        z: 40
        radius: Math.min(8, theme.radius + 2)
        color: "#ee141418"
        border.color: theme.accent
        border.width: 2
        implicitWidth: dropHintLbl.implicitWidth + 28
        implicitHeight: 40
        Label {
            id: dropHintLbl
            anchors.centerIn: parent
            text: qsTr("Drop music to add soundtrack")
            font.pixelSize: 13; font.weight: Font.DemiBold; color: theme.accent
        }
    }
}
