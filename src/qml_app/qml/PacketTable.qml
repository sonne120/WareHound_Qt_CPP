import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WareHound

ColumnLayout {
    id: root
    property int selectedRow: -1
    property bool follow: true
    property int sortColumn: 0
    property int sortOrder: Qt.AscendingOrder
    spacing: 0

    HorizontalHeaderView {
        id: header
        Layout.fillWidth: true
        syncView: table
        clip: true
        delegate: Rectangle {
            required property int column
            required property var display
            implicitHeight: 24
            color: palette.window
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: palette.mid }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: palette.mid }
            Label {
                anchors.centerIn: parent
                text: display
            }
            Label {
                visible: column === root.sortColumn
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                text: root.sortOrder === Qt.AscendingOrder ? "⌃" : "⌄"
                opacity: 0.7
            }
            TapHandler {
                onTapped: {
                    root.sortOrder = (root.sortColumn === column && root.sortOrder === Qt.AscendingOrder)
                                   ? Qt.DescendingOrder : Qt.AscendingOrder
                    root.sortColumn = column
                    Capture.packets.sort(column, root.sortOrder)
                    root.selectedRow = -1
                }
            }
        }
    }

    TableView {
        id: table
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: Capture.packets
        boundsBehavior: Flickable.StopAtBounds
        readonly property var widths: [95, 125, 205, 205, 95, 85]
        readonly property var minimums: [60, 118, 130, 130, 70, 62]
        // Fixed columns shrink (down to a minimum) so Info keeps about 30% of the width.
        readonly property real scale: Math.min(1, (width * 0.7) / 810)
        function fixedWidth(c) { return Math.max(minimums[c], Math.round(widths[c] * scale)) }
        columnWidthProvider: (c) => {
            if (c < widths.length) return fixedWidth(c)
            let used = 0
            for (let i = 0; i < widths.length; ++i) used += fixedWidth(i)
            return Math.max(200, width - used - 2)
        }
        onWidthChanged: forceLayout()
        rowHeightProvider: () => 29
        ScrollBar.vertical: ScrollBar {}

        // Auto-scroll only while the user is at the bottom.
        onMovementEnded: root.follow = atYEnd
        // Deferred: repositioning while TableView rebuilds itself crashes Qt 6.4.
        onRowsChanged: if (root.follow) Qt.callLater(scrollToEnd)
        function scrollToEnd() { if (rows > 0) contentY = Math.max(0, contentHeight - height) }

        delegate: Rectangle {
            required property int row
            required property int column
            required property var display
            required property var background
            implicitHeight: 29
            readonly property bool selected: row === root.selectedRow
            color: selected ? palette.highlight : (background !== undefined ? background : palette.base)
            Text {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: column === 0 || column === 5 ? Text.AlignRight : Text.AlignLeft
                elide: Text.ElideRight
                font.pixelSize: 14
                text: display !== undefined ? display : ""
                color: parent.selected ? palette.highlightedText : "#1e1e1e"
            }
            TapHandler { onTapped: root.selectedRow = row }
        }
    }
}
