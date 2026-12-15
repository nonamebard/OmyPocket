// FreeRDP GUI launcher — connection model and command builder.
//
// Pure functions only: no Quickshell/QML imports, so this file runs under
// node for unit tests. Every connection value is treated as untrusted user
// input: it is validated before it is shown or put on the argv vector, and
// arguments are never re-tokenized by a shell (see the caller's use of
// Util.execArgv).
//
// Connection shape:
//   { name, server, username, domain, password, geometry, fullscreen, keyboard }

function blank() {
  return {
    name: "",
    server: "",
    username: "",
    domain: "",
    password: "",
    geometry: "",
    fullscreen: false,
    keyboard: ""
  }
}

function trim(value) {
  return String(value == null ? "" : value).replace(/^[\s\u00a0]+|[\s\u00a0]+$/g, "")
}

// A server is a bare host (name, IPv4, bracketed IPv6) optionally with
// :port. No whitespace, no shell metacharacters. Everything else is rejected.
function normalizeServer(value) {
  return trim(value)
}

function isValidServer(value) {
  var s = trim(value)
  return s !== "" && /^[A-Za-z0-9._:\[\]-]+$/.test(s)
}

// FreeRDP /size: expects WxH (e.g. 1920x1080).
function isValidGeometry(value) {
  return /^[0-9]{3,5}[xX][0-9]{3,5}$/.test(trim(value))
}

function normalizeConn(raw) {
  var c = (raw && typeof raw === "object") ? raw : {}
  var fullscreen = c.fullscreen === true || String(c.fullscreen) === "true"
  var geometry = trim(c.geometry)
  return {
    name: trim(c.name),
    server: normalizeServer(c.server),
    username: trim(c.username),
    domain: trim(c.domain),
    password: c.password == null ? "" : String(c.password),
    geometry: isValidGeometry(geometry) ? geometry : "",
    fullscreen: fullscreen,
    keyboard: trim(c.keyboard)
  }
}

function isValidConn(conn) {
  return !!(conn && typeof conn === "object" && isValidServer(conn.server))
}

function parseConnections(raw) {
  var out = []
  try {
    var data = JSON.parse(String(raw || ""))
    if (Array.isArray(data)) {
      for (var i = 0; i < data.length; i++) {
        var c = normalizeConn(data[i])
        if (isValidConn(c)) out.push(c)
      }
    }
  } catch (e) { /* unparseable or missing -> no connections */ }
  return out
}

function serializeConnections(list) {
  var clean = []
  if (Array.isArray(list)) {
    for (var i = 0; i < list.length; i++) {
      var c = normalizeConn(list[i])
      if (isValidConn(c)) clean.push(c)
    }
  }
  return JSON.stringify(clean, null, 2)
}

// FreeRDP argv for one connection. Without a password FreeRDP prompts for it,
// which needs a controlling terminal; the caller launches through a terminal
// when needsTerminal() is true. /cert:ignore accepts the server's self-signed
// certificate non-interactively. Keyboard layout is auto-detected, so the
// field is kept on the form but not forwarded.
function buildArgs(conn) {
  var args = ["xfreerdp3"]
  args.push("/v:" + conn.server)
  if (conn.username) args.push("/u:" + conn.username)
  if (conn.domain) args.push("/d:" + conn.domain)
  if (conn.password) args.push("/p:" + conn.password)
  args.push("/cert:ignore")
  if (conn.fullscreen) args.push("/f")
  else if (conn.geometry) args.push("/size:" + conn.geometry)
  return args
}

function needsTerminal(conn) {
  return !conn.password
}

// "host" -> "host:3389"; "host:port" and "[addr]:port" are left as they are.
// Used to name the server (with its default port) in messages.
function serverWithPort(conn) {
  var s = trim(conn && conn.server)
  if (!s) return s
  if (s.charAt(0) === "[") {
    var close = s.indexOf("]")
    if (close >= 0) return s.charAt(close + 1) === ":" ? s : s + ":3389"
  }
  return s.indexOf(":") >= 0 ? s : s + ":3389"
}

if (typeof module !== "undefined") {
  module.exports = {
    blank: blank,
    normalizeConn: normalizeConn,
    isValidConn: isValidConn,
    isValidServer: isValidServer,
    isValidGeometry: isValidGeometry,
    parseConnections: parseConnections,
    serializeConnections: serializeConnections,
    buildArgs: buildArgs,
    needsTerminal: needsTerminal,
    serverWithPort: serverWithPort
  }
}
