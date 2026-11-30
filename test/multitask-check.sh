#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# shellcheck disable=SC2046  # word-split coordinates
# Settings > System > Multitasking: "When I snap a window, show what I can snap next to it" (Snap Assist,
# wine-sg 9025), as Windows 10's: on until turned off (Explorer\Advanced, SnapAssist); clicking it writes 0,
# again 1. Needs wine-sg, Xvfb, xdotool; skips (77) without. SG_SETTINGS_EXE: another build -- mutant
# SG_MUTANT_SNAPASSIST_SETTING_STILL.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
RC=0; XP=""; DPY=${SG_MULTITASK_DPY:-131}
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
for need in Xvfb xdotool; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }
while [ -e "/tmp/.X${DPY}-lock" ] || [ -e "/tmp/.X11-unix/X${DPY}" ]; do DPY=$((DPY + 1)); done
T=$(mktemp -d /var/tmp/sg-multitask.XXXXXX)
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null
    sg_kill_prefix "$T/pfx"
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; rm -rf "$T"
}
trap cleanup EXIT INT TERM
Xvfb ":$DPY" -screen 0 1024x768x24 -nolisten tcp >/dev/null 2>&1 & XP=$!
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=;winemenubuilder.exe=d' WINEDEBUG=-all
export PATH="$WINE_DIR/bin:$PATH"
wine wineboot --init >/dev/null 2>&1; wineserver -w
cp "$EXE" "$WINEPREFIX/drive_c/sg-settings64.exe"
SD="$T/settings.txt"
SG_SETTINGS_DUMP=$(wine winepath -w "$SD" 2>/dev/null | tr -d '\r'); export SG_SETTINGS_DUMP
wine 'C:\sg-settings64.exe' --page multitasking >/dev/null 2>&1 &
i=0; while ! { tr -d '\r' < "$SD"; } 2>/dev/null | grep -q 'show what I can snap' && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
sleep 1
box() { tr -d '\r' < "$SD" | grep -F 'show what I can snap next to it' | head -1; }
val() { wine reg query 'HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced' /v SnapAssist 2>/dev/null | tr -d '\r' | awk '/SnapAssist/ { print $3 }'; }
box | grep -q 'state=1' && pass "Multitasking: \"When I snap a window, show what I can snap next to it\", on" || fail "the box: $(box)"
set -- $(box | sed -n 's/.* at=\([0-9]*\),\([0-9]*\).*/\1 \2/p')
xdotool mousemove "${1:-0}" "${2:-0}" click 1; sleep 1.5
[ "$(val)" = 0x0 ] && pass "unticked: SnapAssist 0" || fail "after a click: SnapAssist '$(val)'"
xdotool mousemove "${1:-0}" "${2:-0}" click 1; sleep 1.5
[ "$(val)" = 0x1 ] && pass "ticked again: SnapAssist 1" || fail "after a second click: SnapAssist '$(val)'"
[ "$RC" = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit "$RC"
