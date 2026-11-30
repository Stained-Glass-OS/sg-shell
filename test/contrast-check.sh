#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate for high contrast (Settings' contrast.c; explorer's Left Alt + Left
# Shift + Print Screen, wine-sg 9358; Windows' default flags, wine-sg 9359), on
# a shell desktop. test/sg-contrast-probe.c reads, from another process, what
# every program sees: SPI_GETHIGHCONTRAST, IsThemeActive and the system colours.
#
#   - the defaults are Windows' (Flags 126: available, its shortcut on and confirmed)
#   - Left Alt+Left Shift+Print Screen asks "Do you want to turn on high
#     contrast?"; Yes: the flag on, visual styles off, High Contrast Black's
#     colours; Linux programs told (sg-settingsctl contrast on black)
#   - the same keys again: off, the colours and the style as they were
#   - a program setting SPI_SETHIGHCONTRAST itself is followed (explorer)
#   - Settings' --set highcontrast on "High Contrast White": white, black text
#
# SG_SETTINGS_EXE runs another Settings (mutants: -DSG_MUTANT_HC_KEEP_STYLE),
# SG_WINE_DIR another Wine (a build tree works). Display :177. Needs Xvfb,
# xdotool and mingw; skips (77) without them.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
SETTINGS="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
MINGW="${MINGW:-x86_64-w64-mingw32-gcc}"
RC=0; DPY="${SG_CONTRAST_DPY:-177}"; XP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }

for need in Xvfb xdotool "$MINGW"; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
if [ -x "$WINE_DIR/bin/wine" ]; then WBIN="$WINE_DIR/bin"; WSERVER="$WINE_DIR/bin/wineserver"
elif [ -x "$WINE_DIR/wine" ]; then WBIN="$WINE_DIR"; WSERVER="$WINE_DIR/server/wineserver"
else echo "SKIP: no wine in $WINE_DIR"; exit 77; fi
[ -f "$SETTINGS" ] || { echo "SKIP: $SETTINGS missing (make build)"; exit 77; }

T=$(mktemp -d /var/tmp/sg-contrast-check.XXXXXX); chmod 755 "$T"
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WSERVER" -k 2>/dev/null
    sg_kill_prefix "$T/pfx" 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; rm -rf "$T"
}
trap cleanup EXIT INT TERM
w() { python3 -c "import time; time.sleep($1)"; }

"$MINGW" -O2 -o "$T/probe.exe" "$HERE/test/sg-contrast-probe.c" -luser32 -luxtheme || { fail "probe did not build"; exit 1; }
# sg-settingsctl's stand-in: what Linux programs would be told
cat > "$T/settingsctl" <<EOF
#!/bin/sh
echo "\$*" >> "$T/settingsctl.log"
EOF
chmod 755 "$T/settingsctl"

Xvfb ":$DPY" -screen 0 1024x768x24 -nolisten tcp >/dev/null 2>&1 & XP=$!
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=' WINEDEBUG=-all
export PATH="$WBIN:$(dirname "$WSERVER"):$PATH" SG_SETTINGSCTL="$T/settingsctl"
wine wineboot --init >/dev/null 2>&1; wineserver -w
cp "$T/probe.exe" "$WINEPREFIX/drive_c/"
cp "$SETTINGS" "$WINEPREFIX/drive_c/sg-settings64.exe"
reg() { wine reg add "$@" /f >/dev/null 2>&1; }
reg 'HKCU\Software\Wine\Explorer' /v Desktop /d shell
reg 'HKCU\Software\Wine\Explorer\Desktops' /v shell /d 1024x768
reg 'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\SystemSettings.exe' /ve /d 'C:\sg-settings64.exe'
wineserver -w
P() { wine 'C:\probe.exe' "$@" 2>/dev/null | tr -d '\r'; }
field() { echo "$1" | awk -v k="$2" '{ for (i = 1; i < NF; i++) if ($i == k) print $(i + 1) }'; }
wait_state() { # KEY VALUE SECONDS
    i=0; while [ "$(field "$(P state)" "$1")" != "$2" ] && [ $i -lt $(( $3 * 2 )) ]; do w 0.5; i=$((i + 1)); done
    [ "$(field "$(P state)" "$1")" = "$2" ]
}

wine explorer /desktop=shell,1024x768 > "$T/explorer.out" 2>&1 &
w 5
S0=$(P state); echo "      before: $S0"
[ "$(field "$S0" HC)" = 126 ] && pass "Windows' default flags (126: the shortcut on, confirmed)" || fail "default flags $(field "$S0" HC)"
W0=$(field "$S0" WINDOW); T0=$(field "$S0" THEME)

# --- the keyboard shortcut ------------------------------------------------------------------------------
xdotool keydown Alt_L keydown Shift_L key Print keyup Shift_L keyup Alt_L
i=0; while [ -z "$(xdotool search --name '^High contrast$' 2>/dev/null)" ] && [ $i -lt 20 ]; do w 0.5; i=$((i + 1)); done
if [ -n "$(xdotool search --name '^High contrast$' 2>/dev/null)" ]; then pass "Left Alt+Left Shift+Print Screen asks first"
else fail "no confirmation"; fi
[ "$(field "$(P state)" ON)" = 0 ] && pass "... and nothing changes before the answer" || fail "on before the answer"
xdotool key Return
if wait_state ON 1 20 && wait_state WINDOW 000000 20; then pass "Yes: high contrast on, High Contrast Black's colours"
else fail "not on: $(P state)"; fi
[ "$(field "$(P state)" TEXT)" = ffffff ] && [ "$(field "$(P state)" HILIGHT)" = 1aebff ] && pass "... white text, cyan selection" \
    || fail "scheme colours: $(P state)"
[ "$(field "$(P state)" THEME)" = 0 ] && pass "visual styles off (classic drawing), as Windows' high contrast" || fail "visual style still on"
w 1; grep -q '^contrast on black$' "$T/settingsctl.log" 2>/dev/null && pass "Linux programs told (contrast on black)" \
    || fail "Linux programs not told ($(cat "$T/settingsctl.log" 2>/dev/null))"

wine 'C:\sg-settings64.exe' --set highcontrast off >/dev/null 2>&1
if wait_state ON 0 20 && wait_state WINDOW "$W0" 20; then pass "off: the colours as they were"
else fail "not back: $(P state)"; fi
[ "$(field "$(P state)" THEME)" = "$T0" ] && pass "... and the visual style" || fail "style not back: $(P state)"
w 1; grep -q '^contrast off$' "$T/settingsctl.log" && pass "Linux programs told (contrast off)" || fail "Linux not told off"
# the shortcut turns it off without asking
wine 'C:\sg-settings64.exe' --set highcontrast on >/dev/null 2>&1
wait_state ON 1 20 || fail "Settings did not turn it on"
xdotool mousemove 900 500 click 1; w 1
xdotool keydown Alt_L keydown Shift_L key Print keyup Shift_L keyup Alt_L
if wait_state ON 0 20 && wait_state WINDOW "$W0" 20; then pass "the shortcut while it is on: off, without asking"
else fail "the shortcut did not turn it off: $(P state)"; fi

# --- a program turns it on -------------------------------------------------------------------------------
P set on
if wait_state WINDOW 000000 20; then pass "a program's SPI_SETHIGHCONTRAST is followed (explorer)"; else fail "not followed: $(P state)"; fi
P set off
wait_state WINDOW "$W0" 20 && pass "... and its off" || fail "off not followed: $(P state)"

# --- Settings ---------------------------------------------------------------------------------------------
wine 'C:\sg-settings64.exe' --set highcontrast on "High Contrast White" >/dev/null 2>&1
if wait_state WINDOW ffffff 6 && [ "$(field "$(P state)" TEXT)" = 000000 ] && [ "$(field "$(P state)" ON)" = 1 ]; then
    pass "Settings: High Contrast White"
else fail "High Contrast White: $(P state)"; fi
grep -q '^contrast on white$' "$T/settingsctl.log" && pass "Linux programs told (contrast on white)" || fail "white not told"
wine 'C:\sg-settings64.exe' --set highcontrast off >/dev/null 2>&1
wait_state WINDOW "$W0" 6 && pass "Settings: off" || fail "Settings off: $(P state)"

[ $RC = 0 ] && echo "contrast-check: all passed" || echo "contrast-check: FAILED"
exit $RC
