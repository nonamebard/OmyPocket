// VNC connection model for the bar plugin. Pure functions (node-testable).
// The plugin never builds the launch command itself — VNC is launched through
// `omypocket vnc connect <index>`, which owns the password obfuscation.
// Connection shape (a `type` tag is added by the plugin, not stored):
//   { name, server, password, geometry, fullscreen, cert }

function blank() {
  return { type: "vnc", name: "", server: "", password: "", geometry: "", fullscreen: false, cert: "" }
}

function trim(value) {
  return String(value == null ? "" : value).replace(/^[\s\u00a0]+|[\s\u00a0]+$/g, "")
}

function isValidServer(value) {
  var s = trim(value)
  return s !== "" && /^[A-Za-z0-9._:\[\]-]+$/.test(s)
}

function isValidGeometry(value) {
  return /^[0-9]{3,5}[xX][0-9]{3,5}$/.test(trim(value))
}

function normalizeConn(raw) {
  var c = (raw && typeof raw === "object") ? raw : {}
  var geometry = trim(c.geometry)
  return {
    type: "vnc",
    name: trim(c.name),
    server: trim(c.server),
    password: c.password == null ? "" : String(c.password),
    geometry: isValidGeometry(geometry) ? geometry : "",
    fullscreen: c.fullscreen === true || String(c.fullscreen) === "true",
    cert: trim(c.cert)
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

// The app's vnc.json has no "type" field, so drop it before writing back.
function serializeConnections(list) {
  var clean = []
  if (Array.isArray(list)) {
    for (var i = 0; i < list.length; i++) {
      var c = normalizeConn(list[i])
      if (!isValidConn(c)) continue
      clean.push({ name: c.name, server: c.server, password: c.password, geometry: c.geometry, fullscreen: c.fullscreen, cert: c.cert })
    }
  }
  return JSON.stringify(clean, null, 2)
}

// "host" -> "host:5900"; "host:port" unchanged. Used in messages.
function serverWithPort(conn) {
  var s = trim(conn && conn.server)
  if (!s) return s
  if (s.charAt(0) === "[") {
    var close = s.indexOf("]")
    if (close >= 0) return s.charAt(close + 1) === ":" ? s : s + ":5900"
  }
  return s.indexOf(":") >= 0 ? s : s + ":5900"
}

if (typeof module !== "undefined") {
  module.exports = {
    blank: blank,
    normalizeConn: normalizeConn,
    isValidConn: isValidConn,
    isValidServer: isValidServer,
    parseConnections: parseConnections,
    serializeConnections: serializeConnections,
    serverWithPort: serverWithPort
  }
}
