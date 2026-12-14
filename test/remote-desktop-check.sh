#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# shellcheck disable=SC2015  # pass/fail one-liners: both only print
# Settings > System > Remote Desktop (ledger i1428, David 2026-12-13: "Remote desktop should have a
# toggle. Potentially a registry setting to be toggled as well as a settings GUI."). The switch is
# the registry's, where Windows keeps it, and Settings and the registry agree both ways:
#   - ms-settings:remotedesktop opens the page; with no value it is off (Windows' default), and it
#     shows the PC name to connect to
#   - reg.exe's fDenyTSConnections 0 shows it on; 1 off
#   - clicking the switch off (as an administrator, through the elevated copy) writes 1 and asks
#     sg-admind (test mode) for "remote-desktop off", which runs sg-remote-desktop set off (a
#     stand-in here, recording); turning it on asks first ("Enable Remote Desktop?"), then writes 0
#     and asks for "remote-desktop on"
#   - Group Policy's fDenyTSConnections greys the switch and wins over the local value
# Read back from SG_SETTINGS_DUMP and the registry.
#   Mutants (make test-remote-desktop): RD_NO_REGISTRY, RD_IGNORE_POLICY each fail it.
# Needs wine-sg, Xvfb and xdotool; skips (77) without. SG_SETTINGS_EXE runs another build;
# SG_WINE_DIR another Wine.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
RC=0; XP=""; LOOP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
for c in Xvfb xdotool python3; do command -v "$c" >/dev/null || { echo "SKIP: $c missing"; exit 77; }; done
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }

T=$(mktemp -d /var/tmp/sg-remote-desktop.XXXXXX)
# shellcheck disable=SC2317
cleanup() {
    [ -n "$LOOP" ] && kill "$LOOP" 2>/dev/null
    WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null
    sg_kill_prefix "$T/pfx"
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -rf "$T" "$SG_GATE_HOME"
}
trap cleanup EXIT INT TERM
Xvfb -displayfd 3 -screen 0 1024x768x24 -nolisten tcp 3>"$T/display" >/dev/null 2>&1 & XP=$!
i=0; while [ ! -s "$T/display" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
[ -s "$T/display" ] || { echo "SKIP: no display of our own"; exit 77; }
export DISPLAY=":$(cat "$T/display")" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDEBUG=-all
export WINEDLLOVERRIDES="mscoree,mshtml=;$WINEDLLOVERRIDES"
export PATH="$WINE_DIR/bin:$PATH"
wine wineboot --init >/dev/null 2>&1

KEY='HKLM\System\CurrentControlSet\Control\Terminal Server'
POL='HKLM\Software\Policies\Microsoft\Windows NT\Terminal Services'
show() {   # show MARK: open the page, wait for its dump to show MARK, print the dump
    rm -f "$T/dump.txt"
    SG_SETTINGS_DUMP=$(wine winepath -w "$T/dump.txt" 2>/dev/null | tr -d '\r') wine "$EXE" ms-settings:remotedesktop >/dev/null 2>&1 &
    i=0; while [ $i -lt 60 ] && ! grep -q "$1" "$T/dump.txt" 2>/dev/null; do sleep 1; i=$((i + 1)); done
    sleep 1; tr -d '\r' < "$T/dump.txt" 2>/dev/null
}
switch() { printf '%s\n' "$1" | grep '^control SgSetCtl .*: Enable Remote Desktop$'; }
regval() { wine reg query "$1" /v fDenyTSConnections 2>/dev/null | tr -d '\r' | sed -n 's/.*REG_DWORD *0x\([0-9a-f]*\).*/\1/p'; }
close_all() { wineserver -k 2>/dev/null; sleep 1; }

# sg-admind in test mode, on a spool of the gate's (the elevated half inherits these), with a
# stand-in sg-remote-desktop that records what it was asked
S="$T/spool"; mkdir -p "$S/requests" "$S/replies"; chmod 700 "$S/requests"
cat > "$T/sg-remote-desktop" <<EOF
#!/bin/sh
echo "\$*" >> "$T/rd-calls"
echo OK
EOF
chmod 755 "$T/sg-remote-desktop"
export SG_ADMIN_TEST=1 SG_ADMIN_SPOOL="$S" SG_ADMIN_SYSTEM_UID="$(id -u)" SG_ADMIN_RD_TOOL="$T/sg-remote-desktop"
( while :; do for f in "$S"/requests/*.req; do [ -e "$f" ] && python3 "$HERE/admin/sg-admind" 2>>"$T/admind.log"; break; done; sleep 0.2; done ) &
LOOP=$!

# 1. no value: off, and the PC name to connect to
out=$(show "Enable Remote Desktop")
sw=$(switch "$out")
case "$sw" in *" state=0 "*) pass "no value: the switch is off (Windows' default)" ;; *) fail "no value: '$sw' $(printf '%s\n' "$out" | head -3)" ;; esac
name=$(wine hostname 2>/dev/null | tr -d '\r')
printf '%s\n' "$out" | grep -qi "Use this PC name to connect from your remote device: $name" && pass "it shows the PC name to connect to ($name)" \
    || fail "no PC name: $(printf '%s\n' "$out" | grep -i 'pc name')"
close_all

# 2. reg.exe sets 0: on
wine reg add "$KEY" /v fDenyTSConnections /t REG_DWORD /d 0 /f >/dev/null 2>&1
out=$(show "Enable Remote Desktop")
case "$(switch "$out")" in *" state=1 "*) pass "reg.exe's fDenyTSConnections 0: the switch is on" ;; *) fail "0: $(switch "$out")" ;; esac

# 3. clicking it off: the registry says 1, and sg-admind was asked to turn it off
: > "$T/rd-calls"
at=$(switch "$out" | sed 's/.* at=\([0-9]*\),\([0-9]*\).*/\1 \2/')
# shellcheck disable=SC2086  # x y
xdotool mousemove $at click 1
i=0; while [ $i -lt 40 ] && ! grep -q '^set off$' "$T/rd-calls"; do sleep 0.5; i=$((i + 1)); done
sleep 1
[ "$(regval "$KEY")" = 1 ] && pass "switched off in Settings: fDenyTSConnections is 1" || fail "switched off: the value is '$(regval "$KEY")'"
grep -q '^set off$' "$T/rd-calls" && pass "...and sg-admind turned it off (sg-remote-desktop set off)" || fail "sg-remote-desktop was asked: $(cat "$T/rd-calls") $(tail -2 "$T/admind.log" 2>/dev/null)"
close_all

# 4. clicking it on: asked first, then 0 and "set on"
out=$(show "Enable Remote Desktop")
case "$(switch "$out")" in *" state=0 "*) pass "reopened: the switch shows the registry's 1 (off)" ;; *) fail "reopened: $(switch "$out")" ;; esac
: > "$T/rd-calls"
at=$(switch "$out" | sed 's/.* at=\([0-9]*\),\([0-9]*\).*/\1 \2/')
# shellcheck disable=SC2086  # x y
xdotool mousemove $at click 1
sleep 2
xdotool key Return     # "Enable Remote Desktop?": OK
i=0; while [ $i -lt 40 ] && ! grep -q '^set on$' "$T/rd-calls"; do sleep 0.5; i=$((i + 1)); done
sleep 1
[ "$(regval "$KEY")" = 0 ] && grep -q '^set on$' "$T/rd-calls" && pass "switched on (after the question): fDenyTSConnections 0, sg-remote-desktop set on" \
    || fail "switched on: value '$(regval "$KEY")', calls: $(cat "$T/rd-calls")"
close_all

# 5. Group Policy: wins, and the switch is greyed
wine reg add "$POL" /v fDenyTSConnections /t REG_DWORD /d 1 /f >/dev/null 2>&1
out=$(show "Enable Remote Desktop")
case "$(switch "$out")" in *" state=0 "*" disabled: "*) pass "Group Policy's 1 over the local 0: off, and greyed" ;; *) fail "policy: $(switch "$out")" ;; esac
printf '%s\n' "$out" | grep -q 'managed by your organization' && pass "...saying it is managed by the organization" || fail "no 'managed' line"
close_all

[ "$RC" = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit "$RC"
