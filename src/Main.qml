import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 840
    height: 720
    minimumWidth: 680
    minimumHeight: 600
    // Task switchers still read this. The bar itself is drawn below so the type can breathe.
    title: "OmyPocket built for Omarchians with Care"
    flags: Qt.Window | Qt.FramelessWindowHint
    visible: true
    property bool dark: appearance.dark
    color: page

    Material.theme: dark ? Material.Dark : Material.Light
    Material.accent: ink
    Material.foreground: ink
    Material.background: page

    FontLoader { id: outfit; source: "qrc:/fonts/Outfit-Regular.ttf" }
    FontLoader { id: outfitSemi; source: "qrc:/fonts/Outfit-SemiBold.ttf" }
    FontLoader { id: outfitBold; source: "qrc:/fonts/Outfit-Bold.ttf" }
    font.family: outfit.name
    font.pixelSize: 15

    property bool helpVisible: false
    property int tab: 0
    readonly property bool editing: (tab === 0 && (userField.activeFocus || hostField.activeFocus || portField.activeFocus || keyField.activeFocus))
        || (tab === 1 && (ipField.activeFocus || maskField.activeFocus || gatewayField.activeFocus || pingField.activeFocus))
        || (tab === 2 && (rdpNameField.activeFocus || rdpServerField.activeFocus || rdpUserField.activeFocus || rdpDomainField.activeFocus || rdpPasswordField.activeFocus || rdpGeometryField.activeFocus || rdpKeyboardField.activeFocus))
        || (tab === 3 && (vncNameField.activeFocus || vncServerField.activeFocus || vncPasswordField.activeFocus || vncGeometryField.activeFocus || vncCertField.activeFocus))
    readonly property color page: dark ? "#111111" : "#FFFFFF"
    readonly property color ink: dark ? "#EDEDED" : "#141414"
    readonly property color muted: dark ? "#9A9A9A" : "#6E6E6E"
    readonly property color card: dark ? "#161616" : "#FFFFFF"
    readonly property color field: dark ? "#1A1A1A" : "#FFFFFF"
    readonly property color line: dark ? "#333333" : "#E2E2E2"
    readonly property color stroke: dark ? "#444444" : "#C8C8C8"
    readonly property color bar: dark ? "#161616" : "#FFFFFF"
    readonly property color hover: dark ? "#2A2A2A" : "#F0F0F0"
    readonly property color scrim: dark ? "#E6111111" : "#D9FFFFFF"
    readonly property color bad: ink
    readonly property string meteor: dark ? "qrc:/meteor-light.png" : "qrc:/meteor-dark.png"

    function kindName(kind) {
        return kind === "wireless" ? qsTr("Wireless") : qsTr("Wired")
    }

    onTabChanged: {
        // ApplicationWindow is not an Item, so focus lives on its content item.
        contentItem.forceActiveFocus()
        if (tab === 1)
            link.refresh()
        else if (tab === 2)
            rdp.refresh()
        else if (tab === 3)
            vnc.refresh()
    }

    function markFor(state) {
        if (state === "checking")
            return muted
        return ink
    }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !editing; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !editing; onActivated: Qt.quit() }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; enabled: helpVisible; onActivated: win.helpVisible = false }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: (tab === 0 || tab === 2 || tab === 3) && !editing && !helpVisible; onActivated: tab === 0 ? backend.connectAuto() : (tab === 2 ? rdp.connectNow() : vnc.connectNow()) }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; enabled: tab === 0 && !editing && !helpVisible; onActivated: backend.connectUsb() }
    Shortcut { sequence: "W"; context: Qt.ApplicationShortcut; enabled: tab === 0 && !editing && !helpVisible; onActivated: backend.connectWifi() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; enabled: !editing && !helpVisible; onActivated: tab === 0 ? backend.refresh() : (tab === 1 ? link.refresh() : (tab === 2 ? rdp.refresh() : vnc.refresh())) }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; enabled: (tab === 2 || tab === 3) && !editing && !helpVisible; onActivated: tab === 2 ? rdp.save() : vnc.save() }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; enabled: tab === 0 && !editing && !helpVisible; onActivated: backend.copyCommand() }
    Shortcut { sequence: "E"; context: Qt.ApplicationShortcut; enabled: tab === 0 && !helpVisible; onActivated: userField.forceActiveFocus() }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: tab === 0 && !editing && backend.canUndo; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; enabled: tab === 0 && !editing && backend.canRedo; onActivated: backend.redo() }

    component TitleButton: Rectangle {
        id: cap
        property string glyph
        signal activated()
        implicitWidth: 34
        implicitHeight: 26
        radius: 4
        color: hot.containsMouse ? win.hover : "transparent"
        Label {
            anchors.centerIn: parent
            text: cap.glyph
            color: win.ink
            font.family: "sans-serif"
            font.pixelSize: 15
            font.weight: Font.Normal
        }
        MouseArea {
            id: hot
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: cap.activated()
        }
    }

    header: Rectangle {
        id: titleBar
        color: win.bar
        implicitHeight: 44

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: win.line
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            onPressed: win.startSystemMove()
            onDoubleClicked: win.visibility = win.visibility === Window.Maximized ? Window.Windowed : Window.Maximized
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 8
            spacing: 12

            Image {
                source: win.meteor
                Layout.preferredWidth: 22
                Layout.preferredHeight: 22
                Layout.alignment: Qt.AlignVCenter
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
            }
            Label {
                text: "OmyPocket built for Omarchians with Care"
                color: win.ink
                font.family: outfit.name
                font.weight: Font.Normal
                font.pixelSize: 15
                font.letterSpacing: 4.2
                font.wordSpacing: 6
                font.hintingPreference: Font.PreferNoHinting
                renderType: Text.QtRendering
                wrapMode: Text.NoWrap
                maximumLineCount: 1
                elide: Text.ElideNone
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
            }
            RowLayout {
                spacing: 2
                Layout.alignment: Qt.AlignVCenter
                TitleButton { glyph: "–"; onActivated: win.showMinimized() }
                TitleButton {
                    glyph: win.visibility === Window.Maximized ? "❐" : "□"
                    onActivated: win.visibility = win.visibility === Window.Maximized ? Window.Windowed : Window.Maximized
                }
                TitleButton { glyph: "×"; onActivated: Qt.quit() }
            }
        }
    }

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
        border.color: selected ? win.ink : win.line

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

    component ThemeToggle: Rectangle {
        implicitWidth: choices.implicitWidth + 6
        implicitHeight: 30
        radius: 15
        color: win.page
        border.width: 1
        border.color: win.stroke

        Row {
            id: choices
            anchors.centerIn: parent
            spacing: 0

            Rectangle {
                width: Math.max(darkText.implicitWidth, lightText.implicitWidth) + 20
                height: 24
                radius: 12
                color: win.dark ? win.ink : "transparent"
                Label {
                    id: darkText
                    anchors.centerIn: parent
                    text: qsTr("Dark")
                    color: win.dark ? win.page : win.muted
                    font.family: outfit.name
                    font.pixelSize: 12
                    font.weight: Font.Normal
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: appearance.dark = true
                }
            }
            Rectangle {
                width: Math.max(darkText.implicitWidth, lightText.implicitWidth) + 20
                height: 24
                radius: 12
                color: win.dark ? "transparent" : win.ink
                Label {
                    id: lightText
                    anchors.centerIn: parent
                    text: qsTr("Light")
                    color: win.dark ? win.muted : win.page
                    font.family: outfit.name
                    font.pixelSize: 12
                    font.weight: Font.Normal
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: appearance.dark = false
                }
            }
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
            color: win.ink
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
            color: win.field
            border.width: 1
            border.color: win.stroke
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

    // Label sits beside the box so Material's floating placeholder cannot be sliced by the border.
    component FieldLabel: Label {
        color: win.muted
        font.family: outfit.name
        font.pixelSize: 14
        Layout.alignment: Qt.AlignVCenter
        horizontalAlignment: Qt.application.layoutDirection === Qt.RightToLeft ? Text.AlignLeft : Text.AlignRight
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideNone
        wrapMode: Text.NoWrap
    }

    component InkField: TextField {
        id: box
        placeholderText: ""
        color: win.ink
        selectionColor: win.ink
        selectedTextColor: win.color
        font.family: outfit.name
        font.pixelSize: 15
        hoverEnabled: true
        selectByMouse: true
        leftPadding: 12
        rightPadding: 12
        topPadding: 8
        bottomPadding: 8
        topInset: 0
        bottomInset: 0
        leftInset: 0
        rightInset: 0
        implicitHeight: 40
        verticalAlignment: TextInput.AlignVCenter
        background: Rectangle {
            implicitWidth: 120
            implicitHeight: 40
            color: win.field
            radius: Math.min(6, theme.radius)
            border.width: 1
            border.color: box.activeFocus ? win.ink : win.stroke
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

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Row {
                    spacing: 22
                    Layout.alignment: Qt.AlignVCenter
                    TabTitle {
                        title: qsTr("ADB")
                        selected: win.tab === 0
                        onChosen: win.tab = 0
                    }
                    TabTitle {
                        title: qsTr("WiReD")
                        selected: win.tab === 1
                        onChosen: win.tab = 1
                    }
                    TabTitle {
                        title: qsTr("Mstsc")
                        selected: win.tab === 2
                        onChosen: win.tab = 2
                    }
                    TabTitle {
                        title: qsTr("VNC")
                        selected: win.tab === 3
                        onChosen: win.tab = 3
                    }
                }
                Item { Layout.fillWidth: true; Layout.minimumWidth: 12 }
                ThemeToggle { Layout.alignment: Qt.AlignVCenter }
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
                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                        contentItem: Rectangle {
                            implicitWidth: 6
                            radius: 3
                            color: win.stroke
                            opacity: parent.active ? 0.95 : 0.4
                        }
                    }

            ColumnLayout {
                id: column
                width: scroller.width
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    Layout.minimumHeight: 72
                    spacing: 14
                    Item {
                        implicitWidth: 52
                        implicitHeight: 52
                        Layout.preferredWidth: 52
                        Layout.preferredHeight: 52
                        Layout.minimumWidth: 52
                        Layout.minimumHeight: 52
                        Layout.maximumWidth: 52
                        Layout.maximumHeight: 52
                        Layout.alignment: Qt.AlignVCenter
                        clip: true
                        Image {
                            id: hero
                            anchors.fill: parent
                            source: win.meteor
                            fillMode: Image.PreserveAspectFit
                            verticalAlignment: Image.AlignVCenter
                            horizontalAlignment: Image.AlignHCenter
                            smooth: true
                            mipmap: true
                        }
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
                    border.color: backend.route === "none" ? win.line : win.ink

                    RowLayout {
                        id: connectRow
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 12

                        Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: win.field
                            border.width: 1
                            border.color: win.stroke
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
                    selectionColor: win.ink
                    selectedTextColor: win.color
                    font.family: "monospace"
                    font.pixelSize: 13
                    Layout.fillWidth: true
                    // TextEdit inside a layout reports a huge implicit width
                    // unless this is set, which then forces the window wide.
                    Layout.maximumWidth: column.width
                }

                GridLayout {
                    columns: 4
                    columnSpacing: 12
                    rowSpacing: 10
                    Layout.fillWidth: true
                    Layout.maximumWidth: column.width

                    FieldLabel { text: qsTr("User") }
                    InkField {
                        id: userField
                        Layout.fillWidth: true
                        Binding on text {
                            restoreMode: Binding.RestoreNone
                            when: !userField.activeFocus
                            value: backend.user
                        }
                        onTextEdited: backend.user = text
                    }
                    FieldLabel { text: qsTr("Host") }
                    InkField {
                        id: hostField
                        Layout.fillWidth: true
                        Binding on text {
                            restoreMode: Binding.RestoreNone
                            when: !hostField.activeFocus
                            value: backend.host
                        }
                        onTextEdited: backend.host = text
                    }

                    FieldLabel { text: qsTr("Port") }
                    InkField {
                        id: portField
                        Layout.fillWidth: true
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 1; top: 65535 }
                        Binding on text {
                            restoreMode: Binding.RestoreNone
                            when: !portField.activeFocus
                            value: backend.portText
                        }
                        onTextEdited: backend.setPortText(text)
                    }
                    FieldLabel { text: qsTr("Key") }
                    InkField {
                        id: keyField
                        Layout.fillWidth: true
                        Binding on text {
                            restoreMode: Binding.RestoreNone
                            when: !keyField.activeFocus
                            value: backend.identity
                        }
                        onTextEdited: backend.identity = text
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

                Flickable {
                    id: localScroller
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: width
                    contentHeight: localColumn.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                        contentItem: Rectangle {
                            implicitWidth: 6
                            radius: 3
                            color: win.stroke
                            opacity: parent.active ? 0.95 : 0.4
                        }
                    }

                    ColumnLayout {
                        id: localColumn
                        width: localScroller.width
                        spacing: 8
                        readonly property int formLabel: Math.max(ipLabel.implicitWidth, maskLabel.implicitWidth, machineLabel.implicitWidth)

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

                        GridLayout {
                            columns: 4
                            columnSpacing: 12
                            rowSpacing: 10
                            Layout.fillWidth: true
                            Layout.maximumWidth: localColumn.width

                            FieldLabel {
                                id: ipLabel
                                text: qsTr("IP address")
                                Layout.preferredWidth: localColumn.formLabel
                                Layout.minimumWidth: localColumn.formLabel
                            }
                            InkField {
                                id: ipField
                                Layout.columnSpan: 3
                                Layout.fillWidth: true
                                inputMethodHints: Qt.ImhPreferNumbers
                                validator: RegularExpressionValidator { regularExpression: /^(?:[0-9]{1,3}\.){0,3}[0-9]{0,3}$/ }
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !ipField.activeFocus
                                    value: link.address
                                }
                                onTextEdited: link.address = text
                            }

                            FieldLabel {
                                id: maskLabel
                                text: qsTr("Subnet mask")
                                Layout.preferredWidth: localColumn.formLabel
                                Layout.minimumWidth: localColumn.formLabel
                            }
                            InkField {
                                id: maskField
                                Layout.fillWidth: true
                                inputMethodHints: Qt.ImhPreferNumbers
                                validator: RegularExpressionValidator { regularExpression: /^(?:[0-9]{1,3}\.){0,3}[0-9]{0,3}$/ }
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !maskField.activeFocus
                                    value: link.mask
                                }
                                onTextEdited: link.mask = text
                            }
                            FieldLabel { text: qsTr("Gateway") }
                            InkField {
                                id: gatewayField
                                Layout.fillWidth: true
                                inputMethodHints: Qt.ImhPreferNumbers
                                validator: RegularExpressionValidator { regularExpression: /^(?:[0-9]{1,3}\.){0,3}[0-9]{0,3}$/ }
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !gatewayField.activeFocus
                                    value: link.gateway
                                }
                                onTextEdited: link.gateway = text
                            }
                        }

                        Rectangle {
                            radius: theme.radius
                            color: win.card
                            border.width: 1
                            border.color: win.stroke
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
                            FieldLabel {
                                id: machineLabel
                                text: qsTr("Other machine")
                                Layout.preferredWidth: localColumn.formLabel
                                Layout.minimumWidth: localColumn.formLabel
                            }
                            InkField {
                                id: pingField
                                Layout.fillWidth: true
                                inputMethodHints: Qt.ImhPreferNumbers
                                validator: RegularExpressionValidator { regularExpression: /^(?:[0-9]{1,3}\.){0,3}[0-9]{0,3}$/ }
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !pingField.activeFocus
                                    value: link.pingAddress
                                }
                                onTextEdited: link.pingAddress = text
                            }
                            Rectangle {
                                radius: theme.radius
                                color: win.card
                                border.width: 1
                                border.color: win.stroke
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
                            text: qsTr("NetworkManager saves the address. Without it, OmyPocket changes the live address and asks for an administrator.")
                            color: win.muted
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }

                Flickable {
                    id: rdpScroller
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: width
                    contentHeight: rdpColumn.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                        contentItem: Rectangle {
                            implicitWidth: 6
                            radius: 3
                            color: win.stroke
                            opacity: parent.active ? 0.95 : 0.4
                        }
                    }

                    ColumnLayout {
                        id: rdpColumn
                        width: rdpScroller.width
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.minimumHeight: 72
                            spacing: 14
                            Item {
                                implicitWidth: 52
                                implicitHeight: 52
                                Layout.preferredWidth: 52
                                Layout.preferredHeight: 52
                                Layout.minimumWidth: 52
                                Layout.minimumHeight: 52
                                Layout.maximumWidth: 52
                                Layout.maximumHeight: 52
                                Layout.alignment: Qt.AlignVCenter
                                clip: true
                                Image {
                                    anchors.fill: parent
                                    source: win.meteor
                                    fillMode: Image.PreserveAspectFit
                                    verticalAlignment: Image.AlignVCenter
                                    horizontalAlignment: Image.AlignHCenter
                                    smooth: true
                                    mipmap: true
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Label {
                                    text: qsTr("Mstsc")
                                    color: win.ink
                                    font.family: outfitSemi.name
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 28
                                }
                                Label {
                                    text: qsTr("Remote desktop over RDP")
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

                        Rectangle {
                            visible: rdp.state !== "ready"
                            Layout.fillWidth: true
                            radius: theme.radius
                            color: win.card
                            border.width: 1
                            border.color: win.line
                            implicitHeight: depRow.implicitHeight + 24

                            RowLayout {
                                id: depRow
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 12

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label {
                                        text: rdp.state === "missing"
                                            ? qsTr("FreeRDP is not installed")
                                            : (rdp.installing ? qsTr("Installing FreeRDP…") : qsTr("Checking FreeRDP…"))
                                        color: win.ink
                                        font.family: outfitSemi.name
                                        font.weight: Font.DemiBold
                                        font.pixelSize: 15
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }
                                }
                                Rectangle {
                                    visible: rdp.state === "missing" && !rdp.installing
                                    radius: theme.radius
                                    color: win.card
                                    border.width: 1
                                    border.color: win.stroke
                                    implicitWidth: installText.implicitWidth + 28
                                    implicitHeight: installText.implicitHeight + 14
                                    Label {
                                        id: installText
                                        anchors.centerIn: parent
                                        text: qsTr("Install")
                                        color: win.ink
                                        font.family: outfitSemi.name
                                        font.weight: Font.DemiBold
                                        font.pixelSize: 14
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: rdp.install()
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("Saved connections")
                                color: win.muted
                                font.pixelSize: 13
                                Layout.fillWidth: true
                            }
                            Label {
                                text: qsTr("New")
                                color: win.ink
                                font.pixelSize: 13
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: rdp.newConnection()
                                }
                            }
                        }

                        Column {
                            id: rdpList
                            Layout.fillWidth: true
                            spacing: 8
                            Repeater {
                                model: rdp.connections
                                delegate: Rectangle {
                                    required property var modelData
                                    required property int index
                                    width: rdpList.width
                                    height: rdpBody.implicitHeight + 28
                                    radius: theme.radius
                                    color: win.card
                                    border.width: rdp.index === index ? 2 : 1
                                    border.color: rdp.index === index ? win.ink : win.line

                                    RowLayout {
                                        id: rdpBody
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 14
                                        spacing: 8

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Label {
                                                text: modelData.name !== "" ? modelData.name : modelData.server
                                                color: win.ink
                                                font.pixelSize: 16
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                            Label {
                                                text: modelData.username !== "" ? modelData.username + "@" + modelData.server : modelData.server
                                                color: win.muted
                                                font.pixelSize: 13
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }
                                        Label {
                                            text: "✕"
                                            color: win.muted
                                            font.pixelSize: 14
                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: rdp.remove(index)
                                            }
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: rdp.select(index)
                                    }
                                }
                            }
                        }

                        GridLayout {
                            columns: 4
                            columnSpacing: 12
                            rowSpacing: 10
                            Layout.fillWidth: true
                            Layout.maximumWidth: rdpColumn.width

                            FieldLabel { text: qsTr("Name") }
                            InkField {
                                id: rdpNameField
                                Layout.fillWidth: true
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !rdpNameField.activeFocus
                                    value: rdp.name
                                }
                                onTextEdited: rdp.name = text
                            }
                            FieldLabel { text: qsTr("Server") }
                            InkField {
                                id: rdpServerField
                                Layout.fillWidth: true
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !rdpServerField.activeFocus
                                    value: rdp.server
                                }
                                onTextEdited: rdp.server = text
                            }

                            FieldLabel { text: qsTr("Username") }
                            InkField {
                                id: rdpUserField
                                Layout.fillWidth: true
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !rdpUserField.activeFocus
                                    value: rdp.username
                                }
                                onTextEdited: rdp.username = text
                            }
                            FieldLabel { text: qsTr("Domain") }
                            InkField {
                                id: rdpDomainField
                                Layout.fillWidth: true
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !rdpDomainField.activeFocus
                                    value: rdp.domain
                                }
                                onTextEdited: rdp.domain = text
                            }

                            FieldLabel { text: qsTr("Password") }
                            InkField {
                                id: rdpPasswordField
                                Layout.fillWidth: true
                                echoMode: TextInput.Password
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !rdpPasswordField.activeFocus
                                    value: rdp.password
                                }
                                onTextEdited: rdp.password = text
                            }
                            FieldLabel { text: qsTr("Resolution") }
                            InkField {
                                id: rdpGeometryField
                                Layout.fillWidth: true
                                placeholderText: "1920x1080"
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !rdpGeometryField.activeFocus
                                    value: rdp.geometry
                                }
                                onTextEdited: rdp.geometry = text
                            }

                            FieldLabel { text: qsTr("Keyboard layout") }
                            InkField {
                                id: rdpKeyboardField
                                Layout.fillWidth: true
                                placeholderText: "en-us"
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !rdpKeyboardField.activeFocus
                                    value: rdp.keyboard
                                }
                                onTextEdited: rdp.keyboard = text
                            }
                            FieldLabel { text: qsTr("Full screen") }
                            Switch {
                                id: rdpFullscreen
                                checked: rdp.fullscreen
                                onToggled: rdp.fullscreen = checked
                                Layout.alignment: Qt.AlignVCenter
                                Material.accent: win.ink
                            }
                        }

                        Label {
                            text: qsTr("Leave the password empty to be asked for it.")
                            color: win.muted
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: rdpConnectRow.implicitHeight + 24
                            radius: theme.radius
                            color: win.card
                            border.width: rdp.canConnect ? 2 : 1
                            border.color: rdp.canConnect ? win.ink : win.line
                            opacity: rdp.installing ? 0.45 : 1

                            RowLayout {
                                id: rdpConnectRow
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 12

                                Rectangle {
                                    radius: Math.min(4, theme.radius)
                                    color: win.field
                                    border.width: 1
                                    border.color: win.stroke
                                    implicitWidth: rdpSpaceText.implicitWidth + 20
                                    implicitHeight: rdpSpaceText.implicitHeight + 12
                                    Label {
                                        id: rdpSpaceText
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
                                        text: qsTr("Space opens the remote desktop")
                                        color: win.muted
                                        font.pixelSize: 13
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                enabled: !rdp.installing
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: rdp.connectNow()
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Rectangle {
                                radius: theme.radius
                                color: win.card
                                border.width: 1
                                border.color: win.stroke
                                implicitWidth: saveText.implicitWidth + 28
                                implicitHeight: saveText.implicitHeight + 14
                                Label {
                                    id: saveText
                                    anchors.centerIn: parent
                                    text: qsTr("Save")
                                    color: win.ink
                                    font.family: outfitSemi.name
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 14
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: rdp.save()
                                }
                            }
                            Label {
                                text: rdp.error !== "" ? rdp.error : rdp.notice
                                visible: text !== ""
                                color: win.ink
                                font.pixelSize: 14
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 10
                            KeyHint { key: "Space"; action: qsTr("Connect") }
                            KeyHint { key: "S"; action: qsTr("Save") }
                            KeyHint { key: "R"; action: qsTr("Check again") }
                            KeyHint { key: "?"; action: qsTr("Show shortcuts") }
                        }
                    }
                }

                Flickable {
                    id: vncScroller
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: width
                    contentHeight: vncColumn.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                        contentItem: Rectangle {
                            implicitWidth: 6
                            radius: 3
                            color: win.stroke
                            opacity: parent.active ? 0.95 : 0.4
                        }
                    }

                    ColumnLayout {
                        id: vncColumn
                        width: vncScroller.width
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.minimumHeight: 72
                            spacing: 14
                            Item {
                                implicitWidth: 52
                                implicitHeight: 52
                                Layout.preferredWidth: 52
                                Layout.preferredHeight: 52
                                Layout.minimumWidth: 52
                                Layout.minimumHeight: 52
                                Layout.maximumWidth: 52
                                Layout.maximumHeight: 52
                                Layout.alignment: Qt.AlignVCenter
                                clip: true
                                Image {
                                    anchors.fill: parent
                                    source: win.meteor
                                    fillMode: Image.PreserveAspectFit
                                    verticalAlignment: Image.AlignVCenter
                                    horizontalAlignment: Image.AlignHCenter
                                    smooth: true
                                    mipmap: true
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Label {
                                    text: qsTr("VNC")
                                    color: win.ink
                                    font.family: outfitSemi.name
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 28
                                }
                                Label {
                                    text: qsTr("Remote desktop over VNC")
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

                        Rectangle {
                            visible: vnc.state !== "ready"
                            Layout.fillWidth: true
                            radius: theme.radius
                            color: win.card
                            border.width: 1
                            border.color: win.line
                            implicitHeight: vncDepRow.implicitHeight + 24

                            RowLayout {
                                id: vncDepRow
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 12

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label {
                                        text: vnc.state === "missing"
                                            ? qsTr("TigerVNC is not installed")
                                            : (vnc.installing ? qsTr("Installing TigerVNC…") : qsTr("Checking TigerVNC…"))
                                        color: win.ink
                                        font.family: outfitSemi.name
                                        font.weight: Font.DemiBold
                                        font.pixelSize: 15
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }
                                }
                                Rectangle {
                                    visible: vnc.state === "missing" && !vnc.installing
                                    radius: theme.radius
                                    color: win.card
                                    border.width: 1
                                    border.color: win.stroke
                                    implicitWidth: vncInstallText.implicitWidth + 28
                                    implicitHeight: vncInstallText.implicitHeight + 14
                                    Label {
                                        id: vncInstallText
                                        anchors.centerIn: parent
                                        text: qsTr("Install")
                                        color: win.ink
                                        font.family: outfitSemi.name
                                        font.weight: Font.DemiBold
                                        font.pixelSize: 14
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: vnc.install()
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("Saved connections")
                                color: win.muted
                                font.pixelSize: 13
                                Layout.fillWidth: true
                            }
                            Label {
                                text: qsTr("New")
                                color: win.ink
                                font.pixelSize: 13
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: vnc.newConnection()
                                }
                            }
                        }

                        Column {
                            id: vncList
                            Layout.fillWidth: true
                            spacing: 8
                            Repeater {
                                model: vnc.connections
                                delegate: Rectangle {
                                    required property var modelData
                                    required property int index
                                    width: vncList.width
                                    height: vncBody.implicitHeight + 28
                                    radius: theme.radius
                                    color: win.card
                                    border.width: vnc.index === index ? 2 : 1
                                    border.color: vnc.index === index ? win.ink : win.line

                                    RowLayout {
                                        id: vncBody
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 14
                                        spacing: 8

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Label {
                                                text: modelData.name !== "" ? modelData.name : modelData.server
                                                color: win.ink
                                                font.pixelSize: 16
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                            Label {
                                                text: modelData.server
                                                color: win.muted
                                                font.pixelSize: 13
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }
                                        Label {
                                            text: "✕"
                                            color: win.muted
                                            font.pixelSize: 14
                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: vnc.remove(index)
                                            }
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: vnc.select(index)
                                    }
                                }
                            }
                        }

                        GridLayout {
                            columns: 4
                            columnSpacing: 12
                            rowSpacing: 10
                            Layout.fillWidth: true
                            Layout.maximumWidth: vncColumn.width

                            FieldLabel { text: qsTr("Name") }
                            InkField {
                                id: vncNameField
                                Layout.fillWidth: true
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !vncNameField.activeFocus
                                    value: vnc.name
                                }
                                onTextEdited: vnc.name = text
                            }
                            FieldLabel { text: qsTr("Server") }
                            InkField {
                                id: vncServerField
                                Layout.fillWidth: true
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !vncServerField.activeFocus
                                    value: vnc.server
                                }
                                onTextEdited: vnc.server = text
                            }

                            FieldLabel { text: qsTr("Password") }
                            InkField {
                                id: vncPasswordField
                                Layout.fillWidth: true
                                echoMode: TextInput.Password
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !vncPasswordField.activeFocus
                                    value: vnc.password
                                }
                                onTextEdited: vnc.password = text
                            }
                            FieldLabel { text: qsTr("Resolution") }
                            InkField {
                                id: vncGeometryField
                                Layout.fillWidth: true
                                placeholderText: "1920x1080"
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !vncGeometryField.activeFocus
                                    value: vnc.geometry
                                }
                                onTextEdited: vnc.geometry = text
                            }

                            FieldLabel { text: qsTr("Certificate") }
                            InkField {
                                id: vncCertField
                                Layout.fillWidth: true
                                placeholderText: qsTr("none")
                                Binding on text {
                                    restoreMode: Binding.RestoreNone
                                    when: !vncCertField.activeFocus
                                    value: vnc.cert
                                }
                                onTextEdited: vnc.cert = text
                            }
                            FieldLabel { text: qsTr("Full screen") }
                            Switch {
                                id: vncFullscreen
                                checked: vnc.fullscreen
                                onToggled: vnc.fullscreen = checked
                                Layout.alignment: Qt.AlignVCenter
                                Material.accent: win.ink
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Rectangle {
                                radius: theme.radius
                                color: win.card
                                border.width: 1
                                border.color: win.stroke
                                implicitWidth: vncImportText.implicitWidth + 28
                                implicitHeight: vncImportText.implicitHeight + 14
                                Label {
                                    id: vncImportText
                                    anchors.centerIn: parent
                                    text: qsTr("Import certificate")
                                    color: win.ink
                                    font.family: outfitSemi.name
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 14
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: vncImportDialog.open()
                                }
                            }
                            Rectangle {
                                radius: theme.radius
                                color: win.card
                                border.width: 1
                                border.color: win.stroke
                                implicitWidth: vncExportText.implicitWidth + 28
                                implicitHeight: vncExportText.implicitHeight + 14
                                Label {
                                    id: vncExportText
                                    anchors.centerIn: parent
                                    text: qsTr("Export certificate")
                                    color: win.ink
                                    font.family: outfitSemi.name
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 14
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: vncExportDialog.open()
                                }
                            }
                        }

                        Label {
                            text: qsTr("Leave the password empty to be asked for it.")
                            color: win.muted
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: vncConnectRow.implicitHeight + 24
                            radius: theme.radius
                            color: win.card
                            border.width: vnc.canConnect ? 2 : 1
                            border.color: vnc.canConnect ? win.ink : win.line
                            opacity: vnc.installing ? 0.45 : 1

                            RowLayout {
                                id: vncConnectRow
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 12

                                Rectangle {
                                    radius: Math.min(4, theme.radius)
                                    color: win.field
                                    border.width: 1
                                    border.color: win.stroke
                                    implicitWidth: vncSpaceText.implicitWidth + 20
                                    implicitHeight: vncSpaceText.implicitHeight + 12
                                    Label {
                                        id: vncSpaceText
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
                                        text: qsTr("Space opens the remote desktop")
                                        color: win.muted
                                        font.pixelSize: 13
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                enabled: !vnc.installing
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: vnc.connectNow()
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Rectangle {
                                radius: theme.radius
                                color: win.card
                                border.width: 1
                                border.color: win.stroke
                                implicitWidth: vncSaveText.implicitWidth + 28
                                implicitHeight: vncSaveText.implicitHeight + 14
                                Label {
                                    id: vncSaveText
                                    anchors.centerIn: parent
                                    text: qsTr("Save")
                                    color: win.ink
                                    font.family: outfitSemi.name
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 14
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: vnc.save()
                                }
                            }
                            Label {
                                text: vnc.error !== "" ? vnc.error : vnc.notice
                                visible: text !== ""
                                color: win.ink
                                font.pixelSize: 14
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 10
                            KeyHint { key: "Space"; action: qsTr("Connect") }
                            KeyHint { key: "S"; action: qsTr("Save") }
                            KeyHint { key: "R"; action: qsTr("Check again") }
                            KeyHint { key: "?"; action: qsTr("Show shortcuts") }
                        }

                        FileDialog {
                            id: vncImportDialog
                            title: qsTr("Import certificate")
                            fileMode: FileDialog.OpenFile
                            nameFilters: [qsTr("Certificates") + " (*.pem *.crt *.cer)"]
                            onAccepted: {
                                vnc.importCertificate(selectedFile)
                                vnc.cert = String(selectedFile).split("/").pop()
                            }
                        }

                        FileDialog {
                            id: vncExportDialog
                            title: qsTr("Export certificate")
                            fileMode: FileDialog.SaveFile
                            nameFilters: [qsTr("Certificates") + " (*.pem *.crt *.cer)"]
                            onAccepted: vnc.exportCertificate(vnc.cert, selectedFile)
                        }
                    }
                }
            }
        }

        HelpOverlay {
            anchors.fill: parent
            open: win.helpVisible
            ink: win.ink
            card: win.card
            field: win.field
            line: win.line
            stroke: win.stroke
            scrim: win.scrim
            onClose: win.helpVisible = false
        }
    }

    // Thin edges keep a frameless window resizable. They sit above the page and do not take clicks from the title text.
    MouseArea {
        z: 40
        parent: win.contentItem
        width: 5
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        cursorShape: Qt.SizeHorCursor
        onPressed: win.startSystemResize(Qt.LeftEdge)
    }
    MouseArea {
        z: 40
        parent: win.contentItem
        width: 5
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        cursorShape: Qt.SizeHorCursor
        onPressed: win.startSystemResize(Qt.RightEdge)
    }
    MouseArea {
        z: 40
        parent: win.contentItem
        height: 5
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        cursorShape: Qt.SizeVerCursor
        onPressed: win.startSystemResize(Qt.TopEdge)
    }
    MouseArea {
        z: 40
        parent: win.contentItem
        height: 5
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        cursorShape: Qt.SizeVerCursor
        onPressed: win.startSystemResize(Qt.BottomEdge)
    }
}
