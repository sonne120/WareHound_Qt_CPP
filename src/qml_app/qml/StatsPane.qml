import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WareHound

// Same panels as the Widgets StatsPanel (QtCharts), drawn with Canvas so the QML app
// needs no QApplication: summary, pps line, protocol donut, top talkers, top ports.
ScrollView {
    id: root
    clip: true
    contentWidth: availableWidth
    readonly property var shades: ["#bfe0f5", "#86c5ec", "#4aa8e0", "#1f8fd6", "#16689e", "#0e4a73", "#08304d", "#d0d7de"]

    component Card: ColumnLayout {
        property alias title: caption.text
        default property alias content: body.data
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        spacing: 4
        Label { id: caption; font.pixelSize: 13 }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: body.implicitHeight + 16
            radius: 6
            color: "#f2f2f2"
            Item {
                id: body
                anchors.fill: parent
                anchors.margins: 8
                implicitHeight: childrenRect.height
            }
        }
    }

    component Plot: Rectangle {
        width: parent.width
        radius: 4
        color: "white"
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: 12

        Item { implicitHeight: 2 }

        Card {
            title: qsTr("Capture summary")
            Label {
                width: parent.width
                textFormat: Text.RichText
                wrapMode: Text.Wrap
                font.pixelSize: 14
                text: Capture.summary
            }
        }

        Card {
            title: qsTr("Packets / second (last 60 s)")
            Plot {
                height: 170
                Canvas {
                    anchors.fill: parent
                    property var values: Capture.packetsPerSecond
                    onValuesChanged: requestPaint()
                    onWidthChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        const left = 44, right = 16, top = 14, bottom = 28
                        const pw = width - left - right, ph = height - top - bottom
                        let max = 1
                        for (const v of values) max = Math.max(max, v)
                        max = Math.ceil(max * 1.2)
                        ctx.font = "13px sans-serif"
                        ctx.fillStyle = "#333"
                        ctx.strokeStyle = "#e3e3e3"
                        ctx.lineWidth = 1
                        ctx.textAlign = "right"
                        for (let i = 0; i <= 4; ++i) {
                            const y = top + ph - i * ph / 4
                            ctx.beginPath(); ctx.moveTo(left, y); ctx.lineTo(left + pw, y); ctx.stroke()
                            ctx.fillText(Math.round(max * i / 4), left - 6, y + 4)
                        }
                        ctx.textAlign = "center"
                        for (let i = 0; i <= 4; ++i) {
                            const x = left + i * pw / 4
                            ctx.beginPath(); ctx.moveTo(x, top); ctx.lineTo(x, top + ph); ctx.stroke()
                            ctx.fillText(-60 + i * 15, x, top + ph + 18)
                        }
                        if (values.length < 2) return
                        ctx.strokeStyle = "#209fdf"
                        ctx.lineWidth = 2
                        ctx.beginPath()
                        const n = values.length
                        for (let i = 0; i < n; ++i) {
                            const x = left + pw * (60 - (n - 1 - i)) / 60
                            const y = top + ph - values[i] / max * ph
                            i === 0 ? ctx.moveTo(x, y) : ctx.lineTo(x, y)
                        }
                        ctx.stroke()
                    }
                }
            }
        }

        Card {
            title: qsTr("Protocols")
            Plot {
                height: 200
                Canvas {
                    id: donut
                    x: 12
                    width: Math.min(parent.width * 0.5, 180)
                    height: parent.height
                    property var rows: Capture.protocols
                    onRowsChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        const cx = width / 2, cy = height / 2, r = Math.min(width, height) / 2 - 16
                        if (rows.length === 0) return
                        let a = -Math.PI / 2
                        for (let i = 0; i < rows.length; ++i) {
                            const sweep = rows[i].share * Math.PI * 2
                            ctx.fillStyle = root.shades[i % root.shades.length]
                            ctx.beginPath()
                            ctx.moveTo(cx, cy)
                            ctx.arc(cx, cy, r, a, a + sweep, false)
                            ctx.closePath()
                            ctx.fill()
                            ctx.strokeStyle = "white"
                            ctx.lineWidth = 1.5
                            ctx.stroke()
                            a += sweep
                        }
                        ctx.fillStyle = "white"
                        ctx.beginPath()
                        ctx.arc(cx, cy, r * 0.4, 0, Math.PI * 2, false)
                        ctx.fill()
                    }
                }
                Column {
                    anchors.left: donut.right
                    anchors.leftMargin: 16
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Repeater {
                        model: Capture.protocols
                        delegate: Row {
                            required property var modelData
                            required property int index
                            spacing: 8
                            Rectangle {
                                width: 10; height: 10
                                anchors.verticalCenter: parent.verticalCenter
                                color: root.shades[index % root.shades.length]
                            }
                            Label {
                                font.pixelSize: 14
                                text: modelData.name + " " + (modelData.share * 100).toFixed(1) + "%"
                            }
                        }
                    }
                }
            }
        }

        Card {
            title: qsTr("Top talkers (source IP)")
            Plot {
                height: Math.max(80, Capture.talkers.length * 34 + 30)
                Column {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8
                    Repeater {
                        model: Capture.talkers
                        delegate: Row {
                            required property var modelData
                            spacing: 8
                            width: parent.width
                            Label {
                                width: 120
                                horizontalAlignment: Text.AlignRight
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData.name
                                font.pixelSize: 13
                                elide: Text.ElideLeft
                            }
                            Rectangle {
                                height: 18
                                width: Math.max(3, (parent.width - 128) * modelData.share)
                                color: "#209fdf"
                                ToolTip.visible: tip.hovered
                                ToolTip.text: modelData.packets + qsTr(" packets")
                                HoverHandler { id: tip }
                            }
                        }
                    }
                }
            }
        }

        Card {
            title: qsTr("Top ports")
            Plot {
                height: portList.contentHeight + 30
                Column {
                    anchors.fill: parent
                    anchors.margins: 6
                    Row {
                        width: parent.width
                        Repeater {
                            model: [qsTr("Port"), qsTr("Packets"), qsTr("Bytes")]
                            delegate: Label {
                                required property string modelData
                                width: parent.width / 3
                                horizontalAlignment: Text.AlignHCenter
                                font.bold: true
                                text: modelData
                            }
                        }
                    }
                    ListView {
                        id: portList
                        width: parent.width
                        height: contentHeight
                        interactive: false
                        model: Capture.ports
                        delegate: Row {
                            required property var modelData
                            required property int index
                            width: portList.width
                            Repeater {
                                model: [modelData.name, modelData.packets, modelData.bytes]
                                delegate: Label {
                                    required property var modelData
                                    width: portList.width / 3
                                    horizontalAlignment: Text.AlignHCenter
                                    text: modelData
                                    padding: 2
                                }
                            }
                        }
                    }
                }
            }
        }

        Item { implicitHeight: 8 }
    }
}
