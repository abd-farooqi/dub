import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: root

    property bool drawerOpen: false

    signal closeRequested()

    visible: drawerOpen
    anchors.fill: parent
    z: 40

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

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
        width: Math.min(parent.width - 48, 430)
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        color: "#141418"
        border.color: "#2b2b35"
        border.width: 1

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            // Drawer header
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: qsTr("Video Edits")
                    font.pixelSize: 17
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
                    spacing: 12

                    // 0. 1-CLICK EDIT RECIPES (BUILT-IN & CUSTOM PRESETS)
                    Rectangle {
                        id: recipesCard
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

                            // Inline save recipe bar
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

                            // 1-click recipe cards
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 5

                                Repeater {
                                    model: {
                                        var _ = translator.language
                                        return recipes.recipes
                                    }
                                    delegate: Rectangle {
                                        id: recipeRow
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
                                                        Layout.maximumWidth: 220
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

                    // 1. SPEED & SMOOTH SLOW MOTION + SPEED RAMP
                    Rectangle {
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
                                implicitHeight: 26
                                from: 0.25
                                to: 2.0
                                stepSize: 0.05
                                value: backend.playbackSpeed
                                enabled: !backend.exporting
                                onMoved: backend.playbackSpeed = value
                            }

                            // Smooth slow-mo mode (shown when slow-mo or speed ramp is active)
                            ColumnLayout {
                                Layout.fillWidth: true
                                visible: backend.playbackSpeed < 0.99 || backend.speedRampEnabled
                                spacing: 5

                                Label {
                                    text: qsTr("Smooth slow-mo")
                                    font.pixelSize: 11
                                    color: "#b4b4be"
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 5

                                    PillButton {
                                        text: qsTr("Off")
                                        active: backend.smoothSlowMo === "off"
                                        enabled: !backend.exporting
                                        onClicked: backend.smoothSlowMo = "off"
                                    }
                                    PillButton {
                                        text: qsTr("Blend (60fps)")
                                        active: backend.smoothSlowMo === "blend"
                                        enabled: !backend.exporting
                                        onClicked: backend.smoothSlowMo = "blend"
                                    }
                                    PillButton {
                                        text: qsTr("Optical Flow")
                                        active: backend.smoothSlowMo === "optical"
                                        enabled: !backend.exporting
                                        onClicked: backend.smoothSlowMo = "optical"
                                    }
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

                            Rectangle {
                                Layout.fillWidth: true
                                height: 1
                                color: "#20202a"
                            }

                            // Beat-Drop Speed Ramp (1-segment slow-mo)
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
                                    Label {
                                        text: qsTr("Slow segment")
                                        font.pixelSize: 11
                                        color: "#b4b4be"
                                    }
                                    Item { Layout.fillWidth: true }
                                    Label {
                                        text: {
                                            var _ = translator.language
                                            return qsTr("%1 – %2")
                                                .arg(backend.formatTime(backend.rampStart))
                                                .arg(backend.formatTime(backend.rampEnd))
                                        }
                                        font.pixelSize: 11
                                        font.family: "monospace"
                                        color: theme.accent
                                    }
                                }

                                RangeSlider {
                                    Layout.fillWidth: true
                                    implicitHeight: 26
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
                                    Label {
                                        text: qsTr("Ramp speed")
                                        font.pixelSize: 11
                                        color: "#b4b4be"
                                    }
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

                    // 2. ASPECT RATIO / REFRAME & 3. MIRROR / ROTATE
                    Rectangle {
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
                                    model: [
                                        { id: "original", label: qsTr("Original") },
                                        { id: "9:16", label: "9:16" },
                                        { id: "4:5", label: "4:5" },
                                        { id: "1:1", label: "1:1" },
                                        { id: "16:9", label: "16:9" }
                                    ]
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
                                    PillButton {
                                        text: qsTr("Crop & Fill")
                                        active: backend.reframeMode === "crop"
                                        enabled: !backend.exporting
                                        onClicked: backend.reframeMode = "crop"
                                    }
                                    PillButton {
                                        text: qsTr("Blur Background")
                                        active: backend.reframeMode === "blur"
                                        enabled: !backend.exporting
                                        onClicked: backend.reframeMode = "blur"
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: backend.reframeMode === "crop"
                                    spacing: 6

                                    Label {
                                        text: qsTr("Focal offset")
                                        font.pixelSize: 11
                                        color: "#b4b4be"
                                    }

                                    Slider {
                                        Layout.fillWidth: true
                                        implicitHeight: 26
                                        from: -1.0
                                        to: 1.0
                                        stepSize: 0.05
                                        value: backend.reframeOffset
                                        enabled: !backend.exporting
                                        onMoved: backend.reframeOffset = value
                                    }

                                    Button {
                                        text: qsTr("Center")
                                        flat: true
                                        visible: Math.abs(backend.reframeOffset) > 0.01
                                        implicitHeight: 24
                                        leftPadding: 6
                                        rightPadding: 6
                                        enabled: !backend.exporting
                                        onClicked: backend.reframeOffset = 0.0
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                height: 1
                                color: "#20202a"
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                PillButton {
                                    text: qsTr("Flip H")
                                    active: backend.flipHorizontal
                                    enabled: !backend.exporting
                                    onClicked: backend.flipHorizontal = !backend.flipHorizontal
                                }

                                PillButton {
                                    text: backend.rotateDegrees === 0
                                        ? qsTr("Rotate 90°")
                                        : qsTr("Rotate (%1°)").arg(backend.rotateDegrees)
                                    active: backend.rotateDegrees !== 0
                                    enabled: !backend.exporting
                                    onClicked: backend.rotateClockwise()
                                }

                                Item { Layout.fillWidth: true }
                            }
                        }
                    }

                    // 4. VIDEO FADES & 5. COLOR PRESETS + VIGNETTE
                    Rectangle {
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
                                text: qsTr("COLOR & FADES")
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.letterSpacing: 0.8
                                color: "#8e8e98"
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 5

                                Repeater {
                                    model: [
                                        { id: "none", label: qsTr("None") },
                                        { id: "warm", label: qsTr("Warm") },
                                        { id: "moody", label: qsTr("Moody") },
                                        { id: "vivid", label: qsTr("Vivid") },
                                        { id: "crisp", label: qsTr("Crisp") },
                                        { id: "bw", label: qsTr("B&W") }
                                    ]
                                    delegate: PillButton {
                                        text: modelData.label
                                        active: backend.colorPreset === modelData.id
                                        enabled: !backend.exporting
                                        onClicked: backend.colorPreset = modelData.id
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                height: 1
                                color: "#20202a"
                            }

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
                                             backend.lutPath !== ""
                                    implicitHeight: 24
                                    leftPadding: 6
                                    rightPadding: 6
                                    enabled: !backend.exporting
                                    onClicked: backend.resetColorAdjustments()
                                }
                            }

                            // Brightness (-0.5..+0.5)
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label {
                                    Layout.preferredWidth: 74
                                    text: qsTr("Brightness")
                                    font.pixelSize: 11
                                    color: "#b4b4be"
                                }
                                Slider {
                                    Layout.fillWidth: true
                                    implicitHeight: 24
                                    from: -0.5
                                    to: 0.5
                                    stepSize: 0.02
                                    value: backend.colorBrightness
                                    enabled: !backend.exporting
                                    onMoved: backend.colorBrightness = value
                                }
                                Label {
                                    Layout.preferredWidth: 40
                                    horizontalAlignment: Text.AlignRight
                                    text: {
                                        var v = Math.round(backend.colorBrightness * 100)
                                        return (v > 0 ? "+" : "") + v
                                    }
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    color: Math.abs(backend.colorBrightness) > 0.005 ? theme.accent : "#8e8e98"
                                }
                            }

                            // Contrast (-0.5..+0.5)
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label {
                                    Layout.preferredWidth: 74
                                    text: qsTr("Contrast")
                                    font.pixelSize: 11
                                    color: "#b4b4be"
                                }
                                Slider {
                                    Layout.fillWidth: true
                                    implicitHeight: 24
                                    from: -0.5
                                    to: 0.5
                                    stepSize: 0.02
                                    value: backend.colorContrast
                                    enabled: !backend.exporting
                                    onMoved: backend.colorContrast = value
                                }
                                Label {
                                    Layout.preferredWidth: 40
                                    horizontalAlignment: Text.AlignRight
                                    text: {
                                        var v = Math.round(backend.colorContrast * 100)
                                        return (v > 0 ? "+" : "") + v
                                    }
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    color: Math.abs(backend.colorContrast) > 0.005 ? theme.accent : "#8e8e98"
                                }
                            }

                            // Saturation (-1.0..+1.0)
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label {
                                    Layout.preferredWidth: 74
                                    text: qsTr("Saturation")
                                    font.pixelSize: 11
                                    color: "#b4b4be"
                                }
                                Slider {
                                    Layout.fillWidth: true
                                    implicitHeight: 24
                                    from: -1.0
                                    to: 1.0
                                    stepSize: 0.04
                                    value: backend.colorSaturation
                                    enabled: !backend.exporting
                                    onMoved: backend.colorSaturation = value
                                }
                                Label {
                                    Layout.preferredWidth: 40
                                    horizontalAlignment: Text.AlignRight
                                    text: {
                                        var v = Math.round(backend.colorSaturation * 100)
                                        return (v > 0 ? "+" : "") + v
                                    }
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    color: Math.abs(backend.colorSaturation) > 0.005 ? theme.accent : "#8e8e98"
                                }
                            }

                            // Warmth (-1.0..+1.0)
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label {
                                    Layout.preferredWidth: 74
                                    text: qsTr("Warmth")
                                    font.pixelSize: 11
                                    color: "#b4b4be"
                                }
                                Slider {
                                    Layout.fillWidth: true
                                    implicitHeight: 24
                                    from: -1.0
                                    to: 1.0
                                    stepSize: 0.04
                                    value: backend.colorWarmth
                                    enabled: !backend.exporting
                                    onMoved: backend.colorWarmth = value
                                }
                                Label {
                                    Layout.preferredWidth: 40
                                    horizontalAlignment: Text.AlignRight
                                    text: {
                                        var v = Math.round(backend.colorWarmth * 100)
                                        return (v > 0 ? "+" : "") + v
                                    }
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    color: Math.abs(backend.colorWarmth) > 0.005 ? theme.accent : "#8e8e98"
                                }
                            }

                            // Optional .cube 3D LUT picker
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                PillButton {
                                    text: backend.lutPath === ""
                                        ? qsTr("Load .cube LUT…")
                                        : qsTr("Change LUT…")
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

                    // 6. REVERSE / BOOMERANG, 7. FREEZE FRAME, 8. STABILIZATION
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: timeCol.implicitHeight + 22
                        radius: theme.radius
                        color: "#101014"
                        border.color: "#25252e"
                        border.width: 1

                        ColumnLayout {
                            id: timeCol
                            anchors.fill: parent
                            anchors.margins: 11
                            spacing: 8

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

                                PillButton {
                                    text: qsTr("Normal")
                                    active: backend.playbackMode === "normal"
                                    enabled: !backend.exporting
                                    onClicked: backend.playbackMode = "normal"
                                }
                                PillButton {
                                    text: qsTr("Reverse")
                                    active: backend.playbackMode === "reverse"
                                    enabled: !backend.exporting
                                    onClicked: backend.playbackMode = "reverse"
                                }
                                PillButton {
                                    text: qsTr("Boomerang")
                                    active: backend.playbackMode === "boomerang"
                                    enabled: !backend.exporting
                                    onClicked: backend.playbackMode = "boomerang"
                                }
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

                            // Freeze start hold
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Label {
                                    Layout.preferredWidth: 84
                                    text: qsTr("Freeze start")
                                    font.pixelSize: 11
                                    color: "#b4b4be"
                                }

                                Slider {
                                    Layout.fillWidth: true
                                    implicitHeight: 26
                                    from: 0.0
                                    to: 3.0
                                    stepSize: 0.25
                                    value: backend.freezeStartSec
                                    enabled: !backend.exporting
                                    onMoved: backend.freezeStartSec = value
                                }

                                Label {
                                    Layout.preferredWidth: 38
                                    horizontalAlignment: Text.AlignRight
                                    text: {
                                        var _ = translator.language
                                        return backend.freezeStartSec.toLocaleString(Qt.locale(), 'f', 1) + "s"
                                    }
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    color: backend.freezeStartSec > 0.01 ? theme.accent : "#8e8e98"
                                }
                            }

                            // Freeze end hold
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Label {
                                    Layout.preferredWidth: 84
                                    text: qsTr("Freeze end")
                                    font.pixelSize: 11
                                    color: "#b4b4be"
                                }

                                Slider {
                                    Layout.fillWidth: true
                                    implicitHeight: 26
                                    from: 0.0
                                    to: 3.0
                                    stepSize: 0.25
                                    value: backend.freezeEndSec
                                    enabled: !backend.exporting
                                    onMoved: backend.freezeEndSec = value
                                }

                                Label {
                                    Layout.preferredWidth: 38
                                    horizontalAlignment: Text.AlignRight
                                    text: {
                                        var _ = translator.language
                                        return backend.freezeEndSec.toLocaleString(Qt.locale(), 'f', 1) + "s"
                                    }
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    color: backend.freezeEndSec > 0.01 ? theme.accent : "#8e8e98"
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                height: 1
                                color: "#20202a"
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

                    // SILENCE JUMP-CUT & SMART VOICE POLISH
                    Rectangle {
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
                        }
                    }

                    // 9. QUICK TEXT OVERLAY & SUBTITLE BURN-IN
                    Rectangle {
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

                            RowLayout {
                                Layout.fillWidth: true
                                visible: backend.overlayText.trim() !== ""
                                spacing: 5

                                Label {
                                    text: qsTr("Position")
                                    font.pixelSize: 11
                                    color: "#b4b4be"
                                }

                                Item { Layout.fillWidth: true }

                                PillButton {
                                    text: qsTr("Top")
                                    active: backend.overlayPosition === "top"
                                    enabled: !backend.exporting
                                    onClicked: backend.overlayPosition = "top"
                                }
                                PillButton {
                                    text: qsTr("Center")
                                    active: backend.overlayPosition === "center"
                                    enabled: !backend.exporting
                                    onClicked: backend.overlayPosition = "center"
                                }
                                PillButton {
                                    text: qsTr("Bottom")
                                    active: backend.overlayPosition === "bottom"
                                    enabled: !backend.exporting
                                    onClicked: backend.overlayPosition = "bottom"
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6

                                PillButton {
                                    text: backend.subtitlePath === ""
                                        ? qsTr("Burn .srt / .ass…")
                                        : qsTr("Change Subtitles…")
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

                                Label {
                                    Layout.fillWidth: true
                                    text: backend.subtitleName
                                    font.pixelSize: 11
                                    color: "#d6d6de"
                                    elide: Text.ElideMiddle
                                }

                                Button {
                                    text: "×"
                                    flat: true
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    enabled: !backend.exporting
                                    onClicked: backend.clearSubtitle()
                                }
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

                    // 10. HARDWARE-ACCELERATED EXPORT
                    Rectangle {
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
