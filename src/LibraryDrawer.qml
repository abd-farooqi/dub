import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: root

    property bool drawerOpen: false

    signal closeRequested()
    signal bookmarkCurrentRequested()
    signal loadBookmarkRequested(string path, real startSeconds)
    signal loadFileRequested(string path)

    visible: drawerOpen
    anchors.fill: parent
    z: 40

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
        width: Math.min(parent.width - 48, 390)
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
            spacing: 14

            // Drawer header
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: qsTr("Audio Library")
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                    color: "#f4f4f6"
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Bookmark Current")
                    flat: true
                    visible: backend.hasAudio
                    enabled: !backend.exporting
                    onClicked: root.bookmarkCurrentRequested()
                }

                Button {
                    text: "×"
                    flat: true
                    implicitWidth: 34
                    onClicked: root.closeRequested()
                }
            }

            // SECTION 1: Saved Bookmarks
            Label {
                text: qsTr("SAVED TIMESTAMPS")
                font.pixelSize: 11
                font.weight: Font.Bold
                font.letterSpacing: 0.8
                color: "#8e8e98"
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(188, Math.max(54, bookmarkList.contentHeight + 12))
                radius: theme.radius
                color: "#101014"
                border.color: "#25252e"
                border.width: 1
                clip: true

                Label {
                    anchors.centerIn: parent
                    visible: library.bookmarks.length === 0
                    width: parent.width - 24
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("Press B to bookmark your current audio and favorite start timestamp.")
                    font.pixelSize: 12
                    color: "#767682"
                }

                ListView {
                    id: bookmarkList
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 4
                    model: library.bookmarks
                    clip: true

                    delegate: Rectangle {
                        width: bookmarkList.width
                        height: 46
                        radius: Math.min(4, theme.radius)
                        color: bmArea.containsMouse ? "#1f1f28" : "#16161c"
                        border.color: bmArea.containsMouse ? theme.accent : "#25252f"
                        border.width: 1

                        MouseArea {
                            id: bmArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.loadBookmarkRequested(modelData.path, modelData.startSeconds)
                                root.closeRequested()
                            }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 6
                            spacing: 8

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.label
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                    color: "#f2f2f5"
                                    elide: Text.ElideRight
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.fileName
                                    font.pixelSize: 11
                                    color: "#7f7f8c"
                                    elide: Text.ElideMiddle
                                }
                            }

                            Rectangle {
                                radius: Math.min(4, theme.radius)
                                color: "#23232d"
                                implicitWidth: tsLbl.implicitWidth + 12
                                implicitHeight: 22
                                Label {
                                    id: tsLbl
                                    anchors.centerIn: parent
                                    text: backend.formatTime(modelData.startSeconds)
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    color: theme.accent
                                }
                            }

                            Button {
                                text: "×"
                                flat: true
                                implicitWidth: 28
                                implicitHeight: 28
                                onClicked: library.removeBookmark(modelData.id)
                            }
                        }
                    }
                }
            }

            // SECTION 2: Pinned Media Folder
            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Label {
                    text: qsTr("PINNED FOLDER")
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    font.letterSpacing: 0.8
                    color: "#8e8e98"
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Refresh")
                    flat: true
                    visible: library.pinnedFolder !== ""
                    onClicked: library.refreshFolder()
                }

                Button {
                    text: library.pinnedFolder === "" ? qsTr("Pin Folder…") : qsTr("Change…")
                    flat: true
                    onClicked: library.pickPinnedFolder()
                }
            }

            Label {
                Layout.fillWidth: true
                visible: library.pinnedFolder !== ""
                text: library.pinnedFolder
                font.pixelSize: 11
                color: "#7c7c88"
                elide: Text.ElideMiddle
            }

            TextField {
                id: librarySearch
                Layout.fillWidth: true
                visible: library.pinnedFolder !== ""
                placeholderText: qsTr("Filter audio files…")
                text: library.filterText
                onTextChanged: library.filterText = text
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: theme.radius
                color: "#101014"
                border.color: "#25252e"
                border.width: 1
                clip: true

                Label {
                    anchors.centerIn: parent
                    width: parent.width - 28
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    visible: library.pinnedFolder === "" || library.folderItems.length === 0
                    text: library.pinnedFolder === ""
                        ? qsTr("Pin a folder of tracks or videos for instant one-click audio swapping.")
                        : qsTr("No matching audio or video files found.")
                    font.pixelSize: 12
                    color: "#767682"
                }

                ListView {
                    id: folderList
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 4
                    model: library.folderItems
                    clip: true

                    delegate: Rectangle {
                        width: folderList.width
                        height: 38
                        radius: Math.min(4, theme.radius)
                        color: itemArea.containsMouse ? "#1f1f28" : "#16161c"
                        border.color: itemArea.containsMouse ? theme.accent : "#23232c"
                        border.width: 1

                        MouseArea {
                            id: itemArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.loadFileRequested(modelData.path)
                                root.closeRequested()
                            }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8

                            Label {
                                Layout.fillWidth: true
                                text: modelData.relPath
                                font.pixelSize: 12
                                color: "#e8e8ee"
                                elide: Text.ElideMiddle
                            }

                            Rectangle {
                                radius: Math.min(4, theme.radius)
                                color: "#22222b"
                                implicitWidth: extLbl.implicitWidth + 10
                                implicitHeight: 20
                                Label {
                                    id: extLbl
                                    anchors.centerIn: parent
                                    text: modelData.ext
                                    font.pixelSize: 10
                                    font.family: "monospace"
                                    color: "#9a9aa6"
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
