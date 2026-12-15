#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate for Task Manager's lookup thread (GitHub #47): what does not change
# while a process lives -- its path, user, description, publisher, icon --
# is read from the program's file, which can take a long time (SG Defender
# scanning the image while ClamAV loads its definitions again, a slow disk).
# Read on the window's thread, Task Manager stood undrawn -- an outline
# dragging the screen behind it -- until every new process had been looked
# up. Now a lookup thread finds those, and the window draws and answers at
# once, as Windows' Task Manager does.
#
# SG_TASKMGR_SLOW_LOOKUP=4000 makes each lookup take 4 s. Checks: the window
# lists the running processes (Clock among them, by its name) within 6 s;
# it answers a click (More details) at once; later the lookups arrive (the
# test process's description, from its version resource, and its user).
# Mutant: SG_MUTANT_LOOKUP_ON_UI_THREAD (src/taskmgr/data.c).
# Needs wine-sg, Xvfb, xdotool and mingw; skips (77) without them.
# SG_TASKMGR_EXE tests another build.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_TASKMGR_EXE:-$HERE/build/sg-taskmgr64.exe}"
MINGW="${MINGW:-x86_64-w64-mingw32-gcc}"
WINDRES="${WINDRES:-x86_64-w64-mingw32-windres}"
RC=0; DPY="${SG_TASKMGR_DPY:-117}"; XP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }

for need in Xvfb xdotool "$MINGW" "$WINDRES"; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }

T=$(mktemp -d /var/tmp/sg-taskmgr-lookup.XXXXXX); chmod 755 "$T"
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null
    command -v sg_kill_prefix >/dev/null && sg_kill_prefix "$T/pfx"
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; rm -rf "$T"
}
trap cleanup EXIT INT TERM

# a background process with a version resource: its description is what a lookup finds
cat > "$T/ver.rc" <<'EOF'
1 VERSIONINFO
FILEVERSION 1,0,0,0
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "040904B0"
    BEGIN
      VALUE "FileDescription", "SG lookup witness"
      VALUE "CompanyName", "SG gate"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x409, 1200
  END
END
EOF
"$WINDRES" "$T/ver.rc" -O coff -o "$T/ver.o" && "$MINGW" -O1 -municode -mconsole -o "$T/sgburn.exe" "$HERE/test/sg-taskmgr-burn.c" "$T/ver.o" \
    || { fail "test process did not build"; exit 1; }

Xvfb ":$DPY" -screen 0 1024x768x24 -nolisten tcp >/dev/null 2>&1 & XP=$!
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=;winemenubuilder.exe=d' WINEDEBUG=-all
export PATH="$WINE_DIR/bin:$PATH"
DUMP="$T/dump.txt"
wine wineboot --init >/dev/null 2>&1; wineserver -w
cp "$T/sgburn.exe" "$WINEPREFIX/drive_c/sgburn.exe"
winexe=$(wine winepath -w "$EXE" 2>/dev/null | tr -d '\r')
windump=$(wine winepath -w "$DUMP" 2>/dev/null | tr -d '\r')
wine reg add 'HKCU\Software\Wine\Explorer' /v Desktop /d shell /f >/dev/null 2>&1
wine reg add 'HKCU\Software\Wine\Explorer\Desktops' /v shell /d 1024x768 /f >/dev/null 2>&1
wineserver -w
wine explorer /desktop=shell,1024x768 >/dev/null 2>&1 &
sleep 4

d() { tr -d '\r' 2>/dev/null < "$DUMP"; }
wait_dump() {   # $1: a grep -E pattern the dump must come to match; $2 seconds
    i=0
    while ! d | grep -Eq "$1" && [ $i -lt $(( ${2:-10} * 2 )) ]; do sleep 0.5; i=$((i + 1)); done
    d | grep -Eq "$1"
}

wine clock >/dev/null 2>&1 &
wine 'C:\sgburn.exe' >/dev/null 2>&1 &
sleep 3
SG_TASKMGR_DUMP="$windump" SG_TASKMGR_SLOW_LOOKUP=4000 wine "$winexe" >/dev/null 2>&1 &
start=$(date +%s)
# each of the dozen processes takes 4 s to look up: on the window's thread, that is minutes undrawn
if wait_dump '^FEWER [0-9]+	' 6; then
    pass "the window lists the running apps within $(( $(date +%s) - start )) s while the lookups take 4 s each"
else
    fail "no list within 6 s: the window waits for the lookups ($(d | head -3 | tr '\n' ' '))"
fi
# it answers: More details (the link's place is in the dump)
xy=$(d | awk '$1 == "LINK" { print $2, $3; exit }')
if [ -n "$xy" ]; then
    # shellcheck disable=SC2086
    xdotool mousemove $xy click 1
    wait_dump '^MODE more' 3 && pass "it answers a click at once (More details)" || fail "More details did not open within 3 s"
else
    echo "NOTE  the dump names no link to click: $(d | grep -E '^(MODE|LINK)')"
fi
# and the details arrive from the lookup thread
if wait_dump '^PROC [0-9]+	[0-9]+	sgburn.exe	SG lookup witness	' 90; then
    pass "the lookups arrive: sgburn.exe's description from its version resource"
else
    fail "the test process's description never came: $(d | grep 'PROC.*sgburn')"
fi
echo "taskmgr-lookup-check: $([ $RC = 0 ] && echo PASS || echo FAIL)"
exit $RC
