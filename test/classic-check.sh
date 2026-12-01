#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate for Windows' classic tabbed applets in the Control Panel (settings2,
# 2026-11-28; src/control/classic.c, sound.c):
#
#   - control.exe: "control folders" / Microsoft.FolderOptions open File
#     Explorer Options, mmsys.cpl the classic Sound dialog (",,1" Recording,
#     "mmsys.cpl sounds" the Sounds tab), srchadmin.dll Indexing Options
#   - File Explorer Options writes what Windows writes where Windows keeps it:
#     LaunchTo, CabinetState's fNewWindowMode, ShellState's single-click
#     (fDoubleClickInWebView cleared, through SHGetSetSettings: wine-sg 8650),
#     Hidden, HideFileExt, ShowStatusBar, NavPaneShowAllFolders, the Search
#     tab's ArchivedFiles; "Clear" empties Quick access's frequent folders
#   - Sound: Playback lists the outputs and sets the default one and a level
#     (sg-settingsctl sound default / volume); Recording lists inputs and
#     opens none; Sounds writes the scheme where PlaySound reads it
#     (HKCU\AppEvents\Schemes\Apps\.Default\<event>\.Current) -- "No Sounds"
#     empties them, the default scheme is the machine's (HKLM\Software\
#     Stained Glass\AppEvents); Communications writes UserDuckingPreference
#
# Mutants (make test-classic): FOLDEROPTS_NEWWINDOW_NOOP, FOLDEROPTS_SINGLECLICK_NOOP,
# FOLDEROPTS_HIDDEN_NOOP, MMSYS_SETTINGS, SOUNDS_NOOP, INDEXING_NOTHING each fail it.
#   - Indexing Options: as Windows shows it with no indexer (the WSearch service's state)
# Needs wine-sg with 8650 (SG_WINE_DIR), Xvfb; skips (77) without them.
# SG_CONTROL_EXE runs another build.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_CONTROL_EXE:-$HERE/build/sg-control64.exe}"
RC=0; DPY="${SG_CLASSIC_DPY:-129}"; XP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }

command -v Xvfb >/dev/null || { echo "SKIP: Xvfb missing"; exit 77; }
command -v x86_64-w64-mingw32-gcc >/dev/null || { echo "SKIP: mingw missing"; exit 77; }
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }

T=$(mktemp -d /var/tmp/sg-classic-check.XXXXXX); chmod 755 "$T"
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null
    sg_kill_prefix "$T/pfx" 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; [ "${KEEP:-0}" = 1 ] && echo "kept $T" || rm -rf "$T"
}
trap cleanup EXIT INT TERM

x86_64-w64-mingw32-gcc -municode -O2 -o "$T/classic-probe.exe" "$HERE/test/classic-probe.c" -lcomctl32 \
    || { fail "probe did not build"; exit 1; }
Xvfb ":$DPY" -screen 0 1024x768x24 -nolisten tcp >/dev/null 2>&1 & XP=$!
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=' WINEDEBUG=-all
export PATH="$WINE_DIR/bin:$PATH" LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8
wine wineboot --init >/dev/null 2>&1; wineserver -w
cp "$EXE" "$T/sg-control64.exe"
reg() { wine reg add "$@" /f >/dev/null 2>&1; }
regq() { wine reg query "$1" /v "$2" 2>/dev/null | tr -d '\r' | awk -v v="$2" '$1 == v { $1 = ""; $2 = ""; sub(/^ +/, ""); print }'; }
regd() { wine reg query "$1" /ve 2>/dev/null | tr -d '\r' | awk '/REG_/ { $1 = ""; $2 = ""; sub(/^ +/, ""); print; exit }'; }
dword() { v=$(regq "$1" "$2"); printf '%d' "${v:-0x99}"; }
# byte N (0-based) of a REG_BINARY value, as a number
byte() { v=$(regq "$1" "$2"); h=$(echo "$v" | cut -c$(($3 * 2 + 1))-$(($3 * 2 + 2))); printf '%d' "0x${h:-0}"; }
P() { wine "$T/classic-probe.exe" "$@" 2>/dev/null </dev/null | tr -d '\r'; }
C() { wine "$T/sg-control64.exe" "$@" >/dev/null 2>&1 </dev/null & }
EXPL='HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer'
ADV="$EXPL\\Advanced"
reg 'HKCU\Software\Wine\Explorer' /v Desktop /d shell
reg 'HKCU\Software\Wine\Explorer\Desktops' /v shell /d 1024x768
wineserver -w
wine explorer /desktop=shell,1024x768 >/dev/null 2>&1 &
sleep 3

# ---- control.exe's names ------------------------------------------------------------------
cres() { wine "$T/sg-control64.exe" --resolve "$@" 2>/dev/null </dev/null | tr -d '\r'; }
ok=1
for pair in 'folders=applet=File Explorer Options tab=0' 'Microsoft.FolderOptions=applet=File Explorer Options tab=0' \
            'mmsys.cpl=applet=Sound tab=0' 'mmsys.cpl,,1=applet=Sound tab=1' 'Microsoft.Sound=applet=Sound tab=0' \
            'srchadmin.dll=applet=Indexing Options tab=0' 'Microsoft.IndexingOptions=applet=Indexing Options tab=0'; do
    a=${pair%%=*}; w=${pair#*=}
    got=$(cres "$a")
    [ "$got" = "$w" ] || { ok=0; fail "control $a -> '$got', want $w"; }
done
got=$(cres mmsys.cpl sounds)
[ "$got" = 'applet=Sound tab=2' ] || { ok=0; fail "control mmsys.cpl sounds -> '$got'"; }
[ $ok = 1 ] && pass "control.exe: folders, mmsys.cpl (and its tabs) and srchadmin.dll open the classic applets"

# ---- File Explorer Options ----------------------------------------------------------------------
FO="File Explorer Options"
reg 'HKCU\Software\Stained Glass\Explorer\QuickAccess\Frequent' /v 'C:\users' /t REG_BINARY /d 0100000000000000
C folders
if [ "$(P wait "$FO")" = up ]; then
    P click "$FO" "Open each folder in its own window"
    P click "$FO" "Single-click to open an item (point to select)"
    P combo "$FO" 0 0                       # Open File Explorer to: Quick access
    P click "$FO" "Clear"
    P tab "$FO" 1
    P tree "$FO" 8                          # Show hidden files, folders, and drives
    P tree "$FO" 10                         # Hide extensions for known file types
    P tree "$FO" 19                         # Show status bar (off)
    P tree "$FO" 29                         # Show all folders
    P tab "$FO" 2
    P click "$FO" "Include compressed files (ZIP, CAB...)"
    P ok "$FO"
    [ "$(P gone "$FO")" = gone ] || fail "File Explorer Options did not close on OK"
    sleep 1
    [ "$(dword "$ADV" LaunchTo)" = 2 ] && pass "Open File Explorer to: Quick access (Advanced\\LaunchTo 2)" \
        || fail "LaunchTo is $(regq "$ADV" LaunchTo)"
    b=$(byte "$EXPL\\CabinetState" Settings 4)
    [ $((b & 0x20)) != 0 ] && pass "Open each folder in its own window: CABINETSTATE's fNewWindowMode" \
        || fail "CabinetState Settings: $(regq "$EXPL\\CabinetState" Settings)"
    b=$(byte "$EXPL" ShellState 4)
    sz=$(byte "$EXPL" ShellState 0)
    [ "$sz" -ge 36 ] && [ $((b & 0x20)) = 0 ] && pass "Single-click: ShellState's fDoubleClickInWebView cleared (SHGetSetSettings)" \
        || fail "ShellState: $(regq "$EXPL" ShellState)"
    [ "$(dword "$ADV" Hidden)" = 1 ] && [ "$(dword "$ADV" HideFileExt)" = 1 ] \
        && pass "View: hidden files shown (Hidden 1), extensions hidden (HideFileExt 1)" \
        || fail "Hidden $(regq "$ADV" Hidden) HideFileExt $(regq "$ADV" HideFileExt)"
    [ "$(dword "$ADV" ShowStatusBar)" = 0 ] && [ "$(dword "$ADV" NavPaneShowAllFolders)" = 1 ] \
        && pass "View: no status bar (ShowStatusBar 0), navigation pane shows all folders" \
        || fail "ShowStatusBar $(regq "$ADV" ShowStatusBar) NavPaneShowAllFolders $(regq "$ADV" NavPaneShowAllFolders)"
    [ "$(dword "$EXPL\\Search\\Preferences" ArchivedFiles)" = 1 ] && pass "Search: include compressed files (ArchivedFiles 1)" \
        || fail "ArchivedFiles $(regq "$EXPL\\Search\\Preferences" ArchivedFiles)"
    wine reg query 'HKCU\Software\Stained Glass\Explorer\QuickAccess\Frequent' >/dev/null 2>&1 \
        && fail "Clear File Explorer history left Quick access's frequent folders" \
        || pass "Clear File Explorer history: Quick access's frequent folders are gone"
    # opened again, it shows what was chosen
    C /folderoptions 0
    P wait "$FO" >/dev/null
    s1=$(P checked "$FO" "Open each folder in its own window"); s2=$(P checked "$FO" "Single-click to open an item (point to select)")
    case "$s1$s2" in checked=1*checked=1*) pass "File Explorer Options shows the saved choices again" ;;
        *) fail "reopened: own window '$s1', single-click '$s2'" ;; esac
    P ok "$FO"
    [ "$(P gone "$FO")" = gone ] || fail "File Explorer Options did not close the second time"
else fail "control folders: no File Explorer Options window"; fi

# ---- Sound ----------------------------------------------------------------------------------------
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
case "\$*" in
sound) printf 'SINK alsa.a\tyes\t50\tno\tSpeakers A\nSINK hdmi.b\tno\t70\tno\tHDMI B\nSOURCE mic.c\tyes\t40\tno\tMicrophone C\n'; echo OK ;;
*) echo OK ;;
esac
} > "\$out.part"
mv "\$out.part" "\$out"
EOF
chmod 755 "$CTL"
export SG_SETTINGSCTL="$CTL"
# the machine's scheme: one event with a sound of its own
WAV="$WINEPREFIX/drive_c/sg-asterisk.wav"
python3 -c "
import wave,struct,math
w=wave.open('$WAV','wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(22050)
w.writeframes(b''.join(struct.pack('<h',int(8000*math.sin(i/10))) for i in range(4000))); w.close()"
reg 'HKLM\Software\Stained Glass\AppEvents\Schemes\Apps\.Default\SystemAsterisk' /ve /d 'C:\sg-asterisk.wav'
SD="Sound"
C mmsys.cpl
if [ "$(P wait "$SD")" = up ]; then
    sleep 1
    [ "$(P count "$SD")" = count=2 ] && pass "Playback lists the sound server's two outputs" || fail "Playback: $(P count "$SD")"
    P list "$SD" end
    : > "$LOG"
    P click "$SD" "Set Default"
    sleep 1
    grep -q '^sound default sink "*hdmi.b"*$' "$LOG" && pass "Set Default: the output becomes the default (sound default sink hdmi.b)" \
        || fail "Set Default: sg-settingsctl heard $(tr '\n' '|' < "$LOG")"
    P click "$SD" "Properties"
    if [ "$(P wait "HDMI B Properties")" = up ]; then
        P slider "HDMI B Properties" 30
        : > "$LOG"
        P ok "HDMI B Properties"; sleep 1
        grep -q '^sound volume sink "*hdmi.b"* 30$' "$LOG" && pass "Properties > Levels: the output's level (sound volume sink hdmi.b 30)" \
            || fail "Levels: sg-settingsctl heard $(tr '\n' '|' < "$LOG")"
    else fail "Properties: no HDMI B Properties window"; fi
    : > "$LOG"
    P tab "$SD" 1; sleep 1
    [ "$(P count "$SD")" = count=1 ] && pass "Recording lists the input" || fail "Recording: $(P count "$SD")"
    grep -v '^sound$' "$LOG" | grep -q . && fail "Recording asked for more than the device list: $(tr '\n' '|' < "$LOG")" \
        || pass "Recording opens no input (only the device list was asked for)"
    P tab "$SD" 2
    P combo "$SD" 0 1                        # No Sounds
    P apply "$SD"; sleep 1
    APPS='HKCU\AppEvents\Schemes\Apps\.Default'
    cur=$(regd "$APPS\\SystemAsterisk\\.Current"); sch=$(regd 'HKCU\AppEvents\Schemes')
    wine reg query "$APPS\\SystemAsterisk\\.Current" >/dev/null 2>&1 && [ -z "$cur" ] && [ "$sch" = .None ] \
        && pass "Sounds: No Sounds empties the events' .Current (Schemes .None)" || fail "No Sounds: .Current '$cur', scheme '$sch'"
    P combo "$SD" 0 0                        # the default scheme: the machine's sounds
    P apply "$SD"; sleep 1
    cur=$(regd "$APPS\\SystemAsterisk\\.Current"); sch=$(regd 'HKCU\AppEvents\Schemes')
    [ "$cur" = 'C:\sg-asterisk.wav' ] && [ "$sch" = .Default ] \
        && pass "Sounds: the default scheme gives each event the machine's sound ($cur)" || fail "default scheme: .Current '$cur', scheme '$sch'"
    P tab "$SD" 3
    P click "$SD" "Do nothing"
    P ok "$SD"; P gone "$SD" >/dev/null; sleep 1
    [ "$(dword 'HKCU\Software\Microsoft\Multimedia\Audio' UserDuckingPreference)" = 3 ] \
        && pass "Communications: Do nothing (UserDuckingPreference 3)" \
        || fail "UserDuckingPreference $(regq 'HKCU\Software\Microsoft\Multimedia\Audio' UserDuckingPreference)"
else fail "control mmsys.cpl: no Sound window"; fi
# ---- Indexing Options ---------------------------------------------------------------------------
IX="Indexing Options"
C srchadmin.dll
if [ "$(P wait "$IX")" = up ]; then
    st=$(P dlgtext "$IX" 100); sv=$(P dlgtext "$IX" 106)
    case "$st$sv" in *"Indexing is not running."*"not installed"*) pass "Indexing Options: indexing is not running, the indexing service is not installed ($sv)" ;;
        *) fail "Indexing Options: '$st' '$sv'" ;; esac
    P click "$IX" "Search options..."
    if [ "$(P wait "$FO")" = up ]; then pass "Indexing Options' Search options opens File Explorer Options"; P ok "$FO"; P gone "$FO" >/dev/null
    else fail "Search options: no File Explorer Options"; fi
else fail "control srchadmin.dll: no Indexing Options window"; fi
exit $RC
