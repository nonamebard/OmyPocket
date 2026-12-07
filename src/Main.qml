import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 840
    height: 640
    minimumWidth: 680
    minimumHeight: 560
    visible: true
    title: "OmyPocket"
    color: "#ffffff"

    Material.theme: Material.Light
    Material.accent: "#141414"
    Material.foreground: "#141414"
    Material.background: "#ffffff"

    FontLoader { id: outfit; source: "qrc:/fonts/Outfit-Regular.ttf" }
    FontLoader { id: outfitSemi; source: "qrc:/fonts/Outfit-SemiBold.ttf" }
    FontLoader { id: outfitBold; source: "qrc:/fonts/Outfit-Bold.ttf" }
    font.family: outfit.name
    font.pixelSize: 15

    property bool helpVisible: false
    readonly property bool editing: userField.activeFocus || hostField.activeFocus || portField.activeFocus || keyField.activeFocus
    readonly property color ink: "#141414"
    readonly property color muted: "#6e6e6e"
    readonly property color card: "#ffffff"
    readonly property color line: "#141414"
    readonly property color bad: "#141414"

    function markFor(state) {
        if (state === "checking")
            return muted
        return ink
    }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !editing; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !editing; onActivated: Qt.quit() }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; enabled: helpVisible; onActivated: win.helpVisible = false }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: !editing && !helpVisible; onActivated: backend.connectAuto() }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; enabled: !editing && !helpVisible; onActivated: backend.connectUsb() }
    Shortcut { sequence: "W"; context: Qt.ApplicationShortcut; enabled: !editing && !helpVisible; onActivated: backend.connectWifi() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; enabled: !editing && !helpVisible; onActivated: backend.refresh() }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; enabled: !editing && !helpVisible; onActivated: backend.copyCommand() }
    Shortcut { sequence: "E"; context: Qt.ApplicationShortcut; enabled: !helpVisible; onActivated: userField.forceActiveFocus() }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: !editing && backend.canUndo; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; enabled: !editing && backend.canRedo; onActivated: backend.redo() }

    component RouteCard: Rectangle {
        property string title
        property string primary
        property string secondary
        property color mark
        property bool selected
        signal chosen()

        Layout.fillWidth: true
        Layout.fillHeight: true
        implicitHeight: body.implicitHeight + 28
        radius: theme.radius
        color: win.card
        border.width: selected ? 2 : 1
        border.color: win.line

        ColumnLayout {
            id: body
            anchors.fill: parent
            anchors.margins: 14
            spacing: 4

            RowLayout {
                spacing: 8
                Rectangle {
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 4
                    color: mark
                }
                Label {
                    text: title
                    color: win.muted
                    font.pixelSize: 13
                    Layout.fillWidth: true
                    elide: Text.ElideNone
                }
            }
            Label {
                text: primary
                color: win.ink
                font.pixelSize: 16
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            Label {
                text: secondary
                color: mark
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                visible: secondary !== ""
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: chosen()
        }
    }

    component KeyHint: Row {
        property string key
        property string action
        spacing: 6
        Rectangle {
            radius: Math.min(4, theme.radius)
            color: "#ffffff"
            border.width: 1
            border.color: win.ink
            implicitWidth: keyText.implicitWidth + 12
            implicitHeight: keyText.implicitHeight + 6
            Label {
                id: keyText
                anchors.centerIn: parent
                text: key
                color: win.ink
                font.pixelSize: 12
            }
        }
        Label {
            text: action
            color: win.muted
            font.pixelSize: 12
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        Flickable {
            id: scroller
            anchors.fill: parent
            anchors.margins: 16
            contentWidth: width
            contentHeight: column.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: column
                width: scroller.width
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 14
                    Image {
                        source: "qrc:/omypocket.svg"
                        Layout.preferredWidth: 52
                        Layout.preferredHeight: 52
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            text: qsTr("ADB")
                            color: win.ink
                            font.family: outfitSemi.name
                            font.weight: Font.DemiBold
                            font.pixelSize: 28
                        }
                        Label {
                            text: qsTr("SSH into your Android phone")
                            color: win.muted
                            font.family: outfit.name
                            font.pixelSize: 12
                            font.capitalization: Font.AllUppercase
                            font.letterSpacing: 1.8
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    RouteCard {
                        title: qsTr("USB")
                        primary: backend.usbCaption
                        secondary: backend.usbState === "ready" ? qsTr("Ready") : ""
                        mark: win.markFor(backend.usbState)
                        selected: backend.route === "usb"
                        onChosen: backend.connectUsb()
                    }
                    RouteCard {
                        title: qsTr("Wi-Fi")
                        primary: backend.endpoint === "" ? backend.wifiCaption : backend.endpoint
                        secondary: backend.endpoint === "" ? "" : backend.wifiCaption
                        mark: win.markFor(backend.wifiState)
                        selected: backend.route === "wifi"
                        onChosen: backend.connectWifi()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: connectRow.implicitHeight + 24
                    radius: theme.radius
                    color: win.card
                    border.width: backend.route === "none" ? 1 : 2
                    border.color: win.line

                    RowLayout {
                        id: connectRow
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 12

                        Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: "#ffffff"
                            border.width: 1
                            border.color: win.ink
                            implicitWidth: spaceText.implicitWidth + 20
                            implicitHeight: spaceText.implicitHeight + 12
                            Label {
                                id: spaceText
                                anchors.centerIn: parent
                                text: "Space"
                                color: win.ink
                                font.family: outfitSemi.name
                                font.weight: Font.DemiBold
                                font.pixelSize: 14
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: qsTr("Connect")
                                color: win.ink
                                font.family: outfitSemi.name
                                font.weight: Font.DemiBold
                                font.pixelSize: 18
                            }
                            Label {
                                visible: backend.route !== "none"
                                text: qsTr("Space connects over %1").arg(backend.routeName)
                                color: win.muted
                                font.pixelSize: 13
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.connectAuto()
                    }
                }

                TextEdit {
                    visible: backend.command !== ""
                    text: backend.command
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    color: win.ink
                    font.family: "monospace"
                    font.pixelSize: 13
                    Layout.fillWidth: true
                    // TextEdit inside a layout reports a huge implicit width
                    // unless this is set, which then forces the window wide.
                    Layout.maximumWidth: column.width
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        TextField {
                            id: userField
                            placeholderText: qsTr("User")
                            color: win.ink
                            placeholderTextColor: win.muted
                            background: Rectangle {
                                color: "transparent"
                                border.color: win.ink
                                border.width: 1
                                radius: Math.min(6, theme.radius)
                            }
                            Layout.fillWidth: true
                            selectByMouse: true
                            Binding on text {
                                when: !userField.activeFocus
                                value: backend.user
                            }
                            onTextEdited: backend.user = text
                        }
                        TextField {
                            id: hostField
                            placeholderText: qsTr("Host")
                            color: win.ink
                            placeholderTextColor: win.muted
                            background: Rectangle {
                                color: "transparent"
                                border.color: win.ink
                                border.width: 1
                                radius: Math.min(6, theme.radius)
                            }
                            Layout.fillWidth: true
                            selectByMouse: true
                            Binding on text {
                                when: !hostField.activeFocus
                                value: backend.host
                            }
                            onTextEdited: backend.host = text
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        TextField {
                            id: portField
                            placeholderText: qsTr("Port")
                            color: win.ink
                            placeholderTextColor: win.muted
                            background: Rectangle {
                                color: "transparent"
                                border.color: win.ink
                                border.width: 1
                                radius: Math.min(6, theme.radius)
                            }
                            Layout.preferredWidth: 168
                            Layout.maximumWidth: 200
                            selectByMouse: true
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator { bottom: 1; top: 65535 }
                            Binding on text {
                                when: !portField.activeFocus
                                value: backend.portText
                            }
                            onTextEdited: backend.setPortText(text)
                        }
                        TextField {
                            id: keyField
                            placeholderText: qsTr("Key")
                            color: win.ink
                            placeholderTextColor: win.muted
                            background: Rectangle {
                                color: "transparent"
                                border.color: win.ink
                                border.width: 1
                                radius: Math.min(6, theme.radius)
                            }
                            Layout.fillWidth: true
                            selectByMouse: true
                            Binding on text {
                                when: !keyField.activeFocus
                                value: backend.identity
                            }
                            onTextEdited: backend.identity = text
                        }
                    }
                }

                Label {
                    visible: backend.identity === ""
                    text: backend.resolvedKey === "" ? qsTr("No SSH key found") : qsTr("Using %1").arg(backend.resolvedKey)
                    color: backend.resolvedKey === "" ? win.bad : win.muted
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Label {
                    text: {
                        const language = translator.language
                        return backend.error !== "" ? backend.error : backend.notice
                    }
                    visible: text !== ""
                    color: win.ink
                    font.pixelSize: 14
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Label {
                    text: qsTr("Termux sshd listens on port 8022. Start it with sshd, and allow this computer's key.")
                    color: win.muted
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 10
                    KeyHint { key: "U"; action: qsTr("Connect over USB") }
                    KeyHint { key: "W"; action: qsTr("Connect over Wi-Fi") }
                    KeyHint { key: "R"; action: qsTr("Check again") }
                    KeyHint { key: "C"; action: qsTr("Copy the command") }
                    KeyHint { key: "E"; action: qsTr("Edit the phone") }
                    KeyHint { key: "?"; action: qsTr("Show shortcuts") }
                }
            }
        }

        HelpOverlay {
            anchors.fill: parent
            open: win.helpVisible
            onClose: win.helpVisible = false
        }
    }
}
