import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One station in the side list: a letter badge, the name, where it is and
// what it plays. The one on air is marked in the accent.
ItemDelegate {
    id: row
    required property var modelData
    required property int index
    property bool onAir: false
    property bool current: false

    width: ListView.view ? ListView.view.width : implicitWidth
    height: 58
    highlighted: current
    Material.roundedScale: theme.radius

    contentItem: RowLayout {
        spacing: 12

        Rectangle {
            Layout.preferredWidth: 34
            Layout.preferredHeight: 34
            radius: Math.min(8, theme.radius + 2)
            color: row.onAir ? theme.accent : Qt.rgba(1, 1, 1, 0.08)
            Text {
                anchors.centerIn: parent
                text: row.modelData.name.trim().charAt(0).toUpperCase()
                color: row.onAir ? theme.accentForeground : "#d8dae5"
                font.pixelSize: 15
                font.bold: true
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Label {
                Layout.fillWidth: true
                text: row.modelData.name
                elide: Text.ElideRight
                font.pixelSize: 14
                font.weight: row.onAir ? Font.DemiBold : Font.Normal
                color: row.onAir ? theme.accent : Material.foreground
            }
            Label {
                Layout.fillWidth: true
                text: {
                    var parts = []
                    if (row.modelData.country) parts.push(row.modelData.country)
                    if (row.modelData.tags) parts.push(row.modelData.tags)
                    return parts.join(" · ")
                }
                elide: Text.ElideRight
                font.pixelSize: 12
                opacity: 0.6
            }
        }

        Label {
            visible: row.modelData.favorite
            text: "★"
            color: theme.accent
            font.pixelSize: 13
        }

        Label {
            visible: row.modelData.bitrate > 0
            text: qsTr("%1 kbps").arg(row.modelData.bitrate)
            font.pixelSize: 11
            opacity: 0.45
        }
    }
}
