#!/bin/bash
# Native desktop controller + Wayland GtkLayerShell OSK for Legion Go 2 (2026-12-25;
# docs/6-game-mode/8-controller-on-desktop.md). Without root, without Steam in the background.
# Usage:
#   bash legion/desktop-controller/install-desktop-controller.sh            # install
#   bash legion/desktop-controller/install-desktop-controller.sh --remove   # remove
set -e
R=$(dirname "$(readlink -f "$0")"); until [ -f "$R/lib/common.sh" ] || [ "$R" = / ]; do R=$(dirname "$R"); done
# shellcheck source=../../lib/common.sh
. "$R/lib/common.sh"
need_user
D="$(dirname "$(readlink -f "$0")")"
BIN=~/.local/bin/legion-desktop-controller
AUTO=~/.config/autostart/legion-desktop-controller.desktop
OLD_STEAM_AUTO=~/.config/autostart/steam-background.desktop

if is_remove "${1:-}"; then
    pkill -u "$USER" -f '^python3 .*/\.local/bin/legion-desktop-controller' 2>/dev/null || true
    rm -f "$BIN" "$AUTO"
    printf 'removed: %s and %s\n' "$BIN" "$AUTO"
    exit 0
fi

command -v python3 >/dev/null || { printf 'missing python3\n' >&2; exit 1; }
python3 -c 'import gi; gi.require_version("Gtk","3.0"); gi.require_version("GtkLayerShell","0.1")' 2>/dev/null \
    || { printf 'missing Python GTK3 / GtkLayerShell bindings\n' >&2; exit 1; }

mkdir -p ~/.local/bin ~/.config/autostart
install -m 755 "$D/legion-desktop-controller" "$BIN.tmp"
mv "$BIN.tmp" "$BIN"
sed "s|@TARGET_HOME@|$HOME|g" "$D/legion-desktop-controller.desktop" > "$AUTO.tmp"
mv "$AUTO.tmp" "$AUTO"

if [ -f "$OLD_STEAM_AUTO" ]; then
    mv "$OLD_STEAM_AUTO" "${OLD_STEAM_AUTO}.bak"
fi

# If Steam already has a per-device 413080 desktop layout for the virtual Deck controller
# (28de-12fb-*.vdf, isolated from Steam Cloud / other devices) and Steam is closed, replace it
# with the empty template so Steam does not open a duplicate OSK or emit desktop inputs.
if ! pgrep -u "$USER" -f 'steamrt64/steam' >/dev/null 2>&1; then
    for vdf in ~/.local/share/Steam/steamapps/common/"Steam Controller Configs"/*/config/413080/28de-12fb-*.vdf; do
        [ -f "$vdf" ] || continue
        [ -f "${vdf}.bak" ] || cp -a "$vdf" "${vdf}.bak"
        sed "s|@VDF_PATH@|$vdf|g" "$D/steam-desktop-layout-disabled.vdf" > "${vdf}.tmp"
        mv "${vdf}.tmp" "$vdf"
    done
fi

pkill -u "$USER" -f '^python3 .*/\.local/bin/legion-desktop-controller' 2>/dev/null || true
if [ -n "${WAYLAND_DISPLAY:-}" ] || [ -n "${DISPLAY:-}" ]; then
    setsid -f "$BIN" </dev/null >/dev/null 2>&1
fi
printf 'installed: %s and %s\n' "$BIN" "$AUTO"
