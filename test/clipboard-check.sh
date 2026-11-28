#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# shellcheck disable=SC2015,SC2046  # pass/fail one-liners: both only print; word-split coordinates
# Clipboard history (Windows 10/11's Win+V, ledger i0756): sg-clipboard. Off until the person turns
# it on, as on Windows -- nothing copied before is kept; Win+V then shows "Turn on". On: the things
# copied (text, HTML, pictures), newest first; Win+V opens the panel at the program's text cursor and
# Down, Enter pastes the chosen one into that program; content a program marks as not for history
# (ExcludeClipboardContentFromMonitorProcessing, CanIncludeInClipboardHistory = 0) is never kept; a
# pinned item survives "Clear all" and signing out, in a file only its owner may open; what is not
# pinned is gone after signing out; turning history off stops it; Settings' Clear (/clear) empties
# the clipboard too; the policy AllowClipboardHistory = 0 keeps it off.
#
# Needs wine-sg, Xvfb, xdotool, mingw; skips (77) without. SG_CLIPBOARD_EXE: another build -- mutants
# SG_MUTANT_CLIP_ALWAYS_ON (kept while off), SG_MUTANT_CLIP_NO_EXCLUDE (marked content kept),
# SG_MUTANT_CLIP_WORLD_READABLE (the pinned file not owner-only).
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_CLIPBOARD_EXE:-$HERE/build/sg-clipboard64.exe}"
SETTINGS="${SG_SETTINGS_EXE:-$HERE/build/sg-settings64.exe}"
MINGW="${MINGW:-x86_64-w64-mingw32-gcc}"
RC=0; XP=""; DPY=${SG_CLIPBOARD_DPY:-97}
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
for need in Xvfb xdotool "$MINGW"; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }
while [ -e "/tmp/.X${DPY}-lock" ] || [ -e "/tmp/.X11-unix/X${DPY}" ]; do DPY=$((DPY + 1)); done
T=$(mktemp -d /var/tmp/sg-clipboard.XXXXXX)
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null
    sg_kill_prefix "$T/pfx"
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; [ -n "${KEEP:-}" ] || rm -rf "$T"
}
trap cleanup EXIT INT TERM
"$MINGW" -O2 -municode -mwindows -o "$T/probe.exe" "$HERE/test/clipboard-probe.c" -lshell32 || { fail "probe did not build"; exit 1; }
cat > "$T/xdotool" <<EOS
#!/bin/sh
for a in "\$@"; do printf '[%s]' "\$a"; done >> "$T/xdotool.log"
echo >> "$T/xdotool.log"
EOS
chmod 755 "$T/xdotool"
Xvfb ":$DPY" -screen 0 1024x768x24 -nolisten tcp >/dev/null 2>&1 & XP=$!
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=;winemenubuilder.exe=d' WINEDEBUG=-all
export PATH="$WINE_DIR/bin:$PATH"
wine wineboot --init >/dev/null 2>&1
wineserver -w
SG_CLIPBOARD_DUMP=$(wine winepath -w "$T/dump.txt" 2>/dev/null | tr -d '\r'); export SG_CLIPBOARD_DUMP
cp "$T/probe.exe" "$EXE" "$WINEPREFIX/drive_c/"
CLIP='C:\'$(basename "$EXE")
TT="$WINEPREFIX/drive_c/target.txt"
state() { grep '^STATE' "$T/dump.txt" 2>/dev/null | tail -1; }
# the items of the last full dump, one per line: "pinned=0 ... [text]"
items() { awk '/^STATE/ { n = 0; delete a } /^ITEM/ { a[n++] = $0 } /^END/ { s = ""; for (i = 0; i < n; i++) s = s a[i] "\n"; last = s } END { printf "%s", last }' "$T/dump.txt" 2>/dev/null; }
nitems() { state | sed -n 's/.* items=\([0-9]*\).*/\1/p'; }
wait_for() { i=0; while ! eval "$1" && [ $i -lt "${2:-40}" ]; do sleep 0.25; i=$((i + 1)); done; eval "$1"; }
copy() { wine 'C:\probe.exe' "$@" >/dev/null 2>&1; sleep 0.7; }
# where the panel is now (it opens at the text cursor, which moves as text is pasted)
panel_pos() { s=$(state); px=$(echo "$s" | sed -n 's/.* at \([-0-9]*\),\([-0-9]*\) .*/\1/p'); py=$(echo "$s" | sed -n 's/.* at \([-0-9]*\),\([-0-9]*\) .*/\2/p'); }
monitor_alive() { [ -n "${MP:-}" ] && kill -0 "$MP" 2>/dev/null; }
reg_hist() { wine reg add 'HKCU\Software\Microsoft\Clipboard' /v EnableClipboardHistory /t REG_DWORD /d "$1" /f >/dev/null 2>&1; }

wine 'C:\probe.exe' target >/dev/null 2>&1 &
wait_for '[ -s "$TT" ]' 60
sleep 1

# ---- off by default ---------------------------------------------------------------------------
start=$(date +%s)
timeout 30 wine "$CLIP" /background >/dev/null 2>&1
[ $(( $(date +%s) - start )) -lt 15 ] && ! grep -q 'monitoring=1' "$T/dump.txt" 2>/dev/null \
    && pass "off until turned on: at sign-in (/background) it keeps nothing and exits" || fail "off by default: $(state)"
copy text "copied-while-off"
: > "$T/dump.txt"
wine "$CLIP" /toggle >/dev/null 2>&1 & MP=$!
wait_for '[ -n "$(state)" ]'
s=$(state)
echo "$s" | grep -q 'on=0 monitoring=0 panel=1' && pass "Win+V with history off: the panel offers \"Turn on\" ($s)" || fail "off panel: $s"
px=$(echo "$s" | sed -n 's/.* at \([-0-9]*\),\([-0-9]*\) .*/\1/p'); py=$(echo "$s" | sed -n 's/.* at \([-0-9]*\),\([-0-9]*\) .*/\2/p')
xdotool mousemove $((px + 60)) $((py + 44 + 96 + 16)) click 1
wait_for 'state | grep -q "on=1 monitoring=1"'
s=$(state)
v=$(wine reg query 'HKCU\Software\Microsoft\Clipboard' /v EnableClipboardHistory 2>/dev/null | tr -d '\r' | awk '/EnableClipboardHistory/ { print $3 }')
echo "$s" | grep -q 'on=1 monitoring=1 panel=1 .* items=0' && [ "$v" = 0x1 ] \
    && pass "Turn on: history on (EnableClipboardHistory 1), and what was copied before is not kept" || fail "turn on: $s; setting '$v'; $(items)"
xdotool key Escape
wait_for 'state | grep -q "panel=0"'
state | grep -q 'panel=0' && monitor_alive && pass "Esc closes the panel; the history keeps running" || fail "Esc: $(state)"

# ---- what is copied ------------------------------------------------------------------------------
copy text "alpha"; copy text "beta"; copy image; copy html "gamma"
wait_for '[ "$(nitems)" = 4 ]' 20
it=$(items)
printf '%s\n' "$it" | sed 's/^/      /'
first=$(printf '%s\n' "$it" | sed -n 1p); second=$(printf '%s\n' "$it" | sed -n 2p); last=$(printf '%s\n' "$it" | sed -n 4p)
case "$first" in *"html=1"*"[gamma]") true ;; *) false ;; esac && case "$second" in *"image=1 []") true ;; *) false ;; esac \
    && case "$last" in *"[alpha]") true ;; *) false ;; esac \
    && pass "four things copied, newest first: HTML with its text, a picture, text" || fail "history: $(printf '%s' "$it" | tr '\n' '|')"
copy exclude "password-1"; copy noinclude "password-2"
sleep 1
[ "$(nitems)" = 4 ] && ! items | grep -q password && pass "content marked not for history (a password manager's) is not kept" \
    || fail "marked content kept: $(items | tr '\n' '|')"
copy text "beta"
wait_for 'items | sed -n 1p | grep -q "\[beta\]"' 12
[ "$(nitems)" = 4 ] && items | sed -n 1p | grep -q '\[beta\]' && pass "copying the same text again brings it to the top, not twice" \
    || fail "duplicate: $(items | tr '\n' '|')"

# ---- Win+V and paste -----------------------------------------------------------------------------
caret=$(sed -n 's/^caret //p' "$TT"); cx=${caret%,*}; cy=${caret#*,}
wine "$CLIP" /toggle >/dev/null 2>&1
wait_for 'state | grep -q "panel=1"'
s=$(state)
px=$(echo "$s" | sed -n 's/.* at \([-0-9]*\),\([-0-9]*\) .*/\1/p'); py=$(echo "$s" | sed -n 's/.* at \([-0-9]*\),\([-0-9]*\) .*/\2/p')
[ -n "$px" ] && [ "$py" -ge "$cy" ] && [ "$py" -le $((cy + 60)) ] && [ "$px" -ge $((cx - 10)) ] && [ "$px" -le $((cx + 10)) ] \
    && pass "Win+V opens the panel at the program's text cursor ($s; caret $caret)" || fail "where: '$s', the caret at $caret"
[ -n "${SG_CLIPBOARD_SHOT:-}" ] && { sleep 1; xdotool mousemove $((px + 100)) $((py + 70)); sleep 0.5; import -display ":$DPY" -window root "$SG_CLIPBOARD_SHOT" 2>/dev/null; }
# beta, gamma, image, alpha: three down is alpha
xdotool key Down; sleep 0.3; xdotool key Down; sleep 0.3; xdotool key Down; sleep 0.3
state | grep -q 'selected=3' && pass "Down moves through the items (the program keeps the keyboard)" || fail "selection: $(state)"
xdotool key Return
wait_for 'grep -q "^text alpha" "$TT"' 20
grep -q '^text alpha$' "$TT" && pass "Enter pastes it into the program in front" || fail "the box has: $(sed -n 's/^text //p' "$TT")"
state | grep -q 'panel=0' && items | sed -n 1p | grep -q '\[alpha\]' && pass "the panel closes; what was pasted is now the newest" \
    || fail "after paste: $(state); $(items | sed -n 1p)"
[ "$(wine 'C:\probe.exe' get 2>/dev/null | tr -d '\r')" = alpha ] && pass "...and it is on the clipboard" || fail "clipboard after paste"

# a click pastes too; "..." > Delete removes one (gamma, alpha, beta, image after it)
wine "$CLIP" /toggle >/dev/null 2>&1
wait_for 'state | grep -q "panel=1"'
panel_pos
xdotool mousemove $((px + 100)) $((py + 44 + 2 * 52 + 22)) click 1
wait_for 'grep -q "^text alphagamma" "$TT"' 20
grep -q '^text alphagamma$' "$TT" && items | sed -n 1p | grep -q '\[gamma\]' && pass "a click on an item pastes it" \
    || fail "click paste: the box has $(sed -n 's/^text //p' "$TT"); $(items | sed -n 1p)"
wine "$CLIP" /toggle >/dev/null 2>&1
wait_for 'state | grep -q "panel=1"'
panel_pos
xdotool mousemove $((px + 330)) $((py + 44 + 52 + 52 + 16)); sleep 0.5; xdotool click 1; sleep 1.5
[ -n "${SG_CLIPBOARD_SHOT:-}" ] && import -display ":$DPY" -window root "${SG_CLIPBOARD_SHOT%.png}-menu.png" 2>/dev/null
xdotool mousemove $((px + 316 + 30)) $((py + 44 + 52 + 52 + 28 + 10)); sleep 0.5; xdotool click 1
wait_for '[ "$(nitems)" = 3 ]' 12
[ "$(nitems)" = 3 ] && ! items | grep -q '\[beta\]' && pass "\"...\" > Delete removes that item" || fail "delete: $(items | tr '\n' '|')"
xdotool key Escape; sleep 0.5

# ---- pin: kept, owner-only ---------------------------------------------------------------------------
wine "$CLIP" /do pin 0 >/dev/null 2>&1
wait_for 'items | sed -n 1p | grep -q "pinned=1"' 12
PF=$(find "$WINEPREFIX/drive_c/users" -path '*Stained Glass/Clipboard/pinned.dat' 2>/dev/null | head -1)
[ -n "$PF" ] && items | sed -n 1p | grep -q 'pinned=1.*\[gamma\]' && pass "Pin: the item is pinned and kept on disk ($PF)" || fail "pin: $(items | sed -n 1p); file '$PF'"
if [ -n "$PF" ]; then
    fm=$(stat -c %a "$PF"); dm=$(stat -c %a "$(dirname "$PF")")
    [ "$fm" = 600 ] && [ "$dm" = 700 ] && pass "only its owner may open it (file $fm, folder $dm)" || fail "pinned file mode $fm, folder $dm"
fi
wine "$CLIP" /do clearall >/dev/null 2>&1
wait_for '[ "$(nitems)" = 1 ]' 12
[ "$(nitems)" = 1 ] && items | grep -q 'pinned=1.*\[gamma\]' && pass "Clear all: everything goes but the pinned item" || fail "clear all: $(items | tr '\n' '|')"

# ---- signing out --------------------------------------------------------------------------------------
copy text "delta"
wait_for '[ "$(nitems)" = 2 ]' 12
wineserver -k 2>/dev/null; wineserver -w; sleep 1
wine 'C:\probe.exe' target >/dev/null 2>&1 &
: > "$T/dump.txt"
wine "$CLIP" /background >/dev/null 2>&1 & MP=$!
wait_for '[ -n "$(state)" ]'
[ "$(nitems)" = 1 ] && items | grep -q 'pinned=1.*\[gamma\]' && ! items | grep -q delta \
    && pass "after signing out and in: the pinned item is back, the rest is gone" || fail "after sign-out: $(state); $(items | tr '\n' '|')"
copy text "epsilon"
wait_for '[ "$(nitems)" = 2 ]' 12
[ "$(nitems)" = 2 ] && pass "it keeps what is copied again from sign-in on" || fail "after sign-in: $(items | tr '\n' '|')"

# ---- Settings' Clear -------------------------------------------------------------------------------------
wine "$CLIP" /clear >/dev/null 2>&1
wait_for '[ "$(nitems)" = 1 ]' 12
[ "$(nitems)" = 1 ] && [ "$(wine 'C:\probe.exe' get 2>/dev/null | tr -d '\r')" = "<none>" ] \
    && pass "Settings' Clear: the history but the pinned item, and the clipboard itself" || fail "/clear: $(items | tr '\n' '|'); clipboard $(wine 'C:\probe.exe' get 2>/dev/null)"

# ---- turned off ----------------------------------------------------------------------------------------
reg_hist 0
wait_for '! monitor_alive' 40
! monitor_alive && pass "turned off in Settings: it stops and goes" || fail "still running after turning off: $(state)"
copy text "after-off"
grep -q 'after-off' "$T/dump.txt" && fail "kept something copied while off" || pass "nothing copied while off is kept"

# ---- Settings > System > Clipboard ------------------------------------------------------------------------
if [ -f "$SETTINGS" ]; then
    cp "$SETTINGS" "$WINEPREFIX/drive_c/sg-settings64.exe"
    wine reg add 'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\sg-clipboard.exe' /ve /d "$CLIP" /f >/dev/null 2>&1
    SD="$T/settings.txt"
    SG_SETTINGS_DUMP=$(wine winepath -w "$SD" 2>/dev/null | tr -d '\r'); export SG_SETTINGS_DUMP
    settings_page() { rm -f "$SD"; wine 'C:\sg-settings64.exe' --page clipboard >/dev/null 2>&1 & wait_for '{ tr -d "\r" < "$SD"; } 2>/dev/null | grep -q "^control SgSetCtl"' 60; sleep 1; }
    toggle() { tr -d '\r' < "$SD" | grep '^control SgSetCtl ' | grep -F ': Clipboard history' | head -1; }
    settings_page
    toggle | grep -q 'state=0' && pass "Settings > System > Clipboard: \"Clipboard history\" shows off" || fail "Settings page: $(toggle)"
    : > "$T/dump.txt"
    set -- $(toggle | sed -n 's/.* at=\([0-9]*\),\([0-9]*\).*/\1 \2/p')
    xdotool mousemove "${1:-0}" "${2:-0}" click 1
    wait_for 'grep -q "monitoring=1" "$T/dump.txt"' 60
    v=$(wine reg query 'HKCU\Software\Microsoft\Clipboard' /v EnableClipboardHistory 2>/dev/null | tr -d '\r' | awk '/EnableClipboardHistory/ { print $3 }')
    [ "$v" = 0x1 ] && grep -q 'monitoring=1' "$T/dump.txt" && pass "turning it on there starts keeping at once (not at the next sign-in)" \
        || fail "Settings on: setting '$v'; $(state)"
    copy text "zeta"
    wait_for '[ "$(nitems)" = 2 ]' 12
    set -- $(tr -d '\r' < "$SD" | grep '^control Button ' | grep -F ': Clear' | head -1 | sed -n 's/.* at=\([0-9]*\),\([0-9]*\).*/\1 \2/p')
    xdotool mousemove "${1:-0}" "${2:-0}" click 1
    wait_for '[ "$(nitems)" = 1 ]' 20
    [ "$(nitems)" = 1 ] && ! items | grep -q zeta && pass "its Clear: everything but the pinned item" || fail "Settings Clear: $(items | tr '\n' '|')"
    reg_hist 0
    wait_for '[ -z "$(pgrep -f "sg-clipboard64.exe /background")" ]' 40
fi

# ---- the policy ---------------------------------------------------------------------------------------------
reg_hist 1
wine reg add 'HKLM\Software\Policies\Microsoft\Windows\System' /v AllowClipboardHistory /t REG_DWORD /d 0 /f >/dev/null 2>&1
: > "$T/dump.txt"
timeout 30 wine "$CLIP" /background >/dev/null 2>&1
copy text "under-policy"
! grep -q 'monitoring=1' "$T/dump.txt" && pass "AllowClipboardHistory = 0 keeps it off, whatever the person's setting" || fail "policy: $(state)"
if [ -f "$SETTINGS" ]; then
    wineserver -k 2>/dev/null; wineserver -w
    settings_page
    toggle | grep -q 'state=0 .* disabled' && tr -d '\r' < "$SD" | grep -q 'managed by your organization' \
        && pass "...and Settings shows it off and managed" || fail "Settings under the policy: $(toggle)"
fi
[ "$RC" = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit "$RC"
