import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WareHound

// MVVM View: no logic, only bindings to the Capture view-model and calls of its invokables.
ApplicationWindow {
    id: window
    width: 1400
    height: 860
    visible: true
    title: Capture.caption

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            spacing: 6

            Label { text: qsTr("Backend") }
            ComboBox {
                model: Capture.backends
                textRole: "name"
                currentIndex: Capture.backendIndex
                enabled: Capture.configEditable
                implicitContentWidthPolicy: ComboBox.WidestText
                onActivated: (index) => Capture.backendIndex = index
            }
            Label { text: qsTr("Interface") }
            ComboBox {
                Layout.preferredWidth: 240
                model: Capture.interfaces
                textRole: "label"
                currentIndex: Capture.interfaceIndex
                enabled: Capture.configEditable
                displayText: count === 0 ? qsTr("No interfaces (try sudo)") : currentText
                onActivated: (index) => Capture.interfaceIndex = index
            }
            TextField {
                Layout.fillWidth: true
                placeholderText: qsTr("capture filter (BPF), e.g. tcp port 443")
                text: Capture.bpf
                enabled: Capture.configEditable
                onTextEdited: Capture.bpf = text
            }
            ToolButton { text: qsTr("▶ Start"); enabled: Capture.canStart; onClicked: Capture.start() }
            ToolButton { text: qsTr("■ Stop"); enabled: Capture.canStop; onClicked: Capture.stop() }
            ToolButton { text: qsTr("Clear"); onClicked: Capture.clear() }
            ToolSeparator {}
            ToolButton { text: qsTr("Undo"); enabled: Capture.canUndo; onClicked: Capture.undo() }
            ToolButton { text: qsTr("Redo"); enabled: Capture.canRedo; onClicked: Capture.redo() }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 6

        RowLayout {
            Label { text: qsTr("Filter") }
            TextField {
                id: filterField
                Layout.fillWidth: true
                placeholderText: qsTr("display filter: tcp and port 443  |  ip.src == 10.0.0.1  |  dns or arp  |  not icmp")
                text: Capture.filterText
                onTextEdited: Capture.filterText = text
                onAccepted: Capture.submitFilter()
                background: Rectangle {
                    radius: 3
                    color: palette.base
                    border.width: 1
                    border.color: Capture.filterKind === CaptureViewModel.Invalid ? "#d33" : palette.mid
                }
            }
            Label {
                Layout.preferredWidth: 220
                text: Capture.filterHint
                color: Capture.filterKind === CaptureViewModel.Invalid ? "#d33" : palette.text
                elide: Text.ElideRight
                ToolTip.visible: hint.hovered && Capture.filterDetail.length > 0
                ToolTip.text: Capture.filterDetail
                HoverHandler { id: hint }
            }
        }

        SplitView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            orientation: Qt.Horizontal

            SplitView {
                SplitView.fillWidth: true
                orientation: Qt.Vertical
                PacketTable { id: table; SplitView.fillHeight: true; SplitView.minimumHeight: 200 }
                DetailsPane { SplitView.preferredHeight: 280; row: table.selectedRow }
            }
            StatsPane { SplitView.preferredWidth: 380 }
        }
    }

    footer: ToolBar {
        RowLayout {
            anchors.fill: parent
            anchors.rightMargin: 10
            Item { Layout.fillWidth: true }
            Label { text: Capture.statusCaptured }
            Label { text: Capture.statusShown }
            Label { text: Capture.statusDropped }
            Label { text: Capture.statusBackend }
        }
    }

    Shortcut { sequences: [StandardKey.Undo]; onActivated: Capture.undo() }
    Shortcut { sequences: [StandardKey.Redo]; onActivated: Capture.redo() }
    Shortcut { sequence: "Ctrl+E"; onActivated: Capture.start() }
    Shortcut { sequence: "Ctrl+."; onActivated: Capture.stop() }
    Shortcut { sequence: "Ctrl+/"; onActivated: { filterField.forceActiveFocus(); filterField.selectAll() } }

    Dialog {
        id: errorDialog
        anchors.centerIn: parent
        title: qsTr("Capture error")
        standardButtons: Dialog.Ok
        modal: true
        Label { id: errorText; wrapMode: Text.Wrap; width: 420 }
    }
    Connections {
        target: Capture
        function onErrorOccurred(message) { errorText.text = message; errorDialog.open() }
    }
}
