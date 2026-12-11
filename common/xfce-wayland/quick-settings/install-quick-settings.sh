#!/bin/sh
# install-quick-settings.sh — unified Quick Settings popup (GTK3 + gtk-layer-shell) and native
# xfce4-panel status pill (network, Bluetooth, volume, battery, power) for Xfce on Wayland.
#   - ~/.local/bin/xfce-quick-settings: one-shot toggle popup (volume/mic/brightness sliders,
#     Wi-Fi, Bluetooth, power profiles, Do Not Disturb, mangowc tiling/layouts, Game Mode);
#   - /usr/lib/xfce4/panel/plugins/libquicksettings.so + quick-settings.desktop: event-driven
#     xfce4-panel 2.0 plugin (D-Bus UPower/NetworkManager/BlueZ + pactl subscribe);
#   - ddcutil + /etc/modules-load.d/i2c-dev.conf + /etc/udev/rules.d/45-ddcutil-i2c.rules:
#     DDC/CI brightness for external monitors (video group);
#   - /etc/udev/rules.d/45-platform-profile.rules: passwordless platform_profile switching (wheel);
#   - ~/.config/autostart/{blueman,nm-applet}.desktop (Hidden=true): hides redundant tray icons.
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

if is_remove "${1:-}"; then
    rm -f "$BIN" "$SO" "$DESK" "$MOD" "$UDEV_DDC" "$UDEV_PP" \
          "$AUTO/blueman.desktop" "$AUTO/nm-applet.desktop"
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
    # shellcheck disable=SC2086
    xbps-install -Sy $pkgs
fi

# 2. User popup script
install -d -o "$U" -g "$U" "$H/.local/bin"
install -m 755 -o "$U" -g "$U" "$D/xfce-quick-settings" "$BIN"

# 3. Native xfce4-panel plugin (built in a temp dir to keep the repo tree clean)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
cp "$D/quick-settings-plugin.c" "$D/quick-settings.desktop" "$D/Makefile" "$TMP/"
make -C "$TMP"
install -Dm755 "$TMP/libquicksettings.so" "$SO"
install -Dm644 "$TMP/quick-settings.desktop" "$DESK"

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

echo "Installed xfce-quick-settings. Add 'quick-settings' to panel-1 and run: xfce4-panel -r"
