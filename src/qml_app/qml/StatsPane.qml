import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WareHound

ScrollView {
    id: root
    clip: true
    ColumnLayout {
        width: root.availableWidth
        spacing: 10

        GroupBox {
            title: qsTr("Capture summary")
            Layout.fillWidth: true
            Label { width: parent.width; text: Capture.summary; wrapMode: Text.Wrap }
        }

        GroupBox {
            title: qsTr("Packets / second (last 60 s)")
            Layout.fillWidth: true
            Canvas {
                id: spark
                implicitWidth: 320
                implicitHeight: 110
                width: parent.width
                property var values: Capture.packetsPerSecond
                onValuesChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.reset()
                    if (values.length < 2) return
                    const max = Math.max(1, ...values)
                    ctx.strokeStyle = "#1f8fd6"
                    ctx.lineWidth = 2
                    ctx.beginPath()
                    for (let i = 0; i < values.length; ++i) {
                        const x = i * width / (values.length - 1)
                        const y = height - 4 - values[i] / max * (height - 8)
                        i === 0 ? ctx.moveTo(x, y) : ctx.lineTo(x, y)
                    }
                    ctx.stroke()
                }
            }
        }

        component Bars: GroupBox {
            property var rows: []
            property string suffix: ""
            Layout.fillWidth: true
            Column {
                width: parent.width
                spacing: 4
                Repeater {
                    model: rows
                    delegate: Item {
                        required property var modelData
                        width: parent.width
                        height: 20
                        Rectangle {
                            width: Math.max(2, parent.width * modelData.share)
                            height: parent.height
                            radius: 2
                            color: "#cfe6f7"
                        }
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            leftPadding: 6
                            text: modelData.name + "  ·  " + modelData.packets + suffix
                        }
                    }
                }
            }
        }

        Bars { title: qsTr("Protocols"); rows: Capture.protocols }
        Bars { title: qsTr("Top talkers (source IP)"); rows: Capture.talkers; suffix: qsTr(" pkts") }
    }
}
