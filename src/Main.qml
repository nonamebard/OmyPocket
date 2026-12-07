import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 840
    height: 720
    minimumWidth: 680
    minimumHeight: 600
    visible: true
    title: "Pocket"
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    FontLoader { id: outfit; source: "qrc:/fonts/Outfit-Regular.ttf" }
    FontLoader { id: outfitSemi; source: "qrc:/fonts/Outfit-SemiBold.ttf" }

    property bool helpVisible: false
    property int tab: 0
    readonly property bool editing: (tab === 0 && (userField.activeFocus || hostField.activeFocus || portField.activeFocus || keyField.activeFocus))
        || (tab === 1 && (ipField.activeFocus || maskField.activeFocus || gatewayField.activeFocus || pingField.activeFocus))

    function kindName(kind) {
        return kind === "wireless" ? qsTr("Wireless") : qsTr("Wired")
    }

    onTabChanged: {
        forceActiveFocus()
        if (tab === 1)
            link.refresh()
    }
    readonly property color ink: "#f4f4f5"
    readonly property color muted: "#9a9aa3"
    readonly property color card: "#16161a"
    readonly property color line: "#2c2c32"
    readonly property color bad: "#ff7a70"

    function markFor(state) {
        if (state === "ready" || state === "open")
            return theme.accent
        if (state === "checking")
            return muted
        return bad
    }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !editing; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !editing; onActivated: Qt.quit() }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; enabled: helpVisible; onActivated: win.helpVisible = false }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: tab === 0 && !editing && !helpVisible; onActivated: backend.connectAuto() }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; enabled: tab === 0 && !editing && !helpVisible; onActivated: backend.connectUsb() }
    Shortcut { sequence: "W"; context: Qt.ApplicationShortcut; enabled: tab === 0 && !editing && !helpVisible; onActivated: backend.connectWifi() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; enabled: !editing && !helpVisible; onActivated: tab === 0 ? backend.refresh() : link.refresh() }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; enabled: tab === 0 && !editing && !helpVisible; onActivated: backend.copyCommand() }
    Shortcut { sequence: "E"; context: Qt.ApplicationShortcut; enabled: tab === 0 && !helpVisible; onActivated: userField.forceActiveFocus() }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: tab === 0 && !editing && backend.canUndo; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; enabled: tab === 0 && !editing && backend.canRedo; onActivated: backend.redo() }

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
        border.color: selected ? theme.accent : win.line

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

    component TabTitle: Item {
        property string title
        property bool selected
        signal chosen()
        implicitWidth: caption.implicitWidth + 2
        implicitHeight: caption.implicitHeight + 10
        Label {
            id: caption
            text: title
            color: selected ? win.ink : win.muted
            font.pixelSize: 15
            font.bold: selected
        }
        Rectangle {
            anchors.left: caption.left
            anchors.right: caption.right
            anchors.top: caption.bottom
            anchors.topMargin: 4
            height: 2
            color: theme.accent
            visible: selected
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
            color: "#222228"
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

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 8

            Row {
                spacing: 22
                TabTitle {
                    title: qsTr("Phone")
                    selected: win.tab === 0
                    onChosen: win.tab = 0
                }
                TabTitle {
                    title: qsTr("WiReD")
                    selected: win.tab === 1
                    onChosen: win.tab = 1
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: win.tab

                Flickable {
                    id: scroller
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: width
                    contentHeight: column.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: column
                width: scroller.width
                spacing: 8

                Label {
                    text: "Pocket"
                    color: win.ink
                    font.pixelSize: 28
                    font.bold: true
                }
                Label {
                    text: qsTr("SSH into your Android phone")
                    color: win.muted
                    font.pixelSize: 15
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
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
                    border.color: backend.route === "none" ? win.line : theme.accent

                    RowLayout {
                        id: connectRow
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 12

                        Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: theme.accent
                            implicitWidth: spaceText.implicitWidth + 20
                            implicitHeight: spaceText.implicitHeight + 12
                            Label {
                                id: spaceText
                                anchors.centerIn: parent
                                text: "Space"
                                color: theme.accentForeground
                                font.pixelSize: 14
                                font.bold: true
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: qsTr("Connect")
                                color: win.ink
                                font.pixelSize: 18
                                font.bold: true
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
                            Material.roundedScale: theme.radius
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
                            Material.roundedScale: theme.radius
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
                            Material.roundedScale: theme.radius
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
                            Material.roundedScale: theme.radius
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
                    color: backend.error !== "" ? win.bad : theme.accent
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

                Flickable {
                    id: localScroller
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: width
                    contentHeight: localColumn.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    ColumnLayout {
                        id: localColumn
                        width: localScroller.width
                        spacing: 8

                        Label {
                            text: qsTr("WiReD")
                            color: win.ink
                            font.family: outfitSemi.name
                            font.weight: Font.DemiBold
                            font.pixelSize: 28
                        }
                        Label {
                            text: qsTr("PC to PC direct connection")
                            color: win.muted
                            font.family: outfit.name
                            font.pixelSize: 12
                            font.capitalization: Font.AllUppercase
                            font.letterSpacing: 1.8
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Label {
                            text: qsTr("Set a static address on this computer.")
                            color: win.muted
                            font.pixelSize: 15
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("Interface")
                                color: win.muted
                                font.pixelSize: 13
                                Layout.fillWidth: true
                            }
                            Label {
                                text: qsTr("Check again")
                                color: win.ink
                                font.pixelSize: 13
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: link.refresh()
                                }
                            }
                        }

                        Label {
                            visible: link.interfaces.length === 0
                            text: qsTr("No network interface")
                            color: win.bad
                            font.pixelSize: 14
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Column {
                            id: nicColumn
                            Layout.fillWidth: true
                            spacing: 8
                            Repeater {
                                model: link.interfaces
                                delegate: Rectangle {
                                    required property var modelData
                                    required property int index
                                    width: nicColumn.width
                                    height: nicBody.implicitHeight + 28
                                    radius: theme.radius
                                    color: win.card
                                    border.width: link.index === index ? 2 : 1
                                    border.color: link.index === index ? win.ink : win.line

                                    Column {
                                        id: nicBody
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 14
                                        spacing: 4
                                        Row {
                                            spacing: 8
                                            Rectangle {
                                                width: 8
                                                height: 8
                                                radius: 4
                                                anchors.verticalCenter: parent.verticalCenter
                                                color: modelData.address === "" ? win.muted : win.ink
                                            }
                                            Label {
                                                text: modelData.name
                                                color: win.ink
                                                font.pixelSize: 16
                                            }
                                        }
                                        Label {
                                            width: nicBody.width
                                            text: modelData.address === "" ? win.kindName(modelData.kind)
                                                                            : modelData.address + " · " + win.kindName(modelData.kind)
                                            color: win.muted
                                            font.pixelSize: 13
                                            wrapMode: Text.WordWrap
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: link.index = index
                                    }
                                }
                            }
                        }

                        TextField {
                            id: ipField
                            placeholderText: qsTr("IP address")
                            Material.roundedScale: theme.radius
                            Layout.fillWidth: true
                            selectByMouse: true
                            inputMethodHints: Qt.ImhPreferNumbers
                            validator: RegularExpressionValidator { regularExpression: /^(?:[0-9]{1,3}\.){0,3}[0-9]{0,3}$/ }
                            Binding on text {
                                when: !ipField.activeFocus
                                value: link.address
                            }
                            onTextEdited: link.address = text
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            TextField {
                                id: maskField
                                placeholderText: qsTr("Subnet mask")
                                Material.roundedScale: theme.radius
                                Layout.fillWidth: true
                                selectByMouse: true
                                inputMethodHints: Qt.ImhPreferNumbers
                                validator: RegularExpressionValidator { regularExpression: /^(?:[0-9]{1,3}\.){0,3}[0-9]{0,3}$/ }
                                Binding on text {
                                    when: !maskField.activeFocus
                                    value: link.mask
                                }
                                onTextEdited: link.mask = text
                            }
                            TextField {
                                id: gatewayField
                                placeholderText: qsTr("Gateway")
                                Material.roundedScale: theme.radius
                                Layout.fillWidth: true
                                selectByMouse: true
                                inputMethodHints: Qt.ImhPreferNumbers
                                validator: RegularExpressionValidator { regularExpression: /^(?:[0-9]{1,3}\.){0,3}[0-9]{0,3}$/ }
                                Binding on text {
                                    when: !gatewayField.activeFocus
                                    value: link.gateway
                                }
                                onTextEdited: link.gateway = text
                            }
                        }

                        Rectangle {
                            radius: theme.radius
                            color: "transparent"
                            border.width: 1
                            border.color: win.ink
                            opacity: link.applying || link.index < 0 ? 0.45 : 1
                            implicitWidth: applyText.implicitWidth + 28
                            implicitHeight: applyText.implicitHeight + 14
                            Label {
                                id: applyText
                                anchors.centerIn: parent
                                text: qsTr("Apply")
                                color: win.ink
                                font.family: outfitSemi.name
                                font.weight: Font.DemiBold
                                font.pixelSize: 14
                            }
                            MouseArea {
                                anchors.fill: parent
                                enabled: !link.applying && link.index >= 0
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: link.apply()
                            }
                        }

                        Label {
                            text: link.addressError !== "" ? link.addressError : link.addressNotice
                            visible: text !== ""
                            color: win.ink
                            font.pixelSize: 14
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            TextField {
                                id: pingField
                                placeholderText: qsTr("Other machine")
                                Material.roundedScale: theme.radius
                                Layout.fillWidth: true
                                selectByMouse: true
                                inputMethodHints: Qt.ImhPreferNumbers
                                validator: RegularExpressionValidator { regularExpression: /^(?:[0-9]{1,3}\.){0,3}[0-9]{0,3}$/ }
                                Binding on text {
                                    when: !pingField.activeFocus
                                    value: link.pingAddress
                                }
                                onTextEdited: link.pingAddress = text
                            }
                            Rectangle {
                                radius: theme.radius
                                color: win.card
                                border.width: 1
                                border.color: win.ink
                                opacity: link.pinging ? 0.45 : 1
                                implicitWidth: pingText.implicitWidth + 28
                                implicitHeight: pingText.implicitHeight + 14
                                Label {
                                    id: pingText
                                    anchors.centerIn: parent
                                    text: qsTr("Ping")
                                    color: win.ink
                                    font.family: outfitSemi.name
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    enabled: !link.pinging
                                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: link.ping()
                                }
                            }
                        }

                        Label {
                            text: link.pingError !== "" ? link.pingError : link.pingNotice
                            visible: text !== ""
                            color: win.ink
                            font.pixelSize: 14
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Label {
                            text: qsTr("NetworkManager saves the address. Without it, Pocket changes the live address and asks for an administrator.")
                            color: win.muted
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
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
