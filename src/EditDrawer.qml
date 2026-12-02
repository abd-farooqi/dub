import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: root

    property bool drawerOpen: false
    property int activeTab: 0 // 0=Recipes, 1=Color, 2=FX, 3=Motion, 4=Audio, 5=Text
    property real currentPlayheadSec: 0.0
    property string selectedFxLayerId: ""

    signal closeRequested()
    signal drawFxRegionRequested()
    signal selectFxLayerRequested(string layerId)

    visible: drawerOpen
    anchors.fill: parent
    z: 40

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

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
    readonly property bool hasAudioEdits: backend.removeSilence ||
                                          backend.cleanSpeech ||
                                          backend.autoDuck ||
                                          backend.audioEffect !== "none" ||
                                          backend.audioPitch !== 0 ||
                                          Math.abs(backend.audioBass) > 0.1 ||
                                          Math.abs(backend.audioTreble) > 0.1 ||
                                          backend.transitionSfx !== "none" ||
                                          backend.sfxHits.length > 0
    readonly property bool hasTextEdits: backend.overlayText.trim() !== "" ||
                                         backend.subtitlePath !== "" ||
                                         (backend.useHardwareEncode && backend.hwEncoderAvailable)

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

    // Dimmed click-outside backdrop
    Rectangle {
        anchors.fill: parent
        color: "#a808080c"

        MouseArea {
            anchors.fill: parent
            onClicked: root.closeRequested()
        }
    }

    // Slide-over panel anchored to the trailing edge
    Rectangle {
        id: panel
        width: Math.min(parent.width - 48, 468)
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        color: "#141418"
        border.color: "#2b2b35"
        border.width: 1

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 10

            // Drawer header
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: qsTr("Video Edits & Effects")
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    color: "#f4f4f6"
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
                    onClicked: backend.resetVideoEdits()
                }

                Button {
                    text: "×"
                    flat: true
                    implicitWidth: 34
                    onClicked: root.closeRequested()
                }
            }

            // 6-tab category navigation bar with active-edit indicator dots
            RowLayout {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: {
                        var _ = translator.language
                        return [
                            { id: 0, label: qsTr("Recipes"), dot: false },
                            { id: 1, label: qsTr("Color"), dot: root.hasColorEdits },
                            { id: 2, label: qsTr("FX"), dot: root.hasFxEdits },
                            { id: 3, label: qsTr("Motion"), dot: root.hasMotionEdits },
                            { id: 4, label: qsTr("Audio"), dot: root.hasAudioEdits },
                            { id: 5, label: qsTr("Text"), dot: root.hasTextEdits }
                        ]
                    }
                    delegate: Button {
                        id: tabBtn
                        Layout.fillWidth: true
                        implicitHeight: 30
                        leftPadding: 4
                        rightPadding: 4
                        topPadding: 0
                        bottomPadding: 0
                        onClicked: {
                            root.activeTab = modelData.id
                            scrollArea.contentY = 0
                        }
                        contentItem: Row {
                            anchors.centerIn: parent
                            spacing: 4
                            Label {
                                text: modelData.label
                                font.pixelSize: 11
                                font.weight: root.activeTab === modelData.id ? Font.DemiBold : Font.Normal
                                anchors.verticalCenter: parent.verticalCenter
                                color: root.activeTab === modelData.id ? theme.accentForeground : "#d0d0d8"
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
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: root.activeTab === modelData.id ? theme.accent
                                 : (tabBtn.hovered ? "#24242f" : "#1a1a22")
                            border.color: root.activeTab === modelData.id ? theme.accent : "#2a2a36"
                            border.width: 1
                        }
                    }
                }
            }

            Flickable {
                id: scrollArea
                objectName: "editDrawerScroll"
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
                    width: scrollArea.width - 10
                    spacing: 10

                    // ================================================================
                    // TAB 0: 1-CLICK EDIT RECIPES
                    // ================================================================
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
                                    text: qsTr("EDIT RECIPES")
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.letterSpacing: 0.8
                                    color: "#8e8e98"
                                }

                                Item { Layout.fillWidth: true }

                                PillButton {
                                    text: recipesCard.savingNew ? qsTr("Cancel") : qsTr("+ Save Recipe")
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
                                                        Layout.maximumWidth: 250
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
                    // TAB 1: COLOR LOOKS, 6 SLIDERS, LUT, VIGNETTE & FADES
                    // ================================================================
                    Rectangle {
                        visible: root.activeTab === 1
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
                                    enabled: !backend.exporting
                                    onClicked: backend.resetColorAdjustments()
                                }
                            }

                            // Brightness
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

                            // Contrast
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

                            // Saturation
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

                            // Warmth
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

                            // Exposure / Gamma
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

                            // Sharpen / Soft Focus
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

                            // Optional .cube 3D LUT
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
                    // TAB 2: VISUAL FX, TARGETED LAYERS, OVERLAYS & FRAMES
                    // ================================================================
                    // 2a. Targeted Per-Pixel & Per-Second Effect Layers
                    Rectangle {
                        visible: root.activeTab === 2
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

                    // 2b. Full-Clip Visual Effects, Stackable Polish & Frames
                    Rectangle {
                        visible: root.activeTab === 2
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

                            // Film Grain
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

                            // Chromatic Aberration / RGB Shift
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

                            // Soft Bloom / Glow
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

                            // Focus Blur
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
                    // TAB 3: MONTAGE TRANSITIONS, MOTION, ZOOM, SPEED & ASPECT
                    // ================================================================
                    // 3.0. Photo Montage, Transitions & Beat-Sync
                    Rectangle {
                        visible: root.activeTab === 3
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
                                Label {
                                    text: qsTr("MONTAGE TRANSITIONS & PHOTO MOTION")
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.letterSpacing: 0.8
                                    color: "#8e8e98"
                                }
                                Item { Layout.fillWidth: true }
                                PillButton {
                                    text: backend.detectingBeats ? qsTr("Syncing…") : qsTr("Sync to Beat")
                                    active: backend.beatTimestamps.length > 0
                                    enabled: !backend.exporting && !backend.detectingBeats && backend.hasAudio && backend.clipCount > 1 && backend.hasPhotos
                                    onClicked: backend.syncClipsToBeats()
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

                    // 3a. Zoom & Camera Motion
                    Rectangle {
                        visible: root.activeTab === 3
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

                    // 3b. Speed & Smooth Slow-Mo + Beat-Drop Ramp
                    Rectangle {
                        visible: root.activeTab === 3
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

                                RowLayout {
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

                    // 3c. Aspect Ratio, Orientation, Reverse, Freeze & Stabilize
                    Rectangle {
                        visible: root.activeTab === 3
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

                                RowLayout {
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
                                        implicitHeight: 24; leftPadding: 6; rightPadding: 6; enabled: !backend.exporting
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

                            RowLayout {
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
                    // TAB 4: SOUND EFFECTS (SFX), AUDIO FX, VOICE POLISH & SILENCE
                    // ================================================================
                    // 4.0. Transition SFX & Timed SFX Hits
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
                        visible: root.activeTab === 4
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

                    // 4a. Audio & Voice Effects
                    Rectangle {
                        visible: root.activeTab === 4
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

                            // Pitch Shift (-6..+6 semitones)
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

                            // Bass EQ (-10..+10 dB)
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

                            // Treble EQ (-10..+10 dB)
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

                    Rectangle {
                        visible: root.activeTab === 4
                        Layout.fillWidth: true
                        implicitHeight: speechCol.implicitHeight + 22
                        radius: theme.radius
                        color: "#101014"
                        border.color: "#25252e"
                        border.width: 1

                        ColumnLayout {
                            id: speechCol
                            anchors.fill: parent
                            anchors.margins: 11
                            spacing: 8

                            Label {
                                text: qsTr("SILENCE & VOICE POLISH")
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
                                    text: qsTr("Remove silences (Auto Jump-Cut)")
                                    checked: backend.removeSilence
                                    enabled: !backend.exporting && (!backend.hasVideo || backend.videoHasAudio)
                                    implicitHeight: 28
                                    font.pixelSize: 12
                                    Material.roundedScale: theme.radius
                                    onToggled: backend.removeSilence = checked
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

                            CheckBox {
                                Layout.fillWidth: true
                                text: qsTr("Clean speech (Voice cleanup)")
                                checked: backend.cleanSpeech
                                enabled: !backend.exporting
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                onToggled: backend.cleanSpeech = checked
                            }

                            CheckBox {
                                Layout.fillWidth: true
                                text: qsTr("Auto-duck music")
                                checked: backend.autoDuck
                                enabled: !backend.exporting && (!backend.hasVideo || backend.videoHasAudio)
                                implicitHeight: 28
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                onToggled: backend.autoDuck = checked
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

                            // Style, Size, Position (visible whenever text is non-empty)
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
    }
}
