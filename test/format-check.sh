#!/bin/sh
# Gate for sg-admind's format-check and format verbs: File Explorer's Format...
# (wine-sg SHFormatDrive, ledger i0931). Runs sg-admind unprivileged
# (SG_ADMIN_TEST=1) against its own spool with stand-ins for lsblk, mkfs,
# udisksctl, umount, mount, sfdisk, systemctl and udevadm; the "devices" are
# regular files in its own directory. It never touches a real disk.
#   sh test/format-check.sh
# Mutants (each must FAIL): SG_MUTANT_FORMAT_SYSTEM_DISK=1, SG_MUTANT_FORMAT_FAT32_ANY=1.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
ADMIND="$HERE/admin/sg-admind"
T=$(mktemp -d /var/tmp/sg-format-check.XXXXXX)
trap 'rm -rf "$T"' EXIT INT TERM
RC=0
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
command -v python3 >/dev/null || { echo "SKIP: no python3"; exit 77; }
S="$T/spool"; B="$T/bin"; CALLS="$T/calls"; D="$T/dev"
mkdir -p "$S/requests" "$S/replies" "$B" "$D"
chmod 700 "$S/requests"
: > "$CALLS"
# the "devices": a USB stick's partition (mounted by sg-automount), a superfloppy
# stick, a data disk's partition mounted in /mnt, the system disk's partitions,
# a write-protected card, a 64 GB stick, an LVM physical volume
for n in sdb1 sdc sdd1 sda1 sda2 sda3 mmcblk0p1 sde1 sdf1 loop0; do head -c 65536 /dev/zero > "$D/$n"; done
cat > "$T/lsblk.json" <<EOF
{"blockdevices": [
 {"name":"sda","path":"$D/sda","type":"disk","size":256060514304,"rm":false,"ro":false,"hotplug":false,"pttype":"gpt","mountpoints":[null],
  "children":[
   {"name":"sda1","path":"$D/sda1","type":"part","size":1073741824,"fstype":"vfat","label":null,"mountpoints":["/boot/efi"],"rm":false,"ro":false,"partn":1,"pttype":"gpt","parttype":"c12a7328-f81f-11d2-ba4b-00a0c93ec93b"},
   {"name":"sda2","path":"$D/sda2","type":"part","size":200000000000,"fstype":"btrfs","label":null,"mountpoints":["/","/home"],"rm":false,"ro":false,"partn":2,"pttype":"gpt","parttype":"0fc63daf-8483-4772-8e79-3d69d8477de4"},
   {"name":"sda3","path":"$D/sda3","type":"part","size":50000000000,"fstype":"ntfs","label":"DATA","mountpoints":["/media/stained-glass/DATA"],"rm":false,"ro":false,"partn":3,"pttype":"gpt","parttype":"ebd0a0a2-b9e5-4433-87c0-68b6b72699c7"}]},
 {"name":"sdb","path":"$D/sdb","type":"disk","size":16000000000,"rm":true,"ro":false,"hotplug":true,"pttype":"dos","mountpoints":[null],
  "children":[
   {"name":"sdb1","path":"$D/sdb1","type":"part","size":16000000000,"fstype":"vfat","label":"OLDSTICK","mountpoints":["/media/OLDSTICK"],"rm":true,"ro":false,"partn":1,"pttype":"dos","parttype":"0x83"}]},
 {"name":"sdc","path":"$D/sdc","type":"disk","size":8000000000,"fstype":"vfat","label":"FLOPPY","rm":true,"ro":false,"hotplug":true,"pttype":null,"mountpoints":[null]},
 {"name":"sdd","path":"$D/sdd","type":"disk","size":500000000000,"rm":false,"ro":false,"hotplug":false,"pttype":"gpt","mountpoints":[null],
  "children":[
   {"name":"sdd1","path":"$D/sdd1","type":"part","size":65536,"fstype":"ext4","label":"backup","mountpoints":["/mnt/backup"],"rm":false,"ro":false,"partn":1,"pttype":"gpt","parttype":"0fc63daf-8483-4772-8e79-3d69d8477de4"}]},
 {"name":"mmcblk0","path":"$D/mmcblk0","type":"disk","size":32000000000,"rm":true,"ro":true,"hotplug":false,"pttype":"dos","mountpoints":[null],
  "children":[
   {"name":"mmcblk0p1","path":"$D/mmcblk0p1","type":"part","size":32000000000,"fstype":"vfat","label":"CARD","mountpoints":[null],"rm":true,"ro":true,"partn":1,"pttype":"dos","parttype":"0x0c"}]},
 {"name":"sde","path":"$D/sde","type":"disk","size":64000000000,"rm":true,"ro":false,"hotplug":true,"pttype":"dos","mountpoints":[null],
  "children":[
   {"name":"sde1","path":"$D/sde1","type":"part","size":64000000000,"fstype":"exfat","label":"BIG","mountpoints":[null],"rm":true,"ro":false,"partn":1,"pttype":"dos","parttype":"0x07"}]},
 {"name":"sdf","path":"$D/sdf","type":"disk","size":1000000000,"rm":false,"ro":false,"hotplug":false,"pttype":"gpt","mountpoints":[null],
  "children":[
   {"name":"sdf1","path":"$D/sdf1","type":"part","size":1000000000,"fstype":"LVM2_member","label":null,"mountpoints":[null],"rm":false,"ro":false,"partn":1,"pttype":"gpt","parttype":"e6d6d379-f507-44c2-a23c-238f2a3df928",
    "children":[{"name":"vg-swap","path":"$D/vg-swap","type":"lvm","size":1000000000,"fstype":"swap","mountpoints":["[SWAP]"]}]}]},
 {"name":"loop0","path":"$D/loop0","type":"loop","size":65536,"fstype":"vfat","label":"LOOPY","rm":false,"ro":false,"hotplug":false,"pttype":null,"mountpoints":["/media/stained-glass/LOOPY"]}
]}
EOF
cat > "$B/lsblk" <<EOF
#!/bin/sh
cat "$T/lsblk.json"
EOF
for tool in mkfs.vfat mkfs.exfat mkfs.ntfs udisksctl umount mount sfdisk systemctl udevadm; do
    cat > "$B/$tool" <<EOF
#!/bin/sh
printf '%s %s\n' "$tool" "\$*" >> "$CALLS"
EOF
done
chmod +x "$B"/*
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

# --- format-check: what the dialog shows ---
r=$(ask format-check "$D/sdb1")
[ "$(oneline "$r")" = "OK|DEVICE $D/sdb1|SIZE 16000000000|FS vfat|LABEL OLDSTICK|REMOVABLE 1|AVAILABLE FAT32 exFAT NTFS" ] \
    && pass "format-check: a USB stick's partition -- its size, file system, label, removable, the file systems offered" \
    || fail "format-check sdb1: $(oneline "$r")"
rm "$B/mkfs.ntfs"
r=$(ask format-check "$D/sdc")
[ "$(oneline "$r")" = "OK|DEVICE $D/sdc|SIZE 8000000000|FS vfat|LABEL FLOPPY|REMOVABLE 1|AVAILABLE FAT32 exFAT" ] \
    && pass "format-check: a stick with no partitions; NTFS offered only when mkfs.ntfs is there" || fail "format-check sdc: $(oneline "$r")"
printf '#!/bin/sh\nprintf "%%s %%s\\n" mkfs.ntfs "$*" >> "%s"\n' "$CALLS" > "$B/mkfs.ntfs"; chmod +x "$B/mkfs.ntfs"
# --- by a drive's root: File Explorer passes the Unix path of the letter (a link to the mount) ---
mkdir -p "$T/dosdevices"; ln -s /media/OLDSTICK "$T/dosdevices/e:"; ln -s / "$T/dosdevices/z:"; ln -s /media/OLDSTICK/photos "$T/dosdevices/p:"
r=$(ask format-check "$T/dosdevices/e:")
[ "$(first "$r")" = OK ] && printf '%s\n' "$r" | grep -qx "DEVICE $D/sdb1" && pass "format-check by a drive letter's link: the volume mounted there (sdb1)" || fail "by letter: $(oneline "$r")"
r=$(ask format-check "$T/dosdevices/z:")
case "$(first "$r")" in "FAILED SYSTEM"*) pass "Z: (the Linux root) by its link: the system's" ;; *) fail "z: $(oneline "$r")";; esac
r=$(ask format-check "$T/dosdevices/p:")
case "$(first "$r")" in "FAILED This drive is a folder of another drive"*) pass "a letter for a folder of a volume is not a volume" ;; *) fail "folder letter: $(oneline "$r")";; esac
r=$(ask format-check "/var/lib/stained-glass/prefix/drive_c")
case "$(first "$r")" in "FAILED SYSTEM"*) pass "C: (a folder on the root file system): the system's" ;; *) fail "c: $(oneline "$r")";; esac
# --- the system's own disk, never ---
: > "$CALLS"
for dev in sda2 sda3 sda1 sdf1; do
    r=$(ask format-check "$D/$dev")
    case "$(first "$r")" in "FAILED "*) ;; *) fail "format-check accepted $dev: $(oneline "$r")";; esac
    r=$(ask format "$D/$dev" exFAT X 1 0)
    case "$(first "$r")" in "FAILED "*) ;; *) fail "formatted $dev: $(oneline "$r")";; esac
done
r=$(ask format "$D/sda3" NTFS DATA 1 0)
case "$(first "$r")" in "FAILED SYSTEM You can't format this volume"*) pass "a volume of the system disk (even one under /media): \"You can't format this volume\"" ;;
    *) fail "system disk's data partition: $(oneline "$r")";; esac
r=$(ask format "$D/sdf1" NTFS X 1 0)
case "$(first "$r")" in "FAILED SYSTEM"*) pass "a disk holding swap (inside LVM) is the system's" ;; *) fail "swap disk: $(oneline "$r")";; esac
[ ! -s "$CALLS" ] && pass "...and no tool was run for any of the system disk's volumes" || fail "a tool ran for the system disk: $(cat "$CALLS")"
# --- refused: write-protected, a disk with partitions, not a device, a path outside /dev ---
r=$(ask format "$D/mmcblk0p1" FAT32 X 1 0); case "$(first "$r")" in "FAILED The disk is write-protected."*) pass "a write-protected card is refused" ;; *) fail "ro: $(oneline "$r")";; esac
r=$(ask format "$D/sdb" FAT32 X 1 0); case "$(first "$r")" in "FAILED "*) pass "a whole disk holding partitions is refused" ;; *) fail "whole disk: $(oneline "$r")";; esac
r=$(ask format "$D/../dev/sdb1" FAT32 X 1 0); case "$(first "$r")" in "FAILED The drive is not valid."*) pass "a device path with .. is refused" ;; *) fail "dotdot: $(oneline "$r")";; esac
r=$(ask format "/etc/passwd" FAT32 X 1 0); case "$(first "$r")" in "FAILED "*) pass "a file of the system's is refused" ;; *) fail "passwd: $(oneline "$r")";; esac
ln -s "$D/sdb1" "$D/sdlink"
r=$(ask format "$D/sdlink" FAT32 X 1 0); case "$(first "$r")" in "FAILED The drive is not valid."*) pass "a symbolic link is not followed" ;; *) fail "link: $(oneline "$r")";; esac
# --- validation of the dialog's choices ---
: > "$CALLS"
for bad in "ext4 X 1 0" "FAT32 X 2 0" "FAT32 X 1 3000" "FAT32 X 1 65536" "FAT32 TOOLONGLABEL 1 0" "FAT32 A*B 1 0" "FAT32 A.B 1 0" "NTFS A/B 1 0"; do
    set -- $bad
    r=$(ask format "$D/sdb1" "$1" "$2" "$3" "$4")
    case "$(first "$r")" in "FAILED "*) ;; *) fail "accepted '$bad': $(oneline "$r")";; esac
done
r=$(ask format "$D/sdb1" exFAT "$(printf 'a\tb')" 1 0); case "$(first "$r")" in "FAILED "*) ;; *) fail "accepted a control character in a label";; esac
r=$(ask format "$D/sde1" FAT32 BIG 1 0)
case "$(first "$r")" in "FAILED FAT32 is offered for volumes of up to 32 GB"*) pass "FAT32 refused on a 64 GB stick, as Windows' dialog offers it only up to 32 GB" ;; *) fail "fat32 64G: $(oneline "$r")";; esac
[ ! -s "$CALLS" ] && pass "bad choices refused before any tool runs" || fail "a tool ran for a bad choice: $(cat "$CALLS")"
# --- a quick format of a mounted stick ---
: > "$CALLS"
r=$(ask format "$T/dosdevices/e:" FAT32 'my stick' 1 4096)
calls=$(oneline "$(cat "$CALLS")")
want="udisksctl unmount --no-user-interaction -b $D/sdb1|mkfs.vfat -F 32 -I -S 512 -s 8 -n MY STICK $D/sdb1|sfdisk --no-reread --part-type $D/sdb 1 0c|udevadm settle --timeout=10|systemctl --no-block start sg-automount@sdb1.service"
[ "$(oneline "$r")" = "OK|FS FAT32|LABEL MY STICK" ] && [ "$calls" = "$want" ] \
    && pass "quick FAT32: unmounted, mkfs.vfat (4096-byte clusters, the label in capitals), partition typed 0c for Windows, mounted again by sg-automount" \
    || fail "quick fat32: $(oneline "$r") / $calls"
grep -q "formatting $D/sdb1 as FAT32" "$T/log" && pass "...and logged" || fail "not logged"
# --- busy: neither udisks nor umount can let go ---
printf '#!/bin/sh\nexit 1\n' > "$B/udisksctl"; printf '#!/bin/sh\nexit 32\n' > "$B/umount"
: > "$CALLS"
r=$(ask format "$D/sdb1" exFAT X 1 0)
case "$(first "$r")" in "FAILED The drive is in use."*) ;; *) fail "busy: $(oneline "$r")";; esac
! grep -q mkfs "$CALLS" && pass "a volume that cannot be unmounted is not formatted (\"The drive is in use.\")" || fail "busy formatted: $(cat "$CALLS")"
for tool in udisksctl umount; do printf '#!/bin/sh\nprintf "%%s %%s\\n" %s "$*" >> "%s"\n' "$tool" "$CALLS" > "$B/$tool"; chmod +x "$B/$tool"; done
# --- a full format: zeros on every byte first; a data disk mounted in /mnt comes back there ---
head -c 65536 /dev/urandom > "$D/sdd1"
: > "$CALLS"
r=$(ask format "$D/sdd1" NTFS Backup 0 0)
calls=$(oneline "$(cat "$CALLS")")
zeros=$(tr -d '\0' < "$D/sdd1" | wc -c)
case "$calls" in "udisksctl unmount --no-user-interaction -b $D/sdd1|mkfs.ntfs -f -F -L Backup $D/sdd1|sfdisk --no-reread --part-type $D/sdd 1 ebd0a0a2-b9e5-4433-87c0-68b6b72699c7|udevadm settle --timeout=10|mount "*"$D/sdd1 /mnt/backup")
    [ "$(first "$r")" = OK ] && [ "$zeros" = 0 ] && pass "full NTFS: every byte zeroed, then mkfs.ntfs; GPT basic data type; mounted again at /mnt/backup (its drive letter's target)" \
        || fail "full: $r zeros-left=$zeros" ;;
    *) fail "full ntfs calls: $calls" ;;
esac
# --- a loop device (the VM's test drive) and the progress file ---
: > "$CALLS"
r=$(ask format "$D/loop0" exFAT Loopy 1 0)
[ "$(first "$r")" = OK ] && grep -qx "mkfs.exfat -L Loopy $D/loop0" "$CALLS" && ! grep -q sfdisk "$CALLS" \
    && pass "exFAT on a loop device: mkfs.exfat, no partition table touched" || fail "loop: $(oneline "$r") / $(cat "$CALLS")"
ls "$S/replies"/*.progress >/dev/null 2>&1 && fail "a progress file was left behind" || pass "no progress file left after the answer"
echo
if [ "$RC" -eq 0 ]; then echo "RESULT: PASS"; else echo "RESULT: FAIL"; fi
exit "$RC"
