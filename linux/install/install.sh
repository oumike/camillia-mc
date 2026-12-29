#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs Camillia for MeshCore on a CardputerZero without the .deb. Run it on
# the device, from a folder holding it, the files beside it in linux/install/
# and the two binaries from linux/build/:
#   sudo ./install.sh            install or update
#   sudo ./install.sh --remove   remove the app, keep its data
# The app runs as whoever starts it from the launcher; that user needs the
# spi, gpio, i2c, dialout (GPS), video (screen) and input (keyboard) groups.
# Every path carries the camillia-mc name, so camillia-mt's "camillia" is left
# alone.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
[[ $EUID -eq 0 ]] || { echo "run with sudo" >&2; exit 1; }
RUN_AS="${CAMILLIA_USER:-${SUDO_USER:-}}"
LAUNCH=/usr/share/APPLaunch

restart_launcher() {
  # The launcher reads its app list at start; it is a user service.
  [[ -n "$RUN_AS" && "$RUN_AS" != root ]] || return 0
  systemctl --user -M "$RUN_AS@" try-restart APPLaunch.service 2>/dev/null || true
}

if [[ "${1:-}" == "--remove" ]]; then
  pkill -x camillia-mc 2>/dev/null || true
  pkill -f "$LAUNCH/bin/camillia-mc-(desktop|gtk)" 2>/dev/null || true
  rm -f "$LAUNCH/bin/camillia-mc" "$LAUNCH/bin/camillia-mc-desktop" "$LAUNCH/bin/camillia-mc-gtk" "$LAUNCH/bin/camillia-mc-launch" \
        "$LAUNCH/applications/camillia-mc.desktop" "$LAUNCH/share/images/camillia-mc.png"
  rm -rf /usr/share/camillia-mc
  restart_launcher
  echo "removed (data kept in ~/.config/camillia-mc)"
  exit 0
fi

# Camillia for Meshtastic and the stock LoRa apps drive the same radio; two
# programs on one SX1262 make neither work. Say so rather than fight over it.
for other in Cap-LoRa-1262 meshterm; do
  if pgrep -f "$other" >/dev/null; then echo "warning: $other is running and uses the same radio" >&2; fi
done
if pgrep -x camillia >/dev/null || pgrep -f "$LAUNCH/bin/camillia-(desktop|gtk)" >/dev/null; then
  echo "warning: Camillia for Meshtastic is running and uses the same radio; run one at a time" >&2
fi
if pgrep -x camillia-mc >/dev/null || pgrep -f "$LAUNCH/bin/camillia-mc-(desktop|gtk)" >/dev/null; then
  echo "note: Camillia for MeshCore is running; the update takes effect when it is next started" >&2
fi

install -d "$LAUNCH/bin" "$LAUNCH/applications" "$LAUNCH/share/images"
# Install beside and rename over, so a running copy keeps its file.
for bin in camillia-mc camillia-mc-gtk; do
  install -m 0755 "$HERE/$bin" "$LAUNCH/bin/.$bin.new"
  mv -f "$LAUNCH/bin/.$bin.new" "$LAUNCH/bin/$bin"
done
ln -sfn camillia-mc-gtk "$LAUNCH/bin/camillia-mc-desktop"
install -m 0755 "$HERE/camillia-mc-launch" "$LAUNCH/bin/camillia-mc-launch"
install -m 0644 "$HERE/camillia-mc.png" "$LAUNCH/share/images/camillia-mc.png"

# Icon paths in the stock entries are relative to $LAUNCH; follow whichever
# form they use.
icon="share/images/camillia-mc.png"
if grep -qh '^Icon=/' "$LAUNCH"/applications/*.desktop 2>/dev/null; then icon="$LAUNCH/share/images/camillia-mc.png"; fi
sed "s|@ICON@|$icon|" "$HERE/camillia-mc.desktop" > "$LAUNCH/applications/camillia-mc.desktop"
chmod 0644 "$LAUNCH/applications/camillia-mc.desktop"
# The desktop menu entry and its Radio submenu, which the app copies into the
# user's folders when it starts (app/czero_process.cpp).
install -d /usr/share/camillia-mc
install -m 0644 "$HERE/camillia-mc-desktop.desktop" /usr/share/camillia-mc/camillia-mc.desktop
install -m 0644 "$HERE/camillia-mc.png" /usr/share/camillia-mc/camillia-mc.png
install -m 0644 "$HERE/camillia-mc-radio.menu" "$HERE/camillia-mc-radio.directory" /usr/share/camillia-mc/

if [[ -n "$RUN_AS" && "$RUN_AS" != root ]]; then
  missing=""
  for g in spi gpio i2c dialout video input; do
    id -nG "$RUN_AS" | tr ' ' '\n' | grep -qx "$g" || missing+=" $g"
  done
  [[ -z "$missing" ]] || echo "warning: $RUN_AS is not in:$missing (sudo usermod -aG <group> $RUN_AS)" >&2
fi
# The desktop app is dynamically linked; the .deb depends on these instead.
if ldd "$LAUNCH/bin/camillia-mc-gtk" 2>/dev/null | grep -q "not found"; then
  echo "warning: the desktop app needs GTK: sudo apt install libgtkmm-3.0-1t64" >&2
fi
if [[ -n "$RUN_AS" && "$RUN_AS" != root ]]; then
  sudo -u "$RUN_AS" -H "$LAUNCH/bin/camillia-mc-launch" --menu || true
fi
restart_launcher
echo "installed; start Camillia for MeshCore from the launcher (log: ~/.config/camillia-mc/app.log)"
