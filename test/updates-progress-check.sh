#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# shellcheck disable=SC2015  # pass/fail one-liners: both only print
# Settings > Updates while Install now runs (GitHub #43): the page shows how far it is, as
# Windows Update does, and keeps still while it refreshes.
#  1. sg-settingsctl says (INSTALL lines) one update installed, one installing, the rest waiting:
#     the card says "Installing: 1 of 20 updates installed (5%)" and each update says Installed,
#     Installing or Waiting to install.
#  2. Scrolled down while the page refreshes (every second and a half while it installs), the
#     screen does not move: it was rebuilt at the top and scrolled back each time -- the content
#     jumped up and down.
# A stand-in sg-settingsctl answers. Needs wine-sg, Xvfb, xdotool, ImageMagick's import, PIL;
# skips (77) without. SG_SETTINGS_EXE runs another build (mutants SG_MUTANT_UPD_NO_INSTALL_PROGRESS,
# SG_MUTANT_REFRESH_FROM_TOP).
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
RC=0; DPY="${SG_UPDPROG_DPY:-131}"; XP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
for need in Xvfb xdotool import; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
python3 -c 'import PIL' 2>/dev/null || { echo "SKIP: no PIL"; exit 77; }
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }
T=$(mktemp -d /var/tmp/sg-updprog.XXXXXX)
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
# the stand-in: Install now under way on twenty updates, the first installed, the second installing;
# apt lists none of them any more (dpkg has unpacked them all), as it does while PackageKit installs
cat > "$T/ctl" <<EOS
#!/bin/sh
out=""; args=""
while [ \$# -gt 0 ]; do case "\$1" in --out) out="\$2"; shift 2 ;; *) args="\$args \$1"; shift ;; esac; done
{
case "\${args# }" in
updates*)
    i=0; while [ \$i -lt 20 ]; do
        printf 'DOWNLOAD pkg%02d\\t1000\\t1000\\n' \$i
        case \$i in 0) s=done ;; 1) s=now ;; *) s=wait ;; esac
        printf 'INSTALL pkg%02d\\t%s\\n' \$i \$s
        i=\$((i + 1)); done
    printf 'INSTALLING yes\\nRESTART no\\nDOWNLOADING no\\nSTAGED no\\nOK\\n' ;;
*) echo 'ERROR unsupported stand-in' ;;
esac
} > "\$out.part"; mv "\$out.part" "\$out"
EOS
chmod +x "$T/ctl"
export SG_SETTINGSCTL="$T/ctl"
dump() { for _i in 1 2 3 4 5; do [ -e "$T/dump.txt" ] && { tr -d '\r' < "$T/dump.txt" 2>/dev/null; return; }; sleep 0.2; done; }
waitfor() { i=0; while [ $i -lt "${2:-60}" ] && ! dump | grep -q -- "$1"; do sleep 0.5; i=$((i + 1)); done; dump | grep -q -- "$1"; }
SG_SETTINGS_DUMP=$(wine winepath -w "$T/dump.txt" | tr -d '\r') wine "$EXE" ms-settings:windowsupdate >/dev/null 2>&1 &
if waitfor "Installing: 1 of 20 updates installed (5%)"; then pass "the card says how far Install now is (1 of 20 installed, 5%)"
else fail "no progress on the card: $(dump | grep -m2 -i 'install' | tr '\n' '|')"; fi
if dump | grep -q "Installed" && dump | grep -q "text Installing$" && dump | grep -q "Waiting to install"; then
    pass "each update says Installed, Installing or Waiting to install"
else fail "the updates' own states: $(dump | grep -c 'Waiting to install') waiting, $(dump | grep -c 'text Installing$') installing"; fi
# 2. scrolled down, then watched over several refreshes
sleep 2
xdotool mousemove 800 500
for _w in 1 2 3 4 5 6; do xdotool click 5; sleep 0.2; done
sleep 2
# the dump's "scroll POS moves N": N counts the content scrolled on screen; a refresh built at the
# top and scrolled back moved it twice a rebuild (too quick for a screenshot to catch every time)
s0=$(dump | sed -n 's/^scroll //p')
sleep 6
s1=$(dump | sed -n 's/^scroll //p')
if [ -n "$s0" ] && [ "$s0" = "$s1" ] && [ "${s0%% *}" -gt 0 ]; then pass "scrolled down ($s0), the refreshes leave the place alone"
else fail "the page scrolls at each refresh: '$s0' then '$s1' (GitHub #43)"; fi
python3 - "$T" <<'PY' && pass "scrolled down, the page keeps still while it refreshes" || fail "the page moves while it refreshes (GitHub #43)"
import subprocess, sys, time
from PIL import Image, ImageChops
t = sys.argv[1]
frames, end = [], time.time() + 7
while time.time() < end:
    p = '%s/f%03d.png' % (t, len(frames))
    subprocess.run(['import', '-window', 'root', p], check=False)
    frames.append(p)
base = Image.open(frames[0]).convert('L')
moved = 0
for p in frames[1:]:
    d = ImageChops.difference(base, Image.open(p).convert('L')).point(lambda v: 255 if v > 40 else 0)
    bb = d.getbbox()
    # more than a sliver changed (a whole band of the page shifted)
    if bb and (bb[2] - bb[0]) * (bb[3] - bb[1]) > 40000:
        moved += 1
print('frames', len(frames), 'moved', moved, file=sys.stderr)
sys.exit(1 if moved else 0)
PY
[ "$RC" = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit "$RC"
