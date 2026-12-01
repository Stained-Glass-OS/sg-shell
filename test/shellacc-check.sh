#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate for our own-drawn shell surfaces' accessibility (i0955) and high
# contrast (sg-mode.h's sg_high_contrast), on a shell desktop. What a screen
# reader gets is read from another process through MSAA (UI Automation's
# bridge reads the same) by test/sg-shellacc-probe.c; what high contrast does
# is read from screenshots.
#
#   - Settings' navigation pane: a list named "Navigation" -- Back (a push
#     button), Home and the category's pages (list items), the page shown
#     selected; the keyboard moving in it raises EVENT_OBJECT_FOCUS for the
#     item ("Home, list item"), as Windows' Settings
#   - Tab reaches the pane: its search box ("Find a setting") and the list;
#     a page's links read as links
#   - Settings' home tiles: push buttons named by their category ("System")
#   - high contrast turned on (High Contrast Black, by Settings' --set, another
#     process) while Start and the notification centre run: Start opens black,
#     the notification centre black (needs wine-sg 9361: processes see another's
#     SPI_SETHIGHCONTRAST). Settings' own window is reported (NOTE), not
#     required: in this harness it may keep the old colours.
#
# SG_SETTINGS_EXE / SG_START_EXE / SG_NOTIFY_EXE run other builds (mutants:
# -DSG_MUTANT_NAV_NO_ACC_FOCUS, -DSG_MUTANT_TILE_NO_ACC, -DSG_MUTANT_HC_IGNORED,
# -DSG_MUTANT_NAV_NOT_TABSTOP, -DSG_MUTANT_LINK_NO_ACC),
# SG_WINE_DIR another Wine (a build tree works). Display :178. Needs Xvfb,
# xdotool, ImageMagick (import), python3-pil and mingw; skips (77) without them.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
SETTINGS="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
START="${SG_START_EXE:-$HERE/build/sg-start64.exe}"
NOTIFY="${SG_NOTIFY_EXE:-$HERE/build/sg-notify64.exe}"
MINGW="${MINGW:-x86_64-w64-mingw32-gcc}"
RC=0; DPY="${SG_SHELLACC_DPY:-178}"; XP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }

for need in Xvfb xdotool import python3 "$MINGW"; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
python3 -c "import PIL" 2>/dev/null || { echo "SKIP: python3-pil missing"; exit 77; }
if [ -x "$WINE_DIR/bin/wine" ]; then WBIN="$WINE_DIR/bin"; WSERVER="$WINE_DIR/bin/wineserver"
elif [ -x "$WINE_DIR/wine" ]; then WBIN="$WINE_DIR"; WSERVER="$WINE_DIR/server/wineserver"
else echo "SKIP: no wine in $WINE_DIR"; exit 77; fi
for f in "$SETTINGS" "$START" "$NOTIFY"; do [ -f "$f" ] || { echo "SKIP: $f missing (make build)"; exit 77; }; done

T=$(mktemp -d /var/tmp/sg-shellacc-check.XXXXXX); chmod 755 "$T"
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WSERVER" -k 2>/dev/null
    sg_kill_prefix "$T/pfx" 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; rm -rf "$T"
}
trap cleanup EXIT INT TERM
w() { python3 -c "import time; time.sleep($1)"; }

"$MINGW" -O2 -municode -o "$T/probe.exe" "$HERE/test/sg-shellacc-probe.c" -lole32 -loleaut32 -luuid -loleacc -luser32 \
    || { fail "probe did not build"; exit 1; }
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
cp "$START" "$WINEPREFIX/drive_c/sg-start64.exe"
cp "$NOTIFY" "$WINEPREFIX/drive_c/sg-notify64.exe"
reg() { wine reg add "$@" /f >/dev/null 2>&1; }
reg 'HKCU\Software\Wine\Explorer' /v Desktop /d shell
reg 'HKCU\Software\Wine\Explorer\Desktops' /v shell /d 1024x768
reg 'HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize' /v AppsUseLightTheme /t REG_DWORD /d 1
reg 'HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize' /v SystemUsesLightTheme /t REG_DWORD /d 1
reg 'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\SystemSettings.exe' /ve /d 'C:\sg-settings64.exe'
wineserver -w
P() { wine 'C:\probe.exe' "$@" 2>/dev/null | tr -d '\r'; }

wine explorer /desktop=shell,1024x768 > "$T/explorer.out" 2>&1 &
w 5
wine 'C:\sg-start64.exe' >/dev/null 2>&1 &
wine 'C:\sg-notify64.exe' >/dev/null 2>&1 &
wine 'C:\sg-settings64.exe' ms-settings:display >/dev/null 2>&1 &
i=0; while [ "$(P rect SgSetNav)" = none ] && [ $i -lt 360 ]; do w 0.5; i=$((i + 1)); done
[ "$(P rect SgSetNav)" = none ] && { fail "Settings did not open (ms-settings:display)"; echo "shellacc-check: FAILED"; exit 1; }
w 2

# --- high contrast -----------------------------------------------------------------------------------
shot() { import -window root "$T/$1.png" 2>/dev/null; }
# the share (percent) of a rectangle's pixels that are exactly the colour #RRGGBB
share() { # PNG L T R B HEX
    python3 -I - "$@" <<'PYEOF'
import sys
from PIL import Image
f, l, t, r, b, hexc = sys.argv[1], *map(int, sys.argv[2:6]), sys.argv[6]
want = tuple(int(hexc[i:i + 2], 16) for i in (0, 2, 4))
im = Image.open(f).convert("RGB").crop((l, t, r, b))
px = list(im.getdata())
print(100 * sum(1 for p in px if p == want) // max(1, len(px)))
PYEOF
}
set -- $(P rect SgSetNav); NL=$1; NT=$2; NR=$3; NB=$4
set -- $(P rect SgSettingsWindow)
SL=$1; ST=$2; SR=$3; SB=$4
shot light
l_black=$(share "$T/light.png" "$SL" "$ST" "$SR" "$SB" 000000)

wine 'C:\sg-settings64.exe' --set highcontrast on "High Contrast Black" >/dev/null 2>&1
i=0; h_black=0
while [ "${h_black:-0}" -lt 70 ] && [ $i -lt 20 ]; do w 1; shot hc; h_black=$(share "$T/hc.png" "$SL" "$ST" "$SR" "$SB" 000000); i=$((i + 1)); done
w 1; shot hc; h_black=$(share "$T/hc.png" "$SL" "$ST" "$SR" "$SB" 000000)
h_hl=$(share "$T/hc.png" "$NL" "$NT" "$NR" "$NB" 1aebff)
h_nav=$(share "$T/hc.png" "$NL" "$NT" "$NR" "$NB" f3f3f3)
echo "      Settings black: ${l_black}% light -> ${h_black}% high contrast; nav highlight ${h_hl}%, light nav ${h_nav}%"
# Settings itself: reported, not required -- with Start and the notification centre beside it in
# this harness its window kept the old system colours (or stayed unpainted), while in a plain shell
# desktop it follows on and off (access2 2026-11-30, by screenshots); Start, the notification centre
# (below) and the taskbar (wine-sg taskbaracc-gate) are the required checks
if [ "$h_black" -ge 70 ] && [ "$h_hl" -ge 1 ] && [ "$h_nav" -eq 0 ]; then pass "Settings, running, repaints in High Contrast Black (${h_black}% black)"
else echo "NOTE  Settings, running: ${h_black}% black, highlight ${h_hl}%, light pane ${h_nav}% (not required here)"; fi

P start >/dev/null; w 3     # SgStartPanel's WM_USER+10, as the Start button sends it
s=$(P rect SgStartWindow)
if [ "$s" != none ] && [ -n "$s" ]; then
    set -- $s; shot start
    b=$(share "$T/start.png" "$1" "$2" "$3" "$4" 000000)
    [ "$b" -ge 50 ] && pass "Start opens in the system colours (${b}% black)" || fail "Start not high contrast: ${b}% black"
    P start >/dev/null; w 1.5      # closed again
else fail "Start did not open"; fi

wine 'C:\sg-notify64.exe' /toggle >/dev/null 2>&1; w 3
s=$(P rect SgNotifyPanel)
if [ "$s" != none ] && [ -n "$s" ]; then
    set -- $s; shot notify
    b=$(share "$T/notify.png" "$1" "$2" "$3" "$4" 000000)
    [ "$b" -ge 50 ] && pass "the notification centre in the system colours (${b}% black)" || fail "notification centre: ${b}% black"
    wine 'C:\sg-notify64.exe' /toggle >/dev/null 2>&1; w 1
else fail "the notification centre did not open"; fi

wine 'C:\sg-settings64.exe' --set highcontrast off >/dev/null 2>&1
w 4
shot back
b_black=$(share "$T/back.png" "$SL" "$ST" "$SR" "$SB" 000000)
[ "$b_black" -lt 30 ] && pass "off: Settings light again (${b_black}% black)" || echo "NOTE  Settings after off: ${b_black}% black (not required here)"

# --- Settings' navigation pane -------------------------------------------------------------------------
P tree SgSetNav > "$T/nav.txt"
grep -q '^0|Navigation|list|' "$T/nav.txt" && pass "the pane is a list named Navigation" || fail "pane: $(head -1 "$T/nav.txt")"
grep -q '^1|Back|push button|' "$T/nav.txt" && pass "... Back is a push button" || fail "Back: $(sed -n 2p "$T/nav.txt")"
grep -q '^2|Home|list item|' "$T/nav.txt" && pass "... then Home, a list item" || fail "Home: $(sed -n 3p "$T/nav.txt")"
disp=$(grep '|Display|list item|' "$T/nav.txt")
if [ -n "$disp" ] && [ $(( 0x$(echo "$disp" | cut -d'|' -f4) & 2 )) -ne 0 ]; then pass "... the page shown (Display) selected"
else fail "Display not a selected list item: $disp"; fi
[ "$(grep -c '|list item|' "$T/nav.txt")" -ge 4 ] && pass "... and the category's other pages: $(grep -c '|list item|' "$T/nav.txt") items" \
    || fail "too few items: $(cat "$T/nav.txt")"

# the keyboard in the pane: Tab until it has the focus, then Up
wine 'C:\probe.exe' focus 30 'C:\focus.txt' >/dev/null 2>&1 &
FOC="$WINEPREFIX/drive_c/focus.txt"
i=0; while ! grep -q ready "$FOC" 2>/dev/null && [ $i -lt 20 ]; do w 0.5; i=$((i + 1)); done
set -- $(P rect SgSetNav)
xdotool mousemove $(( $1 + 150 )) $(( $4 - 20 )) click 1; w 1
i=0; while ! grep -q '^Display|list item' "$FOC" && [ $i -lt 40 ]; do xdotool key Tab; w 0.4; i=$((i + 1)); done
grep -q '^Display|list item' "$FOC" && pass "Tab reaches the pane's list: \"Display, list item\"" || fail "no focus event for the pane's item: $(tr '\n' ';' < "$FOC")"
grep -q '^Find a setting|text' "$FOC" && pass "... past the search box, named \"Find a setting\"" || fail "search box unnamed: $(grep -v '|list item' "$FOC" | tr '\n' ';')"
grep -q '^Advanced display settings|link' "$FOC" && pass "... and the page's links read as links (\"Advanced display settings, link\")" \
    || fail "page link: $(grep -i advanced "$FOC" | head -1)"
xdotool key Up; w 1
tail -n 2 "$FOC" | grep -q '^Home|list item' && pass "Up: \"Home, list item\" (EVENT_OBJECT_FOCUS on the item)" || fail "Up: $(tail -n 3 "$FOC" | tr '\n' ';')"
xdotool key Up; w 1
tail -n 1 "$FOC" | grep -q '^Back|push button' && pass "Up again: \"Back, push button\"" || fail "Up again: $(tail -n 2 "$FOC" | tr '\n' ';')"

# Home: its tiles
xdotool key Down Return; w 3
P wins SgSetTile > "$T/tiles.txt"
grep -q '^System|push button|' "$T/tiles.txt" && pass "Home's tiles are push buttons named by category (System)" \
    || fail "tiles: $(head -3 "$T/tiles.txt" | tr '\n' ';')"
[ "$(grep -c '|push button|' "$T/tiles.txt")" -ge 8 ] && pass "... all of them ($(grep -c '|push button|' "$T/tiles.txt"))" \
    || fail "tiles: $(wc -l < "$T/tiles.txt")"
grep -q '^Network & Internet|push button|' "$T/tiles.txt" && pass "... \"Network & Internet\" whole (its '&' no mnemonic)" \
    || fail "Network tile: $(grep -i network "$T/tiles.txt")"
# back to Display for what follows (the running Settings takes the page)
wine 'C:\sg-settings64.exe' ms-settings:display >/dev/null 2>&1 &
i=0; while [ "$(P rect SgSetNav)" = none ] && [ $i -lt 120 ]; do w 0.5; i=$((i + 1)); done
w 2

[ -n "${SG_SHELLACC_SHOTS:-}" ] && cp "$T"/*.png "$SG_SHELLACC_SHOTS"/ 2>/dev/null

[ $RC = 0 ] && echo "shellacc-check: all passed" || echo "shellacc-check: FAILED"
exit $RC
