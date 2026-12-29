#!/usr/bin/env bash
# Does the AppImage's setup window open on X11, on a PC without libxkbcommon-x11? The release's Linux job runs this
# before anything is published (.github/workflows/release.yml), in a bare Ubuntu 22.04, the oldest system the program is
# for and the one AppImage's catalog tests on:
#
#     docker run --rm -v "$PWD:/repo:ro" ubuntu:22.04 bash /repo/scripts/linux_window_check.sh /repo/dist/<the AppImage>
#
# It installs an X server without a screen (Xvfb) and the X11 libraries every desktop has, then starts, as a user:
# 1. the AppImage, as a double click does: its window must open;
# 2. the program and its libraries as the setup puts them in the game's folder: its window must open;
# 3. the program alone: no window can open, and it must say which package is missing, then end.
# (v0.7.1 opened none: `--version`, all the release asked of it then, needs no window.)
set -euo pipefail

fail() { echo "linux_window_check: $*" >&2; exit 1; }

if [ "${1:-}" != --started ]; then
    app=${1:?the AppImage}
    [ -x "$app" ] || fail "no program at $app"
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -q >/dev/null
    apt-get install -yq --no-install-recommends xvfb xdotool libx11-6 libx11-xcb1 libxcursor1 libxi6 libxrandr2 >/dev/null
    if ldconfig -p | grep -q libxkbcommon-x11; then
        fail "this system has libxkbcommon-x11, so the check would show nothing"
    fi
    install -d -o 1000 -g 1000 /tmp/player
    exec setpriv --reuid=1000 --regid=1000 --clear-groups env HOME=/tmp/player bash "$0" --started "$app"
fi
app=$2
cd "$HOME"

export DISPLAY=:99
unset WAYLAND_DISPLAY WAYLAND_SOCKET
Xvfb "$DISPLAY" -screen 0 1920x1080x24 >xvfb.log 2>&1 &
server=$!
trap 'kill $server 2>/dev/null || true' EXIT
for _ in $(seq 50); do
    xdotool getdisplaygeometry >/dev/null 2>&1 && break
    sleep 0.2
done
xdotool getdisplaygeometry >/dev/null || { cat xvfb.log >&2; fail "the X server did not start"; }

# <what it is> <program> [arguments]: started, its window waited for, then stopped with all it started
opens() {
    local what=$1 pid name=""
    shift
    setsid "$@" >said.log 2>&1 &
    pid=$!
    for _ in $(seq 120); do
        name=$(xdotool search --onlyvisible --name '^TotK NS2E: setup' getwindowname 2>/dev/null | head -n 1 || true)
        [ -z "$name" ] || break
        kill -0 "$pid" 2>/dev/null || break
        sleep 0.5
    done
    kill -- "-$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    [ -n "$name" ] || { cat said.log >&2; fail "$what opened no window"; }
    echo "linux_window_check: $what opened \"$name\""
    for _ in $(seq 50); do
        xdotool search --onlyvisible --name '^TotK NS2E: setup' >/dev/null 2>&1 || return 0
        sleep 0.2
    done
    fail "$what's window did not close"
}

opens "the AppImage" "$app" --appimage-extract-and-run

"$app" --appimage-extract >/dev/null
mkdir game alone
cp squashfs-root/usr/bin/TotK-NS2E game/
cp -r squashfs-root/usr/lib/totk-ns2e "game/TotK NS2E libs"
opens "the program in the game's folder" ./game/TotK-NS2E --output user

cp squashfs-root/usr/bin/TotK-NS2E alone/
status=0
timeout 60 ./alone/TotK-NS2E --output user >said.log 2>&1 || status=$?
if [ "$status" = 0 ] || [ "$status" = 124 ] || ! grep -q "libxkbcommon-x11-0" said.log; then
    cat said.log >&2
    fail "the program without its libraries (exit $status) did not say which package is missing"
fi
echo "linux_window_check: the program without its libraries says which package is missing"
