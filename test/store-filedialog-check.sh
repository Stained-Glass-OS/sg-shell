#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# shellcheck disable=SC2015  # pass/fail one-liners: both only print
# SG Store's "Install from a file..." (GitHub #33): the file dialog opens and the Store keeps
# answering. The catalogue has an app package (PackageFamily), whose lookup at start initialises
# WinRT; that made the window's thread multithreaded and the file dialog froze the Store (the
# dialog's shell objects in another apartment, calling back into its window). A window's thread
# is a single-threaded apartment, as on Windows.
# Mutant (built here): STORE_MTA (no OleInitialize at start: the dialog never comes, the Store
# hangs). Needs wine-sg (SG_WINE_DIR), Xvfb, xdotool and mingw; skips (77) without them.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_STORE_EXE:-$HERE/build/sg-store64.exe}"
MINGW="${MINGW64:-x86_64-w64-mingw32-gcc}"
RC=0; XP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
for need in Xvfb xdotool "$MINGW"; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }

T=$(mktemp -d /var/tmp/sg-store-filedlg.XXXXXX); chmod 755 "$T"
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null
    sg_kill_prefix "$T/pfx"
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    [ -n "${SG_KEEP:-}" ] || rm -rf "$T"
}
trap cleanup EXIT INT TERM

STORE_SRC="$HERE/src/store/main.c $HERE/src/store/details.c $HERE/src/store/catalog.c $HERE/src/store/sysinstall.c $HERE/src/store/icons.c $HERE/src/store/msix.c $HERE/src/browser/fetch.c $HERE/src/browser/manifest.c $HERE/src/zip/zipcore.c"
STORE_LIBS="-lruntimeobject -lsetupapi -lwininet -lbcrypt -lshlwapi -lshell32 -lgdi32 -luser32 -ladvapi32 -lole32 -luuid -lwindowscodecs -lmsimg32 -lcomdlg32"
# shellcheck disable=SC2086
"$MINGW" -municode -mwindows -O1 -Wno-missing-field-initializers -I"$HERE/src/browser" -I"$HERE/src/store" -I"$HERE/src/zip" \
    -DSG_MUTANT_STORE_MTA -o "$T/mut-mta.exe" $STORE_SRC $STORE_LIBS 2>"$T/cc.log" || fail "mutant STORE_MTA does not build: $(tail -3 "$T/cc.log")"

Xvfb -displayfd 3 -screen 0 1280x900x24 -nolisten tcp 3>"$T/display" >/dev/null 2>&1 & XP=$!
i=0; while [ ! -s "$T/display" ] && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
DPY=$(cat "$T/display" 2>/dev/null); [ -n "$DPY" ] || { echo "FAIL  Xvfb did not start"; exit 1; }
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=;winemenubuilder.exe=d' WINEDEBUG=-all
export PATH="$WINE_DIR/bin:$PATH" SG_STORE_DIRECT=1 SG_STORE_NOICONS=1
wine wineboot --init >/dev/null 2>&1; wineserver -w
K='HKLM\Software\Stained Glass\Store\Apps'
wine reg delete "$K" /f >/dev/null 2>&1
reg() { wine reg add "$@" /f >/dev/null 2>&1; }
reg "$K\\P1" /v Name /d 'Packaged App'; reg "$K\\P1" /v Publisher /d 'The gate'; reg "$K\\P1" /v Category /d Utilities
reg "$K\\P1" /v Description /d 'An app package.'; reg "$K\\P1" /v Tier /d windows; reg "$K\\P1" /v Source /d 'winget:Gate.Packaged'
reg "$K\\P1" /v PackageFamily /d 'Gate.Packaged_8wekyb3d8bbwe'
reg "$K\\U1" /v Name /d 'Tool'; reg "$K\\U1" /v Publisher /d 'The gate'; reg "$K\\U1" /v Category /d Media
reg "$K\\U1" /v Description /d 'A tool.'; reg "$K\\U1" /v Tier /d windows; reg "$K\\U1" /v Source /d 'winget:Gate.Tool'
wineserver -w
mkdir -p "$WINEPREFIX/drive_c/gate"
export SG_STORE_DUMP='C:\gate\dump'
D="$WINEPREFIX/drive_c/gate/dump"

# try EXE LABEL: open the Store, click Install from a file..., then Escape and a category
try() {
    rm -f "$D"
    wine "$1" >/dev/null 2>&1 &
    i=0; while ! grep -qa '^hit fromfile' "$D" 2>/dev/null && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
    L=$(grep -a '^hit fromfile' "$D" | head -1 | tr -d '\r')
    [ -n "$L" ] || { echo "no-window"; return; }
    xdotool mousemove "$(echo "$L" | cut -d' ' -f4)" "$(echo "$L" | cut -d' ' -f5)" click 1
    i=0; while ! xdotool search --name '^Install from a file$' >/dev/null 2>&1 && [ $i -lt 30 ]; do sleep 0.5; i=$((i + 1)); done
    if xdotool search --name '^Install from a file$' >/dev/null 2>&1; then echo "dialog"; else echo "no-dialog"; fi
    W=$(xdotool search --name '^Install from a file$' 2>/dev/null | head -1)
    [ -n "$W" ] && { xdotool windowactivate --sync "$W" 2>/dev/null; xdotool key --window "$W" Escape; sleep 2; }
    C=$(grep -a '^hit category Media ' "$D" | head -1 | tr -d '\r')
    [ -n "$C" ] && xdotool mousemove "$(echo "$C" | cut -d' ' -f4)" "$(echo "$C" | cut -d' ' -f5)" click 1
    i=0; while ! grep -qa '^category Media' "$D" 2>/dev/null && [ $i -lt 20 ]; do sleep 0.5; i=$((i + 1)); done
    grep -qa '^category Media' "$D" && echo "answers" || echo "hung"
    wineserver -k; sg_kill_prefix "$WINEPREFIX"; sleep 1
}

R=$(try "$EXE")
case "$R" in *dialog*answers*) case "$R" in *no-dialog*) ;; *) ok=1 ;; esac ;; esac
[ "${ok:-0}" = 1 ] && pass "Install from a file... opens its file dialog; after it the Store still answers (a category click)" \
    || fail "the Store with an app package in its catalogue: $(echo "$R" | tr '\n' ' ')"
R=$(try "$T/mut-mta.exe")
case "$R" in *no-dialog*|*hung*) pass "MUTANT STORE_MTA: the dialog never comes / the Store hangs (gate catches it)" ;;
    *) fail "STORE_MTA not detected: $(echo "$R" | tr '\n' ' ')" ;; esac

[ $RC = 0 ] && echo "store-filedialog-check: PASS" || echo "store-filedialog-check: FAIL"
exit $RC
