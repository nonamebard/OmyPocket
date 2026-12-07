---
name: omypocket
description: |
  SSH to the Android phone OmyPocket is set up for (Termux, port 8022). Use when
  asked to open a shell on the phone, copy a file to or from it, forward a
  port, or check whether the phone is reachable over USB or Wi-Fi.
---

# OmyPocket

OmyPocket stores one phone: a Termux user, a Wi-Fi address, the sshd port (8022
unless changed), and an optional key. It does not edit files on the phone.

No command below needs a display. `omypocket open` is the window; do not wait on it.

## Reach the phone

1. `omypocket status --json` reports `usb`, `wifi`, `route`, and `command`.
   Exit 0 means a route is ready. Exit 1 prints the reason on stderr and sets
   `ok` to false.
2. USB (`route` is `usb`) needs `adb` and an authorized phone. Wi-Fi needs
   `host` saved in the window. The Termux user has to be set either way.
3. `omypocket connect --print --json` forwards the Termux port over USB when that
   is the route, then prints the `ssh` argv in `command`. It does not open a
   terminal. Run that argv yourself.
4. `omypocket connect --usb` or `omypocket connect --wifi` forces the route.
   `--print` still only prints.

`ssh` is run as given. Do not weaken host-key checking. A changed key means
Termux was reinstalled; remove the old line from `known_hosts` only when the
person confirms that.

## On the phone

Termux runs `sshd` on port 8022. The computer's public key belongs in
Termux `~/.ssh/authorized_keys`. The user is whatever `whoami` prints there.
USB debugging has to be on for the cable path. OmyPocket never modifies the phone.
