import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WareHound

ColumnLayout {
    property int row: -1
    readonly property var details: row >= 0 ? Capture.packetDetails(row) : ({})
    spacing: 0

    TabBar {
        id: tabs
        Layout.fillWidth: true
        TabButton { text: qsTr("Details") }
        TabButton { text: qsTr("Hex dump") }
    }
    StackLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        currentIndex: tabs.currentIndex

        ListView {
            clip: true
            model: details.layers || []
            ScrollBar.vertical: ScrollBar {}
            delegate: Column {
                required property var modelData
                width: ListView.view.width
                Label { text: modelData.title; font.bold: true; padding: 4 }
                Repeater {
                    model: modelData.fields
                    delegate: RowLayout {
                        required property var modelData
                        width: parent.width
                        Label { text: modelData.name; Layout.preferredWidth: 170; leftPadding: 20; opacity: 0.65 }
                        Label { text: modelData.value; Layout.fillWidth: true; elide: Text.ElideRight }
                    }
                }
            }
        }
        ScrollView {
            TextArea {
                readOnly: true
                font.family: "monospace"
                text: details.hex || ""
            }
        }
    }
}
