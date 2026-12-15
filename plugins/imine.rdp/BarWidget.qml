import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Rdp.js" as Rdp
import "Vnc.js" as Vnc

BarWidget {
  id: root
  moduleName: "imine.rdp"
  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  // The saved connections are two encrypted files owned by the OmyPocket app
  // (rdp.json and vnc.json); the plugin reads and writes them through the app's
  // CLI so it never needs the key and passwords never sit in a plain file.
  property var rdpConnections: []
  property var vncConnections: []
  property string currentType: "rdp"

  // The connection being edited in the form (fields for both types live here;
  // only the relevant ones are shown).
  property string draftName: ""
  property string draftServer: ""
  property string draftUsername: ""
  property string draftDomain: ""
  property string draftPassword: ""
  property string draftGeometry: ""
  property bool draftFullscreen: false
  property string draftKeyboard: ""
  property string draftCert: ""
  property bool passwordRevealed: false
  property bool connectAttempted: false
  property string connectError: ""
  property var pendingConnect: null

  property bool popupOpen: false
  property bool formOpen: false
  property int editingIndex: -1
  property int connectAfterImport: -1

  Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  function close() { popupOpen = false }

  function reloadConnections() {
    rdpExportProc.running = true
    vncExportProc.running = true
  }

  function writeConnections() {
    if (currentType === "vnc") {
      vncImportProc.payload = Vnc.serializeConnections(vncConnections)
      vncImportProc.stdinEnabled = true
      vncImportProc.running = true
    } else {
      rdpImportProc.payload = Rdp.serializeConnections(rdpConnections)
      rdpImportProc.stdinEnabled = true
      rdpImportProc.running = true
    }
  }

  // Read the encrypted connections through the app CLI (JSON on stdout).
  Process {
    id: rdpExportProc
    command: ["omypocket", "rdp", "export"]
    stdout: StdioCollector {
      waitForEnd: true
      onStreamFinished: { root.rdpConnections = Rdp.parseConnections(text || "") }
    }
  }

  Process {
    id: vncExportProc
    command: ["omypocket", "vnc", "export"]
    stdout: StdioCollector {
      waitForEnd: true
      onStreamFinished: { root.vncConnections = Vnc.parseConnections(text || "") }
    }
  }

  // Write them back the same way; JSON goes over stdin so passwords stay out
  // of argv (and out of the process list).
  Process {
    id: rdpImportProc
    command: ["omypocket", "rdp", "import"]
    property string payload: ""
    stdinEnabled: false
    onStarted: {
      if (stdinEnabled) { write(payload); stdinEnabled = false }
    }
  }

  Process {
    id: vncImportProc
    command: ["omypocket", "vnc", "import"]
    property string payload: ""
    stdinEnabled: false
    onStarted: {
      if (stdinEnabled) { write(payload); stdinEnabled = false }
    }
    onExited: function(exitCode, exitStatus) {
      // Connecting an unsaved VNC draft persists it first (VNC launches by
      // index), then connects once the import has landed on disk.
      if (root.connectAfterImport >= 0) {
        var idx = root.connectAfterImport
        root.connectAfterImport = -1
        if (idx >= 0 && idx < root.vncConnections.length)
          root.connectConn(idx, root.vncConnections[idx])
      }
    }
  }

  // Pre-flight: check the port answers before launching, so a closed port is
  // reported in the form instead of failing silently.
  Process {
    id: rdpReachableProc
    onExited: function(exitCode, exitStatus) {
      if (exitCode === 0) root.launchRdp(root.pendingConnect)
      else root.connectError = strings.t("error.connect").arg(Rdp.serverWithPort(root.pendingConnect))
    }
  }

  Process {
    id: vncReachableProc
    onExited: function(exitCode, exitStatus) {
      if (exitCode === 0) root.launchVnc(root.pendingConnect)
      else root.connectError = strings.t("error.connect").arg(Vnc.serverWithPort(root.pendingConnect))
    }
  }

  function currentDraft() {
    return {
      name: draftName,
      server: draftServer,
      username: draftUsername,
      domain: draftDomain,
      password: draftPassword,
      geometry: draftGeometry,
      fullscreen: draftFullscreen,
      keyboard: draftKeyboard,
      cert: draftCert
    }
  }

  function serverOk() { return currentType === "vnc" ? Vnc.isValidServer(draftServer) : Rdp.isValidServer(draftServer) }

  function launchRdp(c) {
    var argv = Rdp.buildArgs(c)
    // Without a password, FreeRDP prompts for it on the terminal.
    if (Rdp.needsTerminal(c))
      argv = ["omarchy", "launch", "terminal", "--"].concat(argv)
    Util.execArgv(argv)
    popupOpen = false
  }

  function launchVnc(pending) {
    // The app owns the VNC launch (password obfuscation); call it by index.
    Util.execArgv(["omypocket", "vnc", "connect", String(pending.index)])
    popupOpen = false
  }

  function connectConn(index, conn) {
    var c = currentType === "vnc" ? Vnc.normalizeConn(conn) : Rdp.normalizeConn(conn)
    var ok = currentType === "vnc" ? Vnc.isValidConn(c) : Rdp.isValidConn(c)
    if (!ok) return
    connectError = ""
    pendingConnect = { index: index, name: c.name, server: c.server, username: c.username || "", domain: c.domain || "", password: c.password, geometry: c.geometry, fullscreen: c.fullscreen, keyboard: c.keyboard || "", cert: c.cert || "" }
    if (currentType === "vnc") {
      vncReachableProc.command = ["omypocket", "vnc", "reachable", c.server]
      vncReachableProc.running = true
    } else {
      rdpReachableProc.command = ["omypocket", "rdp", "reachable", c.server]
      rdpReachableProc.running = true
    }
  }

  function connectDraft() {
    connectAttempted = true
    if (!serverOk()) return
    if (currentType === "vnc" && editingIndex < 0) {
      // VNC launches by index in the saved file, so an unsaved draft must be
      // persisted first. Append it, then connect once the import completes.
      var c = Vnc.normalizeConn(currentDraft())
      if (!Vnc.isValidConn(c)) return
      var vlist = vncConnections.slice()
      vlist.push(c)
      vncConnections = vlist
      editingIndex = vlist.length - 1
      connectAfterImport = vlist.length - 1
      writeConnections()
      return
    }
    connectConn(editingIndex, currentDraft())
  }

  function saveDraft() {
    var c = currentType === "vnc" ? Vnc.normalizeConn(currentDraft()) : Rdp.normalizeConn(currentDraft())
    var ok = currentType === "vnc" ? Vnc.isValidConn(c) : Rdp.isValidConn(c)
    if (!ok) return
    if (currentType === "vnc") {
      var vlist = vncConnections.slice()
      if (editingIndex >= 0 && editingIndex < vlist.length) vlist[editingIndex] = c
      else vlist.push(c)
      vncConnections = vlist
    } else {
      var rlist = rdpConnections.slice()
      if (editingIndex >= 0 && editingIndex < rlist.length) rlist[editingIndex] = c
      else rlist.push(c)
      rdpConnections = rlist
    }
    writeConnections()
    showList()
  }

  function deleteConn(index) {
    if (currentType === "vnc") {
      if (index < 0 || index >= vncConnections.length) return
      var vlist = vncConnections.slice()
      vlist.splice(index, 1)
      vncConnections = vlist
    } else {
      if (index < 0 || index >= rdpConnections.length) return
      var rlist = rdpConnections.slice()
      rlist.splice(index, 1)
      rdpConnections = rlist
    }
    writeConnections()
  }

  function openForm(index) {
    editingIndex = index
    var list = currentType === "vnc" ? vncConnections : rdpConnections
    var c = (index >= 0 && index < list.length) ? list[index] : (currentType === "vnc" ? Vnc.blank() : Rdp.blank())
    draftName = c.name
    draftServer = c.server
    draftUsername = c.username || ""
    draftDomain = c.domain || ""
    draftPassword = c.password
    draftGeometry = c.geometry
    draftFullscreen = c.fullscreen
    draftKeyboard = c.keyboard || ""
    draftCert = c.cert || ""
    passwordRevealed = false
    connectAttempted = false
    connectError = ""
    formOpen = true
  }

  function showList() {
    formOpen = false
    editingIndex = -1
  }

  function switchType(type) {
    currentType = type
    showList()
  }

  Component.onCompleted: {
    reloadConnections()
  }

  // Bar icon: a monitor with "RDP" inside, wider than a normal glyph slot so
  // the letters stay readable.
  Item {
    id: button
    readonly property color fg: root.bar ? root.bar.barForeground : Commons.Color.foreground
    property bool down: false

    implicitWidth: Math.round(root.barSize * 0.85)
    implicitHeight: root.barSize

    // Held down, the icon gives a little.
    scale: down ? 0.92 : 1
    transformOrigin: Item.Center
    Behavior on scale {
      NumberAnimation { duration: Style.duration(160); easing.type: Easing.Bezier; easing.bezierCurve: Style.easeOut }
    }

    Item {
      id: gfx
      anchors.centerIn: parent
      width: screen.width
      height: screen.height + stand.height + base.height

      Rectangle {
        id: screen
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.round(root.barSize * 0.78)
        height: Math.round(root.barSize * 0.46)
        radius: Math.max(1, Math.round(root.barSize * 0.08))
        color: "transparent"
        border.width: Math.max(1, Math.round(root.barSize * 0.05))
        border.color: button.fg
      }

      Text {
        textFormat: Text.PlainText
        text: "RDP"
        anchors.centerIn: screen
        color: button.fg
        font.family: root.bar ? root.bar.fontFamily : Style.font.family
        font.pixelSize: Math.round(root.barSize * 0.29)
        font.bold: true
      }

      Rectangle {
        id: stand
        anchors.top: screen.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.max(1, Math.round(root.barSize * 0.06))
        height: Math.max(1, Math.round(root.barSize * 0.1))
        color: button.fg
      }

      Rectangle {
        id: base
        anchors.top: stand.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.round(root.barSize * 0.34)
        height: Math.max(1, Math.round(root.barSize * 0.05))
        radius: Math.max(1, Math.round(root.barSize * 0.03))
        color: button.fg
      }
    }

    MouseArea {
      anchors.fill: parent
      hoverEnabled: true
      cursorShape: Qt.PointingHandCursor
      acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
      onEntered: if (root.bar) root.bar.showTooltip(button, strings.t("widget.tooltip"))
      onExited: if (root.bar) root.bar.hideTooltip(button)
      onPressed: button.down = true
      onReleased: button.down = false
      onCanceled: button.down = false
      onClicked: function(mouse) {
        if (mouse.button === Qt.RightButton) {
          openForm(-1)
          popupOpen = true
        } else {
          popupOpen = !popupOpen
          if (popupOpen) showList()
        }
      }
    }
  }

  PopupCard {
    id: popup
    anchorItem: root
    bar: root.bar
    owner: root
    open: root.popupOpen
    contentWidth: popup.fittedContentWidth(Style.space(340))
    contentHeight: popup.fittedContentHeight(cardColumn.implicitHeight)

    Column {
      id: cardColumn
      width: parent.width
      spacing: Style.space(8)

      Row {
        width: parent.width
        spacing: Style.space(6)

        Text {
          textFormat: Text.PlainText
          text: strings.t("panel.title")
          color: Commons.Color.popups.text
          font.family: Style.font.family
          font.pixelSize: Style.font.subtitle
          font.bold: true
        }
        Text {
          textFormat: Text.PlainText
          text: root.currentType === "vnc" ? strings.t("panel.subtitle.vnc") : strings.t("panel.subtitle")
          color: Qt.darker(Commons.Color.popups.text, 1.6)
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          anchors.verticalCenter: parent.verticalCenter
        }
        Item { width: Style.space(6); height: 1 }
        Text {
          textFormat: Text.PlainText
          text: strings.t("type.rdp")
          color: root.currentType === "rdp" ? Commons.Color.accent : Qt.darker(Commons.Color.popups.text, 1.5)
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          font.bold: root.currentType === "rdp"
          anchors.verticalCenter: parent.verticalCenter
          MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: root.switchType("rdp")
          }
        }
        Text {
          textFormat: Text.PlainText
          text: strings.t("type.vnc")
          color: root.currentType === "vnc" ? Commons.Color.accent : Qt.darker(Commons.Color.popups.text, 1.5)
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          font.bold: root.currentType === "vnc"
          anchors.verticalCenter: parent.verticalCenter
          MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: root.switchType("vnc")
          }
        }
      }

      Text {
        textFormat: Text.PlainText
        visible: root.connectError !== ""
        text: root.connectError
        color: Commons.Color.urgent
        font.family: Style.font.family
        font.pixelSize: Style.font.caption
        wrapMode: Text.WordWrap
        width: parent.width
      }

      Loader {
        id: body
        width: parent.width
        sourceComponent: root.formOpen ? formComponent : listComponent
      }
    }
  }

  Component {
    id: listComponent
    Column {
      width: parent.width
      spacing: Style.space(6)

      Text {
        width: parent.width
        visible: (root.currentType === "vnc" ? root.vncConnections.length : root.rdpConnections.length) === 0
        textFormat: Text.PlainText
        text: strings.t("list.empty")
        color: Qt.darker(Commons.Color.popups.text, 1.5)
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        wrapMode: Text.WordWrap
      }

      Repeater {
        model: root.currentType === "vnc" ? root.vncConnections : root.rdpConnections
        delegate: Item {
          required property var modelData
          required property int index
          width: parent.width
          height: Math.max(nameCol.implicitHeight, buttonsRow.implicitHeight) + Style.space(8)

          Column {
            id: nameCol
            anchors.left: parent.left
            anchors.right: buttonsRow.left
            anchors.rightMargin: Style.space(6)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Style.space(2)

            Text {
              textFormat: Text.PlainText
              text: modelData.name !== "" ? modelData.name : modelData.server
              color: Commons.Color.popups.text
              font.family: Style.font.family
              font.pixelSize: Style.font.body
              font.bold: modelData.name !== ""
              elide: Text.ElideRight
              width: parent.width
            }
            Text {
              textFormat: Text.PlainText
              visible: modelData.name !== "" || modelData.username !== ""
              text: modelData.username !== "" ? modelData.username + "@" + modelData.server : modelData.server
              color: Qt.darker(Commons.Color.popups.text, 1.5)
              font.family: Style.font.family
              font.pixelSize: Style.font.caption
              elide: Text.ElideRight
              width: parent.width
            }
          }

          Row {
            id: buttonsRow
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Style.space(4)

            Button {
              text: strings.t("button.connect")
              foreground: Commons.Color.popups.text
              accent: Commons.Color.accent
              onClicked: root.connectConn(index, modelData)
            }
            Button {
              text: "󰏫"
              tooltipText: strings.t("button.edit")
              foreground: Commons.Color.popups.text
              accent: Commons.Color.accent
              onClicked: root.openForm(index)
            }
            Button {
              text: "󰆴"
              tooltipText: strings.t("button.delete")
              foreground: Commons.Color.popups.text
              accent: Commons.Color.accent
              onClicked: root.deleteConn(index)
            }
          }
        }
      }

      Button {
        width: parent.width
        leftAlign: true
        bordered: true
        text: strings.t("button.add")
        iconText: "󰐕"
        foreground: Commons.Color.popups.text
        accent: Commons.Color.accent
        onClicked: root.openForm(-1)
      }
    }
  }

  Component {
    id: formComponent
    Column {
      width: parent.width
      spacing: Style.space(6)

      Column {
        width: parent.width
        spacing: Style.space(2)
        Text {
          textFormat: Text.PlainText
          text: strings.t("field.name")
          color: Qt.darker(Commons.Color.popups.text, 1.4)
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          font.bold: true
        }
        TextField {
          id: nameField
          width: parent.width
          text: root.draftName
          onTextChanged: root.draftName = text
          placeholderText: strings.t("field.name.placeholder")
          foreground: Commons.Color.popups.text
          accent: Commons.Color.accent
        }
      }

      Column {
        width: parent.width
        spacing: Style.space(2)
        Text {
          textFormat: Text.PlainText
          text: strings.t("field.server")
          color: Qt.darker(Commons.Color.popups.text, 1.4)
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          font.bold: true
        }
        TextField {
          id: serverField
          width: parent.width
          text: root.draftServer
          onTextChanged: root.draftServer = text
          placeholderText: strings.t("field.server.placeholder")
          foreground: Commons.Color.popups.text
          accent: Commons.Color.accent
        }
        Text {
          textFormat: Text.PlainText
          visible: root.connectAttempted && !root.serverOk()
          text: strings.t("error.server")
          color: Commons.Color.urgent
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          wrapMode: Text.WordWrap
          width: parent.width
        }
      }

      Column {
        width: parent.width
        visible: root.currentType === "rdp"
        spacing: Style.space(2)
        Text {
          textFormat: Text.PlainText
          text: strings.t("field.username")
          color: Qt.darker(Commons.Color.popups.text, 1.4)
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          font.bold: true
        }
        TextField {
          id: usernameField
          width: parent.width
          text: root.draftUsername
          onTextChanged: root.draftUsername = text
          placeholderText: strings.t("field.username.placeholder")
          foreground: Commons.Color.popups.text
          accent: Commons.Color.accent
        }
      }

      Column {
        width: parent.width
        spacing: Style.space(2)
        Text {
          textFormat: Text.PlainText
          text: strings.t("field.password")
          color: Qt.darker(Commons.Color.popups.text, 1.4)
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          font.bold: true
        }
        Row {
          width: parent.width
          spacing: Style.space(4)
          TextField {
            id: passwordField
            width: parent.width - showButton.width - parent.spacing
            text: root.draftPassword
            onTextChanged: root.draftPassword = text
            password: true
            revealed: root.passwordRevealed
            placeholderText: strings.t("field.password.placeholder")
            foreground: Commons.Color.popups.text
            accent: Commons.Color.accent
          }
          Button {
            id: showButton
            text: root.passwordRevealed ? strings.t("field.password.hide") : strings.t("field.password.show")
            foreground: Commons.Color.popups.text
            accent: Commons.Color.accent
            onClicked: root.passwordRevealed = !root.passwordRevealed
          }
        }
        Text {
          textFormat: Text.PlainText
          text: strings.t("field.password.note")
          color: Qt.darker(Commons.Color.popups.text, 1.7)
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          wrapMode: Text.WordWrap
          width: parent.width
        }
      }

      Column {
        width: parent.width
        visible: root.currentType === "rdp"
        spacing: Style.space(2)
        Text {
          textFormat: Text.PlainText
          text: strings.t("field.domain")
          color: Qt.darker(Commons.Color.popups.text, 1.4)
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          font.bold: true
        }
        TextField {
          id: domainField
          width: parent.width
          text: root.draftDomain
          onTextChanged: root.draftDomain = text
          placeholderText: strings.t("field.domain.placeholder")
          foreground: Commons.Color.popups.text
          accent: Commons.Color.accent
        }
      }

      Column {
        width: parent.width
        spacing: Style.space(2)
        Text {
          textFormat: Text.PlainText
          text: strings.t("field.geometry")
          color: Qt.darker(Commons.Color.popups.text, 1.4)
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          font.bold: true
        }
        TextField {
          id: geometryField
          width: parent.width
          text: root.draftGeometry
          onTextChanged: root.draftGeometry = text
          placeholderText: strings.t("field.geometry.placeholder")
          foreground: Commons.Color.popups.text
          accent: Commons.Color.accent
        }
      }

      Column {
        width: parent.width
        visible: root.currentType === "rdp"
        spacing: Style.space(2)
        Text {
          textFormat: Text.PlainText
          text: strings.t("field.keyboard")
          color: Qt.darker(Commons.Color.popups.text, 1.4)
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
          font.bold: true
        }
        TextField {
          id: keyboardField
          width: parent.width
          text: root.draftKeyboard
          onTextChanged: root.draftKeyboard = text
          placeholderText: strings.t("field.keyboard.placeholder")
          foreground: Commons.Color.popups.text
          accent: Commons.Color.accent
        }
      }

      Toggle {
        width: parent.width
        label: strings.t("field.fullscreen")
        description: strings.t("field.fullscreen.description")
        checked: root.draftFullscreen
        foreground: Commons.Color.popups.text
        accent: Commons.Color.accent
        onClicked: root.draftFullscreen = !root.draftFullscreen
      }

      Row {
        width: parent.width
        spacing: Style.space(6)

        Button {
          text: strings.t("button.connect")
          bordered: true
          foreground: Commons.Color.popups.text
          accent: Commons.Color.accent
          onClicked: root.connectDraft()
        }
        Button {
          text: strings.t("button.save")
          foreground: Commons.Color.popups.text
          accent: Commons.Color.accent
          onClicked: root.saveDraft()
        }
        Button {
          text: strings.t("button.cancel")
          foreground: Commons.Color.popups.text
          accent: Commons.Color.accent
          onClicked: root.showList()
        }
      }
    }
  }
}
