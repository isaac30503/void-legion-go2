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

### Global

| Action | Control |
| :--- | :--- |
| Pause / resume desktop control (keeps `deck-uhid`, for Steam desktop games) | `Steam + Start` |
| Toggle Xbox 360 gamepad mode (`xb360` via InputPlumber D-Bus, for Boosteroid / non-Steam / browser games; `Steam + Select` or `Steam + Start` returns to desktop) | `Steam + Select` |
| Open / close on-screen keyboard (OSK) | `Steam + X` |

### Desktop (pointer & basic keys)

| Action | Control |
| :--- | :--- |
| Move pointer | Right trackpad · Right stick (radial deadzone + curve) |
| Left click / drag | `RT` (`R2`) · or clean single tap on right trackpad (65 ms debounce) |
| Right click / drag | `LT` (`L2`) |
| Smooth vertical scroll | Left stick (`↑` / `↓`, `REL_WHEEL_HI_RES` + `REL_WHEEL`) |
| `Enter` / `Escape` / `Space` | `A` / `B` / `Y` |
| Open on-screen keyboard (OSK) | `X` |
| Arrow keys (`↑ ↓ ← →`) | `D-pad` |

### Desktop — windows & workspaces (hold `LB` = `Super`)

| Action | Control |
| :--- | :--- |
| Move window focus (`Super + arrows`) | `LB + D-pad (↑ ↓ ← →)` |
| Next / previous virtual workspace (`Super + Tab` / `Super + Shift + Tab`) | `LB + RB + D-pad →/↓` · `LB + RB + D-pad ←/↑` |
| Move window within the same workspace | `LB + RT + Right stick` (or right trackpad) |
| Move window to another workspace | `LB + RT + RB + D-pad (← / →)` |
| Resize window | `LB + LT + Right stick` (or right trackpad) |
| Close active window (`Super + W`) | `LB + B` |
| Terminal (`Super + Enter`) / app launcher (`Super + Space`) | `LB + A` / `LB + Y` |
| Applications menu (`Super + Alt + Space`, Whisker Menu) | `LB + RB + Y` |
| Switch workspace with wheel (`Super + wheel`) | `LB + Left stick (↑ / ↓)` |

### On-screen keyboard (`GtkLayerShell`, `Layer.TOP`, `KeyboardMode.NONE` — never steals focus)

Follows the active GTK theme and accent color (`@theme_selected_bg_color`, matching `xfce-quick-settings`) and
`mangowc`'s 8 px gaps / 2 px border / 10 px radius.

| Action | Control |
| :--- | :--- |
| Select key | `D-pad`, Left stick, or Right trackpad (absolute mapping) |
| Type selected key (auto-repeats when held) | `A` · `RT` (`R2`) while touching trackpad · trackpad tap · touchscreen |
| `Enter` | `RT` (`R2`) when not touching trackpad |
| Momentary `Shift` | Hold `LT` (`L2`) *(or on-screen `Shift` key for one-shot)* |
| Momentary `AltGr` (`us-intl` live labels, combinable with `L2`/`L3`) | Hold `LB` (`L1`) *(or on-screen `AltGr` key for one-shot)* |
| Caps Lock | `L3` (left stick click) |
| `Backspace` (auto-repeats) | `X` |
| `Space` | `Y` |
| Move text cursor (`↑ ↓ ← →`, auto-repeats) | Right stick |
| Move keyboard (bottom ↔ top edge) | `RB` (`R1`), `Select`, or on-screen `Move` key |
| Paste (`Ctrl+V`) | `Start` or on-screen `Paste` key |
| Spanish accents, emojis & `Ctrl` shortcuts | On-screen `☺ / Es` key (`ABC` to return) |
| Close keyboard | `B` or `Steam + X` |

## Avoiding duplicate input when Steam is open on the desktop

When you open Steam in desktop mode, Steam's own Desktop Configuration (`AppID 413080`, `X = SHOW_KEYBOARD`) also
reads `/dev/hidraw*` (`28DE:12FB`), which opens Steam's OSK alongside `legion-desktop-controller`'s OSK. To disable
Steam's desktop layout **only on this machine** (without affecting a Steam Deck sharing the same Steam Cloud account):

1. In Steam: **Settings → Controller → Desktop Layout → Edit → gear icon → Switch to unique configuration for this device**.
2. Close Steam completely.
3. Re-run `bash "$B/legion/desktop-controller/install-desktop-controller.sh"`: when Steam is closed, it detects the
   per-device `~/.local/share/Steam/steamapps/common/Steam Controller Configs/<id>/config/413080/28de-12fb-*.vdf`,
   saves a `.bak` copy once, and installs `legion/desktop-controller/steam-desktop-layout-disabled.vdf` (an empty
   layout with zero bindings). Game Mode and per-game Steam Input layouts remain untouched.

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
