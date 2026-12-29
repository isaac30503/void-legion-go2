# shellcheck shell=bash
# shellcheck disable=SC2154  # configuration and colors: defined in base.sh (void-update sources them together)
# proton-cachyos.sh — optional Proton-CachyOS (SLR stable) tracking and updates inside void-update.
# Installed into a fixed Steam compatibility tool folder (proton-cachyos-slr, key "proton-cachyos-slr") so
# games never need manual re-selection after an update. Only active once installed (.version present), so
# machines without it (e.g. IdeaPad) make zero network requests.

VU_PROTON_DIR="$HOME/.local/share/Steam/compatibilitytools.d/proton-cachyos-slr"
VU_PROTON_VER="$VU_PROTON_DIR/.version"
VU_PROTON_API="https://api.github.com/repos/CachyOS/proton-cachyos/releases/latest"

# vu_proton_arch: x86_64_v3 when CPU has AVX2 + BMI2 + FMA, otherwise x86_64
vu_proton_arch() {
    if grep -m1 -q 'avx2' /proc/cpuinfo 2>/dev/null \
        && grep -m1 -q 'bmi2' /proc/cpuinfo 2>/dev/null \
        && grep -m1 -q 'fma' /proc/cpuinfo 2>/dev/null; then
        echo x86_64_v3
    else
        echo x86_64
    fi
}

# vu_proton_latest_tag: prints latest stable tag_name from GitHub releases/latest (non-prerelease)
vu_proton_latest_tag() {
    command -v curl >/dev/null || return 1
    local json
    json=$(timeout "$check_timeout" curl -fsSL -H 'Accept: application/vnd.github+json' "$VU_PROTON_API" 2>/dev/null) || return 1
    printf '%s' "$json" | sed -n 's/.*"tag_name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' | head -1
}

# vu_proton_check: updates $VU_STATE/proton ("proton-cachyos-slr old -> new") if installed and outdated
vu_proton_check() {
    : > "$VU_STATE/proton.new"
    if [ -r "$VU_PROTON_VER" ]; then
        local cur latest
        cur=$(tr -d '[:space:]' < "$VU_PROTON_VER")
        latest=$(vu_proton_latest_tag) || latest=
        if [ -n "$latest" ] && [ "$latest" != "$cur" ]; then
            printf 'proton-cachyos-slr %s -> %s\n' "${cur:-(unknown)}" "$latest" > "$VU_STATE/proton.new"
        fi
    fi
    mv -f "$VU_STATE/proton.new" "$VU_STATE/proton"
}

# vu_proton_update [--install]: updates Proton-CachyOS SLR (or installs it with --install).
# Downloads tar.xz + sha512sum, verifies checksum, rewrites compatibilitytool.vdf with a fixed key,
# and swaps the directory atomically with mv.
vu_proton_update() {
    local install_mode='' cur='' latest arch asset base_url tmp stage top
    [ "${1:-}" = --install ] && install_mode=1
    if [ -r "$VU_PROTON_VER" ]; then
        cur=$(tr -d '[:space:]' < "$VU_PROTON_VER")
    elif [ -z "$install_mode" ]; then
        return 0
    fi

    latest=$(vu_proton_latest_tag) || latest=
    if [ -z "$latest" ]; then
        warn "Proton-CachyOS: could not query latest release"
        [ -n "$install_mode" ] && return 5 || return 0
    fi
    if [ -n "$cur" ] && [ "$latest" = "$cur" ]; then
        : > "$VU_STATE/proton"
        [ -n "$install_mode" ] && ok "Proton-CachyOS is already up to date (%s)" "$cur"
        return 0
    fi

    arch=$(vu_proton_arch)
    asset="proton-${latest}-${arch}.tar.xz"
    base_url="https://github.com/CachyOS/proton-cachyos/releases/download/${latest}"
    echo
    if [ -n "$cur" ]; then
        step "Proton-CachyOS: updating %s -> %s (%s)" "$cur" "$latest" "$arch"
    else
        step "Proton-CachyOS: installing %s (%s)" "$latest" "$arch"
    fi

    tmp=$(mktemp -d) || return 5
    if ! curl -fL --progress-bar -o "$tmp/$asset" "$base_url/$asset" \
        || ! curl -fsSL -o "$tmp/proton-${latest}-${arch}.sha512sum" "$base_url/proton-${latest}-${arch}.sha512sum"; then
        err "Proton-CachyOS: download failed (%s)" "$asset"
        rm -rf "$tmp"
        return 5
    fi

    if ! (cd "$tmp" && sha512sum -c "proton-${latest}-${arch}.sha512sum" >/dev/null); then
        err "Proton-CachyOS: checksum verification failed"
        rm -rf "$tmp"
        return 5
    fi

    mkdir -p "$(dirname "$VU_PROTON_DIR")"
    stage="$VU_PROTON_DIR.new"
    rm -rf "$stage"
    mkdir -p "$stage"
    if ! tar -xJf "$tmp/$asset" -C "$stage"; then
        err "Proton-CachyOS: extraction failed"
        rm -rf "$tmp" "$stage"
        return 5
    fi
    rm -rf "$tmp"

    # Unwrap single top-level directory from the tarball into $stage
    top=$(find "$stage" -mindepth 1 -maxdepth 1 -type d | head -1)
    if [ -n "$top" ] && [ -f "$top/proton" ]; then
        mv "$top" "$VU_PROTON_DIR.stage"
        rm -rf "$stage"
        stage="$VU_PROTON_DIR.stage"
    fi

    cat > "$stage/compatibilitytool.vdf" <<'EOF'
"compatibilitytools"
{
  "compat_tools"
  {
    "proton-cachyos-slr"
    {
      "install_path" "."
      "display_name" "Proton-CachyOS (SLR)"
      "from_oslist"  "windows"
      "to_oslist"    "linux"
    }
  }
}
EOF
    printf '%s\n' "$latest" > "$stage/.version"

    if [ -d "$VU_PROTON_DIR" ]; then
        if pgrep -u "$(id -u)" -f "$VU_PROTON_DIR" >/dev/null 2>&1; then
            warn "Proton-CachyOS: a game is currently running with it; the new version will apply on next launch"
        fi
        rm -rf "$VU_PROTON_DIR.old"
        mv "$VU_PROTON_DIR" "$VU_PROTON_DIR.old"
        mv "$stage" "$VU_PROTON_DIR"
        rm -rf "$VU_PROTON_DIR.old"
    else
        mv "$stage" "$VU_PROTON_DIR"
    fi

    : > "$VU_STATE/proton"
    if [ -n "$cur" ]; then
        ok "Proton-CachyOS updated to %s" "$latest"
    else
        ok "Proton-CachyOS installed (%s): restart Steam to select \"Proton-CachyOS (SLR)\"" "$latest"
    fi
    return 0
}
