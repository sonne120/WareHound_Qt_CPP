import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WareHound

ColumnLayout {
    id: root
    property int selectedRow: -1
    property bool follow: true
    spacing: 0

    HorizontalHeaderView {
        id: header
        Layout.fillWidth: true
        syncView: table
        clip: true
        delegate: Rectangle {
            implicitHeight: 26
            color: palette.button
            border.color: palette.mid
            Label { anchors.fill: parent; anchors.leftMargin: 6; text: display; verticalAlignment: Text.AlignVCenter; font.bold: true }
            TapHandler { onTapped: { Capture.packets.sort(column, Qt.AscendingOrder); root.selectedRow = -1 } }
        }
    }

    TableView {
        id: table
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: Capture.packets
        boundsBehavior: Flickable.StopAtBounds
        readonly property var widths: [70, 110, 150, 150, 70, 60]
        columnWidthProvider: (c) => c < widths.length ? widths[c] : Math.max(200, width - 610)
        rowHeightProvider: () => 22
        ScrollBar.vertical: ScrollBar { id: vbar }

        // Auto-scroll only while the user is at the bottom.
        onMovementEnded: root.follow = atYEnd
        // Deferred: repositioning while TableView rebuilds itself crashes Qt 6.4.
        onRowsChanged: if (root.follow) Qt.callLater(scrollToEnd)
        function scrollToEnd() { if (rows > 0) contentY = Math.max(0, contentHeight - height) }

        delegate: Rectangle {
            required property int row
            required property var display
            required property var background
            implicitHeight: 22
            color: row === root.selectedRow ? palette.highlight : (background !== undefined ? background : palette.base)
            Text {
                anchors.fill: parent
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                text: display !== undefined ? display : ""
                color: row === root.selectedRow ? palette.highlightedText : palette.text
            }
            TapHandler { onTapped: root.selectedRow = row }
        }
    }
}
