# OmyPocket

[![CI](https://github.com/nonamebard/OmyPocket/actions/workflows/ci.yml/badge.svg)](https://github.com/nonamebard/OmyPocket/actions/workflows/ci.yml)

![OmyPocket for Omarchians](img/omypocket-logo.png)

SSH into the Android phone in your pocket. Termux is already running `sshd`. OmyPocket opens the session the fast way: over USB when a phone is plugged in and authorized, and over the saved Wi-Fi address otherwise.

![OmyPocket, ready to connect over USB](img/omypocket.png)

Press Space to connect. The cable wins when `adb` sees an authorized phone, so the session still works after the phone leaves the Wi-Fi. The command OmyPocket will run is on screen, and you can copy it.

## On the phone

Termux listens on port 8022.

1. Install `openssh` in Termux if `sshd` is not there yet.
2. Run `sshd`.
3. Run `whoami` and put that user in OmyPocket.
4. Allow this computer's key. Append the public key (`~/.ssh/id_ed25519.pub`, or whichever OmyPocket says it is using) to `~/.ssh/authorized_keys` in Termux.
5. For the cable, turn on USB debugging and accept this computer on the phone. `adb` comes from the `android-tools` package. Wi-Fi works without it.

OmyPocket does not change the phone. While a USB session is opening it forwards `tcp:8022` to this computer, then runs `ssh`.

## Local connection

The Local Connection tab lists this computer's wired and wireless interfaces and the IPv4 address on each. Choose one, enter an address, subnet mask, and gateway, and Apply makes that the static address.

NetworkManager, when it is installed, saves the profile and asks for permission itself. Otherwise Pocket runs `ip` and, unless it is already an administrator, asks through `pkexec`. That `ip` change is only the live address; it is gone after a reboot.

Ping checks another machine from this computer and shows the round trip when the reply includes one. The window stays usable while either command runs.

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

Settings are saved as you type, in `~/.config/omypocket/phone.json`. An existing `~/.config/pocket` directory is moved there the first time OmyPocket starts, when the new directory is not already present.

## From a shell

`omypocket` and `omypocket open` are the window. The other commands need no display.

```
omypocket status [--json]
omypocket connect [--usb|--wifi] [--print] [--json]
omypocket skill [install]
```

`status` and `connect` exit 1 when that route cannot be used. `--json` prints the result on stdout and the reason on stderr. `connect --print` forwards the Termux port when USB is the route, then prints the `ssh` command instead of opening a terminal.

`omypocket skill install` writes a short agent skill to `~/.agents/skills/omypocket/`.

## Build

```
./bin/build
./bin/test
./bin/install
```

`bin/install` packages OmyPocket with `makepkg` and installs it, so it shows up in the app launcher.

GitHub Actions runs `./bin/build` and `./bin/test` on every push and pull request, headless (`QT_QPA_PLATFORM=offscreen`), on Arch Linux with current Qt 6.
