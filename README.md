# OmyPocket

[![CI](https://github.com/nonamebard/OmyPocket/actions/workflows/ci.yml/badge.svg)](https://github.com/nonamebard/OmyPocket/actions/workflows/ci.yml)

OmyPocket v2.0.0a — built for Omarchians with Care.

SSH into the Android phone in your pocket. Termux is already running `sshd`. OmyPocket opens the session the fast way: over USB when a phone is plugged in and authorized, and over the saved Wi-Fi address otherwise.

![OmyPocket ADB tab in the dark theme](img/omypocket.png)

Press Space to connect. The cable wins when `adb` sees an authorized phone, so the session still works after the phone leaves the Wi-Fi. The command OmyPocket will run is on screen, and you can copy it.

The window is a dark monochrome Outfit UI. **Dark / Light** in the top corner switches theme and writes the choice to `~/.config/omypocket/theme` (`dark` or `light`, one word). Dark is the default the first time you open it. The meteor in the title bar and on the ADB page follows the theme.

![OmyPocket WiReD tab in the dark theme](img/omypocket-wired.png)

![OmyPocket ADB tab in the light theme](img/omypocket-light.png)

## On the phone

Termux listens on port 8022.

1. Install `openssh` in Termux if `sshd` is not there yet.
2. Run `sshd`.
3. Run `whoami` and put that user in OmyPocket.
4. Allow this computer's key. Append the public key (`~/.ssh/id_ed25519.pub`, or whichever OmyPocket says it is using) to `~/.ssh/authorized_keys` in Termux.
5. For the cable, turn on USB debugging and accept this computer on the phone. `adb` comes from the `android-tools` package. Wi-Fi works without it.

OmyPocket does not change the phone. While a USB session is opening it forwards `tcp:8022` to this computer, then runs `ssh`.

## WiReD

The WiReD tab lists this computer's wired and wireless interfaces and the IPv4 address on each. Choose one, enter an address, subnet mask, and gateway, and Apply makes that the static address.

NetworkManager, when it is installed, saves the profile and asks for permission itself. Otherwise OmyPocket runs `ip` and, unless it is already an administrator, asks through `pkexec`. That `ip` change is only the live address; it is gone after a reboot.

Ping checks another machine from this computer and shows the round trip when the reply includes one. The window stays usable while either command runs.

## Mstsc

The Mstsc tab opens a Windows remote desktop with FreeRDP. Enter the server (a host or `host:port`), a username and domain, and a password. Leave the password empty and OmyPocket opens FreeRDP in a terminal so it can ask for one. Save the connection to keep it, then press Space to connect.

When FreeRDP is not installed, the tab says so and offers to install it through `pkexec`. Saved connections live in `~/.local/state/omarchy/settings/rdp.json`, AES-256-GCM encrypted with a key derived from the machine id and shared with the bar plugin.

## VNC

The VNC tab opens a remote desktop over VNC with TigerVNC's `vncviewer`. Enter the server (a host, or `host:port`; the default is port 5900), a password, and an optional window size. Leave the password empty and the viewer asks for it. Press Space to connect.

The tab also has **Import certificate** and **Export certificate** buttons: import a TLS CA certificate (`.pem`/`.crt`) into `~/.config/omypocket/certs` to verify the server, and export one back out. Pick an imported certificate in the connection's Certificate field to pass it to the viewer (`-X509CA`).

When TigerVNC is not installed, the tab says so and offers to install it. Saved connections live in `~/.local/state/omarchy/settings/vnc.json`, encrypted and shared with the bar plugin the same way.

## Remote Desktop bar plugin

OmyPocket also ships the `imine.rdp` Omarchy bar plugin, the same launcher as a bar widget. On first run it copies the plugin into `~/.config/omarchy/plugins/imine.rdp` (and updates it when OmyPocket upgrades), so the bar gains a Remote Desktop widget: left-click lists saved connections, right-click opens a new one, and an RDP/VNC switch shows either protocol's connections. The plugin source lives in `plugins/imine.rdp/`.

## Keys

| Key | Action |
| --- | --- |
| Space | Connect the fastest way (ADB) or the connection (Mstsc/VNC) |
| U | Connect over USB |
| W | Connect over Wi-Fi |
| S | Save the connection (Mstsc/VNC) |
| R | Check again |
| C | Copy the command |
| E | Edit the phone |
| Ctrl+Z | Undo |
| Ctrl+Shift+Z | Redo |
| ? | Show shortcuts |
| Q | Quit |
| Esc | Close the shortcut list |

Settings are saved as you type, in `~/.config/omypocket/phone.json`. An existing `~/.config/pocket` directory is moved there the first time OmyPocket starts, when the new directory is not already present. The theme file is separate, at `~/.config/omypocket/theme`.

## From a shell

`omypocket` and `omypocket open` are the window. The other commands need no display.

```
omypocket status [--json]
omypocket connect [--usb|--wifi] [--print] [--json]
omypocket skill [install]
```

`status` and `connect` exit 1 when that route cannot be used. `--json` prints the result on stdout and the reason on stderr. `connect --print` forwards the Termux port when USB is the route, then prints the `ssh` command instead of opening a terminal.

`omypocket skill install` writes a short agent skill to `~/.agents/skills/omypocket/`.

## Install

`install.sh` detects the distro and installs missing packages with the native package manager. It does not remove or reinstall packages you already have (`pacman -S --needed`, `apt-get install`, or `dnf install`). Running it again is safe.

| System | Package manager | What it installs |
| --- | --- | --- |
| Arch, Omarchy | `pacman` | `qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-wayland`, `openssh`, `xdg-terminal-exec`, `android-tools`, `networkmanager`, `polkit`, `freerdp`, `tigervnc`, `iproute2`, `iputils`. `--from-source` also installs `base-devel` and builds with `makepkg -si --needed`. |
| Debian, Ubuntu | `apt-get` | Qt 6 libraries and QML modules (including `qml6-module-qtqml-workerscript`, which the window needs and Debian splits out of Qt Quick), `openssh-client`, `adb`, `network-manager`, `pkexec`, `iproute2`, `iputils-ping`, `xdg-terminal-exec`, `freerdp2-x11`, `tigervnc-viewer`. `--from-source` also installs `build-essential`, `qmake6`, and the Qt 6 dev packages, then runs `./bin/build`. |
| Fedora | `dnf` | `qt6-qtbase`, `qt6-qtdeclarative`, `qt6-qtsvg`, `qt6-qtwayland`, `openssh-clients`, `android-tools`, `NetworkManager`, `polkit`, `iproute`, `iputils`, `xdg-terminal-exec`, `freerdp`, `tigervnc`. `--from-source` also installs the Qt 6 devel packages and a compiler. |

The default is the latest GitHub release binary (`omypocket-linux-x86_64` or `omypocket-linux-aarch64`), plus `omypocket.desktop` and `omypocket.svg` under the prefix (`/usr/local` unless you pass `--prefix`). On Arch and Omarchy, `--from-source` installs the package with `makepkg`, which puts the same files under `/usr`.

From a checkout:

```
./install.sh --dry-run
./install.sh
./install.sh --from-source
```

One line, from the master branch:

```
curl -fsSL https://raw.githubusercontent.com/nonamebard/OmyPocket/master/install.sh | bash
```

`--dry-run` prints the packages and files it would install and does not change the system. Pass flags after `--` when the script is piped:

```
curl -fsSL https://raw.githubusercontent.com/nonamebard/OmyPocket/master/install.sh | bash -s -- --dry-run
```

The published binary is linked against Qt 6 on Arch. If it does not start on Debian or Fedora, install from source with `--from-source`.

### Arch package

`makepkg -si` installs the `depends` below before packaging. Optional tools are `optdepends` and are not pulled in by pacman; `./install.sh` installs those too.

| | Packages |
| --- | --- |
| depends | `qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-wayland`, `openssh`, `xdg-terminal-exec`, `android-tools`, `networkmanager`, `polkit`, `freerdp`, `tigervnc` |
| makedepends | `gcc`, `make`, `qt6-base`, `qt6-declarative`, `qt6-svg` (`qmake6` comes from `qt6-base`) |
| optdepends | `iproute2` (live address without NetworkManager), `iputils` (ping), `foot` (SSH session on Hyprland) |

`iproute2` and `iputils` are already part of an Arch base system. `foot` is how Omarchy opens the session when Hyprland is running; anywhere else OmyPocket uses `xdg-terminal-exec`.

```
./bin/build
./bin/test
./bin/install
```

`bin/install` builds, then runs `makepkg -fsi` from `pkgbuild/` so OmyPocket shows up in the app launcher.

GitHub Actions runs `./bin/build` and `./bin/test` on every push and pull request, headless (`QT_QPA_PLATFORM=offscreen`), on Arch Linux with current Qt 6.
