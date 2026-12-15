# Remote Desktop — Omarchy shell plugin

A bar-widget plugin that gives FreeRDP a graphical front end: save RDP
connections and launch them from a popup card instead of typing the command.

## What it does

- **Bar icon** (a monitor glyph) in the bar; left-click opens the connection
  list, right-click opens a new-connection form directly.
- **Saved connections** — name, server, username, domain, password, resolution,
  full-screen flag, keyboard layout — kept in one encrypted file shared with
  the OmyPocket app (`~/.local/state/omarchy/settings/rdp.json`). The plugin
  reads and writes it through `omypocket rdp export` / `rdp import`, so it
  never holds the key and passwords never sit in plain text.
- **Connect** launches FreeRDP (`xfreerdp3`) with the right flags:
  - password filled in → launched detached (`/p <password>`);
  - password left empty → launched in a terminal so FreeRDP can prompt.
  - `/cert:ignore` accepts the server's self-signed certificate.
- **Edit / delete** each saved connection, and a form to add a new one with
  live server validation.

## Files

```
manifest.json      plugin manifest (id imine.rdp, bar-widget)
BarWidget.qml      bar widget + popup card (list + form)
Rdp.js             pure model/command logic (unit-testable under node)
i18n/en.json       strings (English; add more languages beside it)
```

## Install

This plugin ships with OmyPocket, which copies it into
`~/.config/omarchy/plugins/imine.rdp` on startup. To install it by hand:

```bash
cp -r <this-dir> ~/.config/omarchy/plugins/imine.rdp
omarchy-shell shell reloadPlugins      # or restart the shell
omarchy plugin enable imine.rdp
omarchy bar put imine.rdp --section right
```

Saving any file under the plugin folder reloads it live. Test the logic:

```bash
cd ~/.config/omarchy/plugins/imine.rdp
omarchy plugin validate .
omarchy agent look plugin .
node -e 'const R=require("./Rdp.js"); console.log(R.buildArgs(R.normalizeConn({server:"srv",username:"u"})))'
```

## Notes

- FreeRDP speaks NLA/CredSSP, so it reaches servers that require Network Level
  Authentication, which older RDP clients cannot.
- The connections file is AES-256-GCM encrypted with a key derived from the
  machine id, so it only opens on the machine that wrote it. Passwords still go
  to FreeRDP on its command line (`/p`); leave the password empty and you will
  be prompted at connect time in a terminal instead.
- `server` accepts a bare host or `host:port` (e.g. `192.168.1.20` or
  `win-pc:3389`). IPv6 literals use brackets, `[::1]:3389`.
- Connection data lives outside the plugin folder, so removing the plugin does
  not delete saved connections.
