#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# shellcheck disable=SC2015  # pass/fail one-liners: both only print
# Settings > Network > Ethernet: "Set as metered connection" (vpn2), as Windows' Settings has it
# for anyone signed in. The page shows the switch for a connected adapter in the setting
# sg-settingsctl ("network metered DEVICE", through sg-netctl) reads, and a click asks for the
# other one ("network metered DEVICE yes"). In a user and network namespace of its own (unshare
# -rn) with a dummy Ethernet adapter d0; a stand-in sg-settingsctl answers and records.
#
# Needs wine-sg, Xvfb, xdotool, ip, unprivileged namespaces; skips (77) without. SG_SETTINGS_EXE
# runs another build (mutant SG_MUTANT_NET_NO_METERED, src/control/set_network.c).
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
for need in Xvfb xdotool ip; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }
unshare -rn true 2>/dev/null || { echo "SKIP: no unprivileged network namespaces"; exit 77; }
T=$(mktemp -d /var/tmp/sg-metered-toggle.XXXXXX)
cleanup() { WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null; sg_kill_prefix "$T/pfx"; rm -rf "$T"; }
trap cleanup EXIT INT TERM
cat > "$T/ctl" <<EOS
#!/bin/sh
out=""; args=""
while [ \$# -gt 0 ]; do case "\$1" in --out) out="\$2"; shift 2 ;; *) args="\$args \$1"; shift ;; esac; done
echo "\${args# }" >> "$T/ctl.log"
case "\${args# }" in
"network metered d0") printf 'METERED-SET no\nMETERED guess-no\nOK\n' ;;
"network metered d0 yes") printf 'METERED-SET yes\nMETERED yes\nOK\n' ;;
*) printf 'ERROR unsupported stand-in\n' ;;
esac > "\$out.part"; mv "\$out.part" "\$out"
EOS
chmod +x "$T/ctl"
cat > "$T/ns.sh" <<EOS
#!/bin/sh
ip link set lo up
ip link add d0 type dummy && ip addr add 10.9.9.2/24 dev d0 && ip link set d0 up && ip route add default via 10.9.9.1 || exit 3
Xvfb :131 -screen 0 1280x900x24 -nolisten tcp >/dev/null 2>&1 & XP=\$!
sleep 1
export DISPLAY=:131 WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=,winemenubuilder.exe=d' WINEDEBUG=-all
export PATH="$WINE_DIR/bin:\$PATH" SG_SETTINGSCTL="$T/ctl"
wine wineboot --init >/dev/null 2>&1
SG_SETTINGS_DUMP=\$(wine winepath -w "$T/dump.txt" | tr -d '\r') wine "$EXE" ms-settings:network-ethernet >/dev/null 2>&1 &
i=0; while [ \$i -lt 80 ] && ! grep -q "Set as metered connection" "$T/dump.txt" 2>/dev/null; do sleep 0.5; i=\$((i + 1)); done
sleep 1
at=\$(tr -d '\r' < "$T/dump.txt" | sed -n 's/.* at=\([0-9]*\),\([0-9]*\): Set as metered connection.*/\1 \2/p' | head -1)
echo "AT \$at"
[ -n "\$at" ] && { xdotool mousemove \$at click 1; sleep 3; }
wineserver -k 2>/dev/null; kill \$XP 2>/dev/null
EOS
chmod +x "$T/ns.sh"
out=$(unshare -rn "$T/ns.sh" 2>&1)
RC=0
grep -q "Set as metered connection" "$T/dump.txt" 2>/dev/null && grep -qx "network metered d0" "$T/ctl.log" 2>/dev/null \
    && echo "PASS  the Ethernet page shows \"Set as metered connection\" for the connected adapter, in its setting" \
    || { echo "FAIL  no metered switch (log: $(tr '\n' '|' < "$T/ctl.log" 2>/dev/null); $out)"; RC=1; }
grep -qx "network metered d0 yes" "$T/ctl.log" 2>/dev/null && echo "PASS  ...and turning it on sets the network as metered" \
    || { echo "FAIL  the switch did not ask for it (log: $(tr '\n' '|' < "$T/ctl.log" 2>/dev/null))"; RC=1; }
[ "$RC" = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit "$RC"
