#!/bin/sh
# The package neither enables nor starts File Sharing (sg-fileshare.service): it Conflicts= with
# Debian's smbd.service, so an upgrade stopped the Samba server a machine already ran (i1749).
# What debian/rules makes debhelper write is read; nothing is installed and no service touched.
#   SG_MUTANT_FILESHARE_ENABLED=1: debhelper's default for every unit, as 0.1.0-382 -- must FAIL
#   SG_MUTANT_FILESHARE_KEPT=1: the postinst leaves the wrong enablement -- must FAIL
set -u
cd "$(dirname "$0")/.." || exit 1
command -v dh_installsystemd >/dev/null 2>&1 || { echo "SKIP  no debhelper"; exit 77; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
rc=0; pass() { echo "PASS  $*"; }; fail() { echo "FAIL  $*"; rc=1; }
mkdir -p "$T/p/debian/sg-shell/usr/lib/systemd/system"
cp debian/control debian/changelog debian/rules "$T/p/debian/"
cp admin/*.service admin/*.path admin/*.timer "$T/p/debian/sg-shell/usr/lib/systemd/system/" 2>/dev/null
rm -f "$T/p/debian/sg-shell/usr/lib/systemd/system/sg-geoclue-agent.service"
if [ "${SG_MUTANT_FILESHARE_ENABLED:-}" = 1 ]; then
    (cd "$T/p" && dh_installsystemd) > "$T/log" 2>&1
else
    (cd "$T/p" && make -f debian/rules override_dh_installsystemd) > "$T/log" 2>&1
fi || { cat "$T/log"; fail "dh_installsystemd"; exit 1; }
# what debhelper adds to the maintainer scripts (its autoscripts and the merged pieces)
find "$T/p/debian" -type f \( -name '*.debhelper' -o -path '*/.debhelper/generated/*' \) -exec cat {} + > "$T/auto"
grep -qE "deb-systemd-helper .*enable .*sg-admind.path" "$T/auto" && pass "the other units are still enabled by the package" \
    || fail "sg-admind.path is no longer enabled"
grep -qE "deb-systemd-helper (--quiet )?(was-enabled|enable) .*sg-fileshare" "$T/auto" && fail "the package enables sg-fileshare.service" \
    || pass "the package does not enable File Sharing"
grep -E 'deb-systemd-invoke|systemctl' "$T/auto" | grep -q sg-fileshare \
    && fail "the package starts or stops sg-fileshare.service" || pass "the package does not start or stop it"

# an upgrade from a package that enabled it: the postinst with a stub systemctl and a scratch root
R="$T/r"; W="$R/etc/systemd/system/multi-user.target.wants"
sed -n '/^# File Sharing with no folder shared/,/^fi$/p' debian/sg-shell.postinst | sed "s#/etc/#$R/etc/#g; s#/run/systemd/system#$R/run#g" > "$T/pi.sh"
[ "${SG_MUTANT_FILESHARE_KEPT:-}" = 1 ] && : > "$T/pi.sh"
mkdir -p "$T/bin"; printf '#!/bin/sh\necho "$*" >> "%s"\n' "$T/calls" > "$T/bin/systemctl"; chmod +x "$T/bin/systemctl"
run() { rm -rf "$R"; mkdir -p "$W" "$R/run" "$R/etc/samba"; ln -s x "$W/sg-fileshare.service"; : > "$T/calls"
    [ "$1" = shared ] && : > "$R/etc/samba/stained-glass-server.conf"
    PATH="$T/bin:$PATH" sh "$T/pi.sh" configure; }
run none
grep -q '^disable sg-fileshare.service' "$T/calls" && grep -q '^start smbd.service' "$T/calls" \
    && pass "no folder shared: the wrong enablement goes and the machine's own Samba is back" || fail "no folder shared: $(cat "$T/calls")"
run shared
[ -s "$T/calls" ] && fail "a folder is shared, yet: $(cat "$T/calls")" || pass "a folder is shared: File Sharing is left on"
exit $rc
