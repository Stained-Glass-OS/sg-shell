#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate (ledger i1477): the dialog font names MS Shell Dlg and Microsoft Sans Serif -- Microsoft Sans
# Serif on Windows, what dialogs without DS_SHELLFONT and .NET WinForms programs are laid out for --
# measure as Liberation Sans (Arial's widths) once theme/52-sg-fonts.reg is in the prefix. As Inter
# (about 11% wider) fixed-size controls cut their labels: XMedia Recode's "Video and Audi".
#
# Mutant: SG_MUTANT_DLGFONT_INTER=1 imports the .reg with those two names mapped to Inter, as before.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE="${SG_WINE:-${SG_WINE_DIR:-/opt/wine-sg}/bin/wine}"
export WINESERVER="${SG_WINESERVER:-$(dirname "$WINE")/wineserver}"
[ -x "$WINESERVER" ] || WINESERVER="$(dirname "$WINE")/server/wineserver"
RC=0
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
REG="$HERE/theme/52-sg-fonts.reg"
n=$(grep -c -E '^"(MS Shell Dlg|Microsoft Sans Serif)"="Liberation Sans"' "$REG")
[ "$n" = 2 ] && pass "52-sg-fonts.reg maps MS Shell Dlg and Microsoft Sans Serif to Liberation Sans" ||
    fail "MS Shell Dlg / Microsoft Sans Serif mappings to Liberation Sans in 52-sg-fonts.reg: $n of 2"
command -v x86_64-w64-mingw32-gcc >/dev/null || { echo "SKIP: mingw-w64 missing"; exit 77; }
[ -x "$WINE" ] || { echo "SKIP: no wine-sg at $WINE"; exit 77; }
fc-list 2>/dev/null | grep -q ': Liberation Sans:' || { echo "SKIP: Liberation Sans (fonts-liberation) is not installed here"; exit 77; }
fc-list 2>/dev/null | grep -q ': Inter[,:]' || { echo "SKIP: Inter (fonts-inter) is not installed here"; exit 77; }
T=$(mktemp -d /var/tmp/sg-dlgfont.XXXXXX)
export WINEPREFIX="$T/pfx" WINEDLLOVERRIDES='mscoree,mshtml=;winemenubuilder.exe=d' WINEDEBUG=-all DISPLAY=
cleanup() { "$WINESERVER" -k 2>/dev/null; sg_kill_prefix "$WINEPREFIX"; rm -rf "$T"; }
trap cleanup EXIT INT TERM
x86_64-w64-mingw32-gcc -O2 -municode -o "$T/probe.exe" "$HERE/test/dlgfont-probe.c" -lgdi32 2>/dev/null ||
    x86_64-w64-mingw32-gcc -O2 -o "$T/probe.exe" "$HERE/test/dlgfont-probe.c" -lgdi32 || { fail "probe did not build"; exit 1; }
"$WINE" wineboot --init >/dev/null 2>&1; "$WINESERVER" -w
if [ "${SG_MUTANT_DLGFONT_INTER:-}" = 1 ]; then
    sed -E 's/^"(MS Shell Dlg|Microsoft Sans Serif)"="Liberation Sans"/"\1"="Inter"/' "$REG" > "$T/fonts.reg"
else
    cp "$REG" "$T/fonts.reg"
fi
"$WINE" regedit /s "$("$WINE" winepath -w "$T/fonts.reg" 2>/dev/null)" >/dev/null 2>&1; "$WINESERVER" -w
timeout 120 "$WINE" "$T/probe.exe" 2>/dev/null | tr -d '\r' > "$T/out.txt"
sed 's/^/      /' "$T/out.txt"
grep -q '^RESULT: PASS' "$T/out.txt" && pass "MS Shell Dlg and Microsoft Sans Serif measure as Liberation Sans, narrower than Inter" ||
    fail "dialog font widths: $(tr '\n' ' ' < "$T/out.txt")"
[ $RC = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit $RC
