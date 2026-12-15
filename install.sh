#!/usr/bin/env bash
# Install OmyPocket and the packages it needs.
# Safe to run again: package installs use --needed or the distro equivalent,
# and the binary, desktop entry, and icon are replaced in place.
set -euo pipefail

REPO="nonamebard/OmyPocket"
RAW="https://raw.githubusercontent.com/${REPO}/master"
PREFIX="${PREFIX:-/usr/local}"
DRY_RUN=0
FROM_SOURCE=0

usage() {
  cat <<EOF
Usage: install.sh [--from-source] [--dry-run] [--prefix DIR]

Install OmyPocket v1.0.1a and the runtime tools it looks up
(Qt 6, ssh, adb, NetworkManager, pkexec, and a terminal launcher).

  (default)        Install the latest GitHub release binary
  --from-source    Build this checkout, or clone ${REPO}.
                   On Arch and Omarchy this is: makepkg -si --needed
  --dry-run        Print what would be installed. Change nothing.
  --prefix DIR     Install the binary, desktop entry, and icon under DIR
                   (default: /usr/local). Ignored for the Arch package,
                   which makepkg installs under /usr.

From a checkout:
  ./install.sh
  ./install.sh --dry-run
  ./install.sh --from-source

From the web:
  curl -fsSL ${RAW}/install.sh | bash
  curl -fsSL ${RAW}/install.sh | bash -s -- --dry-run
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --dry-run) DRY_RUN=1 ;;
    --from-source) FROM_SOURCE=1 ;;
    --prefix)
      [[ $# -ge 2 ]] || { echo "install.sh: --prefix needs a directory" >&2; exit 2; }
      PREFIX=$2
      shift
      ;;
    -h|--help) usage; exit 0 ;;
    *) echo "install.sh: unknown option: $1" >&2; usage >&2; exit 2 ;;
  esac
  shift
done

log() { printf '%s\n' "$*"; }
die() { printf 'install.sh: %s\n' "$*" >&2; exit 1; }

run_root() {
  if [[ "$DRY_RUN" -eq 1 ]]; then
    if [[ "$(id -u)" -eq 0 ]]; then
      printf 'would run:'
    else
      printf 'would run: sudo'
    fi
    printf ' %q' "$@"
    printf '\n'
    return 0
  fi
  if [[ "$(id -u)" -eq 0 ]]; then
    "$@"
  else
    sudo "$@"
  fi
}

# Checkout that contains this script, when it was not piped to bash.
source_root() {
  local src="${BASH_SOURCE[0]:-}"
  if [[ -z "$src" || "$src" == "bash" || ! -f "$src" ]]; then
    return 1
  fi
  local root
  root="$(CDPATH= cd -- "$(dirname -- "$src")" && pwd)"
  [[ -f "$root/omypocket.pro" && -f "$root/bin/build" && -f "$root/pkgbuild/PKGBUILD" ]] || return 1
  printf '%s\n' "$root"
}

os_id() {
  if [[ -r /etc/os-release ]]; then
    # shellcheck disable=SC1091
    (. /etc/os-release && printf '%s' "${ID:-}")
  fi
}

detect_platform() {
  local id
  id="$(os_id)"
  if command -v pacman >/dev/null 2>&1; then
    PM=pacman
    if [[ "$id" == "omarchy" || -d /usr/share/omarchy ]]; then
      DISTRO="Arch/Omarchy"
    else
      DISTRO="Arch"
    fi
  elif command -v apt-get >/dev/null 2>&1; then
    PM=apt
    case "$id" in
      ubuntu) DISTRO="Ubuntu" ;;
      debian) DISTRO="Debian" ;;
      *) DISTRO="${id:-Debian}" ;;
    esac
  elif command -v dnf >/dev/null 2>&1; then
    PM=dnf
    DISTRO="${id:-Fedora}"
    [[ "$DISTRO" == "fedora" ]] && DISTRO="Fedora"
  else
    die "no supported package manager. Need pacman (Arch/Omarchy), apt-get (Debian/Ubuntu), or dnf (Fedora)."
  fi
}

# First package name the distro actually ships, if any.
apt_have() {
  local name
  for name in "$@"; do
    if apt-cache show "$name" >/dev/null 2>&1; then
      printf '%s\n' "$name"
      return 0
    fi
  done
  return 1
}

dnf_have() {
  local name
  for name in "$@"; do
    if dnf -q info "$name" >/dev/null 2>&1; then
      printf '%s\n' "$name"
      return 0
    fi
  done
  return 1
}

# Append the first package name this distro ships. Later names are fallbacks
# (Ubuntu's t64 libraries, Fedora's qt6-* names, and so on).
add_pkg() {
  local resolved=""
  case "$PM" in
    pacman) resolved=$1 ;;
    apt) resolved="$(apt_have "$@")" || resolved="" ;;
    dnf) resolved="$(dnf_have "$@")" || resolved="" ;;
  esac
  if [[ -n "$resolved" ]]; then
    PKGS+=("$resolved")
  else
    MISSING_NAMES+=("$1")
  fi
}

collect_packages() {
  PKGS=()
  MISSING_NAMES=()
  case "$PM" in
    pacman)
      add_pkg qt6-base
      add_pkg qt6-declarative
      add_pkg qt6-svg
      add_pkg qt6-wayland
      add_pkg openssh
      add_pkg xdg-terminal-exec
      add_pkg android-tools
      add_pkg networkmanager
      add_pkg polkit
      add_pkg freerdp
      add_pkg tigervnc
      add_pkg iproute2
      add_pkg iputils
      if [[ "$FROM_SOURCE" -eq 1 ]]; then
        add_pkg base-devel
      fi
      ;;
    apt)
      # Library package names differ across the t64 transition. Prefer the name this distro ships.
      add_pkg libqt6core6t64 libqt6core6
      add_pkg libqt6gui6t64 libqt6gui6
      add_pkg libqt6network6t64 libqt6network6
      add_pkg libqt6dbus6t64 libqt6dbus6
      add_pkg libqt6qml6
      add_pkg libqt6quick6
      add_pkg qml6-module-qtqml
      add_pkg qml6-module-qtqml-models
      add_pkg qml6-module-qtqml-workerscript
      add_pkg qml6-module-qtquick
      add_pkg qml6-module-qtquick-window
      add_pkg qml6-module-qtquick-layouts
      add_pkg qml6-module-qtquick-templates
      add_pkg qml6-module-qtquick-controls
      add_pkg libqt6svg6
      add_pkg qt6-qpa-plugins
      add_pkg qt6-wayland
      add_pkg openssh-client
      add_pkg adb
      add_pkg network-manager
      add_pkg pkexec policykit-1
      add_pkg iproute2
      add_pkg iputils-ping
      add_pkg xdg-terminal-exec
      add_pkg freerdp3-x11 freerdp2-x11
      add_pkg tigervnc-viewer
      if [[ "$FROM_SOURCE" -eq 1 ]]; then
        add_pkg build-essential
        add_pkg qt6-base-dev
        add_pkg qt6-base-dev-tools qmake6
        add_pkg qt6-declarative-dev
        add_pkg qt6-svg-dev
        add_pkg qmake6 qt6-base-dev-tools
      fi
      ;;
    dnf)
      add_pkg qt6-qtbase
      add_pkg qt6-qtdeclarative
      add_pkg qt6-qtsvg
      add_pkg qt6-qtwayland
      add_pkg openssh-clients
      add_pkg android-tools
      add_pkg NetworkManager
      add_pkg polkit
      add_pkg iproute
      add_pkg iputils
      add_pkg xdg-terminal-exec
      add_pkg freerdp
      add_pkg tigervnc
      if [[ "$FROM_SOURCE" -eq 1 ]]; then
        add_pkg gcc
        add_pkg gcc-c++
        add_pkg make
        add_pkg qt6-qtbase-devel
        add_pkg qt6-qtdeclarative-devel
        add_pkg qt6-qtsvg-devel
      fi
      ;;
  esac
}

pkg_installed() {
  case "$PM" in
    pacman)
      if [[ "$1" == "base-devel" ]]; then
        local member missing=0
        while read -r member; do
          [[ -n "$member" ]] || continue
          pacman -Q "$member" >/dev/null 2>&1 || missing=1
        done < <(pacman -Sgq base-devel)
        [[ "$missing" -eq 0 ]]
      else
        pacman -Q "$1" >/dev/null 2>&1
      fi
      ;;
    apt) dpkg-query -W -f '${Status}' "$1" 2>/dev/null | grep -qx 'install ok installed' ;;
    dnf) rpm -q "$1" >/dev/null 2>&1 ;;
  esac
}

install_packages() {
  local pending=() name
  for name in "${PKGS[@]}"; do
    if pkg_installed "$name"; then
      continue
    fi
    pending+=("$name")
  done
  if [[ ${#pending[@]} -eq 0 ]]; then
    log "packages: already installed"
    return 0
  fi
  log "packages to install: ${pending[*]}"
  case "$PM" in
    pacman)
      run_root pacman -S --needed --noconfirm "${pending[@]}"
      ;;
    apt)
      run_root env DEBIAN_FRONTEND=noninteractive apt-get update -y
      run_root env DEBIAN_FRONTEND=noninteractive apt-get install -y "${pending[@]}"
      ;;
    dnf)
      run_root dnf install -y "${pending[@]}"
      ;;
  esac
}

machine_arch() {
  case "$(uname -m)" in
    x86_64|amd64) printf 'x86_64' ;;
    aarch64|arm64) printf 'aarch64' ;;
    *) uname -m ;;
  esac
}

release_asset_url() {
  local arch=$1 json url
  json="$(curl -fsSL -H "Accept: application/vnd.github+json" \
    "https://api.github.com/repos/${REPO}/releases?per_page=10")" || return 1
  # The asset name is exact (no .tar.gz suffix). The URL is quoted in the JSON.
  url="$(printf '%s\n' "$json" | sed -n "s|.*\(https://github.com/${REPO}/releases/download/[^\" ]*/omypocket-linux-${arch}\)\".*|\1|p" | head -n 1)"
  [[ -n "$url" ]] || return 1
  printf '%s\n' "$url"
}

install_tree_file() {
  local mode=$1 src=$2 dest=$3
  if [[ "$DRY_RUN" -eq 1 ]]; then
    log "would install ${src} -> ${dest}"
    return 0
  fi
  local tmp
  tmp="$(mktemp)"
  cp "$src" "$tmp"
  if [[ "$mode" == "755" && "$dest" == */omypocket.desktop ]]; then
    :
  fi
  run_root install -Dm"$mode" "$tmp" "$dest"
  rm -f "$tmp"
}

write_desktop() {
  local bin_path=$1 dest=$2 src tmp
  tmp="$(mktemp)"
  if [[ -n "${ROOT:-}" && -f "$ROOT/pkgbuild/omypocket.desktop" ]]; then
    src="$ROOT/pkgbuild/omypocket.desktop"
    cp "$src" "$tmp"
  else
    src="${RAW}/pkgbuild/omypocket.desktop"
    if [[ "$DRY_RUN" -eq 1 ]]; then
      log "would download ${src}"
      log "would install desktop entry -> ${dest} (Exec=${bin_path})"
      rm -f "$tmp"
      return 0
    fi
    curl -fsSL "$src" -o "$tmp"
  fi
  # Point the launcher at the binary this script installed.
  awk -v exec="Exec=${bin_path}" 'BEGIN { replaced = 0 } /^Exec=/ { print exec; replaced = 1; next } { print } END { if (!replaced) exit 1 }' "$tmp" > "${tmp}.desktop"
  mv "${tmp}.desktop" "$tmp"
  if [[ "$DRY_RUN" -eq 1 ]]; then
    log "would install ${src} -> ${dest} (Exec=${bin_path})"
    rm -f "$tmp"
    return 0
  fi
  run_root install -Dm644 "$tmp" "$dest"
  rm -f "$tmp"
}

install_icon() {
  local dest=$1 src
  if [[ -n "${ROOT:-}" && -f "$ROOT/pkgbuild/omypocket.svg" ]]; then
    src="$ROOT/pkgbuild/omypocket.svg"
    install_tree_file 644 "$src" "$dest"
    return 0
  fi
  src="${RAW}/pkgbuild/omypocket.svg"
  if [[ "$DRY_RUN" -eq 1 ]]; then
    log "would download ${src}"
    log "would install ${src} -> ${dest}"
    return 0
  fi
  local tmp
  tmp="$(mktemp)"
  curl -fsSL "$src" -o "$tmp"
  run_root install -Dm644 "$tmp" "$dest"
  rm -f "$tmp"
}

install_binary_release() {
  local arch url dest
  arch="$(machine_arch)"
  dest="${PREFIX}/bin/omypocket"
  if ! url="$(release_asset_url "$arch")"; then
    die "no GitHub release binary for ${arch}. Run again with --from-source."
  fi
  log "release binary: ${url}"
  if [[ "$DRY_RUN" -eq 1 ]]; then
    log "would install ${url} -> ${dest}"
  else
    local tmp
    tmp="$(mktemp)"
    curl -fsSL "$url" -o "$tmp"
    run_root install -Dm755 "$tmp" "$dest"
    rm -f "$tmp"
  fi
  write_desktop "$dest" "${PREFIX}/share/applications/omypocket.desktop"
  install_icon "${PREFIX}/share/icons/hicolor/scalable/apps/omypocket.svg"
}

ensure_source_tree() {
  if ROOT="$(source_root)"; then
    log "source tree: ${ROOT}"
    return 0
  fi
  ROOT="${XDG_CACHE_HOME:-$HOME/.cache}/omypocket/src"
  if [[ "$DRY_RUN" -eq 1 ]]; then
    log "would clone https://github.com/${REPO}.git -> ${ROOT}"
    return 0
  fi
  if [[ -d "$ROOT/.git" ]]; then
    git -C "$ROOT" fetch --depth 1 origin master
    git -C "$ROOT" checkout -f master
    git -C "$ROOT" reset --hard origin/master
  else
    rm -rf "$ROOT"
    git clone --depth 1 --branch master "https://github.com/${REPO}.git" "$ROOT"
  fi
}

build_from_source() {
  ensure_source_tree
  if [[ "$PM" == "pacman" ]]; then
    if [[ "$(id -u)" -eq 0 ]]; then
      die "makepkg cannot run as root. Run install.sh as a normal user (it will sudo for pacman)."
    fi
    log "building the Arch package with makepkg -si --needed"
    if [[ "$DRY_RUN" -eq 1 ]]; then
      log "would run: makepkg -si --needed --noconfirm (in ${ROOT}/pkgbuild)"
      log "would install /usr/bin/omypocket, /usr/share/applications/omypocket.desktop, and /usr/share/icons/hicolor/scalable/apps/omypocket.svg"
      return 0
    fi
    (cd "$ROOT/pkgbuild" && makepkg -si --needed --noconfirm)
    return 0
  fi
  local dest="${PREFIX}/bin/omypocket"
  log "building from source in ${ROOT}"
  if [[ "$DRY_RUN" -eq 1 ]]; then
    log "would run: ${ROOT}/bin/build"
    log "would install ${ROOT}/build/omypocket -> ${dest}"
    write_desktop "$dest" "${PREFIX}/share/applications/omypocket.desktop"
    install_icon "${PREFIX}/share/icons/hicolor/scalable/apps/omypocket.svg"
    return 0
  fi
  "$ROOT/bin/build"
  run_root install -Dm755 "$ROOT/build/omypocket" "$dest"
  write_desktop "$dest" "${PREFIX}/share/applications/omypocket.desktop"
  install_icon "${PREFIX}/share/icons/hicolor/scalable/apps/omypocket.svg"
}

main() {
  detect_platform
  ROOT=""
  ROOT="$(source_root)" || ROOT=""
  if [[ "$FROM_SOURCE" -eq 1 ]]; then
    log "OmyPocket install: ${DISTRO} (${PM}), from source"
  else
    log "OmyPocket install: ${DISTRO} (${PM}), GitHub release binary"
  fi
  if [[ "$DRY_RUN" -eq 1 ]]; then
    log "dry run: no packages or files will be changed"
  fi
  collect_packages
  if [[ ${#MISSING_NAMES[@]} -gt 0 ]]; then
    die "these packages are not in the ${DISTRO} repositories: ${MISSING_NAMES[*]}"
  fi
  install_packages
  if [[ "$FROM_SOURCE" -eq 1 ]]; then
    build_from_source
  else
    install_binary_release
  fi
  if [[ "$DRY_RUN" -eq 1 ]]; then
    log "dry run complete"
  else
    log "OmyPocket is installed. Launch it from the menu, or run: omypocket"
  fi
}

main
