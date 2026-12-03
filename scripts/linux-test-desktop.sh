#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs a command inside a private headless Wayland desktop, for testing Linux capture where no real desktop
# is available (WSL2, CI, SSH). Nothing appears on screen; the compositor renders into memory.
#
#   gnome: gnome-shell --headless with a virtual monitor, GNOME's ScreenCast API and xdg-desktop-portal-gnome.
#          The GNOME portal shows a picker nobody can click here, so use `--session mutter` with this one.
#   sway:  sway on wlroots' headless backend with xdg-desktop-portal-wlr set to pick the output without
#          asking, so the real portal path (`--session portal`) runs unattended.
#
# Each run gets its own D-Bus session, so its portal never mixes with another desktop's.
# Needs scripts/setup-linux-capture.sh first.
#
# Usage: scripts/linux-test-desktop.sh gnome|sway [--size 1920x1080] [--refresh 60] -- command [args...]
# Example:
#   scripts/linux-test-desktop.sh sway --refresh 120 -- \
#       build/linux-gcc-release/src/cli/camawesome-cli capture --gate --fps 120 --seconds 30 --out /tmp/a.mkv
set -euo pipefail

if [ "${1:-}" != "--inner" ]; then
    exec dbus-run-session -- bash "$0" --inner "$@"
fi
shift

desktop="${1:?gnome or sway}"
shift
size=1920x1080
refresh=60
while [ $# -gt 0 ]; do
    case "$1" in
        --size) size="$2"; shift 2 ;;
        --refresh) refresh="$2"; shift 2 ;;
        --) shift; break ;;
        *) echo "unknown option $1" >&2; exit 2 ;;
    esac
done
[ $# -gt 0 ] || { echo "no command given" >&2; exit 2; }

runtime="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
work="$(mktemp -d)"
pids=()
cleanup() {
    for p in "${pids[@]}"; do kill "$p" 2>/dev/null || true; done
    wait 2>/dev/null || true
    rm -rf "$work"
}
trap cleanup EXIT

# WSLg exports DISPLAY and WAYLAND_DISPLAY for its own desktop. The test desktop must not attach to them,
# but VA-API under WSL2 reaches Mesa's d3d12 driver through X11, so the command gets DISPLAY back.
outer_display="${DISPLAY:-}"
unset DISPLAY WAYLAND_DISPLAY
export XDG_SESSION_TYPE=wayland

# PipeWire and WirePlumber: reuse the user's (systemd starts them on a normal desktop), else start them.
if ! pw-cli info 0 >/dev/null 2>&1; then
    pipewire >"$work/pipewire.log" 2>&1 & pids+=($!)
    sleep 0.5
    wireplumber >"$work/wireplumber.log" 2>&1 & pids+=($!)
    sleep 1
fi

case "$desktop" in
gnome)
    export XDG_CURRENT_DESKTOP=GNOME
    display_name=camawesome-gnome
    # Mutter's virtual monitors take WxH (refresh 60) up to GNOME 46; later versions also take WxH@R.
    monitor="$size"
    if gnome-shell --help 2>&1 | grep -q "WxH@R"; then monitor="${size}@${refresh}"; fi
    gnome-shell --headless --wayland --no-x11 --wayland-display "$display_name" --virtual-monitor "$monitor" \
        >"$work/gnome-shell.log" 2>&1 & pids+=($!)
    ;;
sway)
    export XDG_CURRENT_DESKTOP=sway
    display_name=""
    cat >"$work/sway.conf" <<EOF
output HEADLESS-1 mode ${size}@${refresh}Hz position 0 0
exec dbus-update-activation-environment WAYLAND_DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE XDG_CONFIG_HOME
EOF
    cat >"$work/xdpw.conf" <<EOF
[screencast]
output_name=HEADLESS-1
chooser_type=none
max_fps=${refresh}
EOF
    # Route the ScreenCast portal to the wlroots backend (Ubuntu ships no sway-portals.conf). A private
    # config home keeps this out of the user's own ~/.config.
    mkdir -p "$work/config/xdg-desktop-portal"
    cat >"$work/config/xdg-desktop-portal/sway-portals.conf" <<EOF
[preferred]
default=gtk
org.freedesktop.impl.portal.ScreenCast=wlr
org.freedesktop.impl.portal.Screenshot=wlr
EOF
    export XDG_CONFIG_HOME="$work/config"
    before="$(ls "$runtime" | grep '^wayland-[0-9]*$' || true)"
    WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 WLR_HEADLESS_OUTPUTS=1 \
        sway -c "$work/sway.conf" >"$work/sway.log" 2>&1 & pids+=($!)
    ;;
*) echo "unknown desktop $desktop (gnome or sway)" >&2; exit 2 ;;
esac

# Wait for the compositor's Wayland socket.
for _ in $(seq 1 100); do
    if [ -n "$display_name" ]; then
        [ -S "$runtime/$display_name" ] && break
    else
        new="$(comm -13 <(echo "$before") <(ls "$runtime" | grep '^wayland-[0-9]*$' || true) | head -n1)"
        [ -n "$new" ] && display_name="$new" && break
    fi
    sleep 0.1
done
if [ -z "$display_name" ] || [ ! -S "$runtime/$display_name" ]; then
    echo "compositor did not start; log:" >&2
    cat "$work"/*.log >&2
    exit 1
fi
export WAYLAND_DISPLAY="$display_name"
dbus-update-activation-environment WAYLAND_DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE ${XDG_CONFIG_HOME:+XDG_CONFIG_HOME}

if [ "$desktop" = sway ]; then
    /usr/libexec/xdg-desktop-portal-wlr -c "$work/xdpw.conf" -l "${CAMAWESOME_XDPW_LOG:-WARN}" >"$work/xdpw.log" 2>&1 & pids+=($!)
fi
sleep 2 # let the shell finish starting (GNOME registers its D-Bus services late)

echo "test desktop: $desktop on $WAYLAND_DISPLAY, $size at ${refresh} Hz requested; logs in $work" >&2
status=0
DISPLAY="$outer_display" "$@" || status=$?
if [ "${CAMAWESOME_KEEP_LOGS:-}" = 1 ]; then
    mkdir -p /tmp/camawesome-test-desktop && cp "$work"/*.log /tmp/camawesome-test-desktop/ 2>/dev/null || true
fi
exit "$status"
