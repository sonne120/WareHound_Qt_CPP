import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WareHound

// Layer tree (Field | Value, collapsible) and hex dump, as in the Widgets PacketDetailsView.
ColumnLayout {
    id: root
    property int row: -1
    readonly property var details: row >= 0 ? Capture.packetDetails(row) : ({})
    property var collapsed: ({})
    spacing: 6

    Row {
        Layout.alignment: Qt.AlignHCenter
        spacing: 0
        Repeater {
            model: [qsTr("Details"), qsTr("Hex dump")]
            delegate: Button {
                required property int index
                required property string modelData
                text: modelData
                checkable: true
                checked: stack.currentIndex === index
                onClicked: stack.currentIndex = index
                implicitWidth: 90
                background: Rectangle {
                    radius: 5
                    color: parent.checked ? "#1a7cf5" : palette.button
                    border.color: palette.mid
                }
                contentItem: Label {
                    text: parent.text
                    horizontalAlignment: Text.AlignHCenter
                    color: parent.checked ? "white" : palette.buttonText
                }
            }
        }
    }

    StackLayout {
        id: stack
        Layout.fillWidth: true
        Layout.fillHeight: true

        Rectangle {
            color: palette.base
            border.color: palette.mid
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 1
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Label { text: qsTr("Field"); Layout.preferredWidth: 270; leftPadding: 6; font.pixelSize: 12 }
                    Rectangle { width: 1; height: 18; color: palette.mid }
                    Label { text: qsTr("Value"); Layout.fillWidth: true; leftPadding: 6; font.pixelSize: 12 }
                }
                Rectangle { Layout.fillWidth: true; height: 1; color: palette.mid }
                ListView {
                    id: tree
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    ScrollBar.vertical: ScrollBar {}
                    model: root.details.layers || []
                    delegate: Column {
                        id: layer
                        required property var modelData
                        required property int index
                        readonly property bool open: !root.collapsed[modelData.title]
                        width: tree.width

                        Rectangle {
                            width: parent.width
                            height: 22
                            color: "transparent"
                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                leftPadding: 6
                                spacing: 6
                                Label { text: layer.open ? "⌄" : "›"; width: 12; opacity: 0.6 }
                                Label { text: layer.modelData.title; font.bold: true }
                            }
                            TapHandler {
                                onTapped: {
                                    const c = Object.assign({}, root.collapsed)
                                    c[layer.modelData.title] = layer.open
                                    root.collapsed = c
                                }
                            }
                        }
                        Repeater {
                            model: layer.open ? layer.modelData.fields : []
                            delegate: Rectangle {
                                required property var modelData
                                required property int index
                                width: tree.width
                                height: 21
                                color: index % 2 ? palette.alternateBase : palette.base
                                Label { x: 54; width: 216; anchors.verticalCenter: parent.verticalCenter; text: modelData.name; elide: Text.ElideRight }
                                Label { x: 277; width: parent.width - 283; anchors.verticalCenter: parent.verticalCenter; text: modelData.value; elide: Text.ElideRight }
                            }
                        }
                    }
                }
            }
        }

        ScrollView {
            TextArea {
                readOnly: true
                font.family: "Menlo, Monaco, monospace"
                text: root.details.hex || ""
                background: Rectangle { color: palette.base; border.color: palette.mid }
            }
        }
    }
}
