# Pocket

[![CI](https://github.com/nonamebard/OmyPocket/actions/workflows/ci.yml/badge.svg)](https://github.com/nonamebard/OmyPocket/actions/workflows/ci.yml)

SSH into the Android phone in your pocket. Termux is already running `sshd`. Pocket opens the session the fast way: over USB when a phone is plugged in and authorized, and over the saved Wi-Fi address otherwise.

![Pocket, ready to connect over USB](img/pocket.png)

Press Space to connect. The cable wins when `adb` sees an authorized phone, so the session still works after the phone leaves the Wi-Fi. The command Pocket will run is on screen, and you can copy it.

## On the phone

Termux listens on port 8022.

1. Install `openssh` in Termux if `sshd` is not there yet.
2. Run `sshd`.
3. Run `whoami` and put that user in Pocket.
4. Allow this computer's key. Append the public key (`~/.ssh/id_ed25519.pub`, or whichever Pocket says it is using) to `~/.ssh/authorized_keys` in Termux.
5. For the cable, turn on USB debugging and accept this computer on the phone. `adb` comes from the `android-tools` package. Wi-Fi works without it.

Pocket does not change the phone. While a USB session is opening it forwards `tcp:8022` to this computer, then runs `ssh`.

## Keys

| Key | Action |
| --- | --- |
| Space | Connect the fastest way |
| U | Connect over USB |
| W | Connect over Wi-Fi |
| R | Check again |
| C | Copy the command |
| E | Edit the phone |
| Ctrl+Z | Undo |
| Ctrl+Shift+Z | Redo |
| ? | Show shortcuts |
| Q | Quit |
| Esc | Close the shortcut list |

Settings are saved as you type, in `~/.config/pocket/phone.json`.

## From a shell

`pocket` and `pocket open` are the window. The other commands need no display.

```
pocket status [--json]
pocket connect [--usb|--wifi] [--print] [--json]
pocket skill [install]
```

`status` and `connect` exit 1 when that route cannot be used. `--json` prints the result on stdout and the reason on stderr. `connect --print` forwards the Termux port when USB is the route, then prints the `ssh` command instead of opening a terminal.

`pocket skill install` writes a short agent skill to `~/.agents/skills/pocket/`.

## Build

```
./bin/build
./bin/test
./bin/install
```

`bin/install` packages Pocket with `makepkg` and installs it, so it shows up in the app launcher.

GitHub Actions runs `./bin/build` and `./bin/test` on every push and pull request, headless (`QT_QPA_PLATFORM=offscreen`), on Arch Linux with current Qt 6.
