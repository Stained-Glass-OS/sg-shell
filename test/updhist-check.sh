#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# shellcheck disable=SC2015  # pass/fail one-liners: both only print
# Settings > Updates' Install now and Update history (GitHub #25, David 2026-12-01).
#  1. Updates are available: the page offers Install now; it asks sg-settingsctl
#     "updates install" (sg-update-install.service); while that runs the page says
#     "Installing updates"; when it is done and a restart finishes it, the page says
#     so and offers Restart now.
#  2. "View all update history" opens the Update history page: Stained Glass OS's own
#     versions now, and a list of every update with each package's versions before
#     and after; typing in the box above it narrows the list.
# A stand-in sg-settingsctl answers. Needs wine-sg, Xvfb, xdotool; skips (77)
# without. SG_SETTINGS_EXE runs another build (mutants SG_MUTANT_UPD_NO_INSTALL,
# SG_MUTANT_UPD_NO_RESTART_AFTER, SG_MUTANT_UPDHIST_NO_FILTER).
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
RC=0; DPY="${SG_UPDHIST_DPY:-127}"; XP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
for need in Xvfb xdotool; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }
T=$(mktemp -d /var/tmp/sg-updhist.XXXXXX)
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null
    command -v sg_kill_prefix >/dev/null 2>&1 && sg_kill_prefix "$T/pfx"
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; rm -rf "$T"
}
trap cleanup EXIT INT TERM
Xvfb ":$DPY" -screen 0 1280x800x24 -nolisten tcp >/dev/null 2>&1 & XP=$!
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=,winemenubuilder.exe=d' WINEDEBUG=-all
export PATH="$WINE_DIR/bin:$PATH"
wine wineboot --init >/dev/null 2>&1
mkdir -p "$T/st"
# the stand-in: $T/st/phase is avail -> installing -> done
echo avail > "$T/st/phase"
cat > "$T/ctl" <<EOS
#!/bin/sh
out=""; args=""
while [ \$# -gt 0 ]; do case "\$1" in --out) out="\$2"; shift 2 ;; *) args="\$args \$1"; shift ;; esac; done
echo "\${args# }" >> "$T/ctl.log"
ph=\$(cat "$T/st/phase")
{
case "\${args# }" in
"updates install") echo installing > "$T/st/phase"; echo OK ;;
"updates history")
    printf 'ENTRY 2026-12-01  10:00:00\\t3\\n'
    printf 'CHANGE Updated\\tsg-shell\\t0.1.0-356\\t0.1.0-357\\n'
    printf 'CHANGE Updated\\twine-sg\\t10.0-1273\\t10.0-1274\\n'
    printf 'CHANGE Removed\\toldthing\\t3.1\\t-\\n'
    printf 'ENTRY 2026-11-28  09:00:00\\t1\\n'
    printf 'CHANGE Installed\\tpicocom\\t-\\t3.1-4\\n'
    printf 'VERSION sg-shell\\t0.1.0-357\\nVERSION wine-sg\\t10.0-1274\\nOK\\n' ;;
updates*)
    case \$ph in
    avail) printf 'UPDATE wine-sg\\t10.0-1273\\t10.0-1274\\nINSTALLING no\\nRESTART no\\n' ;;
    installing) printf 'UPDATE wine-sg\\t10.0-1273\\t10.0-1274\\nINSTALLING yes\\nRESTART no\\n'
                [ -e "$T/st/seen-installing" ] && echo done > "$T/st/phase"; touch "$T/st/seen-installing" ;;
    done) printf 'INSTALLING no\\nINSTALLED done\\nRESTART yes\\n' ;;
    esac
    printf 'DOWNLOADING no\\nSTAGED no\\nOK\\n' ;;
*) echo 'ERROR unsupported stand-in' ;;
esac
} > "\$out.part"; mv "\$out.part" "\$out"
EOS
chmod +x "$T/ctl"
export SG_SETTINGSCTL="$T/ctl"
# the dump is replaced whole (written aside, then renamed): read it again if it is between the two
dump() { for _i in 1 2 3 4 5; do [ -e "$T/dump.txt" ] && { tr -d '\r' < "$T/dump.txt" 2>/dev/null; return; }; sleep 0.2; done; }
waitfor() { i=0; while [ $i -lt "${2:-60}" ] && ! dump | grep -q -- "$1"; do sleep 0.5; i=$((i + 1)); done; dump | grep -q -- "$1"; }
SG_SETTINGS_DUMP=$(wine winepath -w "$T/dump.txt" | tr -d '\r') wine "$EXE" ms-settings:windowsupdate >/dev/null 2>&1 &
if waitfor ": Install now$"; then pass "updates available: the page offers Install now"
else fail "no Install now button ($(dump | grep -m3 -E 'control Button' | tr '\n' '|'))"; fi
at=$(dump | sed -n 's/.* at=\([0-9]*\),\([0-9]*\): Install now$/\1 \2/p' | head -1)
if [ -n "$at" ]; then
    # shellcheck disable=SC2086  # x y
    xdotool mousemove $at click 1
    grep -qx "updates install" "$T/ctl.log" 2>/dev/null || sleep 2
fi
grep -qx "updates install" "$T/ctl.log" 2>/dev/null && pass "...which asks sg-settingsctl to install them now" \
    || fail "Install now did not ask for the installation"
waitfor "Installing updates" 20 && pass "while they install, the page says \"Installing updates\"" || fail "no \"Installing updates\""
if waitfor "Restart your PC to finish updating" 30 && dump | grep -q ": Restart now$"; then
    pass "installed, a restart finishes it: the page says so and offers Restart now"
else fail "after the installation: $(dump | grep -E '^text|^control' | tr '\n' '|' | cut -c1-600) / ctl: $(tr '\n' '|' < "$T/ctl.log")"; fi
dump | grep -q ": View all update history$" && pass "the page links to the whole update history" || fail "no View all update history link"

# the Update history page
WINEPREFIX="$T/pfx" wineserver -k 2>/dev/null; sleep 1; rm -f "$T/dump.txt"
SG_SETTINGS_DUMP=$(wine winepath -w "$T/dump.txt" | tr -d '\r') wine "$EXE" ms-settings:windowsupdate-history >/dev/null 2>&1 &
waitfor "^rows " 60
dump | grep -q "^page Update history" && pass "ms-settings:windowsupdate-history opens Update history" || fail "page: $(dump | grep -m1 '^page')"
dump | grep -q "^text sg-shell$" && dump | grep -q "^text 0.1.0-357$" && pass "...Stained Glass OS's own versions now" \
    || fail "no installed versions"
dump | grep -q "^rows [0-9]*: 4$" && dump | grep -q ": 2026-12-01 10:00:00|Updated|wine-sg|10.0-1273|10.0-1274$" &&
    dump | grep -q ": 2026-11-28 09:00:00|Installed|picocom||3.1-4$" \
    && pass "...every update, newest first, each package's versions before and after" \
    || fail "list: $(dump | grep -E '^(rows|row) ' | tr '\n' '|')"
# type in the box above the list
at=$(dump | sed -n 's/^control Edit id=[0-9]* state=[0-9]* at=\([0-9]*\),\([0-9]*\): *$/\1 \2/p' | head -1)
if [ -n "$at" ]; then
    # shellcheck disable=SC2086  # x y
    xdotool mousemove $at click 1; sleep 0.5; xdotool type --delay 80 "1274"; sleep 2
fi
dump | grep -q "^rows [0-9]*: 1$" && dump | grep -q "|wine-sg|10.0-1273|10.0-1274$" \
    && pass "typing a version narrows the list to the update that brought it" \
    || fail "after typing: $(dump | grep -E '^(rows|row) ' | tr '\n' '|')"
[ "$RC" = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit "$RC"
