#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# shellcheck disable=SC2015  # pass/fail one-liners: both only print
# In dark mode Network Connections (sg-ncpa) and the firewall's question
# (sg-control /firewall-prompt, "Security Alert") are dark with light text, and
# in light mode light with dark text (GitHub #39: the first was a white window,
# the second black text on a dark one). Read off the screen, on the gate's own
# Xvfb.
#
#   sh test/darkpanels-check.sh [--mutant NCPA_LIGHT_ONLY|FW_PROMPT_LIGHT_ONLY]
# Needs wine-sg, Xvfb, xdotool, ImageMagick and mingw (SG_WINE_DIR: another Wine); skips (77) without.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
MD=""
if [ "${1:-}" = --mutant ]; then
    case "${2:-}" in
        NCPA_LIGHT_ONLY|FW_PROMPT_LIGHT_ONLY) MD="-DSG_MUTANT_$2" ;;
        *) echo "unknown mutant ${2:-}"; exit 2 ;;
    esac
fi
RC=0; DPY="${SG_DARKPANELS_DPY:-132}"; XP=""
pass() { printf 'PASS  %s\n' "$*"; }
fail() { printf 'FAIL  %s\n' "$*"; RC=1; }
for t in Xvfb xdotool import convert python3 x86_64-w64-mingw32-gcc; do command -v "$t" >/dev/null || { echo "SKIP: $t missing"; exit 77; }; done
[ -x "$WINE_DIR/bin/wine" ] || { echo "SKIP: no wine-sg at $WINE_DIR"; exit 77; }

T=$(mktemp -d /var/tmp/sg-darkpanels.XXXXXX)
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; rm -rf "$T"
}
trap cleanup EXIT
trap 'exit 1' INT TERM

CF="-O2 -municode -mwindows -Wall -Wno-missing-field-initializers"
LIBS="-lcomctl32 -lshell32 -lgdi32 -luser32 -ladvapi32 -lmsimg32 -liphlpapi -lws2_32 -lole32 -luuid -lwindowscodecs -lcomdlg32 -lshlwapi -lwininet -lversion -lwinspool -loleaut32 -loleacc -lsapi -lwinmm"
# shellcheck disable=SC2086
python3 "$HERE/src/control/gen-icon.py" "$T/sg-control.ico" && \
x86_64-w64-mingw32-windres -I "$HERE/src/control" -I "$T" "$HERE/src/control/control.rc" -O coff -o "$T/res.o" && \
python3 "$HERE/src/sg-net-icon.py" "$T/sg-net.ico" && \
x86_64-w64-mingw32-windres -I "$HERE/src" -I "$T" "$HERE/src/sg-net.rc" -O coff -o "$T/nres.o" && \
x86_64-w64-mingw32-gcc $CF $MD -o "$T/sg-control64.exe" "$HERE"/src/control/*.c "$T/res.o" $LIBS && \
x86_64-w64-mingw32-gcc $CF $MD -o "$T/sg-ncpa64.exe" "$HERE/src/sg-ncpa.c" "$T/nres.o" -luxtheme $LIBS \
    || { fail "the programs did not build"; exit 1; }

Xvfb ":$DPY" -screen 0 1280x900x24 -nolisten tcp >/dev/null 2>&1 & XP=$!
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=,winemenubuilder.exe=d' WINEDEBUG=-all
export PATH="$WINE_DIR/bin:$PATH"
wine wineboot --init >/dev/null 2>&1

# look MODE NAME: the window's pixels -> "BG LIGHT DARK": its middle's commonest
# brightness, and how many pixels are far lighter and far darker than that
look() {
    i=0; w=""
    while [ $i -lt 60 ] && [ -z "$w" ]; do sleep 0.5; w=$(xdotool search --onlyvisible --name "^$2\$" 2>/dev/null | tail -1); i=$((i + 1)); done
    [ -n "$w" ] || { echo "none 0 0"; return; }
    sleep 3
    import -window "$w" "$T/$1.png"
    [ -z "${SG_KEEP_SHOTS:-}" ] || cp "$T/$1.png" "$SG_KEEP_SHOTS/$1.png"
    # the command bar and the text rows; not the frame, the question's head band or its buttons
    convert "$T/$1.png" -crop "$3" +repage -colorspace Gray -depth 8 gray:- | python3 -c '
import collections, sys
d = sys.stdin.buffer.read(); c = collections.Counter(d); bg = c.most_common(1)[0][0]
print(bg, sum(n for v, n in c.items() if v > bg + 90), sum(n for v, n in c.items() if v < bg - 90))'
}
# judge MODE WHAT BG LIGHT DARK
judge() {
    case $1 in
        dark)  [ "$3" != none ] && [ "$3" -lt 80 ] && [ "$4" -gt 60 ] && pass "dark mode: $2 is dark with light text ($3 $4 $5)" \
                   || fail "dark mode: $2: background $3, $4 light and $5 dark pixels" ;;
        light) [ "$3" != none ] && [ "$3" -gt 200 ] && [ "$5" -gt 60 ] && pass "light mode: $2 is light with dark text ($3 $4 $5)" \
                   || fail "light mode: $2: background $3, $4 light and $5 dark pixels" ;;
    esac
}
for mode in dark light; do
    if [ $mode = dark ]; then v=0; bg="32 32 32"; fg="255 255 255"; else v=1; bg="255 255 255"; fg="0 0 0"; fi
    wine reg add 'HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize' /v AppsUseLightTheme /t REG_DWORD /d $v /f >/dev/null 2>&1
    # the system colours that go with it (a session's shell sets them; there is none here)
    wine reg add 'HKCU\Control Panel\Colors' /v Window /d "$bg" /f >/dev/null 2>&1
    wine reg add 'HKCU\Control Panel\Colors' /v WindowText /d "$fg" /f >/dev/null 2>&1
    wineserver -k; sleep 1
    wine "$T/sg-ncpa64.exe" --bridged >/dev/null 2>&1 &
    # shellcheck disable=SC2046  # three numbers
    judge $mode "Network Connections" $(look "ncpa-$mode" "Network Connections" 560x28+4+4)
    wineserver -k; sleep 1
    printf 'program=C:\\windows\\system32\\notepad.exe\nkind=windows\ncategory=private\n' > "$T/q.ask"; rm -f "$T/q.open"
    wine "$T/sg-control64.exe" /firewall-prompt "$(wine winepath -w "$T/q.ask" 2>/dev/null | tr -d '\r')" >/dev/null 2>&1 &
    # shellcheck disable=SC2046
    judge $mode "the firewall's question" $(look "fw-$mode" "Security Alert" 440x100+76+116)
    # shellcheck disable=SC2046  # its check boxes: private and public
    judge $mode "its check boxes" $(look "fwbox-$mode" "Security Alert" 440x50+56+222)
    wineserver -k; sleep 1
done
[ "$RC" = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit "$RC"
