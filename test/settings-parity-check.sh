#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate for the Settings and Control Panel parity walk (settings1, 2026-11-28):
#
#   - control.exe: Windows 10's applets open their pages, not a category --
#     (mmsys.cpl: the classic Sound dialog, test/classic-check.sh), main.cpl / "control mouse" Mouse, "control keyboard"
#     Typing, powercfg.cpl Power & sleep, intl.cpl / Microsoft.RegionAndLanguage
#     Region, hdwwiz.cpl / Microsoft.DeviceManager Device Manager, and the
#     canonical names programs pass (Microsoft.Sound, Microsoft.Mouse, ...)
#   - Region: choosing another regional format rewrites the format's values
#     where Windows keeps them (sShortDate, sTimeFormat ...), and "Change data
#     formats" sets a 24-hour short time for English (United States) -- what
#     the person chose, in Control Panel\International
#   - Mouse: the cursor speed reaches the compositor (sg-settingsctl input
#     speed mouse N) as well as SPI_SETMOUSESPEED
#   - Typing: the repeat delay and rate reach the compositor (input repeat)
#   - Touchpad (ms-settings:devices-touchpad): its page; tapping to click is
#     the compositor's (input touchpad tap no)
#   - Storage Sense: the switch makes it run at sign-in; Clean now removes day-old
#     temporary files and asks for the Recycle Bin's old items
#
# Mutants (make test-settings-parity): CONTROL_APPLETS_CATEGORY,
# REGION_KEEP_OLD_VALUES, REGION_FORMAT_NOOP, SPEED_WINDOWS_ONLY, SPEED_ON_RELEASE, SPEED_FROM_SPI (GitHub #31),
# REPEAT_WINDOWS_ONLY, TOUCHPAD_TAP_NOOP, SENSE_NOOP, and (settings2) SENDER_NOOP, BATTERY_AS_AC,
# SWAP_WINDOWS_ONLY, SENSE_SIGNIN_ONLY each fail it.
#   - (settings2) Notifications' senders and their sound; Power & sleep's On battery power timers;
#     Mouse's primary button for every program; Storage Sense on its schedule
# Needs wine-sg, Xvfb, xdotool; skips (77) without them. SG_SETTINGS_EXE runs
# another build; SG_WINE_DIR another Wine.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
RC=0; DPY="${SG_PARITY_DPY:-127}"; XP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }

for need in Xvfb xdotool; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }

T=$(mktemp -d /var/tmp/sg-settings-parity.XXXXXX); chmod 755 "$T"
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null
    sg_kill_prefix "$T/pfx" 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; [ "${KEEP:-0}" = 1 ] && echo "kept $T" || rm -rf "$T"
}
trap cleanup EXIT INT TERM

Xvfb ":$DPY" -screen 0 1024x768x24 -nolisten tcp >/dev/null 2>&1 & XP=$!
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=' WINEDEBUG=-all
export PATH="$WINE_DIR/bin:$PATH" LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8
wine wineboot --init >/dev/null 2>&1; wineserver -w
cp "$EXE" "$T/sg-settings64.exe"
reg() { wine reg add "$@" /f >/dev/null 2>&1; }
regq() { wine reg query "$1" /v "$2" 2>/dev/null | tr -d '\r' | awk -v v="$2" '$1 == v { $1 = ""; $2 = ""; sub(/^ +/, ""); print }'; }
INTL='HKCU\Control Panel\International'
reg 'HKCU\Software\Wine\Explorer' /v Desktop /d shell
reg 'HKCU\Software\Wine\Explorer\Desktops' /v shell /d 1024x768
winexe=$(wine winepath -w "$T/sg-settings64.exe" 2>/dev/null | tr -d '\r')
esc=$(printf '%s' "$winexe" | sed 's/\\/\\\\\\\\/g')
sed "s|Z:\\\\\\\\usr\\\\\\\\libexec\\\\\\\\stained-glass\\\\\\\\shell\\\\\\\\sg-settings64.exe|$esc|g" \
    "$HERE/defaults/65-sg-settings.reg" > "$T/settings.reg"
wine reg import "$(wine winepath -w "$T/settings.reg" | tr -d '\r')" >/dev/null 2>&1
wineserver -w

# the native half: a stand-in sg-settingsctl that logs what it is asked
CTL="$T/sg-settingsctl"; LOG="$T/ctl.log"; : > "$LOG"
cat > "$CTL" <<EOF
#!/bin/sh
out=""; args=""
while [ \$# -gt 0 ]; do
    case "\$1" in --out) out="\$2"; shift 2 ;; *) args="\$args \$1"; shift ;; esac
done
echo "\${args# }" >> "$LOG"
set -- \$args
{
case "\$1" in
storage) printf 'TRASHED 2\t200\n'; echo OK ;;
power) printf 'POWER 10\t0\tyes\tno\t5\t15\tyes\tyes\n'; echo OK ;;
input) [ \$# -eq 1 ] && printf 'SCROLL mouse\tno\nSCROLL touchpad\tno\nSPEED mouse\t%s\nSPEED touchpad\t10\nTOUCHPAD yes\tyes\tyes\tyes\tyes\tyes\nREPEAT 600\t25\n' "\$(cat "$T/mouse-speed" 2>/dev/null || echo 10)"
       [ "\$2" = speed ] && [ "\$3" = mouse ] && { sleep 0.3; echo "\$4" > "$T/mouse-speed"; }; echo OK ;;
*) echo OK ;;
esac
} > "\$out.part"
mv "\$out.part" "\$out"
EOF
chmod 755 "$CTL"
export SG_SETTINGSCTL="$CTL"

# ---- control.exe's applets --------------------------------------------------------------
# (Settings' own --resolve is its URIs; the Control Panel's is the same program
# called sg-control: a copy by that name)
cp "$EXE" "$T/sg-control64.exe"
cres() { wine "$T/sg-control64.exe" --resolve "$1" 2>/dev/null </dev/null | tr -d '\r'; }
ok=1
for pair in 'main.cpl=settings=ms-settings:mousetouchpad' \
            'mouse=settings=ms-settings:mousetouchpad' 'keyboard=settings=ms-settings:typing' \
            'powercfg.cpl=settings=ms-settings:powersleep' 'intl.cpl=settings=ms-settings:regionformatting' \
            'international=settings=ms-settings:regionformatting' \
            'Microsoft.RegionAndLanguage=settings=ms-settings:regionformatting' \
            'hdwwiz.cpl=settings=devmgmt.msc' 'Microsoft.DeviceManager=settings=devmgmt.msc' \
            'Microsoft.Mouse=settings=ms-settings:mousetouchpad' \
            'Microsoft.Keyboard=settings=ms-settings:typing' 'Microsoft.PowerOptions=settings=ms-settings:powersleep' \
            'Microsoft.DefaultPrograms=settings=ms-settings:defaultapps' 'Microsoft.AutoPlay=settings=ms-settings:autoplay' \
            'appwiz.cpl=page=Programs and Features'; do
    a=${pair%%=*}; w=${pair#*=}
    got=$(cres "$a")
    [ "$got" = "$w" ] || { ok=0; fail "control $a -> '$got', want $w"; }
done
[ $ok = 1 ] && pass "control.exe: Sound, Mouse, Keyboard, Power Options, Region and Device Manager open their own pages"
out=$(wine "$T/sg-control64.exe" --dump items 2>/dev/null </dev/null | tr -d '\r')
for item in Sound Mouse Keyboard Region 'Device Manager' 'Default Programs' AutoPlay; do
    echo "$out" | grep -qx "item=$item" || { fail "All Control Panel Items has no $item"; ok=0; }
done
[ $ok = 1 ] && pass "All Control Panel Items lists Sound, Mouse, Keyboard, Region, Device Manager, Default Programs, AutoPlay"

# ---- the Settings window ------------------------------------------------------------------
WINEDEBUG=trace+explorer wine explorer /desktop=shell,1024x768 > "$T/explorer.out" 2>&1 &
i=0; while ! grep -q 'desktop message loop starting' "$T/explorer.out" 2>/dev/null && [ $i -lt 60 ]; do sleep 0.5; i=$((i + 1)); done
DUMP="$T/settings.dump"
export SG_SETTINGS_DUMP="$(wine winepath -w "$DUMP" | tr -d '\r')"
D() { tr -d '\r' < "$DUMP" 2>/dev/null | sed "s/^\xEF\xBB\xBF//" | sed -n "s/^$1 //p" | head -1; }
has() { tr -d '\r' < "$DUMP" 2>/dev/null | grep -qF -- "$1"; }
page_is() {
    i=0
    while [ "$(D page)" != "$1" ] && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
    if [ "$(D page)" = "$1" ]; then pass "$2: the page is $1"; else fail "$2: the page is '$(D page)', want '$1'"; return 1; fi
}
at() {   # the screen centre of the page's control of class $1 whose text is $2
    tr -d '\r' < "$DUMP" | grep "^control $1 " | grep -F -- ": $2" | head -1 | sed -n 's/.* at=\([0-9-]*\),\([0-9-]*\).*/\1 \2/p'
}
click_at() { xdotool mousemove "$1" "$2" click 1; sleep 0.8; }
# a drop-down list chosen from with the keyboard: opened by the click, closed
# again (the pointer over the open list would pick what is under it), then the key
pick() { click_at "$1" "$2"; xdotool key Escape; sleep 0.3; xdotool key "$3"; sleep 2; }
waitlog() { i=0; while ! grep -q "$1" "$LOG" && [ $i -lt 30 ]; do sleep 0.2; i=$((i + 1)); done; grep -q "$1" "$LOG"; }

# Region: another format rewrites the format's values
reg "$INTL" /v sShortDate /d 'yy.M.d'          # something left over from a customised format
wine start ms-settings:regionformatting >/dev/null 2>&1
i=0; while [ ! -s "$DUMP" ] && [ $i -lt 60 ]; do sleep 0.5; i=$((i + 1)); done
page_is Region "ms-settings:regionformatting"
sleep 0.5
set -- $(tr -d '\r' < "$DUMP" | grep '^control ComboBox ' | sed -n '2s/.* at=\([0-9-]*\),\([0-9-]*\).*/\1 \2/p')
cur=$(tr -d '\r' < "$DUMP" | grep '^control ComboBox ' | sed -n '2s/.*: //p')
if [ $# -eq 2 ]; then
    pick "$1" "$2" End      # the last format in the list
    # what the page shows at once (the dump is written as the page is built again,
    # before any other program starts: a new Wine process regenerates the values
    # itself, wine-sg 0168, which would hide a Settings that left the old ones)
    old_sample=$(date +%y.%-m.%-d)
    has "text $old_sample" && fail "Region still shows the old format's short date ($old_sample) after choosing another" \
        || pass "Region shows the new format's data at once (not the old short date $old_sample)"
    new=$(regq "$INTL" LocaleName); sd=$(regq "$INTL" sShortDate); tf=$(regq "$INTL" sTimeFormat); fl=$(regq "$INTL" sg-FormatLocale)
    if [ -n "$new" ] && [ "$new" != en-US ] && [ "$sd" != 'yy.M.d' ] && [ -n "$tf" ] && [ "$fl" = "$new" ]; then
        pass "another regional format ($cur -> $new) rewrites its values: sShortDate $sd, sTimeFormat $tf"
    else fail "the format's values after choosing '$new': sShortDate '$sd' sTimeFormat '$tf' sg-FormatLocale '$fl'"; fi
else fail "no Regional format list on Region"; fi
# back to English (United States), as a new profile has it
reg "$INTL" /v LocaleName /d en-US; reg "$INTL" /v sg-FormatLocale /d en-US
for v in sShortDate sLongDate sShortTime sTimeFormat iFirstDayOfWeek; do wine reg delete "$INTL" /v $v /f >/dev/null 2>&1; done
wine start ms-settings:regionformatting >/dev/null 2>&1; sleep 1

# Change data formats: a 24-hour short time for English (United States)
set -- $(at SgSetLink 'Change data formats')
[ $# -eq 2 ] || set -- $(tr -d '\r' < "$DUMP" | grep '^control .*: Change data formats' | head -1 | sed -n 's/.* at=\([0-9-]*\),\([0-9-]*\).*/\1 \2/p')
if [ $# -eq 2 ]; then click_at "$1" "$2"; else fail "no Change data formats link: $(tr -d '\r' < "$DUMP" | grep '^control ' | tr '\n' '|')"; fi
page_is "Change data formats" "Region > Change data formats"
sleep 0.5
stime=$(tr -d '\r' < "$DUMP" | grep '^control ComboBox ' | sed -n '5p')
set -- $(echo "$stime" | sed -n 's/.* at=\([0-9-]*\),\([0-9-]*\).*/\1 \2/p')
before=$(regq "$INTL" sShortTime)
if [ $# -eq 2 ]; then
    pick "$1" "$2" Down     # after English's own h:mm tt: HH:mm
    after=$(regq "$INTL" sShortTime)
    [ "$after" = HH:mm ] && pass "Change data formats: the 24-hour short time is chosen and kept (sShortTime $after)" \
        || fail "Change data formats: the short time is '$after' (was '$before'), want HH:mm: $(tr -d '\r' < "$DUMP" | grep '^items 2004')"
    items=$(tr -d '\r' < "$DUMP" | grep '^items 2002: ')
    case "$items" in *-??-??*) pass "Short date offers ISO 8601 (yyyy-MM-dd): $items" ;; *) fail "no ISO short date: $items" ;; esac
else fail "no Short time list: $(tr -d '\r' < "$DUMP" | grep '^control ComboBox ' | tr '\n' '|')"; fi

# Mouse: the cursor speed reaches the compositor
wine start ms-settings:mousetouchpad >/dev/null 2>&1
page_is Mouse "ms-settings:mousetouchpad"
sleep 0.5
set -- $(tr -d '\r' < "$DUMP" | grep '^control msctls_trackbar32 ' | head -1 | sed -n 's/.* at=\([0-9]*\),\([0-9]*\).*/\1 \2/p')
if [ $# -eq 2 ]; then
    : > "$LOG"; click_at "$1" "$2"; xdotool key Home; sleep 0.8; xdotool key Right Right; sleep 1.2
    waitlog '^input speed mouse 3$' && pass "Mouse: the cursor speed reaches the compositor (input speed mouse 3)" \
        || fail "cursor speed: sg-settingsctl heard $(tr '\n' '|' < "$LOG")"
else fail "no Cursor speed slider"; fi
# (GitHub #31) the speed follows the slider while it is held, not only once it is let go: the
# channel held down right of the thumb pages it along; and the page opens at the speed the
# pointer has (the compositor's), though Windows' value is lost (MouseSensitivity 0: Wine kept
# SPI_SETMOUSESPEED's as 0 until wine-sg 8353) -- the slider opened at the far left
set -- $(tr -d '\r' < "$DUMP" | grep '^control msctls_trackbar32 ' | head -1 | sed -n 's/.* at=\([0-9]*\),\([0-9]*\).*/\1 \2/p')
if [ $# -eq 2 ]; then
    : > "$LOG"; xdotool mousemove "$(( $1 + 70 ))" "$2" mousedown 1; sleep 1.5
    grep -q '^input speed mouse ' "$LOG" && pass "Mouse: the cursor speed follows the slider while it is held ($(grep -c '^input speed mouse ' "$LOG") changes before it is let go)" \
        || fail "Mouse: nothing reached the compositor while the slider was held: $(tr '\n' '|' < "$LOG")"
    xdotool mouseup 1; sleep 1.5
    # the pointer's speed as the compositor has it, which Windows' value no longer says
    SP=17; echo $SP > "$T/mouse-speed"
    reg 'HKCU\Control Panel\Mouse' /v MouseSensitivity /d 0
    wine start ms-settings:typing >/dev/null 2>&1; page_is Typing "ms-settings:typing (away from Mouse)" >/dev/null
    wine start ms-settings:mousetouchpad >/dev/null 2>&1; page_is Mouse "ms-settings:mousetouchpad (opened again)" >/dev/null
    sleep 0.5
    got=$(tr -d '\r' < "$DUMP" | grep '^control msctls_trackbar32 ' | head -1 | sed -n 's/.* state=\([0-9-]*\).*/\1/p')
    [ "$got" = "$SP" ] && pass "Mouse: opened again, the slider is at the pointer's speed ($got)" \
        || fail "Mouse: opened again, the slider is at '$got', the pointer's speed is '$SP'"
fi

# Typing: the repeat delay reaches the compositor
wine start ms-settings:typing >/dev/null 2>&1
page_is Typing "ms-settings:typing"
sleep 0.5
set -- $(tr -d '\r' < "$DUMP" | grep '^control msctls_trackbar32 ' | head -1 | sed -n 's/.* at=\([0-9]*\),\([0-9]*\).*/\1 \2/p')
if [ $# -eq 2 ]; then
    : > "$LOG"; click_at "$1" "$2"; xdotool key End; sleep 1.2      # the shortest delay (Windows' 0: 250 ms)
    waitlog '^input repeat 250 ' && pass "Typing: the repeat delay reaches the compositor ($(grep '^input repeat' "$LOG" | tail -1))" \
        || fail "repeat delay: sg-settingsctl heard $(tr '\n' '|' < "$LOG")"
else fail "no Repeat delay slider"; fi

# Touchpad: its page, and tapping to click is the compositor's
wine start ms-settings:devices-touchpad >/dev/null 2>&1
page_is Touchpad "ms-settings:devices-touchpad"
sleep 0.5
has 'Tap with a single finger to single-click' && has 'Drag two fingers to scroll' \
    && pass "Touchpad: Windows 10's taps and scrolling" || fail "Touchpad page: $(tr -d '\r' < "$DUMP" | grep '^control ' | tr '\n' '|')"
set -- $(tr -d '\r' < "$DUMP" | grep '^control ' | grep -F ': Tap with a single finger to single-click' | head -1 | sed -n 's/.* at=\([0-9-]*\),\([0-9-]*\).*/\1 \2/p')
if [ $# -eq 2 ]; then
    : > "$LOG"; xdotool mousemove "$(( $1 - 150 ))" "$2" click 1; sleep 1
    waitlog '^input touchpad tap no$' && pass "Touchpad: turning tapping off tells the compositor (input touchpad tap no)" \
        || { : > "$LOG"; click_at "$1" "$2"; waitlog '^input touchpad tap no$' && pass "Touchpad: turning tapping off tells the compositor" \
             || fail "tap: sg-settingsctl heard $(tr '\n' '|' < "$LOG")"; }
else fail "no tap check box"; fi
import -window root "$HERE/build/settings-parity-touchpad.png" 2>/dev/null

# Storage Sense: the switch starts it at sign-in (the Run key); Clean now removes
# temporary files nothing wrote for a day (not newer ones) and asks for the
# Recycle Bin's old items (sg-settingsctl storage trash 30)
TMPD=$(ls -d "$WINEPREFIX"/drive_c/users/*/AppData/Local/Temp 2>/dev/null | head -1)
mkdir -p "$TMPD"; echo old > "$TMPD/sg-old.tmp"; touch -d '3 days ago' "$TMPD/sg-old.tmp"; echo new > "$TMPD/sg-new.tmp"
wine start ms-settings:storagesense >/dev/null 2>&1
page_is Storage "ms-settings:storagesense"
sleep 0.5
set -- $(tr -d '\r' < "$DUMP" | grep '^control SgSetCtl ' | head -1 | sed -n 's/.* at=\([0-9]*\),\([0-9]*\).*/\1 \2/p')
if [ $# -eq 2 ]; then click_at "$1" "$2"; sleep 1; else fail "no Storage Sense switch"; fi
regq 'HKCU\Software\Microsoft\Windows\CurrentVersion\Run' StorageSense | grep -q '/storagesense' \
    && pass "Storage Sense on: it runs at sign-in (Run key StorageSense)" || fail "Storage Sense switch: no Run key ($(regq 'HKCU\Software\Microsoft\Windows\CurrentVersion\Run' StorageSense))"
set -- $(at Button 'Clean now')
if [ $# -eq 2 ]; then
    : > "$LOG"; click_at "$1" "$2"; sleep 2
    [ ! -e "$TMPD/sg-old.tmp" ] && [ -e "$TMPD/sg-new.tmp" ] && pass "Clean now: the day-old temporary file went, the new one stayed" \
        || fail "Clean now: old $( [ -e "$TMPD/sg-old.tmp" ] && echo kept || echo gone), new $( [ -e "$TMPD/sg-new.tmp" ] && echo kept || echo gone)"
    waitlog '^storage trash 30$' && pass "Clean now: the recycle bin's items over 30 days old (storage trash 30)" \
        || fail "Clean now: sg-settingsctl heard $(tr '\n' '|' < "$LOG")"
else fail "no Clean now button: $(tr -d '\r' < "$DUMP" | grep '^control Button' | tr '\n' '|')"; fi
# ---- settings2 ------------------------------------------------------------------------------
# Notifications: the programs that sent notifications, each on or off, each with its sound
NS='HKCU\Software\Microsoft\Windows\CurrentVersion\Notifications\Settings\Contoso.Mail'
reg "$NS" /v sg-DisplayName /d 'Contoso Mail'
wine start ms-settings:notifications >/dev/null 2>&1
page_is "Notifications & actions" "ms-settings:notifications"
sleep 0.5
has 'Contoso Mail' && pass "Notifications: Get notifications from these senders lists Contoso Mail" \
    || fail "no sender on Notifications: $(tr -d '\r' < "$DUMP" | grep -v '^control ' | tr '\n' '|' | cut -c1-400)"
set -- $(tr -d '\r' < "$DUMP" | grep '^control SgSetCtl ' | sed -n '2s/.* at=\([0-9]*\),\([0-9]*\).*/\1 \2/p')
if [ $# -eq 2 ]; then click_at "$1" "$2"; sleep 0.5
    [ "$(regq "$NS" Enabled)" = 0x0 ] && pass "a sender turned off: Notifications\\Settings\\<app> Enabled 0" || fail "sender off: Enabled '$(regq "$NS" Enabled)'"
else fail "no sender switch: $(tr -d '\r' < "$DUMP" | grep '^control SgSetCtl' | tr '\n' '|')"; fi
set -- $(at Button 'Play a sound when a notification arrives')
if [ $# -eq 2 ]; then click_at "$1" "$2"; sleep 0.5
    wine reg query "$NS" /v SoundFile >/dev/null 2>&1 && [ -z "$(regq "$NS" SoundFile)" ] \
        && pass "a sender's sound turned off: an empty SoundFile" || fail "sender sound: SoundFile '$(regq "$NS" SoundFile)'"
else fail "no sender sound box"; fi

# Power & sleep on a laptop: the "On battery power" timers reach sg-settingsctl
wine start ms-settings:powersleep >/dev/null 2>&1
page_is "Power & sleep" "ms-settings:powersleep"
sleep 0.5
has 'On battery power, turn off after' && has 'On battery power, PC goes to sleep after' \
    && pass "Power & sleep on a laptop: On battery power timers" || fail "no battery timers: $(tr -d '\r' < "$DUMP" | grep -v '^control ' | tr '\n' '|' | cut -c1-300)"
set -- $(tr -d '\r' < "$DUMP" | grep '^control ComboBox ' | sed -n '1s/.* at=\([0-9-]*\),\([0-9-]*\).*/\1 \2/p')
if [ $# -eq 2 ]; then
    : > "$LOG"; pick "$1" "$2" Home
    waitlog '^power --screen-dc 1$' && pass "On battery power, turn off after 1 minute: power --screen-dc 1" \
        || fail "battery screen: sg-settingsctl heard $(tr '\n' '|' < "$LOG")"
else fail "no battery combo"; fi

# Mouse: the primary button reaches every program (the compositor's left-handed mode)
wine start ms-settings:mousetouchpad >/dev/null 2>&1
page_is Mouse "ms-settings:mousetouchpad (primary button)"
sleep 0.5
set -- $(tr -d '\r' < "$DUMP" | grep '^control ComboBox ' | sed -n '1s/.* at=\([0-9-]*\),\([0-9-]*\).*/\1 \2/p')
if [ $# -eq 2 ]; then
    : > "$LOG"; pick "$1" "$2" End
    waitlog '^input left-handed yes$' && pass "Mouse: primary button Right reaches the compositor (input left-handed yes)" \
        || fail "primary button: sg-settingsctl heard $(tr '\n' '|' < "$LOG")"
    pick "$1" "$2" Home
else fail "no primary button combo"; fi

# Storage Sense on its schedule: it stays for the session and runs again when due, not only at sign-in
SP='HKCU\Software\Microsoft\Windows\CurrentVersion\StorageSense\Parameters\StoragePolicy'
reg "$SP" /v 01 /t REG_DWORD /d 1; reg "$SP" /v 2048 /t REG_DWORD /d 1; reg "$SP" /v 04 /t REG_DWORD /d 1
echo old > "$TMPD/sg-old2.tmp"; touch -d '3 days ago' "$TMPD/sg-old2.tmp"
wine reg delete "$SP" /v sg-LastRun /f >/dev/null 2>&1
SG_SENSE_INTERVAL_MS=1000 wine "$T/sg-settings64.exe" /storagesense >/dev/null 2>&1 &
sleep 4
[ ! -e "$TMPD/sg-old2.tmp" ] && pass "Storage Sense: due at sign-in, it cleaned" || fail "Storage Sense did not run at sign-in"
echo old > "$TMPD/sg-old3.tmp"; touch -d '3 days ago' "$TMPD/sg-old3.tmp"
sleep 3
[ -e "$TMPD/sg-old3.tmp" ] && pass "Storage Sense: not due again within its day" || fail "Storage Sense ran again before it was due"
wine reg delete "$SP" /v sg-LastRun /f >/dev/null 2>&1     # as if a day had passed
i=0; while [ -e "$TMPD/sg-old3.tmp" ] && [ $i -lt 20 ]; do sleep 0.5; i=$((i + 1)); done
[ ! -e "$TMPD/sg-old3.tmp" ] && pass "Storage Sense: due again, it ran by itself in the running session (not only at sign-in)" \
    || fail "Storage Sense did not run on its schedule"
reg "$SP" /v 01 /t REG_DWORD /d 0      # off: it ends
exit $RC
