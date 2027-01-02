# Changelog

The notable changes of the system and this repository, newest first. The full account of each one (diagnosis,
attempts, measurements) is in the private repository's archive and, until 2026-10-14, in the tag
`recipe-single-file` (*History*).

## 2027-01-02

- **Handheld internal panel 1.25× scaling (`xfce-mango`, `xfce-quick-settings`)**
  ([mango](docs/5-desktop/5-mango.md)):
  `common/xfce-wayland/install-xfce-mango.sh` adds `monitor_rule=name:eDP-1,scale:1.25` when the internal panel is
  `1920x1200` (Legion Go 2 only; keeps external `DP-*`/`HDMI-*` monitors and IdeaPad `1366x768` at `1.0`). Updated
  `get_monitor_metrics()` in `xfce-quick-settings` to keep `ui_scale = 1.0` on logical resolutions `>= 1440×820` so
  the menu scales cleanly at `1.25×` instead of auto-shrinking back to `1.00×`, and capped `legion-osk` height
  dynamically in `legion/desktop-controller/legion-desktop-controller` (`update_metrics()`, `<= 45 %` of logical
  monitor height) so moving the OSK top/bottom leaves zero blind spot.
- **Hardware volume OSD notification (`volume`, `xfce-mango`)**
  ([mango](docs/5-desktop/5-mango.md)):
  added `common/xfce-wayland/mango/volume` (installed to `~/.local/bin/volume` by `install-xfce-mango.sh`, bound to
  `XF86AudioRaiseVolume`/`LowerVolume`/`Mute`/`MicMute` in `mango/config.conf` and matched in `mango-keys`). Adjusts
  PipeWire via `wpctl` (unmuting on volume up) and updates a single `xfce4-notifyd` notification in-place using
  `notify-send -p` / `-r` (`replaces_id` in `$XDG_RUNTIME_DIR/volume-notify-*.id`) with a native `int:value` bar.
- **Quick Settings touch OSK layering & Wi-Fi UX (`xfce-quick-settings`, `legion-desktop-controller`)**
  ([Xfce](docs/5-desktop/1-xfce.md#quick-settings-menu-xfce-quick-settings)):
  moved `legion-osk` (`legion/desktop-controller/legion-desktop-controller`) to `GtkLayerShell.Layer.OVERLAY` and
  `xfce-quick-settings` (`common/xfce-wayland/quick-settings/xfce-quick-settings`) to `GtkLayerShell.Layer.TOP` so
  touchscreen taps on the virtual keyboard do not hit the Quick Settings backdrop and close the menu; improved
  `_connect_wifi()` with an inline `Gtk.Spinner` (`Conectando a <ssid>…`), re-entrancy guard (`_wifi_connecting`),
  band-ladder profile selection (`<ssid> (6 GHz)` → `<ssid> (5 GHz)` → `<ssid>` via `nmcli --wait 30 con up`),
  `timeout_ms=35000` with human-readable timeout errors, and full `nmcli` error messages on failure.

## 2026-12-28

- **Prevent `blueman-tray` from spawning on D-Bus activation (`xfce-quick-settings`)**
  ([Xfce](docs/5-desktop/1-xfce.md#quick-settings-menu-xfce-quick-settings)):
  `common/xfce-wayland/quick-settings/install-quick-settings.sh` now also disables Blueman's `StatusIcon` plugin
  (`gsettings set org.blueman.general plugin-list "['!StatusIcon']"`; reset on `--remove`) so opening
  `blueman-manager` or `blueman-adapters` (which activates `org.blueman.Applet` via D-Bus) does not add a redundant
  Bluetooth icon to `systray`.

## 2026-12-25

- **Native desktop controller + Wayland OSK without Steam (`legion-desktop-controller`)**
  ([Controller on the desktop](docs/6-game-mode/8-controller-on-desktop.md)):
  replaced Steam in the background + 32-bit `extest` (broken after Steam migrated to the 64-bit `steamrt64/steam`
  client) with `legion/desktop-controller/` (`legion-desktop-controller`, ~57 MiB RSS, 0 % CPU idle, no root).
  Reads InputPlumber's `deck-uhid` device (`/dev/hidraw*`, `28DE:12FB`) event-driven via `GLib.io_add_watch` +
  `inotify` hotplug on `/dev`, emits pure mouse and keyboard devices through `/dev/uinput` (right trackpad motion +
  debounced single-tap click, right stick pointer, left stick hi-res scroll, RT/LT clicks, `Steam + Start` pause
  toggle for desktop games), and opens a focusless `GtkLayerShell` (`Layer.TOP`, `KeyboardMode.NONE`) Steam-Deck-style
  virtual keyboard styled with the active GTK theme accent color (`X` / `Steam + X`, navigable with D-pad/left stick,
  right trackpad + contextual `R2`, key repeat, `Move` top/bottom, `Paste`, and Spanish/emoji layer). Updated
  `controller-on-desktop` in `install/pieces.tsv`.
- **Legion Go 2 internal microphone restored via WirePlumber (`50-legion-audio-mic.conf`)**
  ([Audio and Bluetooth](docs/3-hardware-support/3-audio-bluetooth.md)):
  disabled ALSA UCM on `alsa_card.pci-0000_c2_00.6` (Realtek ALC257) and disabled the dead AMD ACP PDM card
  (`acp-pdm-mach` / `snd_acp70`, which outputs flat `0x00000080` silence and caused UCM2 to hijack card 1 and gate
  ALC257's capture behind the 3.5 mm jack). Updated `legion/wireplumber/51-audio-priority.conf` for the restored
  `analog-stereo` nodes and registered `50-legion-audio-mic.conf` in `install/pieces.tsv`.

## 2026-12-11

- **Unified Quick Settings popup and native `xfce4-panel` pill (`xfce-quick-settings`)**
  ([Xfce](docs/5-desktop/1-xfce.md#quick-settings-menu-xfce-quick-settings)):
  added `common/xfce-wayland/quick-settings/` (`xfce-quick-settings` piece in `install/pieces.tsv`, `LI`) — a
  fixed-width (384 px) GTK3 + `gtk-layer-shell` one-shot popup styled with `Orchis-Green-Dark-Compact` and paired
  with an event-driven `xfce4-panel` 2.0 C plugin (`libquicksettings.so`, D-Bus UPower/NetworkManager/BlueZ +
  `pactl subscribe`). Covers output/mic volume (filtering unavailable HDMI UCM ports), global brightness (internal
  backlight + external monitors via `ddcutil` and `i2c-dev`), Wi-Fi/Bluetooth inline menus, passwordless
  `platform_profile` switching (`45-platform-profile.rules`), Do Not Disturb, global `mangowc` layout switching
  (`Dwindle`/`Scroller`/`Floating`) and Game Mode. Replaces `pulseaudio`, `power-manager-plugin`, the exit launcher
  and the `nm-applet`/`blueman` tray icons on `panel-1`.
- **Decky Loader scoped to Game Mode (`switch-mode-root`)**:
  `common/steam/install-passwordless-switch.sh` now writes `/etc/sv/decky/down` and stops `decky` on desktop
  sessions, and removes `down` + starts `decky` on `game`, preventing Decky's `Panel de Control` from reasserting
  `platform_profile=custom` over Xfce's power profiles.
- **Audio priority updated for ALSA UCM (`HiFi`) node names** (`legion/wireplumber/51-audio-priority.conf`).

## 2026-12-05

- **Cursor switched to Oreo Spark Lime and Xfce backgrounds themed to the Super Game Bro palette**
  ([Look and feel](docs/5-desktop/2-look-and-feel.md#icons-theme-and-cursor)):
  replaced `volantes_cursors` with `oreo_spark_lime_cursors` (`oreo-spark-lime-cursors.tar.gz`, Oreo Cursors from
  xfce-look.org `p/1360254`, uploaded to Release `assets-2026-10-26`) across mango, labwc, Xfce xsettings, LightDM
  greeter and Vesktop Flatpak. Added `common/xfce/recolor-xfce-backgrounds.py` (`xfce-backgrounds` piece in
  `install/pieces.tsv`, stage 7) to generate `~/.local/share/backgrounds/xfce-terminal/` from
  `/usr/share/backgrounds/xfce/` preserving vector SVGs and fixing the upstream `+3.375 px` border offset in
  `xfce-light.svg`.

## 2026-12-04

- **Primary terminal migrated to `xfce4-terminal` (`xterm` kept as historical fallback)**
  ([Look and feel](docs/5-desktop/2-look-and-feel.md#terminal-xfce4-terminal-and-xterm-as-historical-fallback),
  [Steam](docs/6-game-mode/1-steam.md#terminal-as-a-game), [Library art](docs/6-game-mode/6-library-art.md#terminal)):
  configured `xfce4-terminal` (`xfce4-terminal.xml`) with the Super Game Bro palette, `JetBrainsMono NFM Blocks 10`,
  `108x35`, login shell and visible menubar on interactive windows; TUI/command launchers (`btop`, `void-update`,
  `mango-keys`, `mango-scratchpad`, `xdg-terminal-exec` with arguments) pass `--hide-menubar`, and `mango-keys` /
  `mango-scratchpad` use `--disable-server` so `flock` and `Super+K` toggle stay isolated. Added `btop.conf`
  (`color_theme = "TTY"`, `theme_background = False`) so `btop` matches the terminal palette. Renamed `common/xterm/`
  → `common/terminal/` (keeping `Xresources` and `xterm-papirus.xpm` as historical fallback), `xterm-steam` →
  `terminal-steam` (with `GTK_THEME=Orchis-Teal-Dark-Compact` for dark mode in `gamescope`) and `art-xterm/` →
  `art-terminal/` (label `TERMINAL`, Papirus `org.xfce.terminal.svg`).

## 2026-11-20

- **Mako 5.0.0 and Adaptive `target_fps` ceiling behavior**
  ([Decky](docs/6-game-mode/5-decky.md#mako-and-fps-limiting), [SteamOS parity](docs/6-game-mode/4-steamos-parity.md#fps-limit-and-vrr)):
  verified with Panel de Control `0.94.1` (which adds native MAKO 5.0.0 under `~/.local/share/panel-de-control/mako/5`)
  and Borderlands 3 that official `mako/5` still defaults to `mailbox_presentation_compatibility = false` /
  `swapchain_image_count_compatibility = false` / `adaptive_stable_cadence = true` and requires `version=1` in
  `launcher.conf`, so the `mako.py` patch remains needed after plugin updates. Clarified that Mako **Adaptive**
  `target_fps` only fills frames *below* the target (`base_fps_cap = 0`, not exposed in Panel de Control) and does not
  cap games already running above it: pair Adaptive with the **in-game FPS limiter** to cap the ceiling, or disable
  Mako so Steam's QAM limiter works.

## 2026-11-14

- **Mako frame generation: `MAILBOX` presentation and Adaptive FPS target**
  ([Decky](docs/6-game-mode/5-decky.md#mako-and-fps-limiting), [SteamOS parity](docs/6-game-mode/4-steamos-parity.md#fps-limit-and-vrr)):
  `mako-launch` disables `VkLayer_FROG_gamescope_wsi` (`DISABLE_GAMESCOPE_WSI=1`) to avoid frame-pacing collapse, so
  FIFO swapchains under Xwayland/VKD3D add heavy input lag and Steam's QAM FPS limiter (`GAMESCOPE_LIMITER_FILE`) has no
  effect under Mako. Documented enabling `mailbox_presentation_compatibility = true` and
  `swapchain_image_count_compatibility = true` in Panel de Control's `mako.py` to eliminate input lag, and using Mako's
  **Adaptive** mode (`target_fps` in Panel de Control) to cap and pace FPS cleanly without editing `conf.toml` externally
  (which triggers `mako_conflict`).

## 2026-11-13

- **Runtime `sleep.target.wants` units in `systemd-compat`** ([systemd-compat](docs/2-base-system/4-systemd-compat.md)):
  Panel de Control 0.89.0's `SleepCoreGuard` writes a oneshot unit (`panel-de-control-sleep-cores.service`) under
  `/run/systemd/system/sleep.target.wants/` and runs `systemctl daemon-reload` to bring offline CPU cores back online
  before sleep. On Void, `systemctl daemon-reload` now collects those units into `/run/systemd-compat/sleep-pre/` and
  removes `/run/systemd/system` immediately (so `dracut`, `e2scrub_all`, and `install-systemd-compat.sh` still see no
  running systemd), and `/etc/elogind/system-sleep/systemd-compat` runs them on `pre` before sleep. `void-update`
  (`--systemd`) also watches `/?run/systemd` paths and verifies the `elogind` hook.

## 2026-10-24

- **The audit ends with its findings** ([Claude Code](docs/8-maintenance/3-claude-code.md)): `common/agent/audit-void.sh`
  gains section 5, every problem once with its severity (CRITICAL only for network, login, boot or remote access lost,
  or data at risk), the figure that proves it and the default fix. A daemon started by both runit and D-Bus is one
  finding with its measured relaunch rate (and, when runit won this boot, a warning that the next boot may lose the
  race); a service of the network, login or remote access that is down is CRITICAL; stray orphans come with
  `xbps-remove` by name (never `-o`: the backup kernel is an orphan on purpose). New processes are counted by parent,
  without the audit's own: the global count, and its "relaunches in a loop?" hint, had made an agent blame 116 of the
  audit's own processes on a 1/s `polkitd` loop.
- **The maintenance agent has one source** (private repository, `agents/`): a short core with hard limits, a fixed
  procedure, an answer template and a worked example, plus reference notes read only when needed; `build.sh` writes
  Claude Code's and Antigravity's copies, and `agents/evals/` measures each change against real cases.
- **The audit reports the own patches** (section 2 and 5): each patched package's last patch test (STILL NEEDED,
  ALREADY INCLUDED…) against the version Void publishes now; a WARN when Void publishes a newer version than the one
  tested (`void-update --summary` tests it again). Files that no piece explains now come with "find what put it there
  and add it as a piece or a recipe line; delete none": the old "or something to remove" made agents propose
  `sudo rm` of files like `/etc/xbps.d/00-repository-main.conf` (3 of 20 answers; 0 of 20 with the new text).
- **Two IdeaPad-only pieces move into the repository** (`I` in `install/pieces.tsv`, `manual`): the Wi-Fi with iwd
  (`common/network/ideapad-wifi-iwd.sh`, [network](docs/2-base-system/2-network.md)) and BFQ on its internal
  mechanical disk (`common/disk/ideapad-bfq.sh`, [storage](docs/2-base-system/3-storage.md)). Until now they lived
  only in the IdeaPad's recipe and the audit reported their files as explained by no piece. The silent-boot piece
  also lists `/etc/modules-load.d/dm-raid.conf.disabled`.
- **`polkitd` out of runit on both machines** ([installation](docs/1-platform/2-installation.md)): D-Bus starts it on
  demand. With both, the loser of the boot race was relaunched once a second (the IdeaPad, 2026-10-23); verified
  after rebooting on both.

## 2026-10-22

- **Steam's "check for updates" asks void-update** (`/usr/local/bin/steamos-update`, [Game Mode](docs/6-game-mode/2-game-mode.md)):
  it says how many updates are pending (packages and Flatpak, the same list as the panel icon) or that there are none;
  it never applies them (that stays on the desktop, with `void-update`). Steam calls it from SteamOS's
  `/usr/bin/steamos-polkit-helpers/`, which did not exist, so every check had ended in "error": the installer now links
  `steamos-update` and a `jupiter-biosupdate` ("no BIOS update") there. Steam's rules, read in its log: the check comes as
  `--enable-duplicate-detection check`, and for the BIOS 7 means "update available", so "up to date" is 0. The count shows
  as the update's version (`38-updates`). **"Apply" opens a `void-update` shortcut** of the library
  (`common/steam/void-update-steam`, [Steam](docs/6-game-mode/1-steam.md#void-update-as-a-game)): void-update in a
  full-screen terminal, with the password typed on Steam's keyboard; nothing is updated without it.

## 2026-10-18

- **A tour, with screenshots** ([docs/tour.md](docs/tour.md); two of them in the README): power-on, the Xfce
  desktop and its window snapping, Game Mode with SteamOS's interface, Decky, the controller seen as a Steam Deck's,
  and a light and a heavy game. Seven screenshots of the real machine in `docs/images/` (WebP, 736 KB; the Steam avatar
  and the controller's id blurred); their third-party content credited in `THIRD_PARTY.md`. The repository's Xfce
  configuration now has the wallpaper the machine uses (`xfce-mouserace.svg`, not `xfce-x.svg`), so the screenshots,
  the configuration and a reinstall agree; the windows screenshot taken again.

## 2026-10-17

- **Tests for `ssh-find`** (`tests/ssh_find_test.py`, 31 checks, run by `tests/run.sh`; 106 in all): without a network,
  with real TCP connections to the loopback and the home network's parts faked — candidates (IPv4, IPv6, link-local
  on every interface), the neighbour table, simultaneous connections (the first that answers wins, a silent address
  costs one round), the order of the ways (last address, MAC in the table, names), a remembered address that is
  another machine's today, discovery rounds only when there are MACs to look for, the deadline, the MACs it learns,
  the state file and `--list`. (After the tag `v2026.10.17.1`.)

- **Rules for the inventory, as for a Void package** ([adding or changing a piece](docs/8-maintenance/4-this-repository.md#adding-or-changing-a-piece)):
  one piece per function; every file with exactly one owner (`verify.sh` now fails on two); `installs` only the paths
  that prove it is there; a new column **`undo`** (like `xbps-remove`: `--remove`, checked against the installer, `rm`,
  or the command); settings made by hand are pieces too (Steam's and Firefox's settings, Decky's plugins, Bluetooth
  pairings, Vesktop). 60 pieces. (After the tag `v2026.10.17`.) From a third outside review: every installed piece
  now needs its proof (the rule compared with "" and the table writes "-": `grub-hidden`, `direct-session` and the
  wallpaper patch had none), with two new forms, `grep:<file>:<regex>` and `xbps-local:<package>`; an installer is
  matched as a whole name in `install.sh` and the docs, not as a substring. From a fourth: `test-direct-session.sh` is
  now `install-direct-session.sh` (an installer named `test-…` was confusing; the old marker in `lightdm.conf` is still
  recognized), and a `grep:` proof that cannot be read without root says "not verifiable" instead of passing.
  From a fifth: `tests/run.sh` stops with a message as root (the scripts refuse root on purpose: 11 tests "failed" for
  that); `THIRD_PARTY.md` says the six Plymouth themes are in use again and what they take from Plymouth's `bgrt` and
  `spinner`; every `rm -rf` of a variable uses `${VAR:?}`; ShellCheck's SC2086 and SC2015 notes are now enforced by
  `verify.sh` (the `a && b || c` became `if`, the splitting on purpose says why); `like-steamos.sh` runs with
  `set -euo pipefail`; the diagnostic scripts moved to `legion/diag/` and `common/diag/`; Python: an unused import,
  `zip(strict=True)`, and the bubbles' opacity written so that it is plainly one per bubble (it already was).

- **The inventory, `install/pieces.tsv`** ([this repository](docs/8-maintenance/4-this-repository.md#the-inventory-installpiecestsv)):
  every piece the repository installs, one per line, enforced by `verify.sh` (every file has its piece, every installer
  its place in the reinstall), checked on each machine by the audit and read by the maintenance agents. Writing it
  found what the reinstall had lost: `install.sh` now installs systemd-compat, Plymouth and `ssh-find`, both reinstall
  documents the wallpaper patches (xfdesktop, Thunar), and Game Mode keeps its loading screen (the `--no-loading-screen`
  of 2026-10-04 had stayed in the reinstall after Plymouth came back). The IdeaPad-only `bluetooth-at-boot.sh` and
  `greeter-without-atspi.sh` are named in their pages.

- **systemd-compat** (`common/systemd-compat/`, [systemd-compat](docs/2-base-system/4-systemd-compat.md)): Decky
  plugins made for SteamOS (Hooandee's Panel de Control and Colores) call `/usr/bin/systemctl restart plugin_loader`
  after updating themselves, `systemctl is-active inputplumber.service`, a `filter-chain` user unit and
  `systemd-inhibit`; on Void none of that existed (the restart button did nothing, Panel hid its controller section).
  Now `systemctl`, `journalctl` and `systemd-run` answer them with runit, the session's processes and elogind, without
  modifying the plugins and without anything resident; `/run/systemd` is never created. Decky logs to
  `/var/log/decky` (svlogd); `python3-yaml` and `caps` installed. `void-update --systemd [--ack]` reports what was not
  served, plugins whose systemd calls changed, and scripts that decide "is there systemd?" by `systemctl` existing;
  one line in the summary. `ssh-survey.sh` now knows runit by PID 1 (it was one of those scripts). 35 → 70 tests.

- **Controller layouts:** xterm and Vesktop use a copy of the layout Steam gives Firefox (Web Browser template, left
  stick as the mouse wheel), kept in `legion/steam/web-browser-layout-controller_steamos_handheld.vdf`
  ([Steam](docs/6-game-mode/1-steam.md#terminal-as-a-game)); the desktop layout takes its left stick from it. The
  keyboard opens with X, as in Valve's desktop template: the docs said RT+X, which no Valve layout has.

- **Plymouth's default is "B with B":** `install-plymouth.sh` without options installs Void B at power-on and Steam B
  as Game Mode's loading screen (before: Steam A for both); `--loading-same` keeps the boot's one for Game Mode.

## 2026-10-16

- **A second screen at another scale (a 4K TV at scale 2):** `wallpaper-watcher` now puts the panels on the external
  screen (xfce4-panel cannot name screens on labwc: `monitor-N-Unknown`, Automatic again without one) and restarts
  `xfdesktop` when a scale changes (4.20.2 drew the Legion's screen zoomed in and ignored its new wallpaper).
  `displays.xml` keeps two saved profiles, "Monitor MSI" and "Sala 4K", applied by themselves. The clock is alone in a
  third, top-centre panel, so it sits in the middle of the screen.

- **`ssh-find`** (`common/ssh-find/`, [network and SSH](docs/2-base-system/2-network.md#ssh-find-finding-the-machines)):
  SSH between the machines no longer depends on one mDNS name. A `ProxyCommand` tries at once the last address that
  worked, the neighbour table by MAC (IPv4 and IPv6 link-local with its interface) and every name, then discovery,
  in rounds for up to 15 s; it learns the machines' MACs; `HostKeyAlias` fixed per machine. Same on both machines,
  without root.

- **Plymouth again**, renewed (`common/boot/install-plymouth.sh`, [boot](docs/1-platform/3-boot.md#the-loading-animations)):
  six animations drawn from vectors at the panel's size — Steam A/B/C and Void A/B/C (A with the firmware logo, B the
  same symbol large, C Steam's mechanism with STEAM or Void's logo with its letters) — for the boot and, the same or
  another, for Game Mode's loading screen (`--loading-…`). `loglevel=2` with `splash` (`silent-boot.sh`): amdgpu's
  `pr_crit` overdrive warning took the screen before Plymouth. At shutdown, black without runit's lines (the animation
  is opt-in: it freezes on the Legion's panel). The Legion: `--void-b --loading-steam-b`.

- Game Mode's loading screen (`steam-loading`) follows the Plymouth theme in use: its frames (any number), the
  firmware logo only when the theme uses it and the theme's height; or a different screen of its own in
  `/usr/local/share/steam-loading/`. It opens at full screen size: before, the first frames came out small and
  cropped in the top-left corner.

## 2026-10-14

- **CI** (GitHub Actions): `install/verify.sh --ci` and the new automated tests (`tests/run.sh`) on every push;
  `verify.sh` also fails on unused catalog entries and broken links between the documents. Versions are dated tags,
  `vYYYY.MM.DD` ([this repository](docs/8-maintenance/4-this-repository.md#versions)).
- labwc: Xfce's settings windows (CSD) get the teal focus border, like Firefox and Steam.
- Commands and installed files no longer hard-code the user name (`$USER`, `$HOME`, `$(hostname)`, `@TARGET_USER@`).
- Documentation reorganized **by the system's layers** (`docs/1-platform` … `docs/8-maintenance`), one page per topic
  with install, check and problems, and [docs/reinstall.md](docs/reinstall.md) as the order of execution. Logs, the
  long rationale and Claude Code's context moved to the private companion repository.
- Public release done properly: **MIT** for this repository's own work, `THIRD_PARTY.md` and `LICENSES/` for what is not
  ours, the GPL binaries' sources in the Release, `local.env.age` moved to the private repository and removed from the
  history, **ShellCheck** clean and part of `verify.sh`.
- `void-update`'s summary fits half a terminal (symbols, short lines; detail under warnings or with `-v`).
- **Power button like the Steam Deck:** press = suspend, held ~3 s = power menu, in Game Mode and on the desktop
  (`common/power-button/`); elogind no longer powers off at the first press.

## 2026-10-13

- The old Spanish argument and option aliases removed.
- `local.env` kept encrypted (age, passphrase), with `install/secrets.sh`.

## 2026-10-11

- **`void-update`** replaces `update-system`: panel icon, checks without root on network connect and every 6 h,
  notifications, Void's news, services with old code, the summary. Both machines migrated to this repository's names
  (`install/migrate.sh`).

## 2026-10-09

- This repository: the Legion's documentation and pieces in English, private values as `@NAME@`, binaries in a
  Release, translatable messages.
- Own patches are **tested against the new code** (`patch-still-needed`) instead of assumed from versions.
- Patched `xfdesktop` and `Thunar`: choosing a wallpaper works on Wayland.
- Decky's "Colores" plugin (controllers' RGB) with `hidapi`.

## 2026-10-08

- steamos-manager with the `set_clocks` patch (no more manual-clock errors); the manual GPU clock and the overdrive.
- `rtkit` started only by D-Bus (it ran twice and looped).
- InputPlumber's CPU use measured and left as is.

## 2026-10-07

- Screen sharing: the wlroots portal with three patches (window sessions restored, no repeated chooser, the chooser
  knows who asks), the chooser always on top; in Game Mode, SteamOS's gamescope portal and a gamescope patch for a
  PipeWire crash.
- Remote Play in Game Mode (32-bit PipeWire modules and VA-API).
- The `void-maintainer` agent.

## 2026-10-06

- Desktop portals and the own screen-share chooser; Discord (Vesktop) through Flatpak, with its art and icons.
- Focus follows the mouse without raising; Xwayland always alive.

## 2026-10-05

- **SteamOS parity**, compared live with a Steam Deck (sysctl, huge pages, real-time audio, earlyoom, gamemode,
  preemption, memlock, gamescope's layer, the FPS limiter); the FPS limit's half-rate solved with VRR.
- The microSD's Steam library mounted at boot; Firefox as a game in Game Mode; `audio-ctrl` and `audio-priority`.

## 2026-10-04

- **InputPlumber** (Valve controller, body gyroscope), **fine TDP** via DKMS, **steamos-manager**, Decky.
- Steam in the background on the desktop with `extest`; Steam closes cleanly on every way out; mode switching without
  a race with elogind.
- Hidden GRUB, no Plymouth; hibernation with the brightness restored; `s2idle`.
- Wi-Fi without power saving, avahi only over Wi-Fi, `udev-net`; `wallpaper-watcher`; Game Mode follows a hot-plugged
  monitor and uses the desktop's cursor; the kernel held in the 6.18 series.

## 2026-10-03

- Installed: Void Linux + Xfce, replacing SteamOS. Game Mode like SteamOS, Xfce on Wayland (labwc) as the normal
  desktop, GRUB with the XS1000's Windows entry and the "void-xterm" theme, per-monitor window scripts.
