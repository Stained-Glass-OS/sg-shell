#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate for the keyboard's accessibility features' Windows half (Settings'
# access.c): Sticky/Filter/Toggle/Mouse Keys act in the compositor
# (sg-compositor's accessx.c, its own gate in a QA VM), which Settings tells
# through sg-settingsctl input access; its shortcut keys run Settings'
# --sethc, which asks as Windows' sethc.exe does. On a shell desktop, with
# sg-settingsctl's stand-in logging what the compositor would be told:
#
#   - --set access sticky on: SPI on and the compositor told (input access 511 ...)
#   - --sethc sticky with Sticky Keys off: "Do you want to turn on Sticky
#     Keys?" first; nothing changes before the answer; Yes: on, told
#   - --sethc sticky while it is on: off without asking
#   - --sethc while the shortcut is off: nothing
#   - a program's own SPI_SETSTICKYKEYS: the compositor told (explorer,
#     wine-sg 9358)
#   - Settings > Ease of Access > Keyboard's Sticky Keys switch: told
#
# SG_SETTINGS_EXE runs another Settings (mutant -DSG_MUTANT_SETHC_NO_CONFIRM),
# SG_WINE_DIR another Wine (a build tree works). Display :178. Needs Xvfb,
# xdotool and mingw; skips (77) without them.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
SETTINGS="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
MINGW="${MINGW:-x86_64-w64-mingw32-gcc}"
RC=0; DPY="${SG_ACCESS_DPY:-178}"; XP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }

for need in Xvfb xdotool "$MINGW"; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
if [ -x "$WINE_DIR/bin/wine" ]; then WBIN="$WINE_DIR/bin"; WSERVER="$WINE_DIR/bin/wineserver"
elif [ -x "$WINE_DIR/wine" ]; then WBIN="$WINE_DIR"; WSERVER="$WINE_DIR/server/wineserver"
else echo "SKIP: no wine in $WINE_DIR"; exit 77; fi
[ -f "$SETTINGS" ] || { echo "SKIP: $SETTINGS missing (make build)"; exit 77; }

T=$(mktemp -d /var/tmp/sg-access-check.XXXXXX); chmod 755 "$T"
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WSERVER" -k 2>/dev/null
    sg_kill_prefix "$T/pfx" 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; rm -rf "$T"
}
trap cleanup EXIT INT TERM
w() { python3 -c "import time; time.sleep($1)"; }

"$MINGW" -O2 -o "$T/probe.exe" "$HERE/test/sg-access-probe.c" -luser32 || { fail "probe did not build"; exit 1; }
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
S() { wine 'C:\sg-settings64.exe' "$@" >/dev/null 2>&1; }
field() { echo "$1" | awk -v k="$2" '{ for (i = 1; i < NF; i++) if ($i == k) print $(i + 1) }'; }
told() { grep -c -- "^input access $1 " "$T/settingsctl.log" 2>/dev/null; }
wait_told() { i=0; while [ "$(told "$1")" -lt "$2" ] && [ $i -lt 40 ]; do w 0.5; i=$((i + 1)); done; [ "$(told "$1")" -ge "$2" ]; }

wine explorer /desktop=shell,1024x768 > "$T/explorer.out" 2>&1 &
w 5
S0=$(P state); echo "      before: $S0"

S --set access sticky on
if [ "$(field "$(P state)" STICKY)" = 511 ] && wait_told 511 1; then pass "--set access sticky on: on, the compositor told (input access 511 ...)"
else fail "sticky on: $(P state) / $(cat "$T/settingsctl.log" 2>/dev/null)"; fi
grep -q '^input access 511 126 1000 1000 500 0 62 62$' "$T/settingsctl.log" && pass "... with Filter, Toggle and Mouse Keys as they are" \
    || fail "input access line: $(cat "$T/settingsctl.log")"

# while it is on: the shortcut turns it off without asking
S --sethc sticky
[ "$(field "$(P state)" STICKY)" = 510 ] && [ -z "$(xdotool search --name '^Sticky Keys$' 2>/dev/null)" ] \
    && pass "the shortcut while it is on: off, without asking" || fail "not off: $(P state)"

# off: it asks first
wine 'C:\sg-settings64.exe' --sethc sticky >/dev/null 2>&1 &
i=0; while [ -z "$(xdotool search --name '^Sticky Keys$' 2>/dev/null)" ] && [ $i -lt 30 ]; do w 0.5; i=$((i + 1)); done
[ -n "$(xdotool search --name '^Sticky Keys$' 2>/dev/null)" ] && pass "the shortcut while it is off: \"Do you want to turn on Sticky Keys?\"" \
    || fail "no question"
[ "$(field "$(P state)" STICKY)" = 510 ] && pass "... nothing changes before the answer" || fail "on before the answer"
xdotool key Return
i=0; while [ "$(field "$(P state)" STICKY)" != 511 ] && [ $i -lt 20 ]; do w 0.5; i=$((i + 1)); done
[ "$(field "$(P state)" STICKY)" = 511 ] && pass "Yes: Sticky Keys on" || fail "Yes did not turn it on: $(P state)"
S --set access sticky off

# the shortcut turned off in Settings: nothing at all
wine reg add 'HKCU\Control Panel\Accessibility\StickyKeys' /v Flags /d 506 /f >/dev/null 2>&1
S --sethc sticky; w 1
[ -z "$(xdotool search --name '^Sticky Keys$' 2>/dev/null)" ] && [ "$(field "$(P state)" STICKY)" = 506 ] \
    && pass "with the shortcut off, Shift five times does nothing" || fail "acted with the shortcut off: $(P state)"
wine reg add 'HKCU\Control Panel\Accessibility\StickyKeys' /v Flags /d 510 /f >/dev/null 2>&1

# a program changes it itself: explorer has Settings tell the compositor
n=$(told 511)
P set sticky on
if wait_told 511 $((n + 1)); then pass "a program's SPI_SETSTICKYKEYS reaches the compositor (explorer)"
else fail "not followed: $(cat "$T/settingsctl.log")"; fi

# the icon in the notification area shows the compositor's state, from its file in the Linux
# session's runtime folder (Wine 12 gives that folder's variable another name: src/sg-hostenv.h)
wine 'C:\sg-settings64.exe' --sticky-indicator >/dev/null 2>&1 &
printf 'latched=1 locked=4 on=1\n' > "$XDG_RUNTIME_DIR/sg-sticky-state"
i=0; while ! P indicator | grep -q ': .*:' && [ $i -lt 20 ]; do w 0.5; i=$((i + 1)); done
ind=$(P indicator)
case "$ind" in "Indicator: Sticky Keys: "*pressed*,*locked*) pass "the icon says which keys are held ($ind)" ;; *) fail "the icon's text: '$ind'" ;; esac
P set sticky off

[ $RC = 0 ] && echo "access-check: all passed" || echo "access-check: FAILED"
exit $RC
