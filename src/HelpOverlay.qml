import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: root
    property bool open: false
    signal close()
    visible: open

    Rectangle {
        anchors.fill: parent
        color: "#ccffffff"
        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.min(560, parent.width - 48)
        height: Math.min(sheet.implicitHeight + 36, parent.height - 48)
        radius: theme.radius
        color: "#ffffff"
        border.color: "#141414"
        border.width: 1

        Flickable {
            anchors.fill: parent
            anchors.margins: 18
            contentWidth: width
            contentHeight: sheet.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            ColumnLayout {
                id: sheet
                width: parent.width
                spacing: 12

                Label {
                    text: qsTr("Shortcuts")
                    color: "#141414"
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                }

                ShortcutRow { key: "Space"; action: qsTr("Connect the fastest way") }
                ShortcutRow { key: "U"; action: qsTr("Connect over USB") }
                ShortcutRow { key: "W"; action: qsTr("Connect over Wi-Fi") }
                ShortcutRow { key: "R"; action: qsTr("Check again") }
                ShortcutRow { key: "C"; action: qsTr("Copy the command") }
                ShortcutRow { key: "E"; action: qsTr("Edit the phone") }
                ShortcutRow { key: "Ctrl+Z"; action: qsTr("Undo") }
                ShortcutRow { key: "Ctrl+Shift+Z"; action: qsTr("Redo") }
                ShortcutRow { key: "?"; action: qsTr("Show shortcuts") }
                ShortcutRow { key: "Q"; action: qsTr("Quit") }
                ShortcutRow { key: "Esc"; action: qsTr("Close") }
            }
        }
    }

    component ShortcutRow: RowLayout {
        property string key
        property string action
        Layout.fillWidth: true
        spacing: 12

        Rectangle {
            radius: Math.min(4, theme.radius)
            color: "#ffffff"
            border.width: 1
            border.color: "#141414"
            Layout.preferredWidth: keyText.implicitWidth + 16
            Layout.preferredHeight: keyText.implicitHeight + 8
            Label {
                id: keyText
                anchors.centerIn: parent
                text: key
                color: "#141414"
                font.pixelSize: 13
            }
        }
        Label {
            text: action
            color: "#141414"
            font.pixelSize: 14
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }
}
