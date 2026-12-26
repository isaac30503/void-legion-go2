# The controller on the desktop

![Native Steam-Deck-style virtual keyboard on the Xfce Wayland desktop, driven by legion-desktop-controller](../images/desktop-osk.webp)

On the desktop (Wayland `mangowc` / `labwc` or X11), **`legion-desktop-controller`** drives the pointer, scroll,
clicks and a Steam-Deck-style virtual keyboard directly from InputPlumber's `deck-uhid` device (`/dev/hidraw*`,
`28DE:12FB`) through `/dev/uinput` — **without running Steam in the background** and without `extest` or root
(~57 MiB RSS, 0 % CPU idle, event-driven via `GLib.io_add_watch` and `inotify` hotplug on `/dev`). **Game Mode does
not use or start this daemon.**

## Install (as the user)

```bash
bash "$B/legion/desktop-controller/install-desktop-controller.sh"
```

Remove with `bash "$B/legion/desktop-controller/install-desktop-controller.sh" --remove`.

- Installs `~/.local/bin/legion-desktop-controller` and `~/.config/autostart/legion-desktop-controller.desktop`.
- If the legacy `~/.config/autostart/steam-background.desktop` is present, it is renamed to `.bak` so Steam no longer
  starts on desktop login.
- **No root or extra permissions needed:** `/dev/hidraw*` (`28DE:12FB`) and `/dev/uinput` already have user ACLs for
  the logged-in seat (`uaccess` / Steam udev rules).

## Controls

- **Desktop mode:**
  - **Right trackpad:** pointer + clean **single tap** after lift (65 ms hardware-flicker debounce) for left click.
  - **Right stick:** pointer (radial deadzone + acceleration curve).
  - **Left stick:** smooth mouse wheel (`REL_WHEEL_HI_RES` + `REL_WHEEL`).
  - **RT / LT:** left click / right click (holdable for drag).
  - **A / B / Y / D-pad:** Enter / Escape / Space / arrow keys.
  - **X** (or **Steam + X**): open the on-screen keyboard.
  - **Steam + Start:** pause / resume desktop control (leaves the controller free when playing a game from the desktop).
- **On-screen keyboard (`GtkLayerShell`, `Layer.TOP`, `KeyboardMode.NONE` — never steals focus):**
  - Follows the active GTK theme and accent color (`@theme_selected_bg_color`, matching `xfce-quick-settings`) and
    `mangowc`'s 8 px gaps / 2 px border / 10 px radius.
  - **D-pad / Left stick** or **Right trackpad** (absolute mapping): select keys.
  - **A** (or **R2** while touching the trackpad, or clean trackpad tap, or touchscreen): type key (with auto-repeat
    when held).
  - **R2** (when not touching the trackpad): Enter; **L2:** momentary Shift; **L3:** Caps Lock; **X:** Backspace
    (repeats); **Y:** Space; **LB / RB:** move text cursor left / right; **Select / Move:** toggle bottom ↔ top edge;
    **Start / Paste:** `Ctrl+V`; **☺ / Es:** Spanish accents (`ñ`, `á é í ó ú`, `¿ ¡` via `us-intl` AltGr), emojis and
    desktop shortcuts (`Ctrl+C/V/X/Z/A/L/W`, `Esc`, `Del`, `Home/End/PgUp/PgDn`, `Super`).
  - **B** (or **Steam + X**): close the keyboard and return to desktop control.

## Check

```bash
~/.local/bin/legion-desktop-controller --check
pgrep -af legion-desktop-controller
grep -E 'N: Name="legion-desktop-' /proc/bus/input/devices   # legion-desktop-mouse and legion-desktop-keyboard
```

## Legacy fallback: Steam in the background + `extest`

Before 2026-12-25, desktop control ran `steam -steamdeck -pipewire -silent` in the background
(`legion/steam/steam-background.desktop`) with Valve's desktop layout (`desktop-layout-controller_steamos_handheld.vdf`,
AppID `413080`) and 32-bit `extest` (`Supreeeme/extest` 1.0.3, `LD_PRELOAD=~/.local/lib/extest/libextest.so`) to bridge
XTest calls into `/dev/uinput`. When Steam migrated its client to 64-bit (`steamrt64/steam`), 32-bit `libextest.so` was
ignored (`wrong ELF class: ELFCLASS32`), which motivated replacing it with `legion-desktop-controller`.

The `legion/steam/steam-background.desktop`, `legion/steam/desktop-layout-controller_steamos_handheld.vdf`,
`legion/steam/web-browser-layout-controller_steamos_handheld.vdf` and `legion/steam/extest/` files remain in the
repository as reference; to rebuild `extest` for 64-bit if ever needed, run
`cargo build --release --target x86_64-unknown-linux-gnu` in `~/src/extest`.
