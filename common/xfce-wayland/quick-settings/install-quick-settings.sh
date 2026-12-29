#!/bin/sh
# install-quick-settings.sh — unified Quick Settings popup (GTK3 + gtk-layer-shell) and native
# xfce4-panel status pill (network, Bluetooth, volume, battery, power) for Xfce on Wayland.
#   - ~/.local/bin/xfce-quick-settings: resident mono-thread popup daemon (volume/mic/brightness
#     sliders, Wi-Fi, Bluetooth, power profiles, Do Not Disturb, mangowc tiling/layouts, Game Mode);
#   - /usr/lib/xfce4/panel/plugins/libquicksettings.so + quick-settings.desktop: event-driven
#     xfce4-panel 2.0 plugin (D-Bus UPower/NetworkManager/BlueZ + pactl subscribe);
#   - ddcutil + /etc/modules-load.d/i2c-dev.conf + /etc/udev/rules.d/45-ddcutil-i2c.rules:
#     DDC/CI brightness for external monitors (video group);
#   - /etc/udev/rules.d/45-platform-profile.rules: passwordless platform_profile switching (wheel);
#   - ~/.config/autostart/{blueman,nm-applet}.desktop (Hidden=true) and Blueman's StatusIcon
#     plugin disabled via gsettings: hides redundant tray icons (even when blueman-applet is
#     D-Bus-activated by blueman-manager/blueman-adapters).
#
#   sudo sh common/xfce-wayland/quick-settings/install-quick-settings.sh            installs
#   sudo sh common/xfce-wayland/quick-settings/install-quick-settings.sh --remove   removes
set -e
R=$(dirname "$(readlink -f "$0")"); until [ -f "$R/lib/common.sh" ] || [ "$R" = / ]; do R=$(dirname "$R"); done
. "$R/lib/common.sh"
need_root
U=$TARGET_USER
H=$TARGET_HOME
D=$(cd "$(dirname "$0")" && pwd)

BIN="$H/.local/bin/xfce-quick-settings"
SO=/usr/lib/xfce4/panel/plugins/libquicksettings.so
DESK=/usr/share/xfce4/panel/plugins/quick-settings.desktop
MOD=/etc/modules-load.d/i2c-dev.conf
UDEV_DDC=/etc/udev/rules.d/45-ddcutil-i2c.rules
UDEV_PP=/etc/udev/rules.d/45-platform-profile.rules
AUTO="$H/.config/autostart"

stop_daemon() {
    uid=$(id -u "$U" 2>/dev/null || true)
    [ -n "$uid" ] || return 0
    sock="/run/user/$uid/xfce-quick-settings.sock"
    [ -S "$sock" ] || return 0
    python3 -c 'import socket,sys; s=socket.socket(socket.AF_UNIX); s.settimeout(0.3); s.connect(sys.argv[1]); s.sendall(b"quit\n"); s.close()' "$sock" 2>/dev/null || true
}

set_blueman_status_icon() {
    command -v gsettings >/dev/null 2>&1 || return 0
    gsettings list-schemas 2>/dev/null | grep -qx 'org.blueman.general' || return 0
    uid=$(id -u "$U" 2>/dev/null || true)
    bus="/run/user/$uid/bus"
    if [ "$1" = "disable" ]; then
        cmd="gsettings set org.blueman.general plugin-list \"['!StatusIcon']\""
    else
        cmd="gsettings reset org.blueman.general plugin-list"
    fi
    if [ -n "$uid" ] && [ -S "$bus" ]; then
        su -s /bin/sh "$U" -c "DBUS_SESSION_BUS_ADDRESS=unix:path=$bus $cmd" >/dev/null 2>&1 || true
    elif command -v dbus-run-session >/dev/null 2>&1; then
        su -s /bin/sh "$U" -c "dbus-run-session -- $cmd" >/dev/null 2>&1 || true
    fi
}

if is_remove "${1:-}"; then
    stop_daemon
    rm -f "$BIN" "$SO" "$DESK" "$MOD" "$UDEV_DDC" "$UDEV_PP" \
          "$AUTO/blueman.desktop" "$AUTO/nm-applet.desktop"
    set_blueman_status_icon reset
    udevadm control --reload-rules >/dev/null 2>&1 || true
    echo "Removed xfce-quick-settings. Remove plugin-24 from xfce4-panel if present and run: xfce4-panel -r"
    exit 0
fi

# 1. Build/runtime packages
pkgs=""
for p in gtk-layer-shell python3-gobject ddcutil xfce4-panel-devel gtk+3-devel gcc pkg-config; do
    xbps-query "$p" >/dev/null 2>&1 || pkgs="$pkgs $p"
done
if [ -n "$pkgs" ]; then
    # Full sync+update (-Su) avoids partial-upgrade mismatches (e.g. dbus-libs vs dbus) on Void.
    # shellcheck disable=SC2086
    xbps-install -Suy $pkgs
fi

# 2. User popup script (stop running daemon so xfce4-panel -r or next click starts the new one)
stop_daemon
install -d -o "$U" -g "$U" "$H/.local/bin"
install -m 755 -o "$U" -g "$U" "$D/xfce-quick-settings" "$BIN"

# 3. Native xfce4-panel plugin (compiled directly with gcc — no make dependency needed)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
# shellcheck disable=SC2046
gcc -O2 -Wall -Wextra -fPIC -shared \
    $(pkg-config --cflags libxfce4panel-2.0 gtk+-3.0 gio-2.0) \
    -o "$TMP/libquicksettings.so" "$D/quick-settings-plugin.c" \
    $(pkg-config --libs libxfce4panel-2.0 gtk+-3.0 gio-2.0) -lm
install -Dm755 "$TMP/libquicksettings.so" "$SO"
install -Dm644 "$D/quick-settings.desktop" "$DESK"

# 4. External monitor brightness (DDC/CI via i2c-dev, group video)
printf 'i2c-dev\n' > "$MOD"
printf 'SUBSYSTEM=="i2c-dev", GROUP="video", MODE="0660"\n' > "$UDEV_DDC"
modprobe i2c-dev >/dev/null 2>&1 || true

# 5. Passwordless platform_profile switching (group wheel)
printf 'ACTION=="add|change", SUBSYSTEM=="platform-profile", RUN+="/bin/chgrp wheel /sys/firmware/acpi/platform_profile", RUN+="/bin/chmod 0664 /sys/firmware/acpi/platform_profile"\n' > "$UDEV_PP"

udevadm control --reload-rules
udevadm trigger --subsystem-match=i2c-dev >/dev/null 2>&1 || true
udevadm trigger --subsystem-match=platform-profile >/dev/null 2>&1 || true

# 6. Hide redundant nm-applet / blueman-applet tray icons (keep their dialogs available on demand)
install -d -o "$U" -g "$U" "$AUTO"
cat > "$AUTO/blueman.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Blueman Applet
Hidden=true
EOF
cat > "$AUTO/nm-applet.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Network
Hidden=true
EOF
chown "$U:$U" "$AUTO/blueman.desktop" "$AUTO/nm-applet.desktop"
chmod 644 "$AUTO/blueman.desktop" "$AUTO/nm-applet.desktop"
# Also disable Blueman's StatusIcon plugin so D-Bus activation of org.blueman.Applet
# (when opening blueman-manager/blueman-adapters) does not spawn blueman-tray.
set_blueman_status_icon disable

echo "Installed xfce-quick-settings. Add 'quick-settings' to panel-1 and run: xfce4-panel -r"
