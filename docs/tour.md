# A tour

What the Legion Go 2 is like to use with this setup, from power-on to playing. Every picture is a screenshot of the
real machine (1920×1200, October–December 2026; the two games run at 16:9, shown without their black bars). The interface is in
Spanish, the machine's language; the scripts follow the system's language too ([i18n](i18n.md)). The pages linked under each one explain how it is done.

## Power-on

![The six boot and loading animations](../common/boot/plymouth-void/preview.png)

No text scrolls by. Void's symbol spins until the session starts (bottom, center: **Void B**). Game Mode shows
Steam's large circle while Steam loads (top, center: **Steam B**). The other four are options.
[Boot](1-platform/3-boot.md#the-loading-animations)

## The desktop: Xfce, set up like a modern desktop

![A clean Xfce desktop: one black bar at the top with workspaces, the clock and the tray, and the rounded launcher dock at the bottom](images/desktop-xfce.webp)

Xfce on Wayland (mangowc), with a single bar at the top: workspaces on the left, the clock in the middle, the tray on
the right, and a rounded autohiding launcher dock at the bottom edge. Dark theme (Orchis), Papirus
icons with green folders, one font everywhere (JetBrains Mono): still Xfce underneath, with a current look. [Xfce](5-desktop/1-xfce.md), [look and feel](5-desktop/2-look-and-feel.md)

![Windows tiled with mangowc in dwindle layout: 8 px gaps, Super Game Bro borders and xfce-quick-settings open](images/desktop-windows.webp)

Windows are tiled automatically by mangowc. In *dwindle* mode, each new window splits the focused one along its
longer side (here: the left half hosts the primary window, and the right half splits into two, with `xfce4-terminal`,
Firefox, Thunar and `tty-clock`). Super+L toggles between
*dwindle* and *scroller* (columns) per workspace. Every gap is the same 8 px, with 2 px borders using the Super Game
Bro palette, and the top-right pill opens `xfce-quick-settings` (volume, mic, global brightness, Wi-Fi, Bluetooth,
power profiles and layout switcher). Super+arrows moves focus; Super+Shift+arrows exchanges window positions.
[mangowc](5-desktop/5-mango.md), [windows and shortcuts](5-desktop/3-windows-and-shortcuts.md)

![Floating window mode in mangowc with xfce-quick-settings showing the Dwindle, Scroller and Floating layout switcher](images/desktop-floating.webp)

Tiling is optional: `xfce-quick-settings` (or `Super+T`) switches the workspace layout on the fly between
**Dwindle** (automatic tiling), **Scroller** (scrolling columns) and **Flotante** (traditional floating windows,
shown above with `tty-clock`, Thunar and `xfce4-terminal`). [mangowc](5-desktop/5-mango.md)

![Native Steam-Deck-style virtual keyboard on the Xfce Wayland desktop, driven by legion-desktop-controller without Steam](images/desktop-osk.webp)

Desktop controller navigation, full `mangowc` window/workspace control and a Steam-Deck-style on-screen keyboard run
natively through `legion-desktop-controller` (~57 MiB RSS, 0 % CPU idle), without starting Steam in the background.
It reads InputPlumber's `deck-uhid` device directly and emits virtual mouse and keyboard events via `/dev/uinput`
(right trackpad with debounced single-tap click, right stick pointer, left stick hi-res scroll, RT/LT clicks, and
`Steam + Start` to pause when playing a game from the desktop). Holding `LB` turns it into a live `Super` layer:
`LB + D-pad` moves window focus, `LB + RB + D-pad` switches workspaces, `LB + RT/LT + right stick` moves or resizes
windows (adding `RB + D-pad` carries a window to another workspace), `LB + B` closes the active window, and
`LB + A`/`Y` opens the terminal or `xfce4-appfinder`. Pressing `X` opens the focusless `GtkLayerShell` keyboard styled
with the active GTK accent color and `mangowc`'s 8 px / 2 px / 10 px geometry, complete with Cairo controller
silhouettes (`X`, `Y`, `L1`, `R1`, `L2`, `R2`, `L3`), live `us-intl` `AltGr` on `LB` (`L1`), right-stick 4-way text
cursor, `RB` (`R1`) top/bottom `Move`, press-and-hold key repeat on both gamepad and touchscreen, `Paste`, and a
Spanish/emoji layer. Every controller shortcut is also listed under `Super + K` (`mango-keys`).
[Controller on the desktop](6-game-mode/8-controller-on-desktop.md)

## Game Mode: SteamOS's interface

![Steam's Game Mode library, with Vesktop and xterm next to the games, each with its own art](images/game-mode-library.webp)

The same Game Mode as a Steam Deck: gamescope drives the screen directly, Steam runs its SteamOS interface, and the
machine starts in whichever mode was used last, without a login screen. Desktop apps can live here as well: Vesktop
(Discord) and xterm have their own library art, made by the repository's generators.
[Game Mode](6-game-mode/2-game-mode.md), [library art](6-game-mode/6-library-art.md),
[how it compares with SteamOS](6-game-mode/4-steamos-parity.md)

![Steam's quick menu with Decky open: SteamGridDB, CSS Loader, Panel de Control, Colores and MAKO](images/game-mode-decky.webp)

Decky Loader in the quick menu, as on SteamOS, with its plugins: art for the library, themes, TDP, fans and controls
(Panel de Control), the controllers' lights (Colores), frame generation (MAKO). Plugins written for SteamOS work as
they are, because systemd-compat answers what they ask of systemd.
[Decky](6-game-mode/5-decky.md), [systemd-compat](2-base-system/4-systemd-compat.md)

![Steam's controller test showing the Legion's controls as a SteamOS Handheld Controller, with L4, L5, R4 and R5](images/game-mode-controller.webp)

Steam sees the Legion's built-in controls as a **Steam Deck controller** ("SteamOS Handheld Controller"), exactly as
on SteamOS: the back buttons (L4, L5, R4, R5), the touchpad and the body's gyroscope, all available to Steam Input.
InputPlumber joins them into that one virtual controller. [Controllers](3-hardware-support/1-controllers.md)

## Playing: from a light game to a heavy one

![Nuclear Throne running in Game Mode](images/game-nuclear-throne.webp)

A light game: Nuclear Throne, which needs little power, so the TDP can be lowered from Steam's own performance menu
to make the battery last.
[Power](3-hardware-support/2-power.md), [steamos-manager](6-game-mode/3-steamos-manager.md)

![Monster Hunter Wilds running in Game Mode](images/game-monster-hunter-wilds.webp)

A demanding one: Monster Hunter Wilds, a Windows game, through Proton, on the Radeon 890M with Mesa from Void's
repositories; the same menu raises the TDP when a game needs it. [Steam](6-game-mode/1-steam.md),
[SteamOS parity](6-game-mode/4-steamos-parity.md)

---

Steam, its interface and its logo are Valve's; the games and their art belong to their publishers (Nuclear Throne:
Vlambeer; Monster Hunter Wilds: Capcom).
The screenshots only show them in use ([THIRD_PARTY.md](../THIRD_PARTY.md)). The Steam avatar and the controller's
serial-like id are blurred.
