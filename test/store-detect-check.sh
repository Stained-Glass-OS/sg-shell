#!/bin/bash
. "$(dirname "$0")/scratch-home.sh"
# SG Store looks at the whole catalogue when it opens and each time its window comes forward. It read all
# Uninstall entries again for every app: with 40 programs installed and 500 apps, seconds (half a minute on a
# busy machine). The entries are read once per look now. What it finds must be exactly what it found before:
# the old way is still in the source (mutant NOENTRYLIST) and both dumps are compared, over 300 apps and 45
# entries -- a hidden part, a "!" pattern, "*", an entry for the person and one for a 32-bit installer's person,
# two entries for one app (the first one counts), and a program the store records itself while it looks.
#
#   SG_WINE=<wine> test/store-detect-check.sh
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE="${SG_WINE:-${SG_WINE_DIR:-/opt/wine-sg}/bin/wine}"
WINESERVER="${SG_WINESERVER:-$(dirname "$WINE")/wineserver}"
[ -x "$WINESERVER" ] || WINESERVER="$(dirname "$WINE")/server/wineserver"
MINGW="${MINGW64:-x86_64-w64-mingw32-gcc}"
RC=0
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
command -v "$MINGW" >/dev/null || { echo "SKIP: $MINGW missing"; exit 77; }
[ -x "$WINE" ] || { echo "SKIP: no wine at $WINE"; exit 77; }
W=$(mktemp -d /var/tmp/sg-store-detect.XXXXXX)
export WINEPREFIX=$W/prefix WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d" SG_DPKG_STATUS='Z:\nonexistent'
trap '"$WINESERVER" -k 2>/dev/null; rm -rf "$W"' EXIT INT TERM
STORE_SRC="$HERE/src/store/main.c $HERE/src/store/details.c $HERE/src/store/catalog.c $HERE/src/store/sysinstall.c $HERE/src/store/icons.c $HERE/src/store/msix.c $HERE/src/browser/fetch.c $HERE/src/browser/manifest.c $HERE/src/zip/zipcore.c"
STORE_LIBS="-lruntimeobject -lsetupapi -lwininet -lbcrypt -lshlwapi -lshell32 -lgdi32 -luser32 -ladvapi32 -lole32 -luuid -lwindowscodecs -lmsimg32 -lcomdlg32"
for v in new NOENTRYLIST STALEENTRIES; do
    d=""; [ $v = new ] || d=-DSG_MUTANT_$v
    "$MINGW" -municode -mwindows -O1 -Wno-missing-field-initializers -I"$HERE/src/browser" -I"$HERE/src/store" -I"$HERE/src/zip" \
        $d -o "$W/$v.exe" $STORE_SRC $STORE_LIBS 2>>"$W/cc.log" || { fail "the store ($v) does not build: $(tail -3 "$W/cc.log")"; exit 1; }
done
timeout 300 "$WINE" wineboot -i >/dev/null 2>&1
python3 - "$W/gate.reg" <<'EOP'
import sys
out = ['Windows Registry Editor Version 5.00', '']
def key(k, **v):
    out.append('[' + k + ']')
    for n, d in v.items(): out.append('"%s"=%s' % (n, d if d.startswith('dword:') else '"' + d.replace('\\', '\\\\') + '"'))
    out.append('')
store = 'HKEY_LOCAL_MACHINE\\Software\\Stained Glass\\Store\\Apps\\'
un = '\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\'
wow = '\\Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\'
def app(n, name, detect, **more): key(store + '%03d' % n, Name=name, Publisher='Gate', Description='x', Category='Utilities', Tier='windows', Source='winget:Gate.App%d' % n, DetectName=detect, **more)
for n in range(1, 301): app(n, 'Gate %d' % n, 'Gate Program %d' % n)
for n in range(5, 205, 5): key('HKEY_LOCAL_MACHINE' + (wow if n % 2 else un) + 'gate%d' % n, DisplayName='Gate Program %d 1.%d' % (n, n), DisplayVersion='1.%d' % n)
app(301, 'Viewer', 'Viewer|!Viewer MP'); key('HKEY_LOCAL_MACHINE' + un + 'vmp', DisplayName='Viewer MP 2', DisplayVersion='2')
app(302, 'Fox ESR', 'Fox*ESR'); key('HKEY_CURRENT_USER' + un + 'fox', DisplayName='Fox 128 (x64) ESR', DisplayVersion='128')
app(303, 'Snake', 'Snake 3'); key('HKEY_LOCAL_MACHINE' + un + 'apart', DisplayName='Snake 3 Executables', DisplayVersion='9', SystemComponent='dword:00000001')
key('HKEY_CURRENT_USER' + un + 'snake', DisplayName='Snake 3', DisplayVersion='3')
app(304, 'Clean', 'Clean'); key('HKEY_CURRENT_USER' + wow + 'clean', DisplayName='Clean', DisplayVersion='4')
app(305, 'Bare App', 'Bare App', RegisterDir='%ProgramFiles%\\Bare App', RegisterProgram='bare.exe')
app(306, 'Bare Friend', 'Bare App')
open(sys.argv[1], 'w', encoding='utf-16').write('\r\n'.join(out))
EOP
mkdir -p "$WINEPREFIX/drive_c/Program Files/Bare App"; : > "$WINEPREFIX/drive_c/Program Files/Bare App/bare.exe"
"$WINE" regedit /S "Z:$(echo "$W/gate.reg" | tr / '\\')" >/dev/null 2>&1
look() { # BUILD: its list; the entry the store itself wrote is taken away first
    "$WINE" reg delete 'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\SgStore-305' /f >/dev/null 2>&1
    rm -f "$W/$1.dump"
    SG_STORE_DUMP="Z:$(echo "$W/$1.dump" | tr / '\\')" timeout 120 "$WINE" "$W/$1.exe" --list >/dev/null 2>&1
    tr -d '\r' < "$W/$1.dump" | grep '^app ' > "$W/$1.apps"; walks=$(tr -d '\r' < "$W/$1.dump" | sed -n 's/^walks //p')
}
look new; new=$walks
look NOENTRYLIST; old=$walks
n=$(grep -c . "$W/new.apps"); i=$(grep -c state=installed "$W/new.apps")
[ "$n" = 306 ] && [ "$i" = 45 ] && pass "306 apps looked at, 45 of them installed" || fail "$n apps, $i installed (306, 45)"
cmp -s "$W/new.apps" "$W/NOENTRYLIST.apps" && pass "the same states and versions as reading the entries for each app" || fail "differs: $(diff "$W/new.apps" "$W/NOENTRYLIST.apps" | head -4)"
s() { sed -n "s/^app $1 .*state=\([a-z-]*\) installed=\([^ ]*\) .*/\1 \2/p" "$W/new.apps"; }
[ "$(s 301)" = "not-installed -" ] && [ "$(s 302)" = "installed 128" ] && [ "$(s 303)" = "installed 3" ] && [ "$(s 304)" = "installed 4" ] \
    && pass "a '!' pattern, a '*', a hidden part, a 32-bit installer's person" || fail "301 $(s 301); 302 $(s 302); 303 $(s 303); 304 $(s 304)"
[ "${s305:=$(s 305)}" = "installed -" ] && [ "$(s 306)" = "installed -" ] && pass "a program recorded during the look is seen by it" || fail "305 $s305; 306 $(s 306)"
[ "$new" -le 4 ] && pass "the entries were read $new times" || fail "the entries were read $new times"
[ "$old" -ge 300 ] && pass "MUTANT NOENTRYLIST reads them $old times (gate catches it)" || fail "NOENTRYLIST: $old"
look STALEENTRIES
cmp -s "$W/new.apps" "$W/STALEENTRIES.apps" && fail "STALEENTRIES not detected" || pass "MUTANT STALEENTRIES misses the program recorded during the look (gate catches it)"
echo
[ "$RC" -eq 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit "$RC"
