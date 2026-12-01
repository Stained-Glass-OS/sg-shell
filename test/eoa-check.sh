#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate for Ease of Access's text settings reaching Windows programs
# (Settings' set_misc.c), read by another program (test/sg-eoa-probe.c):
#
#   - Make text bigger 150%: the system's fonts (message boxes, title bars,
#     menus, icon labels: NONCLIENTMETRICS, the icon title font) half as big
#     again, TextScaleFactor 150 for UWP programs -- the display scale untouched
#   - back to 100%: exactly the fonts there were
#   - Text cursor thickness 4: SPI_GETCARETWIDTH 4; out of range refused
#   - the Text cursor page (ms-settings:easeofaccess-cursor) shows both sliders
#
# SG_SETTINGS_EXE runs another Settings (mutant: -DSG_MUTANT_TEXTSCALE_REG_ONLY),
# SG_WINE_DIR another Wine (a build tree works). Display :179. Needs Xvfb and
# mingw; skips (77) without them.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
SETTINGS="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
MINGW="${MINGW:-x86_64-w64-mingw32-gcc}"
RC=0; DPY="${SG_EOA_DPY:-179}"; XP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }

for need in Xvfb "$MINGW"; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
if [ -x "$WINE_DIR/bin/wine" ]; then WBIN="$WINE_DIR/bin"; WSERVER="$WINE_DIR/bin/wineserver"
elif [ -x "$WINE_DIR/wine" ]; then WBIN="$WINE_DIR"; WSERVER="$WINE_DIR/server/wineserver"
else echo "SKIP: no wine in $WINE_DIR"; exit 77; fi
[ -f "$SETTINGS" ] || { echo "SKIP: $SETTINGS missing (make build)"; exit 77; }

T=$(mktemp -d /var/tmp/sg-eoa-check.XXXXXX); chmod 755 "$T"
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WSERVER" -k 2>/dev/null
    sg_kill_prefix "$T/pfx" 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; rm -rf "$T"
}
trap cleanup EXIT INT TERM
w() { python3 -c "import time; time.sleep($1)"; }

"$MINGW" -O2 -o "$T/probe.exe" "$HERE/test/sg-eoa-probe.c" -luser32 || { fail "probe did not build"; exit 1; }
Xvfb ":$DPY" -screen 0 1024x768x24 -nolisten tcp >/dev/null 2>&1 & XP=$!
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=' WINEDEBUG=-all
export PATH="$WBIN:$(dirname "$WSERVER"):$PATH"
wine wineboot --init >/dev/null 2>&1; wineserver -w
cp "$T/probe.exe" "$WINEPREFIX/drive_c/"
cp "$SETTINGS" "$WINEPREFIX/drive_c/sg-settings64.exe"
P() { wine 'C:\probe.exe' 2>/dev/null | tr -d '\r'; }
field() { echo "$1" | tr ' ' '\n' | sed -n "s/^$2=//p"; }
near() { d=$(( $1 - $2 )); [ "$d" -ge -1 ] && [ "$d" -le 1 ]; }   # MulDiv rounds
S="wine C:\\sg-settings64.exe"

s0=$(P); m0=$(field "$s0" msg); c0=$(field "$s0" caption); i0=$(field "$s0" icon)
echo "      before: $s0"
$S --set textsize 150 >/dev/null 2>&1; wineserver -w
s1=$(P); m1=$(field "$s1" msg); c1=$(field "$s1" caption); i1=$(field "$s1" icon)
echo "      150%:   $s1"
[ "$m0" -ne 0 ] && near "$m1" $(( m0 * 150 / 100 )) && pass "Make text bigger 150%: the message font $m0 -> $m1" \
    || fail "message font $m0 -> $m1"
near "$c1" $(( c0 * 150 / 100 )) && near "$i1" $(( i0 * 150 / 100 )) && pass "... title bars and icon labels too" \
    || fail "caption $c0 -> $c1, icon $i0 -> $i1"
tsf=$(wine reg query 'HKCU\Software\Microsoft\Accessibility' /v TextScaleFactor 2>/dev/null | tr -d '\r' | awk '/TextScaleFactor/ {print $3}')
[ "$tsf" = 0x96 ] && pass "... TextScaleFactor 150 for UWP programs" || fail "TextScaleFactor $tsf"
lp=$(wine reg query 'HKCU\Control Panel\Desktop\WindowMetrics' /v AppliedDPI 2>/dev/null | tr -d '\r' | awk '/AppliedDPI/ {print $3}')
[ -z "$lp" ] || [ "$lp" = 0x60 ] && pass "... the display scale untouched" || fail "display scale changed: $lp"
$S --set textsize 100 >/dev/null 2>&1; wineserver -w
s2=$(P)
[ "$(field "$s2" msg)" = "$m0" ] && [ "$(field "$s2" caption)" = "$c0" ] && [ "$(field "$s2" icon)" = "$i0" ] \
    && pass "back to 100%: exactly the fonts there were" || fail "not back: $s2 (was $s0)"

$S --set caretwidth 4 >/dev/null 2>&1; wineserver -w
[ "$(field "$(P)" caret)" = 4 ] && pass "Text cursor thickness 4: SPI_GETCARETWIDTH 4" || fail "caret: $(P)"
$S --set caretwidth 40 >/dev/null 2>&1; wineserver -w
[ "$(field "$(P)" caret)" = 4 ] && pass "... 40 refused (1 to 20)" || fail "caret 40 taken: $(P)"

export SG_SETTINGS_DUMP='C:\dump.txt'
wine 'C:\sg-settings64.exe' ms-settings:easeofaccess-cursor >/dev/null 2>&1 &
i=0; while ! grep -q 'Text cursor thickness' "$WINEPREFIX/drive_c/dump.txt" 2>/dev/null && [ $i -lt 60 ]; do w 1; i=$((i + 1)); done
grep -q 'Text cursor thickness' "$WINEPREFIX/drive_c/dump.txt" && grep -qi 'blink' "$WINEPREFIX/drive_c/dump.txt" \
    && pass "ms-settings:easeofaccess-cursor: the Text cursor page, thickness and blink rate" \
    || fail "Text cursor page: $(head -c 300 "$WINEPREFIX/drive_c/dump.txt" 2>/dev/null)"

[ $RC = 0 ] && echo "eoa-check: all passed" || echo "eoa-check: FAILED"
exit $RC
