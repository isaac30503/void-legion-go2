#!/bin/bash
# install.sh — the Legion's reinstall (docs/reinstall.md, stages 1–19) as
# numbered stages. Run it as the user (not with sudo): it asks for sudo where needed. The stages that
# are done by hand (Steam, desktop, log in…) are shown and it waits for Enter; at a reboot it stops and says
# how to go on. docs/reinstall.md is the reference: each stage names its page, and its commands are that page's.
#   bash install/install.sh --list            the stages
#   bash install/install.sh                   from the next pending stage (remembered in ~/.local/state)
#   bash install/install.sh --from N          from stage N
#   bash install/install.sh --only N          only stage N
#   bash install/install.sh --dry-run [...]   shows the commands without running them
set -euo pipefail
R=$(dirname "$(readlink -f "$0")"); until [ -f "$R/lib/common.sh" ] || [ "$R" = / ]; do R=$(dirname "$R"); done
. "$R/lib/common.sh"
need_user
REPO="$REPO_ROOT"
B="$REPO/build"
STATE="$HOME/.local/state/void-legion-install.stage"
DRY=; FROM=; ONLY=; LIST=
while [ $# -gt 0 ]; do
    case "$1" in
        --list) LIST=1 ;; --dry-run) DRY=1 ;;
        --from) FROM=$2; shift ;; --only) ONLY=$2; shift ;;
        *) t "unknown option: %s" "$1" >&2; exit 2 ;;
    esac; shift
done

# Each stage (its title is a translatable message: no "%" in it): title | kind (run, manual, reboot) | commands (run in bash, with REPO
# and B set and the translation function t loaded: messages to the user go with t, not echo). A line of the commands that starts
# with "# " is an instruction for a person, shown through the catalog (no "%" in it either); one with "#   " (indented) is a
# command for the person to run, shown as it is.
S_TITLE=(); S_KIND=(); S_CMD=()
stage() { S_TITLE+=("$1"); S_KIND+=("$2"); S_CMD+=("$3"); }

# The private companion repository (Claude Code's context, the logs' archive): the clone's origin + "-private"
SR=$(git -C "$REPO" remote get-url origin 2>/dev/null | sed -E 's#^(https://github.com/|git@github.com:)##; s#\.git$##')-private
export SR

stage "1. Install Void (docs/1-platform/2-installation.md)" manual \
'# By hand, from the Void live ISO: sudo void-installer with the table of docs/1-platform/2-installation.md (and its two traps).
# Then the IdeaPad'"'"'s key in ~/.ssh/authorized_keys, and: sudo rmdir /mnt/home /mnt/steamos-home (if they exist).'
stage "2. The repository: binaries, local.env (from local.env.age), build/" run \
'bash "$REPO/install/fetch-assets.sh"
[ -s "$REPO/local.env" ] || bash "$REPO/install/secrets.sh" open    # asks the passphrase (docs/sanitization.md)
bash "$REPO/install/render.sh" --check
bash "$REPO/install/render.sh"'
stage "3. System (docs/2-base-system/1-system.md)" reboot \
'sudo bash "$B/legion/steps-1-to-3.sh"'
stage "4. Network (docs/2-base-system/2-network.md)" run \
'sudo sh "$B/legion/avahi-wifi-only.sh"
sudo sh "$B/legion/wifi-no-powersave.sh"
sudo sh "$B/legion/udev-net.sh"'
stage "5. SSH in both directions (docs/2-base-system/2-network.md)" run \
'[ -f ~/.ssh/id_ed25519 ] || ssh-keygen -q -t ed25519 -N "" -C "$USER@$(hostname)" -f ~/.ssh/id_ed25519
mkdir -p ~/.ssh && cp "$B/legion/ssh-config" ~/.ssh/config && chmod 600 ~/.ssh/config
bash "$B/common/ssh-find/install-ssh-find.sh"
cat ~/.ssh/id_ed25519.pub
t "-> add that line to the IdeaPad'"'"'s ~/.ssh/authorized_keys; on the IdeaPad: ssh-keygen -R Legion-Go-Gen-2.local"'
stage "6. Desktop: packages and Bluetooth (docs/5-desktop/1-xfce.md)" run \
'sudo bash "$B/legion/desktop-1-root.sh"'
stage "7. Desktop: the user's pieces (docs/5-desktop/1-xfce.md)" run \
'V="$B/common"
mkdir -p ~/.bashrc.d && cp "$V/shell/99-exec-fish.sh" ~/.bashrc.d/
grep -q "bashrc.d" ~/.bashrc || { cp ~/.bashrc ~/.bashrc.bak && cat "$V/shell/bashrc-block.sh" >> ~/.bashrc; }
mkdir -p ~/.config/fish/functions ~/.local/bin
bash "$B/install/install-i18n.sh"
cp "$V/fish/functions/"{__vl_t,fish_prompt,fish_greeting,disk-ops}.fish ~/.config/fish/functions/
cp "$V/fish/functions/"{install-pkg,remove-pkg,audio-ctrl,audio-priority}.fish ~/.config/fish/functions/
cp "$V/ssh-setup/ssh-setup.fish" ~/.config/fish/functions/
cp "$V/ssh-setup/ssh-survey.sh" ~/.config/fish/ && chmod +x ~/.config/fish/ssh-survey.sh
fish -c "fish_add_path -U ~/.local/bin"
bash "$V/void-update/install-void-update.sh" --no-tray   # void-update + patch test (the icon, at the end)
mkdir -p ~/.local/share/fonts ~/.themes ~/.local/share/icons
cp "$V/fonts/"*.ttf ~/.local/share/fonts/
cp -r "$V/terminal/jetbrains-blocks" ~/.local/share/fonts/ && chmod +x ~/.local/share/fonts/jetbrains-blocks/regenerate.sh
fc-cache -f ~/.local/share/fonts
tar xzf "$V/xfce/orchis-themes.tar.gz" -C ~/.themes/
python3 "$V/xfce/recolor-orchis-wingreen.py"
curl -fL "https://github.com/ful1e5/Bibata_Cursor/releases/download/v2.0.7/Bibata-Modern-Classic.tar.xz" -o /tmp/Bibata-Modern-Classic.tar.xz
echo "7d3495864e5bbef02f5e77de760b2905903b63c71495a78ef6306d19a3b556d8  /tmp/Bibata-Modern-Classic.tar.xz" | sha256sum -c -
tar -xf /tmp/Bibata-Modern-Classic.tar.xz -C ~/.local/share/icons/ && rm -f /tmp/Bibata-Modern-Classic.tar.xz
mkdir -p ~/.icons/default ~/.local/share/icons/default
ln -sfn ~/.local/share/icons/Bibata-Modern-Classic ~/.icons/Bibata-Modern-Classic
printf "[Icon Theme]\nInherits=Bibata-Modern-Classic\n" > ~/.icons/default/index.theme
printf "[Icon Theme]\nInherits=Bibata-Modern-Classic\n" > ~/.local/share/icons/default/index.theme
python3 "$V/xfce/recolor-xfce-backgrounds.py"
install -m 755 "$V/xfce/theme-switch" ~/.local/bin/theme-switch
if [ -f /usr/share/applications/io.github.celluloid_player.Celluloid.desktop ]; then
  xdg-mime default io.github.celluloid_player.Celluloid.desktop $(grep "^MimeType=" /usr/share/applications/io.github.celluloid_player.Celluloid.desktop | cut -d= -f2 | tr ";" "\n" | grep -E "^(video/|application/x-matroska$)")
fi
X="$V/terminal"; mkdir -p ~/.config/xfce4 ~/.config/btop ~/.local/share/xfce4/helpers
cp "$X/Xresources" ~/.Xresources && cp "$X/xterm-papirus.xpm" ~/.local/share/icons/
cp "$X/helpers.rc" ~/.config/xfce4/helpers.rc && cp "$X/xprofile" ~/.xprofile
cp "$X/btop.conf" ~/.config/btop/btop.conf
cp "$X/xfce4-terminal.desktop" ~/.local/share/xfce4/helpers/xfce4-terminal.desktop
cp "$X/xdg-terminal-exec" ~/.local/bin/ && chmod +x ~/.local/bin/xdg-terminal-exec
mkdir -p ~/.config/fastfetch && cp "$V/fastfetch/gen-config.py" ~/.config/fastfetch/ && python3 ~/.config/fastfetch/gen-config.py'
stage "8. Desktop: the login screen (docs/5-desktop/2-look-and-feel.md)" run \
'sudo bash "$B/legion/desktop-2-root.sh"'
stage "9. Xfce configuration — WITH THE SESSION CLOSED: run this stage from a text console (Ctrl+Alt+F2)" run \
'pkill -u "$(id -un)" -x xfconfd || true
L="$B/legion"; X="$B/common/xfce"
mkdir -p ~/.config/xfce4/xfconf ~/.config/gtk-3.0 ~/.local/bin ~/.config/autostart
cp -r "$L/xfce/xfce-perchannel-xml" ~/.config/xfce4/xfconf/
cp -r "$L/xfce/panel" ~/.config/xfce4/
cp "$L/xfce/gtk.css" ~/.config/gtk-3.0/gtk.css
cp "$X/"{window-snap,window-focus,new-windows} ~/.local/bin/ && chmod +x ~/.local/bin/{window-snap,window-focus,new-windows}
cp "$X/new-windows.desktop" ~/.config/autostart/
rm -f ~/.local/bin/{ventana-acoplar,ventana-foco,ventanas-nuevas} ~/.config/autostart/ventanas-nuevas.desktop   # the old Spanish names, if they are there (otherwise two watchers run)'
stage "10. Claude Code, with its context from the private repository (docs/8-maintenance/3-claude-code.md)" run \
'command -v claude >/dev/null || [ -x ~/.local/bin/claude ] || curl -fsSL https://claude.ai/install.sh | bash
P="$REPO-private"
[ -d "$P" ] || gh repo clone "$SR" "$P"
M=~/.claude/projects/$(echo ~/Work | sed "s/[^A-Za-z0-9]/-/g")/memory
mkdir -p ~/Work/.claude/agents "$M"
cp "$P/claude/CLAUDE-void-legion.md" ~/Work/CLAUDE.md
cp "$P/claude/memory/"*.md "$M/"
cp "$P/claude/agents/void-maintainer.md" ~/Work/.claude/agents/
t "-> log in: cd ~/Work && claude   (on the Legion itself)"'
stage "11. Boot: hidden GRUB, kernel held (docs/1-platform/3-boot.md); XS1000 connected" reboot \
'sudo bash "$B/legion/grub-root.sh"
sudo sh "$B/legion/grub-hidden.sh"
sudo xbps-pkgdb -m hold linux linux-headers
sudo sh "$B/common/boot/install-plymouth.sh"
t "-> unmount the XS1000 if it is mounted (udisksctl unmount -b /dev/sda4) before the reboot"'
stage "12. Steam (docs/6-game-mode/1-steam.md)" run \
'sudo sh "$B/common/steam/install-steam.sh"
mkdir -p ~/.local/share/applications ~/.local/lib/extest
cp "$B/legion/steam/steam-extest.desktop" ~/.local/share/applications/steam.desktop
install -m 755 "$B/legion/steam/extest/libextest.so" ~/.local/lib/extest/'
stage "13. By hand: log out and back in; open Steam FROM THE MENU, let it update, log in, close it" manual \
'# (docs/6-game-mode/1-steam.md)'
stage "14. Game Mode, the sessions and Xfce on Wayland (docs/6-game-mode/2-game-mode.md, docs/4-sessions/1-login-and-modes.md)" reboot \
'sudo sh "$B/common/steam/install-game-mode.sh"
sudo sh "$B/common/power-button/install-power-button.sh"
sudo sh "$B/common/steam/install-direct-session.sh"
sudo sh "$B/common/steam/install-passwordless-switch.sh"
sudo sh "$B/common/xfce-wayland/install-xfce-wayland.sh"
sudo sh "$B/common/xfce-wayland/install-xfce-mango.sh"
sudo bash "$B/common/xfce-wayland/xfdesktop-wallpaper/install-xfdesktop-wallpaper.sh"
sudo bash "$B/common/xfce-wayland/thunar-wallpaper/install-thunar-wallpaper.sh"
thunar -q || true'
stage "15. Hardware and SteamOS parity (docs/3-hardware-support/, docs/6-game-mode/3-steamos-manager.md)" reboot \
'sudo bash "$B/legion/install-inputplumber.sh"
sudo bash "$B/legion/tdp/install-tdp.sh"
sudo sh "$B/common/steam/steamos-manager/install-steamos-manager.sh"
sudo xbps-pkgdb -m manual speech-dispatcher
sudo sh "$B/legion/gpu-overdrive.sh"
sudo sh "$B/legion/brightness-on-wake.sh"
sudo bash "$B/legion/like-steamos.sh"
sudo sh "$B/common/systemd-compat/install-systemd-compat.sh"'
stage "16. microSD (docs/2-base-system/3-storage.md) — with Steam CLOSED" run \
'sudo sh "$B/legion/microsd-at-boot.sh"
t "-> in Steam, add /mnt/microsd as a library"'
stage "17. By hand in Steam and on the desktop (docs/reinstall.md, stage 17: Steam settings, Terminal and Firefox as games, Decky, art, controller layout, Bluetooth, Vesktop and screen sharing, audio order)" manual \
'# Follow stage 17 of docs/reinstall.md, item by item (1–8); each item links to its page. The scripted parts of it (the art one with Steam closed):
#   install -m 755 "$B/common/steam/terminal-steam" "$B/common/steam/firefox-steam" "$B/common/steam/void-update-steam" ~/.local/bin/
#   sudo sh "$B/common/steam/install-decky.sh"
#   python3 "$B/common/steam/art-terminal/generate.py"
#   bash "$B/legion/desktop-controller/install-desktop-controller.sh"
#   bash "$B/legion/portal-wlr-patch/build-portal-wlr.sh"; bash "$B/legion/screen-share/install.sh"
#   sudo sh "$B/common/steam/portal-gamescope/install-portal-gamescope.sh"; bash "$B/common/steam/gamescope-patch/build-gamescope.sh"
#   cp "$B/legion/wireplumber/51-audio-priority.conf" ~/.config/wireplumber/wireplumber.conf.d/'
stage "18. Check (docs/check.md and void-update)" manual \
'# void-update   → must end in "All in order" ("Todo en orden" in Spanish); then: void-update --tray --enable (panel icon)'
stage "19. Clean up: archive the logs of ~ in the private repository and delete them" run \
'P="$REPO-private"; D="$P/archive/logs-$(date +%F)"
[ -d "$P" ] || gh repo clone "$SR" "$P"
mkdir -p "$D" && cp ~/*.log "$D/" 2>/dev/null || true
git -C "$P" add -A && git -C "$P" commit -qm "logs of the reinstall" && git -C "$P" push -q
rm -f -- ~/*.log
t "-> logs archived in %s" "$D"'

N=${#S_TITLE[@]}
if [ -n "$LIST" ]; then
    for i in $(seq 0 $((N-1))); do printf '%2d  [%-6s] %s\n' $((i+1)) "${S_KIND[$i]}" "$(t "${S_TITLE[$i]}")"; done
    exit 0
fi
start=1
[ -r "$STATE" ] && start=$(( $(cat "$STATE") + 1 ))
[ -n "$FROM" ] && start=$FROM
end=$N
[ -n "$ONLY" ] && { start=$ONLY; end=$ONLY; }
export REPO B
for i in $(seq "$start" "$end"); do
    k=$((i-1))
    echo; t "==== %s/%s %s" "$i" "$N" "$(t "${S_TITLE[$k]}")"
    while IFS= read -r line; do
        case "$line" in
            "#  "*) printf '   | %s\n' "$line" ;;                      # an indented command: as it is
            "# "*)  printf '   | # %s\n' "$(t "${line#\# }")" ;;     # prose: through the catalog
            *)     printf '   | %s\n' "$line" ;;
        esac
    done <<< "${S_CMD[$k]}"
    [ -n "$DRY" ] && continue
    case "${S_KIND[$k]}" in
        manual)
            read -r -p "$(t "Done? Enter to go on, Ctrl+C to stop: ")" _ ;;
        run|reboot)
            read -r -p "$(t "Run it? [Y/n] ")" ans
            case "$ans" in [nN]*) t "stopped; to go on: bash install/install.sh --from %s" "$i"; exit 0 ;; esac
            I18N_REPO_DIR=$REPO bash -euo pipefail -c '. "$REPO/lib/i18n.sh"; eval "$1"' _ "${S_CMD[$k]}" || { t "!! stage %s failed; fix it and: bash install/install.sh --from %s" "$i" "$i"; exit 1; } ;;
    esac
    mkdir -p "$(dirname "$STATE")"; echo "$i" > "$STATE"
    if [ "${S_KIND[$k]}" = reboot ]; then
        t "-> reboot now (sudo reboot); afterwards: bash install/install.sh   (it goes on at stage %s)" "$((i+1))"
        exit 0
    fi
done
[ -z "$DRY" ] && t "all stages done"
exit 0
