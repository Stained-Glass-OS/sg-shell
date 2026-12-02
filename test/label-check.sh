#!/bin/sh
# Gate for sg-admind's label verb: File Explorer's Rename on a drive (wine-sg shell32, ledger
# i1317). Runs sg-admind unprivileged (SG_ADMIN_TEST=1) against its own spool with stand-ins for
# lsblk, fatlabel, exfatlabel, ntfslabel, e2label, btrfs and udevadm; it never touches a real disk.
# Only the label of the volume mounted exactly at a drive's root changes -- any local volume, the
# system's too (Windows lets an administrator rename C:) -- checked against its file system.
#   sh test/label-check.sh
# Mutant (must FAIL): SG_MUTANT_LABEL_FOLDER=1 (a folder of a volume taken for the volume).
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
ADMIND="$HERE/admin/sg-admind"
T=$(mktemp -d /var/tmp/sg-label-check.XXXXXX)
trap 'rm -rf "$T"' EXIT INT TERM
RC=0
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
command -v python3 >/dev/null || { echo "SKIP: no python3"; exit 77; }
S="$T/spool"; B="$T/bin"; CALLS="$T/calls"; D="$T/dev"; M="$T/mnt"
mkdir -p "$S/requests" "$S/replies" "$B" "$D" "$M/stick/photos" "$M/data" "$M/backup" "$M/card" "$M/big"
chmod 700 "$S/requests"
: > "$CALLS"
for n in sda2 sda3 sdb1 sdd1 sde1 mmcblk0p1 sdf1 vg-swap; do : > "$D/$n"; done
echo OLD > "$M/stick/.windows-label"
cat > "$T/lsblk.json" <<JSON
{"blockdevices": [
 {"name":"sda","path":"$D/sda","type":"disk","mountpoints":[null],"children":[
   {"name":"sda2","path":"$D/sda2","type":"part","fstype":"btrfs","label":null,"mountpoints":["/","/home"],"ro":false},
   {"name":"sda3","path":"$D/sda3","type":"part","fstype":"ntfs","label":"DATA","mountpoints":["$M/data"],"ro":false}]},
 {"name":"sdb","path":"$D/sdb","type":"disk","mountpoints":[null],"children":[
   {"name":"sdb1","path":"$D/sdb1","type":"part","fstype":"vfat","label":"OLDSTICK","mountpoints":["$M/stick"],"ro":false}]},
 {"name":"sdd","path":"$D/sdd","type":"disk","mountpoints":[null],"children":[
   {"name":"sdd1","path":"$D/sdd1","type":"part","fstype":"ext4","label":"backup","mountpoints":["$M/backup"],"ro":false}]},
 {"name":"sde","path":"$D/sde","type":"disk","mountpoints":[null],"children":[
   {"name":"sde1","path":"$D/sde1","type":"part","fstype":"exfat","label":"BIG","mountpoints":["$M/big"],"ro":false}]},
 {"name":"mmcblk0","path":"$D/mmcblk0","type":"disk","ro":true,"mountpoints":[null],"children":[
   {"name":"mmcblk0p1","path":"$D/mmcblk0p1","type":"part","fstype":"vfat","label":"CARD","mountpoints":["$M/card"],"ro":true}]},
 {"name":"sdf","path":"$D/sdf","type":"disk","mountpoints":[null],"children":[
   {"name":"sdf1","path":"$D/sdf1","type":"part","fstype":"LVM2_member","mountpoints":[null],
    "children":[{"name":"vg-swap","path":"$D/vg-swap","type":"lvm","fstype":"swap","mountpoints":["[SWAP]"]}]}]}
]}
JSON
printf '#!/bin/sh\ncat "%s"\n' "$T/lsblk.json" > "$B/lsblk"
for tool in fatlabel exfatlabel ntfslabel e2label btrfs udevadm; do
    printf '#!/bin/sh\nprintf "%%s %%s\\n" %s "$*" >> "%s"\n' "$tool" "$CALLS" > "$B/$tool"
done
chmod +x "$B/lsblk" "$B/fatlabel" "$B/exfatlabel" "$B/ntfslabel" "$B/e2label" "$B/btrfs" "$B/udevadm"
export SG_ADMIN_TEST=1 SG_ADMIN_SPOOL="$S" SG_ADMIN_PATH="$B" SG_ADMIN_SYSTEM_UID="$(id -u)" SG_ADMIN_DEV_DIR="$D"
next_id() { n=$(($(cat "$T/n" 2>/dev/null || echo 0) + 1)); echo "$n" > "$T/n"; printf '%016x' "$n"; }
ask() {
    id=$(next_id)
    printf '%s\n' "$@" > "$S/requests/.$id"
    mv "$S/requests/.$id" "$S/requests/$id.req"
    python3 "$ADMIND" 2>>"$T/log"
    cat "$S/replies/$id.rep" 2>/dev/null || echo "(no reply)"
}
first() { printf '%s\n' "$1" | head -1; }
oneline() { printf '%s' "$1" | tr '\n' '|'; }
mkdir -p "$T/dosdevices"
ln -s "$M/stick" "$T/dosdevices/e:"; ln -s "$M/stick/photos" "$T/dosdevices/p:"; ln -s / "$T/dosdevices/z:"

# --- a USB stick by its drive letter's link: FAT keeps it in capitals ---
: > "$CALLS"
r=$(ask label "$T/dosdevices/e:" 'my stick')
[ "$(oneline "$r")" = "OK|LABEL MY STICK" ] && grep -qx "fatlabel $D/sdb1 MY STICK" "$CALLS" \
    && pass "a FAT stick by its drive letter: fatlabel on the volume mounted there, in capitals" \
    || fail "stick: $(oneline "$r") calls $(oneline "$(cat "$CALLS")")"
grep -qx "udevadm trigger --action=change --settle $D/sdb1" "$CALLS" \
    && pass "...udev told, so udisks (and Wine's mount manager) read the new label" || fail "no udevadm: $(oneline "$(cat "$CALLS")")"
[ ! -e "$M/stick/.windows-label" ] && pass "...Wine's old .windows-label, which would hide it, removed" || fail ".windows-label still there"
ask label "$T/dosdevices/e:" '' >/dev/null
grep -qx "fatlabel -r $D/sdb1" "$CALLS" && pass "an empty label clears it" || fail "empty: $(oneline "$(cat "$CALLS")")"
# --- other file systems, the system's own volume too ---
: > "$CALLS"
r=$(ask label "$T/dosdevices/z:" 'System')
[ "$(first "$r")" = OK ] && grep -qx "btrfs filesystem label / System" "$CALLS" \
    && pass "the system's own volume (btrfs, by its mount point): an administrator may rename it, as C: on Windows" \
    || fail "system: $(oneline "$r")"
r=$(ask label "$M/data" 'Data Disk'); grep -qx "ntfslabel --force $D/sda3 Data Disk" "$CALLS" && pass "NTFS: ntfslabel" || fail "ntfs: $(oneline "$r")"
r=$(ask label "$M/backup" 'Backups'); grep -qx "e2label $D/sdd1 Backups" "$CALLS" && pass "ext4: e2label" || fail "ext4: $(oneline "$r")"
r=$(ask label "$M/big" 'Big Stick'); grep -qx "exfatlabel $D/sde1 Big Stick" "$CALLS" && pass "exFAT: exfatlabel" || fail "exfat: $(oneline "$r")"
# --- refused, with no tool run ---
: > "$CALLS"
r=$(ask label "$T/dosdevices/p:" 'X')
case "$(first "$r")" in "FAILED This drive cannot be renamed here"*) pass "a drive letter for a folder of a volume is not a volume" ;; *) fail "folder: $(oneline "$r")";; esac
r=$(ask label "$D/sdb1" 'X'); case "$(first "$r")" in "FAILED "*) pass "a device path is not a drive's root: refused" ;; *) fail "device path: $(oneline "$r")";; esac
r=$(ask label "/etc" 'X'); case "$(first "$r")" in "FAILED "*) pass "a system folder is refused" ;; *) fail "/etc: $(oneline "$r")";; esac
r=$(ask label "$M/card" 'X'); case "$(first "$r")" in "FAILED The disk is write-protected."*) pass "a write-protected card is refused" ;; *) fail "ro: $(oneline "$r")";; esac
for bad in 'A*B' 'A.B' 'TWELVECHARSX' "$(printf 'a\tb')" 'a/b'; do
    r=$(ask label "$T/dosdevices/e:" "$bad"); case "$(first "$r")" in "FAILED "*) ;; *) fail "accepted FAT label '$bad': $(oneline "$r")";; esac
done
r=$(ask label "$M/backup" 'seventeen chars x')
case "$(first "$r")" in "FAILED The volume label is too long"*) pass "ext4's 16-byte limit" ;; *) fail "long ext4: $(oneline "$r")";; esac
[ ! -s "$CALLS" ] && pass "...no tool ran for any refused request" || fail "a tool ran for a refused request: $(oneline "$(cat "$CALLS")")"
exit $RC
