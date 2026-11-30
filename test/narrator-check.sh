#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate for Narrator (sg-narrator, narrator.exe), the screen reader: what it
# says is its dump (SG_NARRATOR_DUMP, a line per utterance; SG_NARRATOR_MUTE
# keeps it silent), on a shell desktop with a window of standard controls
# (test/sg-narrator-target.c) driven from the X keyboard:
#
#   - Win+Ctrl+Enter starts it (explorer, wine-sg 9358; started directly with a
#     note on a Wine without the key) and, at the end, turns it off
#   - the window coming to the front: "Narrator Target, window"
#   - Tab: "Word wrap, check box, not checked"; Space ticks it: "checked"
#   - Tab: "File name:, edit, notes.txt" (the label before the edit, its value)
#   - typing "a" into it: "a"; typing into the password box: "star", never
#     the character (UIA_IsPasswordPropertyId / STATE_SYSTEM_PROTECTED)
#   - the list box's items as the arrows move: "Green, list item, selected,
#     2 of 3" (wine-sg 9356/9357: the list box proxy and its caret events)
#   - Insert+T: the window title; Settings' Narrator page by Tab: its toggle
#     ("Turn on Narrator, check box, checked") and voice list ("Choose a voice,
#     combo box", wine-sg 9356)
#
# SG_NARRATOR_EXE runs another build (the mutants: -DSG_MUTANT_NARRATOR_PW_ECHO,
# -DSG_MUTANT_NARRATOR_NO_LEGACY), SG_SETTINGS_EXE another Settings,
# SG_WINE_DIR another Wine (a build tree works). Display :176. Needs Xvfb,
# xdotool and mingw; skips (77) without them.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_NARRATOR_EXE:-$HERE/build/sg-narrator64.exe}"
SETTINGS="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
MINGW="${MINGW:-x86_64-w64-mingw32-gcc}"
RC=0; DPY="${SG_NARRATOR_DPY:-176}"; XP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
note() { echo "NOTE  $*"; }

for need in Xvfb xdotool "$MINGW"; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
if [ -x "$WINE_DIR/bin/wine" ]; then WBIN="$WINE_DIR/bin"; WSERVER="$WINE_DIR/bin/wineserver"
elif [ -x "$WINE_DIR/wine" ]; then WBIN="$WINE_DIR"; WSERVER="$WINE_DIR/server/wineserver"
else echo "SKIP: no wine in $WINE_DIR"; exit 77; fi
[ -f "$EXE" ] && [ -f "$SETTINGS" ] || { echo "SKIP: $EXE or $SETTINGS missing (make build)"; exit 77; }

T=$(mktemp -d /var/tmp/sg-narrator-check.XXXXXX); chmod 755 "$T"
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WSERVER" -k 2>/dev/null
    sg_kill_prefix "$T/pfx" 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; rm -rf "$T"
}
trap cleanup EXIT INT TERM
w() { python3 -c "import time; time.sleep($1)"; }

"$MINGW" -O2 -municode -mwindows -o "$T/target.exe" "$HERE/test/sg-narrator-target.c" -luser32 -lgdi32 || { fail "target did not build"; exit 1; }

Xvfb ":$DPY" -screen 0 1024x768x24 -nolisten tcp >/dev/null 2>&1 & XP=$!
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=' WINEDEBUG=-all
export PATH="$WBIN:$(dirname "$WSERVER"):$PATH"
wine wineboot --init >/dev/null 2>&1; wineserver -w
cp "$T/target.exe" "$EXE" "$WINEPREFIX/drive_c/"
cp "$SETTINGS" "$WINEPREFIX/drive_c/sg-settings64.exe"
NAR="C:\\$(basename "$EXE")"
reg() { wine reg add "$@" /f >/dev/null 2>&1; }
reg 'HKCU\Software\Wine\Explorer' /v Desktop /d shell
reg 'HKCU\Software\Wine\Explorer\Desktops' /v shell /d 1024x768
# App Paths and ms-settings: as defaults/83-sg-narrator.reg and 65-sg-settings.reg have them, at these builds
reg 'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\narrator.exe' /ve /d "$NAR"
reg 'HKLM\Software\Classes\ms-settings' /v 'URL Protocol' /d ''
reg 'HKLM\Software\Classes\ms-settings\shell\open\command' /ve /d '"C:\sg-settings64.exe" "%1"'
wineserver -w
DUMP="$WINEPREFIX/drive_c/narrator.txt"
export SG_NARRATOR_DUMP='C:\narrator.txt' SG_NARRATOR_MUTE=1 SG_NARRATOR_NO_ORCA=1 SG_NARRATOR_TRACE="${SG_NARRATOR_TRACE:-}"
wine explorer /desktop=shell,1024x768 > "$T/explorer.out" 2>&1 &
w 5
wine 'C:\target.exe' >/dev/null 2>&1 &
i=0; while [ -z "$(xdotool search --name 'Narrator Target' 2>/dev/null)" ] && [ $i -lt 40 ]; do w 0.5; i=$((i + 1)); done
w 1

said() { grep -F -x -q -- "$1" "$DUMP" 2>/dev/null; }
wait_said() { # TEXT SECONDS
    i=0; while ! said "$1" && [ $i -lt $(( $2 * 4 )) ]; do w 0.25; i=$((i + 1)); done
    said "$1"
}
key() { xdotool key "$@"; w 1; }

# --- on: Win+Ctrl+Enter --------------------------------------------------------------------------------
xdotool key super+ctrl+Return
if wait_said "Starting Narrator" 8; then pass "Win+Ctrl+Enter starts Narrator"
else
    note "Win+Ctrl+Enter did not start Narrator (a Wine without wine-sg 9358?): started directly"
    wine "$NAR" >/dev/null 2>&1 &
    wait_said "Starting Narrator" 10 || { fail "Narrator did not start"; exit 1; }
fi
i=0; while ! grep -q '^READY' "$DUMP" && [ $i -lt 20 ]; do w 0.25; i=$((i + 1)); done
grep -q '^READY uia=1' "$DUMP" && pass "UI Automation's focus events are Narrator's" || fail "no UI Automation focus handler ($(grep READY "$DUMP"))"

W=$(xdotool search --name 'Narrator Target' | head -1)
xdotool windowactivate "$W" 2>/dev/null; w 2
wait_said "Narrator Target, window" 4 && pass "the window's title when it comes to the front" || fail "no window title"

key Tab
wait_said "Word wrap, check box, not checked" 3 && pass "Tab: the check box, its name and state" || fail "check box not read"
key space
wait_said "checked" 3 && pass "Space: the check box's new state" || fail "the ticked state not read"
key Tab
wait_said "File name:, edit, notes.txt" 3 && pass "Tab: the edit, named by its label, with its text" || fail "edit not read"
key End a
wait_said "a" 3 && pass "a character typed is echoed" || fail "typed character not echoed"
key Tab
wait_said "Password:, edit" 3 && pass "the password box" || fail "password box not read"
n0=$(grep -c -x 'star' "$DUMP")
key q z
n1=$(grep -c -x 'star' "$DUMP")
if [ "$n1" -ge $((n0 + 2)) ] && ! said "q" && ! said "z"; then pass "a password's characters are never spoken (star)"
else fail "password characters spoken ($(grep -x -E 'q|z|star' "$DUMP" | tr '\n' ' '))"; fi
key Tab
key Down Down
if wait_said "Green, list item, selected, 2 of 3" 3; then pass "list box items as the arrows move (and their place)"
else fail "list box item not read ($(tail -2 "$DUMP" | tr '\n' '|'))"; fi
key Insert+t
[ "$(grep -c -x 'Narrator Target' "$DUMP")" -ge 1 ] && pass "Insert+T reads the window title" || fail "Insert+T"

# --- Settings' Narrator page -----------------------------------------------------------------------------
wine 'C:\sg-settings64.exe' ms-settings:easeofaccess-narrator > "$T/settings.out" 2>&1 &
i=0; while [ -z "$(xdotool search --name '^Settings$' 2>/dev/null)" ] && [ $i -lt 40 ]; do w 0.5; i=$((i + 1)); done
w 2
# no window manager in the shell desktop: a click on its title bar brings it to the front
SW=$(xdotool search --name '^Settings$' | head -1)
eval "$(xdotool getwindowgeometry --shell "$SW" 2>/dev/null)"
xdotool mousemove $((X + 120)) $((Y + 12)) click 1 2>/dev/null
wait_said "Settings, window" 6 || { note "no Settings title: $(xdotool search --name Settings getwindowname %@ 2>/dev/null | tr "\n" "|") $(tail -3 "$T/settings.out")"; }
w 2
for k in Tab Tab Tab Tab Tab Tab; do key "$k"; done
said "Turn on Narrator, check box, checked" && pass "Settings: the toggle reads as a check box, on" || fail "Settings toggle not read"
if grep -q '^Choose a voice, combo box' "$DUMP"; then pass "Settings: the voice list, named by its label"
elif grep -A1 -x 'Start Narrator after sign-in, check box, not checked' "$DUMP" | grep -q '^Change voice speed'; then
    note "no SAPI voices in this prefix: Settings shows no voice list (combo boxes: wine-sg's msaaitems gate)"
else fail "voice combo box not read"; fi
grep -q '^Change voice speed, slider, 10$' "$DUMP" && pass "Settings: the speed slider and its value" || fail "speed slider not read"

# --- off: Win+Ctrl+Enter ---------------------------------------------------------------------------------
xdotool key super+ctrl+Return
if wait_said "CLOSED" 8; then pass "Win+Ctrl+Enter turns it off"
else
    note "Win+Ctrl+Enter did not stop it: closed directly"
    wine "$NAR" /close >/dev/null 2>&1; wait_said "CLOSED" 8 || fail "Narrator did not close"
fi

[ $RC = 0 ] && echo "narrator-check: all passed" || { echo "narrator-check: FAILED (dump below)"; cat "$DUMP"; }
exit $RC
