#!/bin/sh
# Gate for sg-admind, the Control Panel's privileged half. Runs it unprivileged
# (SG_ADMIN_TEST=1) against a spool of its own, with stand-ins for the system
# tools that record how they were called, and checks each operation does what
# it should -- and, above all, what it refuses.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
ADMIND="$HERE/admin/sg-admind"
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT INT TERM
RC=0
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
command -v python3 >/dev/null || { echo "SKIP: no python3"; exit 77; }

S="$T/spool"; B="$T/bin"; CALLS="$T/calls"
mkdir -p "$S/requests" "$S/replies" "$B" "$T/zoneinfo/America"
chmod 700 "$S/requests"
: > "$CALLS"; : > "$T/zoneinfo/America/Denver"
printf '127.0.0.1\tlocalhost\n127.0.1.1\told-name\n' > "$T/hosts"

# the accounts the stand-in getent knows
cat > "$T/passwd" <<'EOF'
root:x:0:0:root:/root:/bin/bash
sgsystem:x:990:990:SYSTEM:/var/lib/stained-glass:/usr/sbin/nologin
owner:x:1000:1000:Owner:/home/owner:/bin/bash
bob:x:1001:1001:Bob:/home/bob:/bin/bash
carol:x:1002:1002:Carol:/home/carol:/bin/bash
EOF
cat > "$T/group" <<'EOF'
sgwine:x:980:owner,bob,carol
sg-admins:x:981:owner
sudo:x:27:owner
EOF

# every stand-in records its name, arguments and stdin
for tool in hostnamectl useradd userdel chpasswd gpasswd timedatectl systemctl sg-domain-join apt-get runuser sg-location smbcontrol sg-remote-desktop; do
    cat > "$B/$tool" <<EOF
#!/bin/sh
in=\$(cat 2>/dev/null)
printf '%s %s | %s\n' "$tool" "\$*" "\$in" >> "$CALLS"
EOF
done
# timedatectl also answers "is the clock synchronised?" (yes while $T/ntp-on exists)
cat > "$B/timedatectl" <<EOF
#!/bin/sh
in=\$(cat 2>/dev/null)
printf '%s %s | %s\n' timedatectl "\$*" "\$in" >> "$CALLS"
[ "\$1" = show ] && { [ -f "$T/ntp-on" ] && echo yes || echo no; }
exit 0
EOF
cat > "$B/getent" <<EOF
#!/bin/sh
f="$T/\$1"; [ -f "\$f" ] || exit 2
grep "^\$2:" "\$f" || exit 2
EOF
cat > "$B/loginctl" <<'EOF'
#!/bin/sh
# carol is signed in
[ "$2" = carol ] && { echo active; exit 0; }
exit 1
EOF
# sg-remote-desktop (sg-session): OK, or refused while $T/rd-policy exists (Group Policy sets it)
cat > "$B/sg-remote-desktop" <<EOF
#!/bin/sh
printf '%s %s | \n' sg-remote-desktop "\$*" >> "$CALLS"
[ -f "$T/rd-policy" ] && { echo "ERROR managed Some settings are managed by your organization: Remote Desktop is set by Group Policy."; exit 4; }
echo enabled; echo OK
EOF
# dpkg-query -L: the package's files, one of them its registry defaults
cat > "$B/dpkg-query" <<'EOF'
#!/bin/sh
printf '/usr/share/doc/%s\n/usr/share/stained-glass/defaults.d/89-sg-office.reg\n/usr/share/stained-glass/defaults.d/README\n' "$2"
EOF
chmod +x "$B"/*

export SG_ADMIN_TEST=1 SG_ADMIN_SPOOL="$S" SG_ADMIN_PATH="$B" SG_ADMIN_ZONEINFO="$T/zoneinfo" \
    SG_ADMIN_HOSTS="$T/hosts" SG_ADMIN_SYSTEM_UID="$(id -u)" SG_ADMIN_TZ_AUTO="$T/tz-auto" SG_ADMIN_DEFENDER_CONF="$T/defender.conf" SG_ADMIN_DEFENDER_STATE="$T/def" SG_ADMIN_DEFENDER_RUNTIME="$T/defrun" SG_ADMIN_DEFENDER_EXCLUSIONS="$T/def-excl" SG_ADMIN_LOGIND_DROPIN="$T/logind.d/60-sg-power.conf" \
    SG_ADMIN_LOCATION_TOOL="$B/sg-location" SG_ADMIN_RD_TOOL="$B/sg-remote-desktop" SG_ADMIN_SHARES_CONF="$T/samba/stained-glass-shares.conf" SG_ADMIN_SMB_CONF="$T/samba/smb.conf"
# a fresh request id each time -- ask runs in $(...), so no shell variable
next_id() { n=$(($(cat "$T/n" 2>/dev/null || echo 0) + 1)); echo "$n" > "$T/n"; printf '%016x' "$n"; }
# ask VERB ARGS... -- file a request, run sg-admind, print the reply
ask() {
    id=$(next_id)
    printf '%s\n' "$@" > "$S/requests/.$id"
    mv "$S/requests/.$id" "$S/requests/$id.req"
    python3 "$ADMIND" 2>>"$T/log"
    cat "$S/replies/$id.rep" 2>/dev/null || echo "(no reply)"
}
first() { printf '%s\n' "$1" | head -1; }

r=$(ask ping); [ "$(printf "%s" "$r" | tr "\n" " ")" = "OK pong" ] && pass "ping answers" || fail "ping: $r"

# --- computer name ---
r=$(ask hostname new-pc)
[ "$(first "$r")" = OK ] && grep -q '^hostnamectl set-hostname new-pc ' "$CALLS" \
    && pass "renames the computer through hostnamectl" || fail "rename: $r"
grep -q "^127.0.1.1	new-pc$" "$T/hosts" && grep -q '^127.0.0.1	localhost$' "$T/hosts" \
    && pass "points 127.0.1.1 at the new name, leaving the rest of hosts" || fail "hosts: $(cat "$T/hosts")"
: > "$CALLS"
for bad in '-lead' 'has space' 'waytoolongcomputername' 'a;b' ''; do
    r=$(ask hostname "$bad")
    case "$(first "$r")" in "FAILED "*) ;; *) fail "accepted computer name '$bad'";; esac
done
[ ! -s "$CALLS" ] && pass "refuses bad computer names without touching the system" || fail "a bad name reached a tool: $(cat "$CALLS")"

# --- accounts ---
: > "$CALLS"
r=$(ask user-add dave 'Dave Example' administrator 'pa ss:w0rd')
[ "$(first "$r")" = OK ] && pass "creates an administrator" || fail "user-add: $r"
grep -q "^useradd -m -s /bin/bash -c Dave Example -G sgwine,sg-admins,sudo dave " "$CALLS" \
    && pass "... in sgwine, sg-admins and sudo, as sg-install makes the owner" || fail "useradd call: $(cat "$CALLS")"
grep -q '^chpasswd  | dave:pa ss:w0rd$' "$CALLS" && pass "... password set through chpasswd's stdin" || fail "chpasswd: $(cat "$CALLS")"
grep -q 'pa ss:w0rd' "$T/log" && fail "the password reached the log" || pass "the password is never logged"
: > "$CALLS"
r=$(ask user-add erin Erin standard secret)
grep -q -- "-G sgwine erin " "$CALLS" && pass "a standard account is only in sgwine" || fail "standard: $(cat "$CALLS")"
: > "$CALLS"
for bad in root sgsystem Bob '1abc' 'x;rm -rf' 'owner'; do
    r=$(ask user-add "$bad" X standard pw)
    case "$(first "$r")" in "FAILED "*) ;; *) fail "user-add accepted '$bad'";; esac
done
r=$(ask user-add frank 'Frank' superuser pw); case "$(first "$r")" in "FAILED "*) ;; *) fail "accepted type superuser";; esac
r=$(ask user-add frank 'a:b' standard pw); case "$(first "$r")" in "FAILED "*) ;; *) fail "accepted ':' in a full name";; esac
r=$(ask user-add frank 'Frank' standard ''); case "$(first "$r")" in "FAILED "*) ;; *) fail "accepted an empty password";; esac
[ ! -s "$CALLS" ] && pass "refuses reserved, existing and malformed accounts, types and passwords" || fail "reached a tool: $(cat "$CALLS")"

: > "$CALLS"
r=$(ask user-type owner standard)
case "$(first "$r")" in "FAILED "*"only administrator"*) pass "will not demote the only administrator";; *) fail "demoted the last admin: $r";; esac
r=$(ask user-remove owner delete)
case "$(first "$r")" in "FAILED "*"only administrator"*) pass "will not remove the only administrator";; *) fail "removed the last admin: $r";; esac
r=$(ask user-type bob administrator)
grep -q '^gpasswd -a bob sg-admins' "$CALLS" && grep -q '^gpasswd -a bob sudo' "$CALLS" \
    && pass "makes an account an administrator (sg-admins and sudo)" || fail "promote: $r $(cat "$CALLS")"
r=$(ask user-type root administrator)
case "$(first "$r")" in "FAILED "*) pass "will not touch a system account";; *) fail "changed root: $r";; esac
: > "$CALLS"
r=$(ask user-remove carol delete)
case "$(first "$r")" in "FAILED "*"signed in"*) pass "will not remove a signed-in account";; *) fail "removed carol: $r";; esac
r=$(ask user-remove bob keep)
grep -q '^userdel bob ' "$CALLS" && pass "removes an account, keeping its files when asked" || fail "remove keep: $(cat "$CALLS")"
r=$(ask user-remove bob delete)
grep -q '^userdel -r bob ' "$CALLS" && pass "... or deleting them" || fail "remove delete: $(cat "$CALLS")"
: > "$CALLS"
r=$(ask user-password bob 'n3w pass')
grep -q '^chpasswd  | bob:n3w pass$' "$CALLS" && pass "resets a password through chpasswd" || fail "password: $r"
# a person's own password: sg-password-change (a stand-in that records its
# NUL-separated stdin and answers as the real one; "wrong" is the wrong
# current password) -- not chpasswd, which cannot re-encrypt the keyring
cat > "$B/sg-password-change" <<EOF
#!/bin/sh
in=\$(tr '\\0' '|')
printf 'sg-password-change | %s\n' "\$in" >> "$CALLS"
case "\$in" in *"|wrong|"*) echo "FAIL current"; exit 1;; *"|short|"*) echo "FAIL You must choose a longer password."; exit 1;; esac
echo OK
EOF
chmod +x "$B/sg-password-change"
export SG_ADMIN_PWCHANGE="$B/sg-password-change"
: > "$CALLS"; : > "$T/log"
r=$(ask user-password-own bob 'old pw1' 'n3w pw2')
[ "$(first "$r")" = OK ] && grep -q '^sg-password-change | bob|old pw1|n3w pw2|$' "$CALLS" && ! grep -q '^chpasswd' "$CALLS" \
    && pass "changes a person's own password through sg-password-change (current and new), not chpasswd" || fail "own password: $r / $(cat "$CALLS")"
grep -q 'old pw1\|n3w pw2' "$T/log" && fail "a password of user-password-own reached the log" || pass "... neither password is logged"
r=$(ask user-password-own bob wrong 'n3w pw2')
[ "$(first "$r")" = "FAILED The current password is incorrect." ] && pass "a wrong current password is refused as such" || fail "wrong current: $r"
r=$(ask user-password-own bob 'old pw1' short)
case "$(first "$r")" in "FAILED "*"longer password"*) pass "PAM's reason for refusing a new password is shown";; *) fail "refused new: $r";; esac
: > "$CALLS"
r=$(ask user-password-own root 'old' 'new')
case "$(first "$r")" in "FAILED "*) [ ! -s "$CALLS" ] && pass "will not change a system account's password" || fail "root reached a tool";; *) fail "own password for root: $r";; esac
r=$(ask user-password-own bob '' 'new')
case "$(first "$r")" in "FAILED "*) pass "an empty current password is refused";; *) fail "empty current: $r";; esac
# an sg-session without the helper: the reset, as before
r=$(SG_ADMIN_PWCHANGE="$T/none" ask user-password-own bob 'old pw1' 'n3w pw2')
grep -q '^chpasswd  | bob:n3w pw2$' "$CALLS" && pass "without sg-password-change it falls back to the reset" || fail "fallback: $r / $(cat "$CALLS")"
# MUTANT NOKEYRING: user-password-own as a plain reset (chpasswd) -- the
# keyring would stay on the old password
sed 's/^    "user-password-own": (op_user_password_own, 3),$/    "user-password-own": (lambda a: op_user_password([a[0], a[2]]), 3),/' "$ADMIND" > "$T/mut-nokeyring"
grep -q 'op_user_password_own, 3' "$T/mut-nokeyring" && fail "the NOKEYRING mutant did not apply"
: > "$CALLS"
id=$(next_id); printf 'user-password-own\nbob\nold pw1\nn3w pw2\n' > "$S/requests/.m"; mv "$S/requests/.m" "$S/requests/$id.req"
python3 "$T/mut-nokeyring" 2>>"$T/log"
grep -q '^sg-password-change | bob|old pw1|n3w pw2|$' "$CALLS" && ! grep -q '^chpasswd' "$CALLS" \
    && fail "NOKEYRING not detected" || pass "MUTANT NOKEYRING (a reset instead) is caught"

# --- time ---
: > "$CALLS"
r=$(ask timezone America/Denver)
grep -q '^timedatectl set-timezone America/Denver ' "$CALLS" && pass "sets the time zone" || fail "timezone: $r"
[ "$(cat "$T/tz-auto" 2>/dev/null)" = off ] && pass "...and a zone chosen by hand turns 'automatically' off" || fail "tz-auto after a zone: $(cat "$T/tz-auto" 2>/dev/null)"
r=$(ask timezone-auto on)
[ "$(first "$r")" = OK ] && [ "$(cat "$T/tz-auto")" = on ] && pass "turns 'Set time zone automatically' on" || fail "timezone-auto on: $r"
# the device's location switch (Settings > Privacy > Location): sg-location turns GeoClue on or off
: > "$CALLS"
r=$(ask location off)
[ "$(first "$r")" = OK ] && grep -q '^sg-location off ' "$CALLS" && pass "turns location off for the device (sg-location off)" || fail "location off: $r $(cat "$CALLS")"
: > "$CALLS"
r=$(ask location on)
[ "$(first "$r")" = OK ] && grep -q '^sg-location on ' "$CALLS" && pass "...and on" || fail "location on: $r"
: > "$CALLS"
r=$(ask location maybe)
case "$(first "$r")" in "FAILED "*) ! grep -q sg-location "$CALLS" && pass "...only on or off" || fail "location maybe ran sg-location" ;; *) fail "accepted location maybe" ;; esac
# Remote Desktop (Settings > System > Remote Desktop, i1428): sg-remote-desktop set on|off applies it at once
: > "$CALLS"
r=$(ask remote-desktop on)
[ "$(first "$r")" = OK ] && grep -q '^sg-remote-desktop set on ' "$CALLS" && pass "turns Remote Desktop on (sg-remote-desktop set on)" || fail "remote-desktop on: $r $(cat "$CALLS")"
: > "$CALLS"
r=$(ask remote-desktop off)
[ "$(first "$r")" = OK ] && grep -q '^sg-remote-desktop set off ' "$CALLS" && pass "...and off" || fail "remote-desktop off: $r"
: > "$CALLS"
r=$(ask remote-desktop maybe)
case "$(first "$r")" in "FAILED "*) ! grep -q sg-remote-desktop "$CALLS" && pass "...only on or off" || fail "remote-desktop maybe ran sg-remote-desktop" ;; *) fail "accepted remote-desktop maybe" ;; esac
touch "$T/rd-policy"
r=$(ask remote-desktop on)
case "$(first "$r")" in "FAILED Some settings are managed by your organization"*) pass "...refused, saying why, while Group Policy sets it" ;; *) fail "remote-desktop under a policy: $r" ;; esac
rm -f "$T/rd-policy"
# what the power button and the lid do (Power & sleep): logind's, a drop-in of our own
r=$(ask power-buttons ignore suspend hibernate)
[ "$(first "$r")" = OK ] && grep -qx 'HandleLidSwitch=ignore' "$T/logind.d/60-sg-power.conf" \
    && grep -qx 'HandleLidSwitchExternalPower=suspend' "$T/logind.d/60-sg-power.conf" && grep -qx 'HandlePowerKey=hibernate' "$T/logind.d/60-sg-power.conf" \
    && grep -qx '\[Login\]' "$T/logind.d/60-sg-power.conf" && pass "sets what the lid (on battery, plugged in) and the power button do" || fail "power-buttons: $r $(cat "$T/logind.d/60-sg-power.conf" 2>&1)"
r=$(ask power-buttons ignore suspend 'poweroff
HandleSuspendKey=ignore')
case "$(first "$r")" in "FAILED "*) pass "...only the actions logind knows (no lines slipped in)" ;; *) fail "accepted a made-up action: $r" ;; esac
r=$(ask defender off)
[ "$(first "$r")" = OK ] && grep -qx "enabled=0" "$T/defender.conf" && pass "turns SG Defender off" || fail "defender off: $r"
r=$(ask defender on)
[ "$(first "$r")" = OK ] && grep -qx "enabled=1" "$T/defender.conf" && pass "...and on" || fail "defender on: $r"
r=$(ask defender sometimes)
case "$(first "$r")" in "FAILED "*) pass "...only on or off" ;; *) fail "accepted defender sometimes" ;; esac
# real-time protection: off for a while (it comes back by itself), as on Windows
r=$(ask defender-realtime off)
until=$(cat "$T/defrun/realtime-off" 2>/dev/null); left=$(( ${until:-0} - $(date +%s) ))
[ "$(first "$r")" = OK ] && [ "$left" -gt 14000 ] && [ "$left" -le 14400 ] \
    && pass "real-time protection off, for four hours at most" || fail "defender-realtime off: $r ($left s)"
r=$(ask defender-realtime on)
[ "$(first "$r")" = OK ] && [ ! -e "$T/defrun/realtime-off" ] && pass "...and back on" || fail "defender-realtime on: $r"
# MUTANT REALTIME_FOREVER: off with no end (Windows turns it back on by itself)
sed 's/^REALTIME_OFF_FOR = 4 \* 3600$/REALTIME_OFF_FOR = 10 ** 9/' "$ADMIND" > "$T/mut-rtforever"
grep -q '^REALTIME_OFF_FOR = 4 \* 3600$' "$T/mut-rtforever" && fail "the REALTIME_FOREVER mutant did not apply"
id=$(next_id); printf 'defender-realtime\noff\n' > "$S/requests/.m"; mv "$S/requests/.m" "$S/requests/$id.req"
python3 "$T/mut-rtforever" 2>>"$T/log"
left=$(( $(cat "$T/defrun/realtime-off") - $(date +%s) ))
[ "$left" -gt 14400 ] && pass "MUTANT REALTIME_FOREVER is caught" || fail "REALTIME_FOREVER not detected ($left s)"
rm -f "$T/defrun/realtime-off"
r=$(ask defender-realtime never)
case "$(first "$r")" in "FAILED "*) pass "...only on or off" ;; *) fail "accepted defender-realtime never" ;; esac
# exclusions: absolute paths, added once, removed
r=$(ask defender-exclusion add /home/bob/Tools)
r=$(ask defender-exclusion add /home/bob/Tools)
[ "$(first "$r")" = OK ] && [ "$(grep -cx /home/bob/Tools "$T/def-excl")" = 1 ] && pass "an exclusion is added (once)" || fail "exclusion add: $r"
for bad in relative/path '/a/../etc' '/x
/etc' /; do
    r=$(ask defender-exclusion add "$bad")
    case "$(first "$r")" in "FAILED "*) : ;; *) fail "exclusion accepted '$bad'"; break ;; esac
done
grep -qx /etc "$T/def-excl" || grep -q '\.\.' "$T/def-excl" || pass "...not a relative path, a .., two lines or the root"
r=$(ask defender-exclusion remove /home/bob/Tools)
[ "$(first "$r")" = OK ] && ! grep -qx /home/bob/Tools "$T/def-excl" && pass "...and removed" || fail "exclusion remove: $r"
# --- Stained Glass Firewall: sg-admind runs sg-firewall's changes for an
# elevated program (the prompt's Allow access, Settings, netsh, hnetcfg)
cat > "$B/sg-firewall" <<EOF
#!/bin/sh
printf 'sg-firewall %s |\n' "\$*" >> "$CALLS"
case "\$*" in
*relative*) echo "ERROR invalid A program is its full path."; exit 2 ;;
rule-add*) echo 0a1b2c3d; echo OK ;;
*) echo OK ;;
esac
EOF
chmod +x "$B/sg-firewall"
fw_case() {   # expected first reply line (prefix), description, then the request
    want=$1; what=$2; shift 2
    : > "$CALLS"
    r=$(ask firewall "$@")
    case "$(first "$r")" in "$want"*) pass "$what" ;; *) fail "$what: $r" ;; esac
}
fw_case OK "firewall: an app allowed (the prompt's Allow access)" rule-add allow private,public any '*' 'C:\Program Files\Sonos\Sonos.exe' Sonos prompt
grep -qF 'sg-firewall rule-add allow private,public any * C:\Program Files\Sonos\Sonos.exe Sonos prompt |' "$CALLS" \
    && printf '%s\n' "$r" | grep -qx 0a1b2c3d && pass "...each field one argument, the new rule's id answered" \
    || fail "firewall rule-add call: $(cat "$CALLS") / $r"
fw_case OK "firewall: a profile off" profile public off
fw_case OK "firewall: Restore defaults" reset
fw_case OK "firewall: a rule a program stored" registry-push '{1234}' 'v2.30|Action=Allow|Dir=In|LPort=3400|'
fw_case "FAILED A program is its full path" "firewall: sg-firewall's refusal is passed on" rule-add allow private any '*' relative.exe x
fw_case "FAILED That is not" "firewall: only the changes an administrator makes (not migrate)" migrate
[ ! -s "$CALLS" ] && pass "...and sg-firewall is not run for it" || fail "ran sg-firewall migrate"
fw_case "FAILED Malformed" "firewall: the wrong number of fields" profile public
sed 's/    if sub not in FIREWALL_COMMANDS:/    if False:/; s/    lo, hi = FIREWALL_COMMANDS\[sub\]/    lo, hi = 0, 9/' "$ADMIND" > "$T/admind-mut"
: > "$CALLS"; id=$(next_id); printf 'firewall\nmigrate\n' > "$S/requests/.$id"; mv "$S/requests/.$id" "$S/requests/$id.req"
python3 "$T/admind-mut" 2>>"$T/log"
grep -q 'sg-firewall migrate' "$CALLS" && pass "MUTANT FW_ANY_COMMAND (any subcommand passed on) is caught" || fail "FW_ANY_COMMAND mutant not detected"

# --- restore points: sg-admind runs sg-snapshot's administrator commands
cat > "$B/sg-snapshot" <<EOF
#!/bin/sh
printf 'sg-snapshot %s |\n' "\$*" >> "$CALLS"
case "\$1" in
rollback) echo "PENDING \$2"; echo OK ;;
convert-schedule) echo "ERROR Connect your PC to power first."; exit 1 ;;
*) echo OK ;;
esac
EOF
chmod +x "$B/sg-snapshot"
rp_case() {   # expected first reply line (prefix), description, then the request
    want=$1; what=$2; shift 2
    : > "$CALLS"
    r=$(ask restore-point "$@")
    case "$(first "$r")" in "$want"*) pass "$what" ;; *) fail "$what: $r" ;; esac
}
rp_case OK "restore points: going back to one" rollback 20261008-185501
grep -qF 'sg-snapshot rollback 20261008-185501 |' "$CALLS" && printf '%s\n' "$r" | grep -qx 'PENDING 20261008-185501' \
    && pass "...sg-snapshot rollback ID, its answer passed back" || fail "rollback call: $(cat "$CALLS") / $r"
rp_case OK "restore points: one made by hand" create
grep -qF 'sg-snapshot create --label Restore point made in Settings --kind manual |' "$CALLS" && pass "...labelled as Settings' own" || fail "create: $(cat "$CALLS")"
rp_case OK "restore points: undo the last update (ext4)" undo-update
rp_case "FAILED Connect your PC to power first." "restore points: sg-snapshot's refusal of a conversion is passed on" convert-schedule
rp_case "FAILED Malformed" "restore points: an id that is not one" rollback '../../etc'
[ ! -s "$CALLS" ] && pass "...and sg-snapshot is not run for it" || fail "ran sg-snapshot with a bad id: $(cat "$CALLS")"
rp_case "FAILED That is not" "restore points: not the boot service's commands (boot, apt-hook)" boot
[ ! -s "$CALLS" ] && pass "...and sg-snapshot is not run for them" || fail "ran sg-snapshot boot"
sed 's/    if sub not in RESTORE_COMMANDS:/    if False:/; s/    n, timeout = RESTORE_COMMANDS\[sub\]/    n, timeout = len(rest), 60/' "$ADMIND" > "$T/admind-mut"
: > "$CALLS"; id=$(next_id); printf 'restore-point\nboot\n' > "$S/requests/.$id"; mv "$S/requests/.$id" "$S/requests/$id.req"
python3 "$T/admind-mut" 2>>"$T/log"
grep -q 'sg-snapshot boot' "$CALLS" && pass "MUTANT RP_ANY_COMMAND (any subcommand passed on) is caught" || fail "RP_ANY_COMMAND mutant not detected"

# quarantine: what sg-defender left, restored as its owner or deleted
Q="$T/def/quarantine"; mkdir -p "$Q" "$T/def/notices/$(id -u)" "$T/dl"
quar() {   # ID NAME CONTENT
    printf '%s' "$3" > "$Q/$1.bin"
    printf '{"id": "%s", "path": "%s/dl/%s", "uid": %s, "signature": "Test", "sha256": "%s", "mode": 493}' \
        "$1" "$T" "$2" "$(id -u)" "$(printf '%s' "$3" | sha256sum | cut -d' ' -f1)" > "$Q/$1.json"
    echo '{}' > "$T/def/notices/$(id -u)/$1.json"
}
quar 20261003-160447-aaaaaa setup.exe "infected-ish"
r=$(ask defender-restore 20261003-160447-aaaaaa)
[ "$(first "$r")" = OK ] && [ "$(cat "$T/dl/setup.exe" 2>/dev/null)" = infected-ish ] && [ -x "$T/dl/setup.exe" ] \
    && [ ! -e "$Q/20261003-160447-aaaaaa.bin" ] && [ ! -e "$T/def/notices/$(id -u)/20261003-160447-aaaaaa.json" ] \
    && pass "Restore puts a quarantined file back where it was, runnable as it was, and clears it" || fail "restore: $r"
grep -q "^$(printf infected-ish | sha256sum | cut -d' ' -f1) setup.exe" "$T/def/allowed" 2>/dev/null \
    && pass "...and sg-defender is told to let that file be" || fail "not on the allowed list"
quar 20261003-160447-bbbbbb setup.exe "second"
r=$(ask defender-restore 20261003-160447-bbbbbb)
[ "$(cat "$T/dl/setup (restored).exe" 2>/dev/null)" = second ] && [ "$(cat "$T/dl/setup.exe")" = infected-ish ] \
    && pass "...beside a file of the same name, not over it" || fail "restore beside: $r"
quar 20261003-160447-cccccc planted.exe "third"; echo keep > "$T/victim"; ln -s "$T/victim" "$T/dl/planted.exe"
r=$(ask defender-restore 20261003-160447-cccccc)
[ "$(cat "$T/victim")" = keep ] && pass "...never through a link planted where it was" || fail "followed a planted link"
quar 20261003-160447-dddddd gone.exe "fourth"
r=$(ask defender-delete 20261003-160447-dddddd)
[ "$(first "$r")" = OK ] && [ ! -e "$Q/20261003-160447-dddddd.bin" ] && [ ! -e "$T/dl/gone.exe" ] \
    && pass "Delete removes a quarantined file for good" || fail "delete: $r"
r=$(ask defender-restore ../../etc/passwd)
case "$(first "$r")" in "FAILED "*) pass "...only quarantine ids" ;; *) fail "accepted a path as a quarantine id" ;; esac
r=$(ask timezone-auto maybe)
case "$(first "$r")" in "FAILED "*) pass "...only on or off" ;; *) fail "accepted timezone-auto maybe" ;; esac
: > "$CALLS"
for bad in '../../etc/passwd' 'America/Nowhere' 'America' '/etc/passwd' 'a b'; do
    r=$(ask timezone "$bad")
    case "$(first "$r")" in "FAILED "*) ;; *) fail "accepted zone '$bad'";; esac
done
[ ! -s "$CALLS" ] && pass "refuses zones that are not in zoneinfo" || fail "bad zone reached timedatectl"
r=$(ask ntp on); grep -q '^timedatectl set-ntp true' "$CALLS" && pass "turns time synchronisation on" || fail "ntp: $r"
: > "$CALLS"
r=$(ask time '2026-09-25 14:30:00')
grep -q '^timedatectl set-time 2026-09-25 14:30:00 ' "$CALLS" && pass "sets the clock by hand" || fail "time: $r"
: > "$CALLS"
for bad in '2026-02-30 10:00:00' '2026-09-25 25:00:00' 'now' '2026-09-25T14:30:00' '1999-01-01 00:00:00' '2026-09-25 14:30:00 --adjust'; do
    r=$(ask time "$bad")
    case "$(first "$r")" in "FAILED "*) ;; *) fail "accepted time '$bad'";; esac
done
grep -q 'set-time' "$CALLS" && fail "a bad time reached timedatectl" || pass "refuses times that are not a date and time"
touch "$T/ntp-on"; : > "$CALLS"
r=$(ask time '2026-09-25 14:30:00')
case "$(first "$r")" in "FAILED "*) if grep -q 'set-time' "$CALLS"; then fail "set the clock while synchronised"; else pass "refuses a hand-set clock while synchronised"; fi;; *) fail "time with ntp on: $r";; esac
rm -f "$T/ntp-on"

# --- domain, updates ---
: > "$CALLS"
r=$(ask join-domain sgtest.lan administrator 10.0.2.15 'Dom@inPw')
grep -q '^sg-domain-join --domain sgtest.lan --user administrator --password-stdin --dc 10.0.2.15 | Dom@inPw$' "$CALLS" \
    && pass "joins a domain, the password on stdin" || fail "join: $r $(cat "$CALLS")"
r=$(ask join-domain 'not a domain' administrator '' pw); case "$(first "$r")" in "FAILED "*) pass "refuses a malformed domain";; *) fail "join accepted a bad realm";; esac
r=$(ask update-check); grep -q '^systemctl start --no-block sg-update-prepare.service' "$CALLS" && pass "starts the update check" || fail "update: $r"

# --- where updates come from ---
A="$T/sources.list.d"; mkdir -p "$A"; export SG_APT_SOURCES="$A"
printf 'Types: deb\nURIs: https://deb.debian.org/debian\nSuites: trixie\nComponents: main\n' > "$A/debian.sources"
r=$(ask source-add extras https://repo.example.org/debian "stable" "main contrib")
f="$A/sg-user-extras.sources"
{ [ "$(first "$r")" = OK ] && grep -qx 'URIs: https://repo.example.org/debian' "$f" && grep -qx 'Components: main contrib' "$f" \
    && grep -qx 'Enabled: yes' "$f"; } && pass "adds a source (deb822, sg-user-NAME.sources)" || fail "source-add: $r $(cat "$f" 2>/dev/null)"
r=$(ask source-add extras https://other.example.org/ stable main); case "$(first "$r")" in "FAILED "*) pass "not twice under one name";; *) fail "source-add twice: $r";; esac
r=$(ask source-add ../evil https://a.example/ stable main); case "$(first "$r")" in "FAILED "*) pass "refuses a name that is a path";; *) fail "bad name: $r";; esac
r=$(ask source-add x 'file:///etc/shadow' stable main); case "$(first "$r")" in "FAILED "*) pass "refuses an address that is not the web";; *) fail "bad uri: $r";; esac
r=$(ask source-add y 'https://a.example/ x' stable main); case "$(first "$r")" in "FAILED "*) pass "refuses an address with a space (a second field)";; *) fail "uri with space: $r";; esac
r=$(ask source-add z https://a.example/ 'stable
Signed-By: /x' main); case "$(first "$r")" in "FAILED "*) pass "refuses a field smuggled into a list";; *) fail "smuggled field: $r";; esac
r=$(ask source-enable debian.sources no)
{ [ "$(first "$r")" = OK ] && grep -qx 'Enabled: no' "$A/debian.sources" && grep -qx 'Suites: trixie' "$A/debian.sources"; } \
    && pass "turns a source off, the rest of it kept" || fail "source-enable: $r $(cat "$A/debian.sources")"
r=$(ask source-enable debian.sources yes); grep -qx 'Enabled: yes' "$A/debian.sources" && ! grep -qx 'Enabled: no' "$A/debian.sources" \
    && pass "and on again" || fail "source-enable yes: $(cat "$A/debian.sources")"
r=$(ask source-enable ../../etc/passwd no); case "$(first "$r")" in "FAILED "*) pass "only files in the sources folder";; *) fail "enable path: $r";; esac
r=$(ask source-remove extras); { [ "$(first "$r")" = OK ] && [ ! -e "$f" ]; } && pass "removes a source added here" || fail "source-remove: $r"
r=$(ask source-remove debian); case "$(first "$r")" in "FAILED "*) pass "and only those";; *) fail "removed a system source: $r";; esac
[ -f "$A/debian.sources" ] || fail "debian.sources is gone"

# --- SG Store: system packages (apt-install, deb-install) ---
# a stand-in apt-get that reports progress on APT::Status-Fd, looks at the
# progress file sg-admind publishes meanwhile, and "installs" (the section's
# own; the others' stand-ins come back after it)
cp "$B/apt-get" "$T/apt-get.others"; cp "$B/dpkg-query" "$T/dpkg-query.others"
cat > "$B/apt-get" <<EOF
#!/bin/sh
fd=; last=
for a in "\$@"; do case \$a in APT::Status-Fd=*) fd=\${a#APT::Status-Fd=} ;; esac; last=\$a; done
# what an install would download (\$T/dlsize bytes, when set) and its simulation: not installs
case " \$* " in
  *" --print-uris "*) [ -f "$T/dlsize" ] && printf "'http://deb.example/%s.deb' %s_9.9_amd64.deb %s SHA256:0\n" "\$last" "\$last" "\$(cat "$T/dlsize")"; exit 0 ;;
  *" -s "*) exit 0 ;;
esac
printf 'apt-get %s\n' "\$*" >> "$CALLS"
printf '%s\n' "\${SG_SNAP_SOURCE:-none}" >> "$T/apt-source"
case " \$* " in *" update "*) exit 0 ;; esac
[ -n "\$fd" ] && eval "printf 'pmstatus:x:50:Unpacking the thing\n' >&\$fd"
sleep 0.6
cat "$S"/replies/*.progress >> "$T/progress-seen" 2>/dev/null
if [ -f "\$last" ]; then printf '%s %s\n' "\$(dpkg-deb -f "\$last" Package)" "\$(dpkg-deb -f "\$last" Version)" >> "$T/installed"
else printf '%s 9.9\n' "\$last" >> "$T/installed"; fi
EOF
cat > "$B/dpkg-query" <<EOF
#!/bin/sh
# -L: the package's files, one of them its registry defaults
[ "\$1" = -L ] && { printf '/usr/share/doc/%s\n/usr/share/stained-glass/defaults.d/89-sg-office.reg\n/usr/share/stained-glass/defaults.d/README\n' "\$2"; exit 0; }
eval "pkg=\\\${\$#}"
v=\$(sed -n "s/^\$pkg //p" "$T/installed" 2>/dev/null | tail -1)
[ -n "\$v" ] || exit 1
printf 'installed %s' "\$v"
EOF
printf '#!/bin/sh\nprintf "apt-mark %%s\\n" "$*" >> "%s"\n' "$CALLS" > "$B/apt-mark"
chmod +x "$B/apt-get" "$B/dpkg-query" "$B/apt-mark"
DEBS="$T/debs"; mkdir -p "$DEBS" "$T/work"; chmod 700 "$DEBS"
export SG_ADMIN_DEBS="$DEBS" SG_ADMIN_WORK="$T/work"
: > "$CALLS"; : > "$T/installed"
r=$(ask apt-install gimp)
{ [ "$(first "$r")" = OK ] && grep -q '^apt-get .* install gimp$' "$CALLS" && printf '%s' "$r" | grep -q 'gimp 9.9'; } \
    && pass "apt-install runs apt-get install and answers the installed version" || fail "apt-install: $r / $(cat "$CALLS")"
source_case() { # ADMIND -- what apt-get was told about who asked
    : > "$T/apt-source"
    id=$(next_id); printf 'apt-install\ngimp\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"
    sort -u "$T/apt-source" | tr '\n' ' '
}
[ "$(source_case "$ADMIND")" = "store " ] && pass "apt runs for the SG Store as SG_SNAP_SOURCE=store (its restore points are kept apart from the updates')" \
    || fail "apt's SG_SNAP_SOURCE: $(sort -u "$T/apt-source" | tr '\n' ' ')"
sed 's/, SG_SNAP_SOURCE="store"))/))/' "$ADMIND" > "$T/mut-nosource"
grep -q 'SG_SNAP_SOURCE="store"' "$T/mut-nosource" && fail "the NOSOURCE mutant did not apply"
[ "$(source_case "$T/mut-nosource")" != "store " ] && pass "MUTANT NOSOURCE (apt not told it is the Store) is caught" || fail "NOSOURCE not detected"
grep -q '^PROGRESS [0-9]' "$T/progress-seen" 2>/dev/null && grep -q 'Unpacking the thing' "$T/progress-seen" \
    && pass "and publishes apt's progress while it runs" || fail "progress: $(cat "$T/progress-seen" 2>/dev/null)"
[ -z "$(ls "$S"/replies/*.progress 2>/dev/null)" ] && pass "the progress file goes with the answer" || fail "progress left behind"
grep -q '^apt-get .*APT::Keep-Downloaded-Packages=false.* install gimp$' "$CALLS" \
    && pass "and does not keep the packages it downloaded (they filled qa5's disk)" || fail "downloads kept: $(cat "$CALLS")"
sed '/"APT::Keep-Downloaded-Packages=false",$/d' "$ADMIND" > "$T/mut-keepdebs"
grep -q 'Keep-Downloaded-Packages=false' "$T/mut-keepdebs" && fail "the KEEPDEBS mutant did not apply"
: > "$CALLS"
id=$(next_id); printf 'apt-install\ngimp\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
python3 "$T/mut-keepdebs" 2>>"$T/log"
grep 'install gimp$' "$CALLS" | grep -q 'Keep-Downloaded-Packages=false' && fail "KEEPDEBS not detected" \
    || pass "MUTANT KEEPDEBS (downloads kept) is caught"
# an installation cut short before: apt refuses ("dpkg was interrupted")
# until dpkg --configure -a has run; sg-admind runs it and asks apt again
cp "$B/apt-get" "$T/apt-get.plain"
{ printf '#!/bin/sh\n'
  printf '[ -f "%s" ] && case " $* " in *" install "*) echo "E: dpkg was interrupted, you must manually run '"'"'dpkg --configure -a'"'"' to correct the problem."; exit 100 ;; esac\n' "$T/interrupted"
  printf 'case " $* " in *" -f install "*) printf "apt-get -f install\\n" >> "%s"; rm -f "%s"; exit 0 ;; esac\n' "$CALLS" "$T/broken"
  printf '[ -f "%s" ] && case " $* " in *" install "*) echo "E: Unmet dependencies. Try '"'"'apt --fix-broken install'"'"' with no packages (or specify a solution)."; exit 100 ;; esac\n' "$T/broken"
  printf 'exec "%s" "$@"\n' "$T/apt-get.plain"; } > "$B/apt-get"
printf '#!/bin/sh\nprintf "dpkg %%s\\n" "$*" >> "%s"\n[ "$*" = "--force-confdef --force-confold --configure -a" ] && rm -f "%s"\n[ -f "%s" ] && exit 1\nexit 0\n' "$CALLS" "$T/interrupted" "$T/broken" > "$B/dpkg"
chmod +x "$B/apt-get" "$B/dpkg"
interrupted_case() { # ADMIND -- the reply's first line
    : > "$CALLS"; : > "$T/installed"; : > "$T/interrupted"
    id=$(next_id); printf 'apt-install\ngimp\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; first "$(cat "$S/replies/$id.rep" 2>/dev/null)"
}
r=$(interrupted_case "$ADMIND")
{ [ "$r" = OK ] && grep -q '^dpkg --force-confdef --force-confold --configure -a$' "$CALLS" && [ ! -e "$T/interrupted" ]; } \
    && pass "after an installation cut short, it finishes it (dpkg --configure -a) and installs" || fail "interrupted dpkg: $r / $(tr '\n' '|' < "$CALLS")"
sed 's/    if rc != 0 and ("dpkg was interrupted" in out or /    if False and ("dpkg was interrupted" in out or /' "$ADMIND" > "$T/mut-nofinish"
grep -q 'if rc != 0 and ("dpkg was interrupted"' "$T/mut-nofinish" && fail "the NOFINISH mutant did not apply"
r=$(interrupted_case "$T/mut-nofinish")
[ "$r" != OK ] && pass "MUTANT NOFINISH (every install refused after one cut short) is caught" || fail "NOFINISH not detected"
# a package cut off mid-unpack: dpkg --configure -a leaves what needs it
# unconfigured, until apt-get -f install fetches it again
broken_case() { : > "$T/broken"; interrupted_case "$1"; }
r=$(broken_case "$ADMIND")
{ [ "$r" = OK ] && grep -q '^apt-get -f install$' "$CALLS" && [ ! -e "$T/broken" ]; } \
    && pass "and when a package was cut off mid-unpack, apt-get -f install fetches it again, then installs" || fail "broken after interrupt: $r / $(tr '\n' '|' < "$CALLS")"
sed '/frc, fout = apt_get_once(\["-f", "install"\]/s/\["-f", "install"\]/["check"]/' "$ADMIND" > "$T/mut-nofixbroken"
grep -q '"-f", "install"' "$T/mut-nofixbroken" && fail "the NOFIXBROKEN mutant did not apply"
r=$(broken_case "$T/mut-nofixbroken")
[ "$r" != OK ] && pass "MUTANT NOFIXBROKEN (left with unmet dependencies) is caught" || fail "NOFIXBROKEN not detected"
# after a first try, dpkg's mark is gone but the packages are not finished:
# apt says only "Unmet dependencies ... apt --fix-broken install"
r=$(: > "$T/broken"; : > "$CALLS"; : > "$T/installed"
    id=$(next_id); printf 'apt-install\ngimp\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$ADMIND" 2>>"$T/log"; first "$(cat "$S/replies/$id.rep" 2>/dev/null)")
{ [ "$r" = OK ] && grep -q '^apt-get -f install$' "$CALLS"; } \
    && pass "...also when apt only says to fix what is broken (dpkg's mark already gone)" || fail "unmet dependencies left: $r / $(tr '\n' '|' < "$CALLS")"
cp "$T/apt-get.plain" "$B/apt-get"; rm -f "$B/dpkg" "$T/interrupted" "$T/broken"
: > "$CALLS"
for bad in 'gimp; reboot' '-oAPT::X=1' '../gimp' 'Gimp' ''; do
    r=$(ask apt-install "$bad"); case "$(first "$r")" in "FAILED "*) ;; *) fail "apt-install '$bad': $r" ;; esac
done
[ ! -s "$CALLS" ] && pass "refuses what is not a package name, apt never runs" || fail "a bad name reached apt: $(cat "$CALLS")"
grep -q '^runuser ' "$CALLS" && fail "a package not ours was registered in the Windows side" || true
# one of our own (SG Office): installed, then registered as SYSTEM at once
reg_cases() { # ADMIND -- one word per case
    : > "$CALLS"; : > "$T/installed"
    id=$(next_id); printf 'apt-install\nsg-office\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    reg_call=$(grep '^runuser ' "$CALLS")
    { [ "$(first "$r")" = OK ] && grep -q '^apt-get .* install sg-office$' "$CALLS" \
      && printf '%s' "$reg_call" | grep -q '^runuser -u sgsystem -- env HOME=/var/lib/stained-glass XDG_RUNTIME_DIR=/run/stained-glass sh -c .*wine reg import.* sg-register /usr/share/stained-glass/defaults.d/89-sg-office.reg |' \
      && ! printf '%s' "$reg_call" | grep -q 'README\|sg-prefix-init'; } && echo registered || echo not-registered
    : > "$CALLS"
    id=$(next_id); printf 'apt-install\ngimp\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"
    grep -q '^runuser ' "$CALLS" && echo registers-others || echo ours-only
}
# shellcheck disable=SC2046
set -- $(reg_cases "$ADMIND")
[ "${1:-}" = registered ] && pass "apt-install of our own package (sg-office) imports its registry defaults as the machine account" \
    || fail "sg-office not registered: $(tr '\n' '|' < "$CALLS")"
[ "${2:-}" = ours-only ] && pass "and only ours: another package is not registered" || fail "gimp was registered"
sed 's/^        register_defaults(pkg)$/        pass/' "$ADMIND" > "$T/mut-noregister"
grep -q '^        register_defaults(pkg)$' "$T/mut-noregister" && fail "the NOREGISTER mutant did not apply"
# shellcheck disable=SC2046
set -- $(reg_cases "$T/mut-noregister")
[ "${1:-}" != registered ] && pass "MUTANT NOREGISTER leaves SG Office unregistered until a restart (gate catches it)" || fail "NOREGISTER not detected"

P="$T/pkg"; mkdir -p "$P/DEBIAN"
printf 'Package: sg-gate-hello\nVersion: 1.2-3\nArchitecture: all\nMaintainer: Gate <g@example.org>\nDescription: gate\n' > "$P/DEBIAN/control"
dpkg-deb --root-owner-group --build "$P" "$T/hello.deb" >/dev/null 2>&1 || fail "the gate's .deb does not build"
stage() { cp "$T/hello.deb" "$DEBS/$1"; }
# deb_file_request ADMIND ID VERSION [link] -- stage, file the request, run
deb_request() {
    stage "$2.deb"
    [ -n "${4:-}" ] && ln "$DEBS/$2.deb" "$T/extra-link"     # a second name: not SYSTEM's own file
    printf 'deb-install\n%s\nsg-gate-hello\n%s\n' "$2.deb" "$3" > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$2.req"
    python3 "$1" 2>>"$T/log"; rm -f "$T/extra-link"
    cat "$S/replies/$2.rep" 2>/dev/null
}
deb_cases() { # the sg-admind to test -- prints one word per case
    : > "$CALLS"; : > "$T/installed"
    id=$(next_id); r=$(deb_request "$1" "$id" 1.2-3)
    { [ "$(first "$r")" = OK ] && grep -q "^apt-get .* install $T/work/sg-deb-[^/]*/package.deb\$" "$CALLS" \
      && [ ! -e "$DEBS/$id.deb" ] && [ -z "$(ls -A "$T/work")" ]; } && echo installs || echo "no-install"
    # the file changed after it was shown: another version
    : > "$CALLS"
    id=$(next_id); r=$(deb_request "$1" "$id" 1.2-4); rm -f "$DEBS/$id.deb"
    case "$(first "$r")" in "FAILED The file changed"*) grep -q ' install ' "$CALLS" && echo installed-changed || echo refuses-changed ;;
                            *) echo installed-changed ;; esac
    # a staged file with another name as well: not SYSTEM's own
    : > "$CALLS"
    id=$(next_id); r=$(deb_request "$1" "$id" 1.2-3 link); rm -f "$DEBS/$id.deb"
    case "$(first "$r")" in "FAILED "*) grep -q ' install ' "$CALLS" && echo installed-foreign || echo refuses-foreign ;;
                            *) echo installed-foreign ;; esac
}
# shellcheck disable=SC2046
set -- $(deb_cases "$ADMIND")
[ "${1:-}" = installs ] && pass "deb-install takes SYSTEM's staged .deb, apt installs its own copy, both copies go" || fail "deb-install: ${1:-} $(tail -2 "$T/log")"
[ "${2:-}" = refuses-changed ] && pass "a package that is not the version shown is refused, apt never runs" || fail "changed: ${2:-}"
[ "${3:-}" = refuses-foreign ] && pass "a staged file that is not SYSTEM's own is refused" || fail "foreign: ${3:-}"
: > "$CALLS"
for bad in '../hello.deb' 'hello.deb' "$(next_id).deb/x"; do
    r=$(ask deb-install "$bad" sg-gate-hello 1.2-3); case "$(first "$r")" in "FAILED "*) ;; *) fail "deb-install '$bad': $r" ;; esac
done
id=$(next_id); ln -s "$T/hello.deb" "$DEBS/$id.deb"
r=$(ask deb-install "$id.deb" sg-gate-hello 1.2-3); rm -f "$DEBS/$id.deb"
case "$(first "$r")" in "FAILED "*) ;; *) fail "deb-install through a link: $r" ;; esac
id=$(next_id); printf 'not a package\n' > "$DEBS/$id.deb"
r=$(ask deb-install "$id.deb" sg-gate-hello 1.2-3)
case "$(first "$r")" in "FAILED The file is not a Linux"*) ;; *) fail "deb-install of a non-package: $r" ;; esac
[ ! -s "$CALLS" ] && pass "refuses other names, links and files that are not packages, apt never runs" || fail "reached apt: $(cat "$CALLS")"
# mutants: without the version check, without the owner check -- the gate must catch both
sed 's/^        if (pkg, ver) != (want_pkg, want_ver):/        if False:/' "$ADMIND" > "$T/mut-nocheck"
sed "s/^            if not stat.S_ISREG(st.st_mode) or st.st_nlink != 1 or st.st_uid != system_uid():  # SYSTEM's own\$/            if False:/" "$ADMIND" > "$T/mut-noowner"
[ "$(grep -c 'if False:' "$T/mut-nocheck")" = 1 ] && [ "$(grep -c 'if False:' "$T/mut-noowner")" = 1 ] || fail "the mutants did not apply"
# shellcheck disable=SC2046
set -- $(deb_cases "$T/mut-nocheck")
[ "${2:-}" != refuses-changed ] && pass "MUTANT NOVERSIONCHECK installs a changed package (gate catches it)" || fail "NOVERSIONCHECK not detected"
# shellcheck disable=SC2046
set -- $(deb_cases "$T/mut-noowner")
[ "${3:-}" != refuses-foreign ] && pass "MUTANT NOOWNER installs a file that is not SYSTEM's own (gate catches it)" || fail "NOOWNER not detected"
# Steam's kind of package: it asks for 32-bit libraries (steam-libs-i386) and
# brings its own apt source, where those libraries are. i386 goes on first;
# after the package, its missing Recommends come from the new source.
cat > "$B/dpkg" <<EOF
#!/bin/sh
case "\$1" in
--print-architecture) echo amd64 ;;
--print-foreign-architectures) cat "$T/foreign" 2>/dev/null ;;
--add-architecture) printf 'dpkg --add-architecture %s\n' "\$2" >> "$CALLS"; echo "\$2" >> "$T/foreign" ;;
esac
EOF
chmod +x "$B/dpkg"
P="$T/steampkg"; mkdir -p "$P/DEBIAN" "$P/etc/apt/sources.list.d"
printf 'Package: sg-gate-steam\nVersion: 1:1.0-1\nArchitecture: amd64\nMaintainer: Gate <g@example.org>\nDepends: curl, python3 (>= 3.4)\nRecommends: sg-gate-libs-amd64, sg-gate-libs-i386, sudo, xdg-utils | sg-gate-other\nDescription: gate\n' > "$P/DEBIAN/control"
echo 'deb https://repo.example.org stable main' > "$P/etc/apt/sources.list.d/sg-gate-steam.list"
dpkg-deb --root-owner-group --build "$P" "$T/steam.deb" >/dev/null 2>&1 || fail "the gate's Steam-like .deb does not build"
steam_request() { # ADMIND -- prints the reply
    id=$(next_id); cp "$T/steam.deb" "$DEBS/$id.deb"
    printf 'deb-install\n%s\nsg-gate-steam\n1:1.0-1\n' "$id.deb" > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; cat "$S/replies/$id.rep" 2>/dev/null
}
steam_cases() { # ADMIND -- one word per case
    : > "$CALLS"; printf 'sudo 1.9\nxdg-utils 1.2\n' > "$T/installed"; : > "$T/foreign"
    r=$(steam_request "$1")
    add=$(grep -n 'add-architecture i386' "$CALLS" | cut -d: -f1 | head -1)
    deb=$(grep -n ' install .*/package.deb$' "$CALLS" | cut -d: -f1 | head -1)
    { [ "$(first "$r")" = OK ] && [ -n "$add" ] && [ -n "$deb" ] && [ "$add" -lt "$deb" ]; } && echo i386-first || echo no-i386
    { [ -n "$deb" ] && grep -q ' install sg-gate-libs-amd64$' "$CALLS" && grep -q ' install sg-gate-libs-i386:i386$' "$CALLS" \
      && [ "$(sed -n "$deb,\$p" "$CALLS" | grep -c ' update$')" -ge 1 ] && ! grep -q ' install sudo$\| install sg-gate-other$' "$CALLS"; } \
        && echo recommends || echo no-recommends
    : > "$CALLS"; printf 'sudo 1.9\nxdg-utils 1.2\n' > "$T/installed"
    r=$(steam_request "$1")
    { [ "$(first "$r")" = OK ] && ! grep -q add-architecture "$CALLS"; } && echo once || echo twice
    { grep -q '^apt-mark auto sg-gate-libs-amd64$' "$CALLS" && grep -q '^apt-mark auto sg-gate-libs-i386:i386$' "$CALLS"; } \
        && echo marked || echo manual
    # installed again after an Uninstall that left its libraries: apt still
    # learns the source the package added (Valve's steamdeps asked for a root
    # apt-get update, qa4 2026-10-27)
    : > "$CALLS"; printf 'sudo 1.9\nxdg-utils 1.2\nsg-gate-libs-amd64 1.0\nsg-gate-libs-i386 1.0\n' > "$T/installed"
    r=$(steam_request "$1")
    deb=$(grep -n ' install .*/package.deb$' "$CALLS" | cut -d: -f1 | head -1)
    { [ "$(first "$r")" = OK ] && [ -n "$deb" ] && [ "$(sed -n "$deb,\$p" "$CALLS" | grep -c ' update$')" -ge 1 ]; } \
        && echo refreshed || echo stale
}
# shellcheck disable=SC2046
set -- $(steam_cases "$ADMIND")
[ "${1:-}" = i386-first ] && pass "a package that asks for i386 libraries turns i386 on before it installs" || fail "i386: ${1:-} $(cat "$CALLS")"
[ "${2:-}" = recommends ] && pass "then its missing Recommends come from the source it added (the i386 one as :i386; ones met are left)" || fail "recommends: ${2:-} $(cat "$CALLS")"
[ "${3:-}" = once ] && pass "i386 already on: left as it is" || fail "turned on twice: $(cat "$CALLS")"
[ "${4:-}" = marked ] && pass "the Recommends it installs are marked automatic (its Uninstall takes them)" || fail "recommends left manual: $(cat "$CALLS")"
[ "${5:-}" = refreshed ] && pass "its Recommends all there already: the package lists are still refreshed after it (Steam's own repository)" || fail "lists stale: $(cat "$CALLS")"
# shellcheck disable=SC2046
set -- $(SG_MUTANT_RECOMMENDS_MANUAL=1 steam_cases "$ADMIND")
[ "${4:-}" = manual ] && pass "MUTANT RECOMMENDS_MANUAL (Steam's libraries stay after Uninstall) is caught" || fail "RECOMMENDS_MANUAL not detected"
# shellcheck disable=SC2046
set -- $(SG_MUTANT_DEB_SOURCES_STALE=1 steam_cases "$ADMIND")
[ "${5:-}" = stale ] && pass "MUTANT DEB_SOURCES_STALE (steamdeps asks for apt-get update) is caught" || fail "DEB_SOURCES_STALE not detected"
: > "$CALLS"; : > "$T/installed"
id=$(next_id); r=$(deb_request "$ADMIND" "$id" 1.2-3)
{ [ "$(first "$r")" = OK ] && ! grep -q 'add-architecture' "$CALLS" && [ "$(grep -c ' install ' "$CALLS")" = 1 ]; } \
    && pass "a plain package: no i386, nothing more installed" || fail "plain: $(cat "$CALLS")"
# a recommended library that cannot be had: the package is still installed, and the answer says what is missing
cp "$B/apt-get" "$T/apt-get.store"
awk '{print} /^case " \$\* " in \*" update "\*\) exit 0 ;; esac$/ {print "case \" $* \" in *\" sg-gate-libs-i386:i386 \"*) exit 100 ;; esac"}' "$T/apt-get.store" > "$B/apt-get"
grep -q 'exit 100' "$B/apt-get" || fail "the failing apt-get stand-in did not apply"
printf 'sudo 1.9\nxdg-utils 1.2\n' > "$T/installed"; : > "$T/foreign"
r=$(steam_request "$ADMIND")
{ [ "$(first "$r")" = OK ] && printf '%s\n' "$r" | grep -qx 'Not installed: sg-gate-libs-i386'; } \
    && pass "a recommended library that fails is named, the package still installed" || fail "failed recommend: $r"
cp "$T/apt-get.store" "$B/apt-get"
sed 's/^        if wants_i386(rel) and "i386" not in foreign_archs():$/        if False:/' "$ADMIND" > "$T/mut-noi386"
sed 's/^    failed = install_recommends(rel, 60, 38) if sources else \[\]$/    failed = []/' "$ADMIND" > "$T/mut-norec"
[ "$(grep -c 'if False:' "$T/mut-noi386")" = 1 ] && ! grep -q 'failed = install_recommends(rel, 60, 38) if sources' "$T/mut-norec" || fail "the i386 mutants did not apply"
# shellcheck disable=SC2046
set -- $(steam_cases "$T/mut-noi386")
[ "${1:-}" != i386-first ] && pass "MUTANT NOI386 leaves i386 off (gate catches it)" || fail "NOI386 not detected"
# shellcheck disable=SC2046
set -- $(steam_cases "$T/mut-norec")
[ "${2:-}" != recommends ] && pass "MUTANT NORECOMMENDS skips Steam's libraries (gate catches it)" || fail "NORECOMMENDS not detected"
# Steam from SG Store (apt-install steam-launcher): Valve's apt source and key
# go in first (identical to the files Valve's package ships), i386 before the
# install, then the 32-bit libraries the launcher recommends
cat > "$B/apt-cache" <<'EOF'
#!/bin/sh
[ "$1" = show ] || exit 1
eval "pkg=\${$#}"
case "$pkg" in
steam-launcher) printf 'Package: steam-launcher\nVersion: 1:1.0.0.87\nDepends: apt (>= 1.1), curl, python3 (>= 3.4)\nRecommends: steam-libs-amd64, steam-libs-i386, sudo, xdg-utils | steamos-base-files\nDescription: Launcher for the Steam software distribution service\n' ;;
*) printf 'Package: %s\nVersion: 9.9\nDepends: libc6\nDescription: x\n' "$pkg" ;;
esac
EOF
chmod +x "$B/apt-cache"
mkdir -p "$T/keyrings"; export SG_ADMIN_VENDORS="$HERE/admin/apt-vendors" SG_ADMIN_KEYRINGS="$T/keyrings"
store_steam() { # ADMIND -- one word per case
    : > "$CALLS"; printf 'sudo 1.9\nxdg-utils 1.2\n' > "$T/installed"; : > "$T/foreign"
    rm -f "$A/steam-stable.list" "$T/keyrings/steam.gpg"
    id=$(next_id); printf 'apt-install\nsteam-launcher\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    cmp -s "$A/steam-stable.list" "$HERE/admin/apt-vendors/steam-stable.list" && cmp -s "$T/keyrings/steam.gpg" "$HERE/admin/apt-vendors/steam.gpg" \
        && echo source || echo no-source
    add=$(grep -n 'add-architecture i386' "$CALLS" | cut -d: -f1 | head -1)
    ins=$(grep -n ' install steam-launcher$' "$CALLS" | cut -d: -f1 | head -1)
    { [ "$(first "$r")" = OK ] && [ -n "$add" ] && [ -n "$ins" ] && [ "$add" -lt "$ins" ]; } && echo i386-first || echo no-i386
    { grep -q ' install steam-libs-amd64$' "$CALLS" && grep -q ' install steam-libs-i386:i386$' "$CALLS" && ! grep -q ' install sudo$' "$CALLS"; } \
        && echo libs || echo no-libs
}
# shellcheck disable=SC2046
set -- $(store_steam "$ADMIND")
[ "${1:-}" = source ] && pass "Steam from SG Store: Valve's apt source and key are put in place (Valve's own files)" || fail "steam source: ${1:-} $(ls "$A" "$T/keyrings")"
[ "${2:-}" = i386-first ] && pass "and i386 turned on before the launcher installs" || fail "steam i386: ${2:-} $(tr '\n' '|' < "$CALLS")"
[ "${3:-}" = libs ] && pass "and its 32-bit libraries come with it" || fail "steam libs: ${3:-} $(tr '\n' '|' < "$CALLS")"
: > "$CALLS"; rm -f "$A/steam-stable.list"
r=$(ask apt-install gimp)
{ [ "$(first "$r")" = OK ] && [ ! -e "$A/steam-stable.list" ] && ! grep -q add-architecture "$CALLS"; } \
    && pass "another package brings no source and no i386" || fail "gimp: $(tr '\n' '|' < "$CALLS")"
# the drive cannot hold it: refused before apt starts, saying how much it needs (qa5: apt stopped
# half-way, "No space left on device"); with room, it installs
space_cases() { # ADMIND -- one word per case
    : > "$CALLS"; : > "$T/installed"; echo 2147483648 > "$T/dlsize"
    id=$(next_id); printf 'apt-install\ngimp\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    SG_ADMIN_FREE_BYTES=1073741824 python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    { case "$(first "$r")" in "FAILED "*"needs 2.2 GB of free space"*"1.0 GB free"*) true ;; *) false ;; esac; } && ! grep -q ' install gimp$' "$CALLS" \
        && echo refused || echo "installed:$(first "$r")"
    : > "$CALLS"; echo 10485760 > "$T/dlsize"
    id=$(next_id); printf 'apt-install\ngimp\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    SG_ADMIN_FREE_BYTES=1073741824 python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    { [ "$(first "$r")" = OK ] && grep -q ' install gimp$' "$CALLS"; } && echo room || echo "no-room:$(first "$r")"
    rm -f "$T/dlsize"
}
# shellcheck disable=SC2046
set -- $(space_cases "$ADMIND")
[ "${1:-}" = refused ] && pass "an install the drive cannot hold is refused before apt starts, saying what it needs and what is free" || fail "space: ${1:-}"
[ "${2:-}" = room ] && pass "...and one it can hold goes ahead" || fail "space with room: ${2:-}"
sed 's/^    if need + SPACE_MARGIN > free:$/    if False:/' "$ADMIND" > "$T/mut-nospace"
grep -q '^    if False:$' "$T/mut-nospace" || fail "the NOSPACECHECK mutant did not apply"
# shellcheck disable=SC2046
set -- $(space_cases "$T/mut-nospace")
[ "${1:-}" != refused ] && pass "MUTANT NOSPACECHECK starts apt on a full drive (gate catches it)" || fail "NOSPACECHECK not detected"
sed 's/^    vendor = add_vendor_source(pkg)$/    vendor = False/' "$ADMIND" > "$T/mut-novendor"
grep -q 'vendor = False' "$T/mut-novendor" || fail "the NOVENDOR mutant did not apply"
# shellcheck disable=SC2046
set -- $(store_steam "$T/mut-novendor")
[ "${1:-}" != source ] && [ "${3:-}" != libs ] && pass "MUTANT NOVENDOR: no Valve source, no libraries (gate catches it)" || fail "NOVENDOR not detected"
# the browsers' Linux builds (SG Store's drop-down): the maker's source and key
# (the files its package writes itself), and Mozilla's pin -- only firefox
# from Mozilla's repository, so Debian's firefox-esr stays Debian's
mkdir -p "$T/prefs"; export SG_ADMIN_PREFERENCES="$T/prefs"
browser() { # ADMIND PACKAGE FILE:DIR... -- "ok" when the reply is OK and every file is the maker's
    rm -f "$A"/google-chrome.sources "$A"/microsoft-edge.list "$A"/mozilla.list "$T"/keyrings/* "$T"/prefs/*
    id=$(next_id); printf 'apt-install\n%s\n' "$2" > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    [ "$(first "$r")" = OK ] || { echo "reply:$(first "$r")"; return; }
    pkg=$2; shift 2
    for fd in "$@"; do cmp -s "${fd#*:}/${fd%%:*}" "$HERE/admin/apt-vendors/${fd%%:*}" || { echo "missing:${fd%%:*}"; return; }; done
    echo ok
}
r=$(browser "$ADMIND" google-chrome-stable "google-chrome.sources:$A" "google-chrome.gpg:$T/keyrings")
[ "$r" = ok ] && pass "Chrome for Linux: Google's source and key, as Chrome writes them" || fail "chrome: $r"
r=$(browser "$ADMIND" microsoft-edge-stable "microsoft-edge.list:$A" "microsoft-edge.gpg:$T/keyrings")
[ "$r" = ok ] && pass "Edge for Linux: Microsoft's source and key" || fail "edge: $r"
# a keyring left from an earlier try, the maker's old key (Microsoft's with a
# SHA-1 binding, which Debian 13's apt refuses: "not signed", Edge never
# installed on qa5 2026-10-22), is replaced by ours; kept, every later try
# failed the same way
edge_stale() { # ADMIND -- "fresh" when the stale keyring was replaced
    rm -f "$A"/microsoft-edge.list "$T"/keyrings/*
    printf 'an old key\n' > "$T/keyrings/microsoft-edge.gpg"
    id=$(next_id); printf 'apt-install\n%s\n' microsoft-edge-stable > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"
    cmp -s "$T/keyrings/microsoft-edge.gpg" "$HERE/admin/apt-vendors/microsoft-edge.gpg" && echo fresh || echo stale
}
[ "$(edge_stale "$ADMIND")" = fresh ] && pass "an out-of-date key from an earlier try is replaced by the maker's current one" || fail "a stale Edge keyring was kept"
sed 's/^        stale = where == "keyrings" and .*/        stale = False/' "$ADMIND" > "$T/mut-nokeyrefresh"
grep -q '^        stale = False$' "$T/mut-nokeyrefresh" || fail "the NOKEYREFRESH mutant did not apply"
[ "$(edge_stale "$T/mut-nokeyrefresh")" = stale ] && pass "MUTANT NOKEYREFRESH keeps the stale key (gate catches it)" || fail "NOKEYREFRESH not detected"
# the makers' keys we ship are bound with SHA-256 or better: Debian 13's apt
# (sqv) refuses a SHA-1 binding signature
if command -v gpg >/dev/null; then
    weak=""
    for k in "$HERE"/admin/apt-vendors/*.gpg "$HERE"/admin/apt-vendors/*.asc; do
        gpg --list-packets "$k" 2>/dev/null | awk '/^:signature packet/ {sig=1} sig && /sigclass 0x1[0-3]|sigclass 0x18/ {self=1} sig && /digest algo/ { if (self && $3 == "2,") bad=1; sig=0; self=0 } END {exit !bad}' && weak="$weak $(basename "$k")"
    done
    [ -z "$weak" ] && pass "every maker's key we ship is bound with SHA-256 or better (Debian 13 refuses SHA-1)" || fail "SHA-1-bound keys:$weak"
fi
r=$(browser "$ADMIND" firefox "mozilla.list:$A" "packages.mozilla.org.asc:$T/keyrings" "mozilla.pref:$T/prefs")
[ "$r" = ok ] && pass "Firefox for Linux: Mozilla's source, key and pin" || fail "firefox: $r"
grep -q '^Package: firefox firefox-l10n-\*$' "$HERE/admin/apt-vendors/mozilla.pref" && grep -q '^Pin-Priority: 100$' "$HERE/admin/apt-vendors/mozilla.pref" \
    && pass "the pin takes only firefox from Mozilla (everything else at 100, below Debian's)" || fail "mozilla.pref"
# Mozilla's repository already configured by hand (Mozilla's own
# instructions: mozilla.sources with its key in /etc/apt/keyrings): the Store
# reuses it -- a second entry naming another keyring makes apt refuse every
# source ("Conflicting values set for option Signed-By", David's VM
# 2026-10-06). sg-session's sg-apt-sources does it; mutant: without it.
TOOL=${SG_APT_SOURCES_TOOL:-}
for c in "$HERE/../sg-session/lib/sg-apt-sources" "$HOME/Stained-Glass-OS/sg-session/lib/sg-apt-sources" /usr/lib/stained-glass/sg-apt-sources; do
    [ -n "$TOOL" ] || { [ -x "$c" ] && TOOL=$c; }
done
own_mozilla() { # TOOL -- "reused" when no mozilla.list was added beside the user's .sources
    rm -f "$A"/*; mkdir -p "$T/etckeys"; cp "$HERE/admin/apt-vendors/packages.mozilla.org.asc" "$T/etckeys/"
    printf 'Types: deb\nURIs: https://packages.mozilla.org/apt\nSuites: mozilla\nComponents: main\nSigned-By: %s/etckeys/packages.mozilla.org.asc\n' "$T" > "$A/mozilla.sources"
    id=$(next_id); printf 'apt-install\nfirefox\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    SG_ADMIN_APT_SOURCES_TOOL=$1 python3 "$ADMIND" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    { [ "$(first "$r")" = OK ] && [ ! -e "$A/mozilla.list" ] && [ -e "$A/mozilla.sources" ]; } && echo reused || echo "added:$(ls "$A" | tr '\n' ' ')"
}
if [ -n "$TOOL" ]; then
    r=$(own_mozilla "$TOOL")
    [ "$r" = reused ] && pass "Firefox for Linux with Mozilla's repository already set up by hand: reused, no conflicting second entry" || fail "own mozilla source: $r"
    r=$(own_mozilla /nonexistent)
    [ "$r" != reused ] && pass "MUTANT no sg-apt-sources: a second Mozilla entry is added (gate catches it)" || fail "NO_ADOPT mutant not detected"
    # a machine that never had it: the source the Store adds stays on -- with
    # the source first, healing turned it off as keyless before the key came
    # ("Package 'firefox' has no installation candidate", qa4 2026-10-25)
    fresh_mozilla() { # ADMIND -- "on" when mozilla.list is in place and not commented out
        rm -f "$A"/* "$T"/prefs/*; rm -rf "$T/aroot"; mkdir -p "$T/aroot/usr/share/keyrings"
        id=$(next_id); printf 'apt-install\nfirefox\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
        SG_APT_ROOT="$T/aroot" SG_ADMIN_KEYRINGS="$T/aroot/usr/share/keyrings" SG_ADMIN_APT_SOURCES_TOOL=$TOOL python3 "$1" 2>>"$T/log"
        grep -q '^deb .*packages.mozilla.org' "$A/mozilla.list" 2>/dev/null && echo on || echo "off:$(head -c 120 "$A/mozilla.list" 2>/dev/null)"
    }
    r=$(fresh_mozilla "$ADMIND")
    [ "$r" = on ] && pass "Firefox for Linux on a machine that never had it: Mozilla's source stays on (key first)" || fail "fresh mozilla source: $r"
    sed 's/in sorted(VENDOR_SOURCES\[pkg\], key=lambda f: f\[1\] == "sources"):/in VENDOR_SOURCES[pkg]:/' "$ADMIND" > "$T/mut-sourcefirst"
    grep -q 'in VENDOR_SOURCES\[pkg\]:$' "$T/mut-sourcefirst" || fail "the SOURCEFIRST mutant did not apply"
    r=$(fresh_mozilla "$T/mut-sourcefirst")
    [ "$r" != on ] && pass "MUTANT SOURCEFIRST: the source is turned off before its key arrives (gate catches it)" || fail "SOURCEFIRST not detected"
    rm -f "$A"/*
else echo "SKIP  sg-session's sg-apt-sources not found (SG_APT_SOURCES_TOOL): the reuse case"; fi
r=$(browser "$T/mut-novendor" firefox "mozilla.list:$A")
[ "$r" != ok ] && pass "MUTANT NOVENDOR: no Mozilla source (gate catches it)" || fail "NOVENDOR not detected for firefox"
rm -f "$B/apt-cache"
rm -f "$B/dpkg"
cp "$T/apt-get.others" "$B/apt-get"; cp "$T/dpkg-query.others" "$B/dpkg-query"

# --- SG Store: Uninstall (apt-remove) ---
# stand-ins: apt-get (-s shows what would go, from $T/rdeps: "PKG REMOVED..."
# lines; remove takes packages out of $T/installed), dpkg-query (status,
# version, Essential/Priority, Depends, and -L: SG Office's real registry
# files), runuser (keeps the unregistration .reg it is handed)
cp "$B/apt-get" "$T/apt-get.others"; cp "$B/dpkg-query" "$T/dpkg-query.others"; cp "$B/runuser" "$T/runuser.others"
mkdir -p "$T/defaults"; cp "$HERE"/office/defaults/89-sg-office*.reg "$T/defaults/"
cat > "$B/apt-get" <<EOF
#!/bin/sh
printf 'apt-get %s\n' "\$*" >> "$CALLS"
sim=; act=; pkgs=
for a in "\$@"; do case \$a in -s) sim=1 ;; -*|*=*) ;; remove|autoremove|install|update) act=\$a ;; *) pkgs="\$pkgs \$a" ;; esac; done
if [ -n "\$sim" ]; then
    if [ "\$act" = autoremove ]; then
        while read -r p needer; do
            [ -n "\$p" ] || continue
            [ -n "\$needer" ] && grep -q "^\$needer " "$T/installed" && continue
            grep -q "^\$p " "$T/installed" && echo "Remv \$p [1.0]"
        done < "$T/auto" 2>/dev/null
        exit 0
    fi
    for p in \$pkgs; do echo "Remv \$p [1.0]"; sed -n "s/^\$p //p" "$T/rdeps" 2>/dev/null | tr ' ' '\n' | sed '/^$/d; s/^/Remv /; s/$/ [1.0]/'; done
    exit 0
fi
[ "\$act" = remove ] && for p in \$pkgs; do grep -v "^\$p " "$T/installed" > "$T/installed.n"; mv "$T/installed.n" "$T/installed"; done
exit 0
EOF
cat > "$B/dpkg-query" <<EOF
#!/bin/sh
[ "\$1" = -L ] && { ls "$T/defaults"/*.reg; echo /usr/share/doc/\$2; exit 0; }
eval "pkg=\\\${\$#}"
case "\$*" in
  *Essential*) case \$pkg in base-files) echo "yes required" ;; *) echo "no optional" ;; esac; exit 0 ;;
  *Multi-Arch*) awk -v p="\$pkg" '\$1 == p || index(\$1, p ":") == 1' "$T/installed" 2>/dev/null | while read -r n v; do
        case \$n in *:*) a=\${n#*:} ;; *) a=amd64 ;; esac
        echo "\$a|\$(sed -n "s/^\$pkg //p" "$T/ma" 2>/dev/null)|installed"; done; exit 0 ;;
  *Depends*) sed -n "s/^\$pkg //p" "$T/deps" 2>/dev/null; exit 0 ;;
esac
v=\$(sed -n "s/^\$pkg //p" "$T/installed" 2>/dev/null | tail -1)
[ -n "\$v" ] || exit 1
printf 'installed %s' "\$v"
EOF
cat > "$B/runuser" <<EOF
#!/bin/sh
printf 'runuser %s\n' "\$*" >> "$CALLS"
for a in "\$@"; do case \$a in *.reg) [ -f "\$a" ] && cp "\$a" "$T/unreg.reg" ;; esac; done
exit 0
EOF
chmod +x "$B/apt-get" "$B/dpkg-query" "$B/runuser"
export SG_ADMIN_DEFAULTS="$T/defaults"
remove_cases() { # ADMIND -- one word per case
    # a Linux app: removed, with the library it alone brought (auto, its dependency)
    printf 'gimp 2.10\nlibgimp 2.10\nlibc6 2.41\nsg-shell 0.1.0-86\n' > "$T/installed"
    printf 'gimp libgimp, libc6\n' > "$T/deps"; printf 'libgimp\n' > "$T/auto"; : > "$T/rdeps"; : > "$CALLS"
    id=$(next_id); printf 'apt-remove\ngimp\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    { [ "$(first "$r")" = OK ] && grep -q '^apt-get .* --purge remove gimp$' "$CALLS" && grep -q '^apt-get .* --purge remove libgimp$' "$CALLS" \
      && ! grep -q 'libc6$' "$CALLS" && ! grep -q '^gimp ' "$T/installed"; } && echo removed || echo not-removed
    # what would take the system with it: refused, apt never removes
    printf 'tool 1.0\nsg-shell 0.1.0-86\n' > "$T/installed"; printf 'tool sg-shell\n' > "$T/rdeps"; : > "$T/deps"; : > "$CALLS"
    id=$(next_id); printf 'apt-remove\ntool\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    { case "$(first "$r")" in "FAILED "*"sg-shell"*) true ;; *) false ;; esac; } && ! grep -q '^apt-get [^-]*-y.* remove' "$CALLS" \
      && echo guarded || echo unguarded
    # SG Office: unregistered from the Windows side as the machine account first, then removed with its editors
    printf 'sg-office 0.1.0-86\nsg-office-editors 8.2\nsg-shell 0.1.0-86\n' > "$T/installed"
    printf 'sg-office sg-shell (= 0.1.0-86), wine-sg | wine, sg-office-editors\n' > "$T/deps"; printf 'sg-office-editors\n' > "$T/auto"
    : > "$T/rdeps"; : > "$CALLS"; rm -f "$T/unreg.reg"
    id=$(next_id); printf 'apt-remove\nsg-office\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    unreg_line=$(grep -n '^runuser -u sgsystem .*sg-unregister .*89-sg-office' "$CALLS" | head -1 | cut -d: -f1)
    remove_line=$(grep -n '^apt-get -y .* remove sg-office$' "$CALLS" | head -1 | cut -d: -f1)
    { [ "$(first "$r")" = OK ] && [ -n "$unreg_line" ] && [ -n "$remove_line" ] && [ "$unreg_line" -lt "$remove_line" ] \
      && grep -q '^apt-get .* remove sg-office-editors$' "$CALLS" \
      && grep -qF '[-HKEY_LOCAL_MACHINE\Software\Classes\SGOffice.Document.12]' "$T/unreg.reg" \
      && grep -qF '[-HKEY_LOCAL_MACHINE\Software\Microsoft\Windows\CurrentVersion\App Paths\sg-documents.exe]' "$T/unreg.reg" \
      && grep -qF '"SG Office"=-' "$T/unreg.reg" && grep -qF '"SGOffice.Document.12"=-' "$T/unreg.reg" \
      && ! grep -qF '[-HKEY_LOCAL_MACHINE\Software\Classes\.docx]' "$T/unreg.reg"; } && echo unregistered || echo not-unregistered
    # another architecture's leftovers (Steam's i386 libraries, for
    # autoremove) are not this app's: Firefox goes, libx11-6 stays; and an
    # i386 dependency an app did bring (Multi-Arch: foreign) goes with it
    printf 'firefox 150
libx11-6 1.8
libx11-6:i386 1.8
libstdc++6 14
libstdc++6:i386 14
steam-installer 1.0
steam-libs-i386:i386 1.0
' > "$T/installed"
    printf 'firefox libx11-6, libstdc++6
steam-installer steam-libs-i386 (= 1.0), libstdc++6
' > "$T/deps"
    printf 'libx11-6:i386
libstdc++6:i386
steam-libs-i386:i386
' > "$T/auto"; printf 'steam-libs-i386 foreign
' > "$T/ma"; : > "$T/rdeps"; : > "$CALLS"
    id=$(next_id); printf 'apt-remove\nfirefox\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    id=$(next_id); printf 'apt-remove\nsteam-installer\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r2=$(cat "$S/replies/$id.rep" 2>/dev/null)
    { [ "$(first "$r")" = OK ] && [ "$(first "$r2")" = OK ] && grep -q '^apt-get .* remove firefox$' "$CALLS" \
      && ! grep -qE '^apt-get [^-]*-y.* remove .*lib(x11-6|stdc)' "$CALLS" && grep -q '^apt-get .* remove steam-libs-i386:i386$' "$CALLS"; } \
      && echo archsafe || echo archblind
    rm -f "$T/ma"
    # a part whose removal would take more than leftovers (what still needs
    # it, here a program the person installed): the parts stay, apt removes
    # only the app
    printf 'shotwell 0.32
libgexiv2 0.14
libgexiv2-tool 1.0
' > "$T/installed"
    printf 'shotwell libgexiv2
' > "$T/deps"; printf 'libgexiv2
' > "$T/auto"; printf 'libgexiv2 libgexiv2-tool
' > "$T/rdeps"; : > "$CALLS"
    id=$(next_id); printf 'apt-remove\nshotwell\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    { [ "$(first "$r")" = OK ] && grep -q '^apt-get .* remove shotwell$' "$CALLS" && ! grep -qE '^apt-get [^-]*-y.* remove .*libgexiv2' "$CALLS" \
      && grep -q '^libgexiv2-tool ' "$T/installed"; } && echo contained || echo cascaded
    # what it brought, all the way down: Steam's recommended steam-libs-i386,
    # then the 32-bit libraries under it once that is gone (200 stayed)
    printf 'steam-launcher 1.0\nsteam-libs-i386:i386 1.0\nlibgl1:i386 1.7\nlibc6 2.41\nlibc6:i386 2.41\n' > "$T/installed"
    printf 'steam-launcher curl, steam-libs-i386\nsteam-libs-i386:i386 libgl1, libc6\n' > "$T/deps"
    printf 'steam-libs-i386:i386\nlibgl1:i386\nlibc6:i386\n' > "$T/auto"; printf 'steam-libs-i386 foreign\n' > "$T/ma"; : > "$T/rdeps"; : > "$CALLS"
    id=$(next_id); printf 'apt-remove\nsteam-launcher\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null); rm -f "$T/ma"
    { [ "$(first "$r")" = OK ] && grep -q '^apt-get .* remove steam-libs-i386:i386$' "$CALLS" && grep -qE '^apt-get -y .* remove (.* )?libgl1:i386( |$)' "$CALLS" \
      && ! grep -q '^libgl1:i386 ' "$T/installed" && grep -q '^libc6 ' "$T/installed" && ! grep -q '^libc6:i386 ' "$T/installed"; } && echo deep || echo shallow
    # what became unneeded that its dependencies do not name (libsndfile1,
    # needed by libpulse0 alone): taken too; a leftover from before stays
    printf 'steam-launcher 1.0\nsteam-libs-i386:i386 1.0\nlibpulse0:i386 17\nlibsndfile1:i386 1.2\noldjunk 1.0\n' > "$T/installed"
    printf 'steam-launcher steam-libs-i386\nsteam-libs-i386:i386 libpulse0\n' > "$T/deps"
    printf 'steam-libs-i386:i386\nlibpulse0:i386\nlibsndfile1:i386 libpulse0:i386\noldjunk\n' > "$T/auto"
    printf 'steam-libs-i386 foreign\n' > "$T/ma"; : > "$T/rdeps"; : > "$CALLS"
    id=$(next_id); printf 'apt-remove\nsteam-launcher\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null); rm -f "$T/ma"
    { [ "$(first "$r")" = OK ] && ! grep -q '^libpulse0:i386 ' "$T/installed" && ! grep -q '^libsndfile1:i386 ' "$T/installed" \
      && grep -q '^oldjunk ' "$T/installed"; } && echo swept || echo unswept
}
# shellcheck disable=SC2046
set -- $(remove_cases "$ADMIND")
[ "${1:-}" = removed ] && pass "apt-remove uninstalls (purges) a Linux app, with the dependency it alone brought (not shared libraries)" \
    || fail "apt-remove gimp: ${1:-} $(tr '\n' '|' < "$CALLS")"
[ "${2:-}" = guarded ] && pass "apt-remove refuses what would remove the system's own packages (sg-shell); apt removes nothing" \
    || fail "apt-remove guard: ${2:-} $(tr '\n' '|' < "$CALLS")"
[ "${7:-}" = swept ] && pass "apt-remove also takes what became unneeded that no dependency names (not what was unneeded before)" \
    || fail "apt-remove sweep: ${7:-} $(tr '\n' '|' < "$CALLS") / $(tr '\n' ' ' < "$T/installed")"
# shellcheck disable=SC2046
set -- $(SG_MUTANT_NO_SWEEP=1 remove_cases "$ADMIND")
[ "${7:-}" = unswept ] && pass "MUTANT NO_SWEEP (Steam's 49 libraries stay) is caught" || fail "NO_SWEEP not detected"
# shellcheck disable=SC2046
set -- $(remove_cases "$ADMIND")
[ "${6:-}" = deep ] && pass "apt-remove takes what the app brought all the way down (Steam: steam-libs-i386, then the libraries under it, libc6:i386 too; libc6 stays)" \
    || fail "apt-remove depth: ${6:-} $(tr '\n' '|' < "$CALLS")"
# shellcheck disable=SC2046
set -- $(SG_MUTANT_REMOVE_ONE_ROUND=1 remove_cases "$ADMIND")
[ "${6:-}" = shallow ] && pass "MUTANT REMOVE_ONE_ROUND (Steam's 32-bit libraries stay) is caught" || fail "REMOVE_ONE_ROUND not detected"
# shellcheck disable=SC2046
set -- $(SG_MUTANT_FOREIGN_PROTECTED=1 remove_cases "$ADMIND")
[ "${6:-}" = shallow ] && pass "MUTANT FOREIGN_PROTECTED (libc6:i386 kept as the system's) is caught" || fail "FOREIGN_PROTECTED not detected"
[ "${5:-}" = contained ] && pass "apt-remove leaves the app's parts when removing them would take more than leftovers (no cascade)" \
    || fail "apt-remove cascade: ${5:-} $(tr '\n' '|' < "$CALLS")"
[ "${4:-}" = archsafe ] && pass "apt-remove takes no other architecture's leftovers for the app's (Firefox: libx11-6 stays; Steam's steam-libs-i386:i386 goes)" \
    || fail "apt-remove multiarch: ${4:-} $(tr '\n' '|' < "$CALLS")"
[ "${3:-}" = unregistered ] && pass "apt-remove of SG Office takes its ProgIDs, App Paths and values out of the Windows side (not .docx itself), then it and its editors go" \
    || fail "apt-remove sg-office: ${3:-} $(tr '\n' '|' < "$CALLS") $(head -c 600 "$T/unreg.reg" 2>/dev/null)"
: > "$CALLS"; printf 'base-files 13\nsg-shell 0.1.0-86\nwine-sg 10.0-133\n' > "$T/installed"; : > "$T/rdeps"
for bad in 'gimp; reboot' '-oAPT::X=1' 'base-files' 'sg-shell' 'wine-sg' 'notinstalled'; do
    r=$(ask apt-remove "$bad"); case "$(first "$r")" in "FAILED "*) ;; *) fail "apt-remove '$bad': $r" ;; esac
done
grep ' remove ' "$CALLS" | grep -qv -- ' -s ' && fail "a refused removal reached apt: $(cat "$CALLS")" \
    || pass "refuses names, the base system (essential, ours, Wine) and what is not installed; apt removes nothing"
sed 's/^    for name in \[pkg\] + gone:$/    for name in []:/' "$ADMIND" > "$T/mut-noguard"
grep -q 'for name in \[\]:' "$T/mut-noguard" || fail "the NOGUARD mutant did not apply"
# shellcheck disable=SC2046
set -- $(remove_cases "$T/mut-noguard")
[ "${2:-}" = unguarded ] && pass "MUTANT NOGUARD removes sg-shell with a tool (gate catches it)" || fail "NOGUARD not detected"
sed 's/^        unregister_defaults(pkg)$/        pass/' "$ADMIND" > "$T/mut-nounreg"
grep -q '^        unregister_defaults(pkg)$' "$T/mut-nounreg" && fail "the NOUNREG mutant did not apply"
# shellcheck disable=SC2046
set -- $(remove_cases "$T/mut-nounreg")
[ "${3:-}" != unregistered ] && pass "MUTANT NOUNREG leaves SG Office's file types behind (gate catches it)" || fail "NOUNREG not detected"
sed 's/\["--purge", "remove"/["remove"/' "$ADMIND" > "$T/mut-nopurge"
grep -q '"--purge"' "$T/mut-nopurge" && fail "the NOPURGE mutant did not apply"
# shellcheck disable=SC2046
set -- $(remove_cases "$T/mut-nopurge")
[ "${1:-}" != removed ] && pass "MUTANT NOPURGE leaves the app's conffiles (its apt source) behind (gate catches it)" || fail "NOPURGE not detected"
sed 's/^    return name if arch in ("", "all", native_arch()) else "%s:%s" % (name, arch)$/    return name/' "$ADMIND" > "$T/mut-archblind"
grep -q '^    return name$' "$T/mut-archblind" || fail "the ARCHBLIND mutant did not apply"
# shellcheck disable=SC2046
set -- $(remove_cases "$T/mut-archblind")
[ "${4:-}" = archblind ] && pass "MUTANT ARCHBLIND asks apt to remove libx11-6 with Firefox (gate catches it)" || fail "ARCHBLIND not detected"
sed 's/^        if cascade is None or any(.*):$/        if False:/' "$ADMIND" > "$T/mut-partsunchecked"
grep -q '^        if False:$' "$T/mut-partsunchecked" || fail "the PARTSUNCHECKED mutant did not apply"
# shellcheck disable=SC2046
set -- $(remove_cases "$T/mut-partsunchecked")
[ "${5:-}" = cascaded ] && pass "MUTANT PARTSUNCHECKED removes a part and what still needs it (gate catches it)" || fail "PARTSUNCHECKED not detected"
# the maker's files go with the app: Edge's purge deletes its key and leaves
# microsoft-edge.list, and every apt-get update after warned "Failed to parse
# keyring" (qa5 2026-10-22); Steam's are taken whole; a source the person
# changed stays, and so does its key
vendor_remove() { # ADMIND -- one word per case
    printf 'microsoft-edge-stable 155\nsteam-launcher 1.0\n' > "$T/installed"; : > "$T/deps"; : > "$T/auto"; : > "$T/rdeps"
    cp "$HERE/admin/apt-vendors/microsoft-edge.list" "$A/"; rm -f "$T/keyrings/microsoft-edge.gpg"
    cp "$HERE/admin/apt-vendors/steam-stable.list" "$A/"; cp "$HERE/admin/apt-vendors/steam.gpg" "$T/keyrings/"
    id=$(next_id); printf 'apt-remove\nmicrosoft-edge-stable\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    { [ "$(first "$r")" = OK ] && [ ! -e "$A/microsoft-edge.list" ]; } && echo edge-gone || echo edge-left
    id=$(next_id); printf 'apt-remove\nsteam-launcher\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    { [ "$(first "$r")" = OK ] && [ ! -e "$A/steam-stable.list" ] && [ ! -e "$T/keyrings/steam.gpg" ]; } && echo steam-gone || echo steam-left
    printf 'steam-launcher 1.0\n' > "$T/installed"
    { cat "$HERE/admin/apt-vendors/steam-stable.list"; echo '# mine'; } > "$A/steam-stable.list"; cp "$HERE/admin/apt-vendors/steam.gpg" "$T/keyrings/"
    id=$(next_id); printf 'apt-remove\nsteam-launcher\n' > "$S/requests/.r"; mv "$S/requests/.r" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"; r=$(cat "$S/replies/$id.rep" 2>/dev/null)
    { [ "$(first "$r")" = OK ] && [ -e "$A/steam-stable.list" ] && [ -e "$T/keyrings/steam.gpg" ]; } && echo changed-kept || echo changed-taken
    rm -f "$A/steam-stable.list" "$T/keyrings/steam.gpg"
}
# shellcheck disable=SC2046
set -- $(vendor_remove "$ADMIND")
[ "${1:-}" = edge-gone ] && pass "Edge uninstalled: its source goes too once its key is gone (no \"Failed to parse keyring\" at every update)" || fail "edge source: ${1:-}"
[ "${2:-}" = steam-gone ] && pass "Steam uninstalled: Valve's source and key go with it" || fail "steam source: ${2:-}"
[ "${3:-}" = changed-kept ] && pass "a maker's source the person changed stays, with its key" || fail "changed source: ${3:-}"
sed 's/^    remove_vendor_source(pkg)$/    pass/' "$ADMIND" > "$T/mut-novendorremove"
grep -q '^    remove_vendor_source(pkg)$' "$T/mut-novendorremove" && fail "the NOVENDORREMOVE mutant did not apply"
# shellcheck disable=SC2046
set -- $(vendor_remove "$T/mut-novendorremove")
[ "${1:-}" = edge-left ] && [ "${2:-}" = steam-left ] && pass "MUTANT NOVENDORREMOVE leaves the makers' sources behind (gate catches it)" || fail "NOVENDORREMOVE not detected"
unset SG_ADMIN_DEFAULTS
cp "$T/apt-get.others" "$B/apt-get"; cp "$T/dpkg-query.others" "$B/dpkg-query"; cp "$T/runuser.others" "$B/runuser"

# --- automatic sign-in and the kiosk app (Settings > Accounts > Kiosk) ---
# greetd's configuration as the image ships it
cat > "$T/greetd.toml" <<'TOML'
# greetd: the Windows-style login screen (ADR 0008).

[terminal]
vt = 1

[default_session]
command = "/usr/lib/stained-glass/sg-login-ui"
user = "sggreet"
TOML
cp "$T/greetd.toml" "$T/greetd.orig"
export SG_ADMIN_GREETD_CONF="$T/greetd.toml" SG_ADMIN_AUTOLOGON_CONF="$T/etc-sg/autologon.conf"
# what greetd will read: TOML, its initial session's user and command (tomllib: python 3.11)
toml_get() {   # FILE -> "initial_user|initial_command|default_command|default_user"
    python3 - "$1" <<'PY'
import sys, tomllib
c = tomllib.load(open(sys.argv[1], "rb"))
i = c.get("initial_session", {}); d = c.get("default_session", {})
print("%s|%s|%s|%s" % (i.get("user", ""), i.get("command", ""), d.get("command", ""), d.get("user", "")))
PY
}
autologon_checks() {   # ADMIND -> sets K_* results
    K_ON=no; K_OFF=no
    id=$(next_id); printf 'autologon\nbob\n' > "$S/requests/.k"; mv "$S/requests/.k" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"
    [ "$(toml_get "$T/greetd.toml" 2>/dev/null)" = "bob|/usr/bin/sg-session-start|/usr/lib/stained-glass/sg-login-ui|sggreet" ] && K_ON=yes
    id=$(next_id); printf 'autologon\n\n' > "$S/requests/.k"; mv "$S/requests/.k" "$S/requests/$id.req"
    python3 "$1" 2>>"$T/log"
    cmp -s "$T/greetd.toml" "$T/greetd.orig" && [ ! -e "$T/etc-sg/autologon.conf" ] && K_OFF=yes
    cp "$T/greetd.orig" "$T/greetd.toml"; rm -f "$T/etc-sg/autologon.conf"
}
if python3 -c 'import tomllib' 2>/dev/null; then
    r=$(ask autologon bob)
    [ "$(first "$r")" = OK ] && [ "$(toml_get "$T/greetd.toml")" = "bob|/usr/bin/sg-session-start|/usr/lib/stained-glass/sg-login-ui|sggreet" ] \
        && grep -qx 'user=bob' "$T/etc-sg/autologon.conf" \
        && pass "automatic sign-in: greetd's initial session signs bob in; the sign-in screen stays the default session" \
        || fail "autologon bob: $r / $(cat "$T/greetd.toml")"
    [ "$(stat -c %a "$T/greetd.toml")" = 644 ] && [ "$(stat -c %a "$T/etc-sg/autologon.conf")" = 644 ] \
        && pass "...both files readable by everyone (greetd, the session, Settings), written whole" || fail "modes: $(stat -c '%n %a' "$T/greetd.toml" "$T/etc-sg/autologon.conf")"
    grep -qi 'password' "$T/greetd.toml" "$T/etc-sg/autologon.conf" && fail "a password is kept" || pass "...and no password is kept anywhere"
    r=$(ask autologon bob)
    [ "$(grep -c '^\[initial_session\]' "$T/greetd.toml")" = 1 ] && pass "...asked again: still one initial session" || fail "twice: $(cat "$T/greetd.toml")"
    r=$(ask kiosk Sonos 'C:\Program Files (x86)\Sonos\Sonos.exe' '--kiosk "x"' 'C:\Program Files (x86)\Sonos' '')
    [ "$(first "$r")" = OK ] && grep -qxF 'kiosk-app=C:\Program Files (x86)\Sonos\Sonos.exe' "$T/etc-sg/autologon.conf" \
        && grep -qxF 'kiosk-args=--kiosk "x"' "$T/etc-sg/autologon.conf" && grep -qx 'kiosk-name=Sonos' "$T/etc-sg/autologon.conf" \
        && grep -qx 'user=bob' "$T/etc-sg/autologon.conf" && pass "the kiosk app (a Windows program) is kept for that account" || fail "kiosk: $r / $(cat "$T/etc-sg/autologon.conf")"
    cp "$T/etc-sg/autologon.conf" "$T/kiosk.before"
    r=$(ask kiosk Sonos 'C:\Sonos.exe' 'a
user=root' '' '')
    case "$(first "$r")" in "FAILED "*) cmp -s "$T/kiosk.before" "$T/etc-sg/autologon.conf" && pass "...no line can be slipped into it" || fail "changed by a refused request";; *) fail "accepted a line break: $r";; esac
    r=$(ask kiosk Both 'C:\a.exe' '' '' "$T/app.desktop")
    case "$(first "$r")" in "FAILED "*) pass "...one program, not two";; *) fail "accepted two: $r";; esac
    r=$(ask kiosk Shell 'C:\a.bat' '' '' '')
    case "$(first "$r")" in "FAILED "*) pass "...a program or a shortcut to one, not a script";; *) fail "accepted .bat: $r";; esac
    r=$(ask kiosk Gone '' '' '' "$T/none.desktop")
    case "$(first "$r")" in "FAILED "*) pass "...a Linux app that is not there is refused";; *) fail "accepted a missing .desktop: $r";; esac
    printf '[Desktop Entry]\nType=Application\nName=App\nExec=true\n' > "$T/app.desktop"
    r=$(ask kiosk App '' '' '' "$T/app.desktop")
    [ "$(first "$r")" = OK ] && grep -qx "kiosk-desktop=$T/app.desktop" "$T/etc-sg/autologon.conf" && ! grep -q '^kiosk-app=' "$T/etc-sg/autologon.conf" \
        && pass "a Linux app as the kiosk app (its .desktop file), replacing the Windows one" || fail "kiosk desktop: $r / $(cat "$T/etc-sg/autologon.conf")"
    r=$(ask kiosk '' '' '' '' '')
    [ "$(first "$r")" = OK ] && ! grep -q '^kiosk-' "$T/etc-sg/autologon.conf" && grep -qx 'user=bob' "$T/etc-sg/autologon.conf" \
        && pass "no kiosk app: removed, automatic sign-in stays" || fail "kiosk off: $r / $(cat "$T/etc-sg/autologon.conf")"
    r=$(ask kiosk App '' '' '' "$T/app.desktop")
    r=$(ask autologon carol)
    grep -qx 'user=carol' "$T/etc-sg/autologon.conf" && ! grep -q '^kiosk-' "$T/etc-sg/autologon.conf" \
        && [ "$(toml_get "$T/greetd.toml" | cut -d'|' -f1)" = carol ] \
        && pass "another account: its own sign-in, without bob's kiosk app" || fail "switch: $(cat "$T/etc-sg/autologon.conf")"
    for who in root sgsystem nosuch 'bob"'; do
        r=$(ask autologon "$who")
        case "$(first "$r")" in "FAILED "*) ;; *) fail "signed $who in automatically: $r";; esac
    done
    [ "$(toml_get "$T/greetd.toml" | cut -d'|' -f1)" = carol ] && pass "never a system account, an unknown one or a made-up name" || fail "refusals changed it"
    r=$(ask autologon '')
    [ "$(first "$r")" = OK ] && cmp -s "$T/greetd.toml" "$T/greetd.orig" && [ ! -e "$T/etc-sg/autologon.conf" ] \
        && pass "off: greetd's configuration exactly as before, nothing kept" || fail "off: $r / $(diff "$T/greetd.orig" "$T/greetd.toml")"
    r=$(ask kiosk App '' '' '' "$T/app.desktop")
    case "$(first "$r")" in "FAILED "*) [ ! -e "$T/etc-sg/autologon.conf" ] && pass "no kiosk app without automatic sign-in";; *) fail "kiosk without autologon: $r";; esac
    # an initial session somebody else configured is not ours to replace
    printf '\n[initial_session]\ncommand = "sway"\nuser = "john"\n' >> "$T/greetd.toml"; cp "$T/greetd.toml" "$T/greetd.foreign"
    r=$(ask autologon bob)
    case "$(first "$r")" in "FAILED "*) cmp -s "$T/greetd.toml" "$T/greetd.foreign" && pass "an initial session not ours is left alone (refused)";; *) fail "replaced a foreign initial session: $r";; esac
    cp "$T/greetd.orig" "$T/greetd.toml"
    # MUTANTS: no initial session written / turning it off leaves it
    autologon_checks "$ADMIND"
    [ "$K_ON $K_OFF" = "yes yes" ] && pass "(the mutants' baseline holds)" || fail "baseline: $K_ON $K_OFF"
    sed 's/"\[initial_session\]",/"[initial_sessions]",/' "$ADMIND" > "$T/mut-noinitial"
    autologon_checks "$T/mut-noinitial"
    [ "$K_ON" = no ] && pass "MUTANT AUTOLOGON_NOINITIAL (greetd never signs in) is caught" || fail "AUTOLOGON_NOINITIAL not detected"
    sed 's/^        greetd_autologon("")$/        pass/' "$ADMIND" > "$T/mut-nooff"
    autologon_checks "$T/mut-nooff"
    [ "$K_OFF" = no ] && pass "MUTANT AUTOLOGON_NOOFF (turning it off leaves it on) is caught" || fail "AUTOLOGON_NOOFF not detected"
else
    echo "SKIP  automatic sign-in: no tomllib (python3 < 3.11)"
fi

# --- what is not a request ---
r=$(ask reboot-now); case "$(first "$r")" in "FAILED Unknown"*) pass "refuses an unknown verb";; *) fail "unknown verb: $r";; esac
r=$(ask hostname a b); case "$(first "$r")" in "FAILED Malformed"*) pass "refuses the wrong number of fields";; *) fail "arity: $r";; esac
# ... into the RUNNING shared wineserver: its socket is under /tmp, so the
# service must not have a private /tmp (it had: the import went to a second
# server of its own, and SG Store said "restart, then install it again")
private_tmp() { grep -Eiq '^[[:space:]]*PrivateTmp[[:space:]]*=[[:space:]]*(yes|true|on|1|disconnected)' "$1"; }
private_tmp "$HERE/admin/sg-admind.service" && fail "sg-admind.service has a private /tmp: apt-install's registration misses the running wineserver" \
    || pass "sg-admind shares /tmp, so its registration reaches the running shared wineserver"
sed 's/^TimeoutStartSec=/PrivateTmp=yes\nTimeoutStartSec=/' "$HERE/admin/sg-admind.service" > "$T/mut-privtmp.service"
private_tmp "$T/mut-privtmp.service" && pass "MUTANT PRIVATETMP (the old unit) is caught" || fail "PRIVATETMP mutant not detected"

# ---- folder sharing (i0978): Advanced Sharing / NetShareAdd
mkdir -p "$T/samba" "$T/share dir"
printf '[global]\n   workgroup = WORKGROUP\n' > "$T/samba/smb.conf"
: > "$CALLS"
r=$(ask share-add Projects "$T/share dir" 'Team projects' 0 read)
c="$T/samba/stained-glass-shares.conf"
sect() { sed -n "/^\[$1\]/,/^\[/p" "$c"; }
[ "$(first "$r")" = OK ] && sect Projects | grep -qxF "   path = $T/share dir" && sect Projects | grep -qx '   read only = yes' \
    && sect Projects | grep -qx '   guest ok = no' && sect Projects | grep -qx '   comment = Team projects' \
    && pass "share-add: a section of its own (path, comment, Everyone read: read only, no guests)" || fail "share-add: $r / $(cat "$c" 2>/dev/null)"
grep -qxF "include = $c" "$T/samba/smb.conf" && grep -q '^\[global\]' "$T/samba/smb.conf" \
    && pass "...smb.conf includes it, the rest kept" || fail "smb.conf: $(cat "$T/samba/smb.conf")"
grep -q '^smbcontrol smbd reload-config' "$CALLS" && pass "...and smbd reloads its configuration" || fail "no reload: $(cat "$CALLS")"
r=$(ask share-add 'Hidden$' "$T/share dir" '' 5 full)
[ "$(first "$r")" = OK ] && sect 'Hidden\$' | grep -qx '   read only = no' && sect 'Hidden\$' | grep -qx '   max connections = 5' \
    && sect 'Hidden\$' | grep -qx '   browseable = no' \
    && pass "a hidden share (name\$), full control, five users at most" || fail "hidden: $r / $(cat "$c")"
[ "$(grep -c '^include = ' "$T/samba/smb.conf")" = 1 ] && pass "...the include is added once" || fail "include twice"
for bad in 'projects' 'a/b' 'homes' 'x%U' ''; do
    r=$(ask share-add "$bad" "$T/share dir" '' 0 read)
    case "$(first "$r")" in "FAILED "*) ;; *) fail "share-add accepted the name '$bad': $r";; esac
done
r=$(ask share-add Other "$T/nowhere" '' 0 read); case "$(first "$r")" in "FAILED The folder"*) ;; *) fail "shared a missing folder: $r";; esac
r=$(ask share-add Other "$T/share dir" 'a%Ub' 0 read); case "$(first "$r")" in "FAILED "*) ;; *) fail "accepted % in a comment: $r";; esac
r=$(ask share-add Other "$T/share dir" '' 0 write); case "$(first "$r")" in "FAILED "*) ;; *) fail "accepted permission write: $r";; esac
[ "$(grep -c '^\[' "$c")" = 2 ] && pass "refuses a name in use (any case), bad names, a missing folder, % and bad permissions" || fail "shares now: $(grep '^\[' "$c")"
# smbd not running (decide1): the first share starts File Sharing (sg-fileshare.service, smbd with
# our own configuration), the last one taken away stops it; without Samba it is refused as Windows
# refuses with the Server service stopped. (Mutants SG_MUTANT_SHARE_NO_START=1 and
# SG_MUTANT_FILESHARE_STAYS=1 sh test/admind-check.sh must fail here.)
cat > "$B/systemctl" <<EOF
#!/bin/sh
printf '%s %s |\n' systemctl "\$*" >> "$CALLS"
case "\$*" in
    "is-active --quiet sg-fileshare.service") [ -f "$T/fileshare-on" ] && exit 0; exit 3 ;;
    "enable --now sg-fileshare.service") : > "$T/fileshare-on" ;;
    "disable --now sg-fileshare.service") rm -f "$T/fileshare-on" ;;
    is-active*) exit 3 ;;
esac
exit 0
EOF
chmod +x "$B/systemctl"
export SG_ADMIN_FILESHARE_CONF="$T/samba/stained-glass-server.conf" SG_ADMIN_SMBD="$B/smbd" SG_ADMIN_NETWORK_USERS="$T/network-users" \
    SG_ADMIN_PAMCHECK="$B/pamcheck"
fs="$T/samba/stained-glass-server.conf"
printf '#!/bin/sh\nexit 0\n' > "$B/smbd"; chmod +x "$B/smbd"
: > "$CALLS"
r=$(ask share-add Third "$T/share dir" '' 0 read)
[ "$(first "$r")" = OK ] && grep -q '^\[Third\]' "$c" && grep -q '^systemctl enable --now sg-fileshare.service' "$CALLS" \
    && pass "smbd not running: the first share starts File Sharing (sg-fileshare.service), as Windows' Server service serves it" \
    || fail "server off: $r / $(cat "$CALLS")"
grep -qx '   map to guest = never' "$fs" && grep -qx '   restrict anonymous = 2' "$fs" && grep -qx '   load printers = no' "$fs" \
    && grep -qx '   smb ports = 445' "$fs" && grep -qx '   disable netbios = yes' "$fs" && grep -qxF "include = $c" "$fs" \
    && ! grep -q '^\[homes\]' "$fs" \
    && pass "...its configuration: no guests, no anonymous, no printers, no home folders, 445 only, our shares" \
    || fail "fileshare conf: $(cat "$fs" 2>/dev/null)"
grep -q '^systemctl reload sg-fileshare.service' "$CALLS" && pass "...and it is told to read the shares again" || fail "no fileshare reload: $(cat "$CALLS")"
r=$(ask share-remove projects)
[ "$(first "$r")" = OK ] && ! grep -q '^\[Projects\]' "$c" && grep -q '^\[Hidden\$\]' "$c" \
    && pass "share-remove takes the share away (any case), keeps the others" || fail "share-remove: $r / $(cat "$c")"
r=$(ask share-remove Projects); case "$(first "$r")" in "FAILED The share does not exist."*) pass "share-remove of no such share: \"The share does not exist.\"";; *) fail "remove twice: $r";; esac
ask share-remove 'Hidden$' >/dev/null
: > "$CALLS"
r=$(ask share-remove Third)
[ "$(first "$r")" = OK ] && grep -q '^systemctl disable --now sg-fileshare.service' "$CALLS" \
    && pass "the last share taken away stops File Sharing" || fail "fileshare stays: $r / $(cat "$CALLS")"
rm -f "$B/smbd"
r=$(ask share-add Fourth "$T/share dir" '' 0 read)
[ "$(first "$r")" = "FAILED File and printer sharing is turned off." ] && ! grep -q '^\[Fourth\]' "$c" \
    && pass "without smbd (Samba not installed) a share is refused: \"File and printer sharing is turned off.\"" || fail "no smbd: $r"
printf '#!/bin/sh\nexit 0\n' > "$B/smbd"; chmod +x "$B/smbd"

# network sign-in (decide1): an NT hash only for a person who turns it on with their password
cat > "$B/pamcheck" <<'EOS'
#!/bin/sh
in=$(tr '\0' ' ')
[ "$in" = "bob right-pw " ] && { echo OK; exit 0; }
echo "FAIL auth"; exit 1
EOS
cat > "$B/smbpasswd" <<EOF
#!/bin/sh
in=\$(tr '\n' ',')
printf 'smbpasswd %s | %s\n' "\$*" "\$in" >> "$CALLS"
EOF
chmod +x "$B/pamcheck" "$B/smbpasswd"
: > "$CALLS"
r=$(ask network-signin bob on wrong-pw)
[ "$(first "$r")" = "FAILED The password is incorrect." ] && ! grep -q '^smbpasswd' "$CALLS" && ! grep -qx bob "$T/network-users" 2>/dev/null \
    && pass "network sign-in with a wrong password: refused, no hash stored" || fail "wrong pw: $r / $(cat "$CALLS")"
r=$(ask network-signin bob on right-pw)
[ "$(first "$r")" = OK ] && grep -qF "smbpasswd -c $fs -s -a bob | right-pw,right-pw," "$CALLS" && grep -qx bob "$T/network-users" \
    && pass "network sign-in on: Samba keeps bob's NT hash (smbpasswd -a), bob is listed for Settings" || fail "on: $r / $(cat "$CALLS")"
grep -q 'right-pw\|wrong-pw' "$T/log" && fail "a network sign-in password reached the log" || pass "...its password is never logged"
: > "$CALLS"
r=$(ask user-password bob new-reset-pw)
grep -qF "smbpasswd -c $fs -s -a bob | new-reset-pw,new-reset-pw," "$CALLS" && pass "an administrator's reset: bob's network password follows" || fail "reset: $(cat "$CALLS")"
: > "$CALLS"
r=$(ask user-password carol other-pw)
! grep -q '^smbpasswd' "$CALLS" && pass "...nobody else gets one (carol never turned it on)" || fail "carol got a hash: $(cat "$CALLS")"
: > "$CALLS"
r=$(ask network-signin bob off '')
[ "$(first "$r")" = OK ] && grep -qF "smbpasswd -c $fs -x bob" "$CALLS" && ! grep -qx bob "$T/network-users" \
    && pass "network sign-in off: the hash is removed" || fail "off: $r / $(cat "$CALLS")"

# not SYSTEM's: the file's owner is checked
: > "$CALLS"
id=$(next_id); printf 'update-check\n' > "$S/requests/$id.req"
SG_ADMIN_SYSTEM_UID=12345 python3 "$ADMIND" 2>>"$T/log"
[ ! -e "$S/replies/$id.rep" ] && [ ! -s "$CALLS" ] && [ ! -e "$S/requests/$id.req" ] \
    && pass "ignores (and clears) a request not owned by SYSTEM" || fail "acted on a foreign request"
# a link is never followed
printf 'update-check\n' > "$T/elsewhere"
id=$(next_id); ln -s "$T/elsewhere" "$S/requests/$id.req"
python3 "$ADMIND" 2>>"$T/log"
[ ! -e "$S/replies/$id.rep" ] && [ ! -s "$CALLS" ] && pass "does not follow a symbolic link planted as a request" || fail "followed a link"

echo
if [ "$RC" -eq 0 ]; then echo "RESULT: PASS"; else echo "RESULT: FAIL"; fi
exit "$RC"
