#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# The Start menu (sg-start), under a headless shell session.
#
# Shortcuts are planted in the user's and the common Start Menu (one nested
# three folders deep, 200 more for size, one added after sg-start started),
# then the menu is opened the way explorer opens it (SgStartPanel,
# WM_USER+10) and driven with X-level keys and clicks. sg-start writes what it
# shows to SG_START_DUMP after every paint, and the checks read that and the
# screen: the layout above the taskbar, every app with its icon and letter
# headers, "Recently added", the default pinned tiles, type-to-search (apps
# and settings, Enter runs the best match, Escape closes), the
# context menu pinning and unpinning, the power menu and machine policy,
# the expanding rail, keyboard selection, click-away, and how fast it opens.
# Start follows the Windows mode (SystemUsesLightTheme) and Settings >
# Personalization > Start, and follows the display scale, not the screen's size.
# Screenshots: build/start-{open,light,search,context,power,rail,nolist,fullscreen,horizon,horizon-allprograms,glass}.png.
#
#   make test, or: sh test/start-check.sh
#   SG_WINE=<wine> SG_WINESERVER=<wineserver> to use another Wine build.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
WINE="${SG_WINE:-$WINE_DIR/bin/wine}"
export WINESERVER="${SG_WINESERVER:-$(dirname "$WINE")/wineserver}"
[ -x "$WINESERVER" ] || WINESERVER="$(dirname "$WINE")/server/wineserver"
START="${SG_START_EXE:-$HERE/build/sg-start64.exe}"
RC=0; DPY=${SG_DISPLAY:-87}; T=$(mktemp -d); chmod 755 "$T"; XP=""
W=1280; H=800; BAR=40
export HOME="$T"
# shellcheck disable=SC2317
cleanup() { "$WINESERVER" -k 2>/dev/null; sg_kill_prefix "$WINEPREFIX" 2>/dev/null; [ -n "$XP" ] && kill "$XP" 2>/dev/null; rm -f "/tmp/.X${DPY}-lock"; rm -rf "$T"; }
trap cleanup EXIT INT TERM
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }

for t in Xvfb xdotool import identify x86_64-w64-mingw32-gcc; do command -v "$t" >/dev/null || { echo "SKIP: $t missing"; exit 77; }; done
[ -x "$WINE" ] && [ -f "$START" ] || { echo "SKIP: wine-sg or sg-start not built"; exit 77; }

export WINEPREFIX="$T/pfx" WINEDLLOVERRIDES='mscoree,mshtml=' WINEDEBUG=-all SG_START_DUMP="$T/dump"
# no host Linux apps: Start's sync (sg-linuxapp) would make each one's shortcut now, all "Recently added"
# ...but one of the test's own, as GIMP's: its Name= does not hold "GIMP"
mkdir -p "$T/xdg/applications"; export XDG_DATA_DIRS="$T/xdg" XDG_DATA_HOME="$T/xdg"
printf '[Desktop Entry]\nType=Application\nName=GNU Image Manipulation Program\nExec=true %%U\n' > "$T/xdg/applications/org.gimp.GIMP.desktop"
"$WINE" wineboot --init >/dev/null 2>&1; "$WINESERVER" -w
"${MINGW64:-x86_64-w64-mingw32-gcc}" -O2 -municode -mwindows -o "$T/poke.exe" "$HERE/test/sg-start-poke.c" 2>/dev/null
"${MINGW64:-x86_64-w64-mingw32-gcc}" -O2 -municode -o "$T/mklnk.exe" "$HERE/test/sg-start-mklnk.c" -lole32 -luuid -lshell32
# programs join the shell's desktop, as sg-run-explorer arranges
# the shell's defaults (fonts, colours) as a new profile gets them
for r in "$HERE"/theme/*.reg; do "$WINE" regedit /S "$("$WINE" winepath -w "$r" 2>/dev/null)" >/dev/null 2>&1; done
"$WINE" reg add 'HKCU\Software\Wine\Explorer' /v Desktop /d shell /f >/dev/null 2>&1
"$WINE" reg add 'HKCU\Software\Wine\Explorer\Desktops' /v shell /d ${W}x${H} /f >/dev/null 2>&1
USERPROG='C:\users\'"$(id -un)"'\AppData\Roaming\Microsoft\Windows\Start Menu\Programs'
COMMONPROG='C:\ProgramData\Microsoft\Windows\Start Menu\Programs'
"$WINESERVER" -w
"$WINE" "$T/mklnk.exe" "$USERPROG\\Tests\\Deeper\\Deepest" "Zeta Test App" 'C:\windows\notepad.exe' >/dev/null 2>&1
"$WINE" "$T/mklnk.exe" "$COMMONPROG\\Filler" "Filler" 'C:\windows\system32\winver.exe' 200 >/dev/null 2>&1
# a shortcut at the top of the Start Menu folder, beside Programs (SumatraPDF's)
"$WINE" "$T/mklnk.exe" "${USERPROG%\\Programs}" "Root Level App" 'C:\windows\notepad.exe' >/dev/null 2>&1
# a program and its manual, the manual first by name (HWiNFO's "HWiNFO Manual", a PDF)
mkdir -p "$WINEPREFIX/drive_c/users/Public/Documents"; echo manual > "$WINEPREFIX/drive_c/users/Public/Documents/quill-manual.txt"
"$WINE" "$T/mklnk.exe" "$USERPROG\\Quill" "Quill Manual" 'C:\users\Public\Documents\quill-manual.txt' >/dev/null 2>&1
"$WINE" "$T/mklnk.exe" "$USERPROG\\Quill" "Quill64" 'C:\windows\notepad.exe' >/dev/null 2>&1
# an uninstaller's leftover: a shortcut to a program gone from the disk, beside a live one
"$WINE" "$T/mklnk.exe" "$COMMONPROG" "Quasar" 'C:\Program Files\Quasar\quasar.exe' >/dev/null 2>&1
"$WINE" "$T/mklnk.exe" "$USERPROG" "Quasar Live" 'C:\windows\notepad.exe' >/dev/null 2>&1
"$WINESERVER" -w
nlnk=$(find "$WINEPREFIX/drive_c" -path '*Start Menu/Programs*' -name '*.lnk' | wc -l)
[ "$nlnk" -ge 201 ] || { fail "the test's shortcuts were not made ($nlnk)"; echo "RESULT: FAIL"; exit 1; }

rm -f "/tmp/.X${DPY}-lock"
Xvfb ":$DPY" -screen 0 ${W}x${H}x24 -ac >/dev/null 2>&1 & XP=$!; sleep 2
export DISPLAY=":$DPY"
"$WINE" explorer /desktop=shell,${W}x${H} > "$T/explorer.log" 2>&1 &
i=0; while [ $i -lt 60 ] && ! xdotool search --name 'shell - Wine Desktop' >/dev/null 2>&1; do sleep 0.5; i=$((i+1)); done
sleep 2
# Sleep's native half (sg-session's sg-settingsctl), stood in for: it records
# what it is asked, and says this session may suspend but not hibernate --
# until the gate makes it say no.
cat > "$T/settingsctl" <<EOS
#!/bin/sh
out=""; prev=""; for a; do [ "\$prev" = --out ] && out="\$a"; prev="\$a"; done
echo "\$1 \$2" >> "$T/ctl.log"
case "\$1" in
  sleep-caps) if [ -f "$T/cannot-sleep" ]; then printf 'CAN suspend no\\nCAN hibernate na\\nOK\\n'
              else printf 'CAN suspend yes\\nCAN hibernate no\\nOK\\n'; fi ;;
  *) printf 'OK\\n' ;;
esac > "\$out.part" && mv "\$out.part" "\$out"
EOS
chmod +x "$T/settingsctl"
export SG_SETTINGSCTL="$T/settingsctl"
# the machine's own /system-update and /run/reboot-required never reach the menu: stand-ins here
SG_SYSTEM_UPDATE=$("$WINE" winepath -w "$T/system-update" 2>/dev/null | tr -d '\r')
SG_REBOOT_REQUIRED=$("$WINE" winepath -w "$T/reboot-required" 2>/dev/null | tr -d '\r')
export SG_SYSTEM_UPDATE SG_REBOOT_REQUIRED
"$WINE" "$START" >/dev/null 2>&1 &
sleep 4
# added after the menu first ran: "Recently added"
"$WINE" "$T/mklnk.exe" "$USERPROG" "Brand New App" 'C:\windows\notepad.exe' >/dev/null 2>&1
# ...but not a system tool an update brought (wine.inf's Administrative Tools; i1295)
"$WINE" "$T/mklnk.exe" "$COMMONPROG\\Administrative Tools" "Gate System Tool" 'C:\windows\system32\winver.exe' >/dev/null 2>&1

d() { cat "$T/dump" 2>/dev/null; }
has() { d | grep -qxF "$1"; }
val() { d | sed -n "s/^$1=//p"; }
poke() { "$WINE" "$T/poke.exe" >/dev/null 2>&1; sleep 2; }
shot() { import -window root "$HERE/build/start-$1.png" 2>/dev/null; }
panel_y=$((H - BAR - 640))   # the panel sits on the taskbar; 640 px tall at 96 DPI
click() { xdotool mousemove "$1" "$2" click "${3:-1}"; sleep 1.5; }

# --- opening -------------------------------------------------------------------
poke
[ "$(val visible)" = 1 ] && pass "Start opens on SgStartPanel's WM_USER+10 (the Start button, the Windows key)" || { fail "did not open"; echo "RESULT: FAIL"; exit 1; }
[ "$(val dropshadow)" = 1 ] && pass "Start's class asks for a shadow (CS_DROPSHADOW: the desktop's compositor draws it)" || fail "no CS_DROPSHADOW: $(val dropshadow)"
[ "$(val acrylic)" = 88 ] && pass "Start is frosted with Transparency effects on (__wine_sg_acrylic 88)" || fail "Start acrylic: $(val acrylic)"
P=$(xdotool search --name '^Start$' 2>/dev/null | head -1)
[ "$(val rect)" = "0,$panel_y,708,$((H - BAR))" ] && pass "it stands on the taskbar at the left: $(val rect)" || fail "placement: $(val rect)"
[ "$(val open_ms)" -ge 0 ] 2>/dev/null && [ "$(val open_ms)" -lt 200 ] && pass "it opens in $(val open_ms) ms with $(val apps) apps" || fail "slow to open: $(val open_ms) ms"
has "item Zeta Test App" && pass "apps come from the Start Menu, three folders deep" || fail "the nested shortcut is missing"
[ "$(d | grep -c '^item Filler ')" -ge 200 ] && pass "all of them (200 more in the common Start Menu)" || fail "fillers: $(d | grep -c '^item Filler ')"
has "header Z" && has "header F" && pass "grouped under letter headers" || fail "no letter headers"
d | grep -q '(no icon)' && fail "some apps have no icon: $(d | grep '(no icon)' | head -3)" || pass "every app has its icon"
# (anywhere among the three: the host's own Linux apps, newly installed, are listed too)
d | sed -n '/^header Recently added$/,/^header [^R]/p' | grep -qxF "item Brand New App" && pass "a new app is under Recently added" \
    || fail "Recently added: $(d | grep -E '^(header|item)' | head -6 | tr '\n' '|')"
d | sed -n '/^header Recently added$/,/^header [^R]/p' | grep -qxF "item Gate System Tool" \
    && fail "an OS tool new in everyone's Start menu is under Recently added (mutant START_OS_TOOLS_RECENT?)" \
    || { has "item Gate System Tool" && pass "...but not a system tool an update added to everyone's Start menu (listed, not recent)" \
         || fail "the new system tool is not listed at all"; }
has "tile File Explorer" && has "tile Notepad" && has "tile Control Panel" && has "tile SG Store" && pass "pinned by default: File Explorer, Control Panel, Notepad, SG Store" || fail "tiles: $(d | grep '^tile')"
shot open
colors=$(import -window "$P" -depth 4 "$T/c.gif" 2>/dev/null; identify -format '%k' "$T/c.gif" 2>/dev/null || echo 1)
[ "${colors:-1}" -ge 8 ] && pass "it paints icons, tiles and text ($colors colours)" || fail "flat panel ($colors colours)"
# the rail's glyphs and the user's round badge are smooth (sg-smooth.h): GDI's
# lines gave them stepped edges, only the bar's and the glyph's own colour
# (David 2026-10-05: "low quality"). Edges counted in distinct colours.
# Mutants: SG_MUTANT_JAGGED_GLYPHS (2 each), SG_MUTANT_JAGGED_AVATAR (53).
crop_colours() { convert "$HERE/build/start-open.png" -crop "24x24+12+$(( H - BAR - $1 ))" +repage -format %k info: 2>/dev/null; }
g=$(crop_colours 184); s=$(crop_colours 89); w=$(crop_colours 39)
[ "${g:-0}" -ge 6 ] && [ "${s:-0}" -ge 6 ] && [ "${w:-0}" -ge 6 ] \
    && pass "the rail's documents, settings and power glyphs are smooth ($g, $s, $w colours)" || fail "jagged rail glyphs: ${g:-?}, ${s:-?}, ${w:-?} colours (want 6 or more each)"
a=$(crop_colours 232)
[ "${a:-0}" -ge 70 ] && pass "the user's round badge is smooth ($a colours)" || fail "jagged user badge: ${a:-?} colours (want 70 or more)"

# --- the Windows mode (SystemUsesLightTheme) --------------------------------------------
px() { convert "$HERE/build/start-$1.png" -format "%[fx:int(255*p{$2,$3}.r)],%[fx:int(255*p{$2,$3}.g)],%[fx:int(255*p{$2,$3}.b)]" info: 2>/dev/null; }
[ "$(val mode)" = dark ] && [ "$(px open 700 $((H - BAR - 12)))" = "31,31,31" ] && pass "Start is dark in the default (dark) Windows mode" || fail "dark mode: $(val mode) $(px open 700 $((H - BAR - 12)))"
"$WINE" reg add 'HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize' /v SystemUsesLightTheme /t REG_DWORD /d 1 /f >/dev/null 2>&1
poke; poke
shot light
[ "$(val mode)" = light ] && [ "$(px light 700 $((H - BAR - 12)))" = "242,242,242" ] && pass "and light when the Windows mode is light" || fail "light mode: $(val mode) $(px light 700 $((H - BAR - 12)))"
# the taskbar's looks (Taskbar Style, wine-sg 0600): Start takes their colours and a frame in the bar's
TBSTYLE() { "$WINE" reg add 'HKCU\Software\Stained Glass\Taskbar' /v Style /t REG_DWORD /d "$1" /f >/dev/null 2>&1; }
TBSTYLE 1; poke; poke; shot horizon
# Horizon's Start is laid out as that era's was (David: "much more faithful"):
# the user and a picture on a blue band with an orange rule under it; pinned
# and most used programs on white at the left with "All Programs" and its
# green arrow at the foot; places on pale blue at the right; Log Off and
# Turn Off Computer at the right of a blue band at the bottom. All Programs
# opens the programs as cascading menus.
hr=$(val rect); hx=$(echo "$hr" | cut -d, -f1); hy=$(echo "$hr" | cut -d, -f2); hr2=$(echo "$hr" | cut -d, -f3); hb=$(echo "$hr" | cut -d, -f4)
blue() { echo "$1" | awk -F, '{ exit !($3 > $1 + 80 && $3 > 150) }'; }
red() { echo "$1" | awk -F, '{ exit !($1 > $2 + 60 && $1 > $3 + 60) }'; }
green() { echo "$1" | awk -F, '{ exit !($2 > $1 + 50 && $2 > $3 + 50) }'; }
orange() { echo "$1" | awk -F, '{ exit !($1 > 200 && $2 > 110 && $2 < 200 && $3 < 140) }'; }
geo() { val "$1" | cut -d, -f"$2"; }   # geo NAME FIELD: a part's rectangle in the panel (left,top,right,bottom)
[ "$(val acrylic)" = 0 ] && pass "Horizon's Start is not frosted (its era had none)" || fail "Horizon acrylic: $(val acrylic)"
[ "$(val look)" = horizon ] && [ "$(val xp)" = 1 ] && [ $((hr2 - hx)) = 384 ] && [ $((hb - hy)) = 506 ] \
    && pass "Horizon: Start of that era's proportions, 384 x 506 ($hr)" || fail "Horizon Start: look $(val look) xp $(val xp) rect $hr"
[ "$(val xhead)" = "0,0,384,58" ] && blue "$(px horizon $((hx + 300)) $((hy + 30)))" \
    && pass "the user on a blue band across the top ($(px horizon $((hx + 300)) $((hy + 30))))" || fail "head: $(val xhead) $(px horizon $((hx + 300)) $((hy + 30)))"
orange "$(px horizon $((hx + 192)) $((hy + 58)))" && pass "an orange rule under it, brightest in the middle ($(px horizon $((hx + 192)) $((hy + 58))))" \
    || fail "rule: $(px horizon $((hx + 192)) $((hy + 58)))"
[ "$(geo xright 1)" = 192 ] && [ "$(px horizon $((hx + 100)) $((hb - 120)))" = "255,255,255" ] && [ "$(px horizon $((hx + 300)) $((hb - 60)))" = "211,229,250" ] \
    && pass "two columns: programs on white at the left (192 px), places on pale blue at the right" \
    || fail "columns: right $(val xright) left $(px horizon $((hx + 100)) $((hb - 120))) right $(px horizon $((hx + 300)) $((hb - 60)))"
d | grep -q '^xpin ' && [ "$(d | grep -c '^mfu ')" -ge 1 ] && pass "pinned programs above the most used ($(d | grep -c '^xpin ') pinned, $(d | grep -c '^mfu ') most used)" \
    || fail "left column: $(d | grep -E '^(xpin|mfu) ' | tr '\n' '|')"
[ "$(geo xall 1)" -le 4 ] && [ "$(geo xall 3)" = 192 ] && [ "$(geo xall 4)" -le "$(geo xfoot 2)" ] && [ $(($(geo xfoot 2) - $(geo xall 4))) -le 6 ] \
    && pass "All Programs at the foot of the left column ($(val xall))" || fail "All Programs: $(val xall) foot $(val xfoot)"
ay=$((hy + ($(geo xall 2) + $(geo xall 4)) / 2)); ga=0
for gx in $(seq $((hx + 100)) 4 $((hx + 188))); do green "$(px horizon "$gx" "$ay")" && ga=1; done
[ $ga = 1 ] && pass "with its green arrow" || fail "no green arrow on the All Programs row"
[ "$(geo xfoot 2)" = $((506 - 42)) ] && blue "$(px horizon $((hx + 20)) $((hb - 20)))" && [ "$(geo xturnoff 3)" = $((384 - 8)) ] \
    && [ "$(geo xlogoff 3)" -lt "$(geo xturnoff 1)" ] && [ "$(geo xlogoff 2)" -gt "$(geo xfoot 2)" ] \
    && pass "Log Off then Turn Off Computer at the right of the blue foot ($(val xlogoff) $(val xturnoff))" \
    || fail "foot: $(val xfoot) logoff $(val xlogoff) turnoff $(val xturnoff) $(px horizon $((hx + 20)) $((hb - 20)))"
tx=$((hx + $(geo xturnoff 1) + 6)); ty=$((hy + ($(geo xturnoff 2) + $(geo xturnoff 4)) / 2 - 8))
red "$(px horizon $tx $ty)" && pass "Turn Off's red button ($(px horizon $tx $ty))" || fail "turn off button: $(px horizon $tx $ty)"
click $((hx + 150)) "$ay"; shot horizon-allprograms
[ "$(val menu)" = allprograms ] && val menu_items | tr ',' '\n' | grep -qx Tests && val menu_items | tr ',' '\n' | grep -qx Filler \
    && val menu_items | tr ',' '\n' | grep -qx 'Root Level App' \
    && pass "All Programs cascades: the Start Menu's own shortcuts, then the program folders ($(val menu_items | cut -c1-60))" \
    || fail "All Programs: menu $(val menu) items $(val menu_items | cut -c1-120)"
xdotool key Escape; sleep 1
[ "$(val menu)" = "" ] && [ "$(val visible)" = 1 ] && pass "and Escape closes it, Start staying open" || fail "the menu stayed: $(val menu) (visible $(val visible))"
xdotool type --delay 80 'Root Level'; sleep 1.5
d | grep -qxE '(item|best) Root Level App' && pass "a search finds a shortcut at the top of the Start Menu folder, beside Programs (SumatraPDF's)" \
    || fail "the Start Menu folder's own shortcut is not found (mutant NOSTARTROOT: SG_START_EXE=<built with -DSG_MUTANT_NOSTARTROOT>)"
xdotool key Escape; sleep 1; [ "$(val visible)" = 1 ] || poke
TBSTYLE 2; poke; poke; shot glass
# Glass's Start is laid out as that era's was: programs on white at the
# left with All Programs (in place) and a search box under them; the user's
# picture over a glass column of places at the right; Shut down at its foot
gr=$(val rect); gx=$(echo "$gr" | cut -d, -f1); gy=$(echo "$gr" | cut -d, -f2); gr2=$(echo "$gr" | cut -d, -f3); gb=$(echo "$gr" | cut -d, -f4)
glassblue() { echo "$1" | awk -F, '{ exit !($3 > $1 + 30 && $1 < 110) }'; }
[ "$(val look)" = glass ] && [ "$(val seven)" = 1 ] && [ $((gr2 - gx)) = 430 ] && [ $((gb - gy)) = 520 ] \
    && pass "Glass: Start of that era's proportions, 430 x 520 ($gr)" || fail "Glass Start: look $(val look) seven $(val seven) rect $gr"
[ "$(px glass $((gx + 120)) $((gy + 400)))" = "255,255,255" ] && glassblue "$(px glass $((gx + 340)) $((gy + 470)))" \
    && [ "$(geo gleft 3)" -le 260 ] && [ "$(geo xright 1)" -gt "$(geo gleft 3)" ] \
    && pass "programs on white at the left, a glass column at the right ($(px glass $((gx + 340)) $((gy + 470))))" \
    || fail "Glass columns: left $(px glass $((gx + 120)) $((gy + 400))) right $(px glass $((gx + 340)) $((gy + 470))) $(val gleft) $(val xright)"
[ "$(geo gsearch 4)" -gt "$(geo gleft 4)" ] && [ "$(px glass $((gx + 200)) $((gy + ($(geo gsearch 2) + $(geo gsearch 4)) / 2)))" = "255,255,255" ] \
    && [ "$(geo xall 4)" -le "$(geo gleft 4)" ] && [ "$(geo xturnoff 1)" -gt "$(geo gleft 3)" ] && [ "$(geo xturnoff 2)" -ge "$(geo gleft 4)" ] \
    && pass "a search box under the programs, All Programs at their foot, Shut down under the glass column" \
    || fail "Glass parts: search $(val gsearch) all $(val xall) shut down $(val xturnoff) left $(val gleft)"
# the search box's magnifier, drawn soft-edged like the rail's glyphs (it was
# a GDI pen: two colours, stepped). Mutant SG_MUTANT_JAGGED_MAGNIFIER (2).
mx=$((gx + $(geo gsearch 3) - 14 - 7)); my=$((gy + ($(geo gsearch 2) + $(geo gsearch 4)) / 2 - 1 - 7))
m=$(convert "$HERE/build/start-glass.png" -crop "14x14+$mx+$my" +repage -format %k info: 2>/dev/null)
[ "${m:-0}" -ge 6 ] && pass "the search box's magnifier is smooth ($m colours)" || fail "jagged search magnifier: ${m:-?} colours (want 6 or more)"
[ "$(val acrylic)" = 72 ] && pass "and it is frosted more, as glass (72)" || fail "Glass acrylic: $(val acrylic)"
click $((gx + 60)) $((gy + ($(geo xall 2) + $(geo xall 4)) / 2))
[ "$(val list | cut -d' ' -f1)" = 1 ] && has "item Zeta Test App" && pass "All Programs lists the programs in place" || fail "Glass All Programs: $(val list)"
# ...in dark text on the white column: in the glass palette's white only the
# icons showed (a user's report, 2026-11-11). Mutant SG_MUTANT_SEVEN_WHITE_LIST.
shot glass-list
lt=$(geo gleft 2); lb=$(geo xall 2)
dark=$(convert "$HERE/build/start-glass-list.png" -crop "160x$((lb - lt - 16))+$((gx + 70))+$((gy + lt + 8))" +repage \
       -colorspace Gray -threshold 40% -format '%[fx:int((1-mean)*w*h+0.5)]' info: 2>/dev/null)
[ "${dark:-0}" -ge 200 ] && pass "...their names in dark text on the white ($dark dark pixels)" \
    || fail "Glass All Programs names do not show on the white: ${dark:-?} dark pixels (want 200 or more)"
click $((gx + 60)) $((gy + ($(geo xall 2) + $(geo xall 4)) / 2))
[ "$(val list | cut -d' ' -f1)" = 0 ] && pass "and Back returns" || fail "Glass Back: $(val list)"
# Start's own look (Start\Look, David 2026-10-02: "select Rounded, then go to
# Start and select Horizon giving you the XP start menu with the centered
# look"): Horizon's Start with the flat bar centred -- over the middle;
# Classic tiles with the Glass bar
SLOOK() { "$WINE" reg add 'HKCU\Software\Stained Glass\Start' /v Look /t REG_DWORD /d "$1" /f >/dev/null 2>&1; }
ALIGN() { "$WINE" reg add 'HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced' /v TaskbarAl /t REG_DWORD /d "$1" /f >/dev/null 2>&1; }
TBSTYLE 0; SLOOK 2; ALIGN 1; poke; poke; shot horizon-centred
cr=$(val rect); cx=$(echo "$cr" | cut -d, -f1); cx2=$(echo "$cr" | cut -d, -f3)
[ "$(val look)" = horizon ] && [ "$(val xp)" = 1 ] && [ $((cx2 - cx)) = 384 ] && [ "$cx" = $(( (W - 384) / 2 )) ] \
    && pass "Start's own look Horizon with a centred flat bar: that era's Start, over the middle ($cr)" \
    || fail "Start Look 2: look $(val look) xp $(val xp) rect $cr (want x $(( (W - 384) / 2 )))"
ALIGN 0; TBSTYLE 2; SLOOK 0; poke; poke
[ "$(val look)" = flat ] && [ "$(val xp)" = 0 ] && [ "$(val seven)" = 0 ] \
    && pass "Start's own look Classic with the Glass bar: the tiles" || fail "Start Look 0 with Glass bar: look $(val look) xp $(val xp) seven $(val seven)"
"$WINE" reg delete 'HKCU\Software\Stained Glass\Start' /v Look /f >/dev/null 2>&1
"$WINE" reg delete 'HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced' /v TaskbarAl /f >/dev/null 2>&1
TBSTYLE 0
"$WINE" reg add 'HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize' /v SystemUsesLightTheme /t REG_DWORD /d 0 /f >/dev/null 2>&1
poke; poke

# --- keyboard -------------------------------------------------------------------
xdotool key Down; sleep 0.8
d | grep -q '^selected ' && pass "arrow keys select in the list: $(d | sed -n 's/^selected //p')" || fail "no selection on Down"
xdotool key Tab; sleep 0.8
[ "$(d | sed -n 's/^selected-tile //p')" = "File Explorer" ] && pass "Tab goes to the tiles" || fail "Tab: $(d | grep selected)"

# --- search ----------------------------------------------------------------------
xdotool type --delay 80 note; sleep 1.5
[ "$(val search)" = note ] && [ "$(d | sed -n 's/^best //p')" = Notepad ] && pass "typing searches; Notepad is the best match for 'note'" || fail "search: $(val search) / $(d | grep '^best')"
has "item File Explorer" && fail "search results still list File Explorer" || pass "and only what matches is listed"
shot search
xdotool key Escape; sleep 1
[ "$(val visible)" = 0 ] && pass "Escape with a search typed closes Start, as Windows' does" || fail "Escape left Start open: search '$(val search)' (mutant START_ESC_CLEARS: SG_START_EXE=<built with -DSG_MUTANT_START_ESC_CLEARS>)"
poke; [ "$(val visible)" = 1 ] && [ "$(val search)" = "" ] && pass "and Start opens again with the search empty" || fail "reopened: visible $(val visible) search '$(val search)'"
xdotool type --delay 80 uninstall; sleep 1.5
[ "$(d | sed -n 's/^best //p')" = "Apps & features" ] && pass "settings are found too: 'uninstall' -> Apps & features" || fail "settings search: $(d | grep '^best')"
xdotool key Escape; sleep 1; poke
# GitHub #23: the Region, Language and keyboard pages by their words, as Windows' Start finds them
# (mutant SG_MUTANT_START_FEW_SETTINGS)
for w in region:"Region settings" language:"Language settings" keyboard:"Edit language and keyboard options" printer:"Printers & scanners" wifi:"Wi-Fi settings"; do
    xdotool type --delay 80 "${w%%:*}"; sleep 1.5
    if d | grep -qxE "(best|item) ${w#*:}"; then pass "'${w%%:*}' finds ${w#*:}"
    else fail "'${w%%:*}' search: $(d | grep -E '^(best|item)' | head -4 | tr '\n' ' ')"; fi
    xdotool key Escape; sleep 1; poke
done
xdotool type --delay 80 environment; sleep 1.5
d | sed -n 's/^best //p' | grep -q '^Edit .*environment variables' \
    && pass "'environment' finds the environment variables, as Windows' Start does ($(d | sed -n 's/^best //p'))" \
    || fail "environment search: $(d | grep '^best') $(d | grep '^item' | head -3 | tr '\n' ' ')"
xdotool key Escape; sleep 1; poke
xdotool type --delay 80 txt; sleep 1.5
[ "$(d | sed -n 's/^best //p')" = Notepad ] && pass "apps are found by what they open: 'txt' -> Notepad" || fail "keyword search: $(d | grep '^best')"
xdotool key Escape; sleep 1; poke
xdotool type --delay 80 quill; sleep 1.5
{ [ "$(d | sed -n 's/^best //p')" = Quill64 ] && has "item Quill Manual"; } \
    && pass "as well matched, a program comes before a document: 'quill' -> Quill64, then Quill Manual (a document)" \
    || fail "program before document: $(d | grep -E '^(best|item)' | head -3 | tr '\n' ' ') (mutant START_DOCS_EQUAL: SG_START_EXE=<built with -DSG_MUTANT_START_DOCS_EQUAL>)"
xdotool key Escape; sleep 1; poke
xdotool type --delay 80 gimp; sleep 1.5
[ "$(d | sed -n 's/^best //p')" = "GNU Image Manipulation Program" ] \
    && pass "a Linux app is found by its .desktop file's name: 'gimp' -> GNU Image Manipulation Program" \
    || fail "Linux app words: $(d | grep -E '^(best|item)' | head -3 | tr '\n' ' ') (mutant START_NOLINUXWORDS)"
xdotool key Escape; sleep 1; poke
xdotool type --delay 80 quasar; sleep 1.5
{ [ "$(d | sed -n 's/^best //p')" = "Quasar Live" ] && ! d | grep -qxE '(item|best) Quasar'; } \
    && pass "a shortcut whose program is gone is not offered: 'quasar' -> Quasar Live only (Wireshark's leftover)" \
    || fail "dead shortcut: $(d | grep -E '^(best|item)' | head -3 | tr '\n' ' ') (mutant START_DEADLINKS)"
xdotool key Escape; sleep 1
[ "$(val visible)" = 0 ] && pass "and Escape closes Start" || fail "still open"

poke; xdotool type --delay 80 note; sleep 1; xdotool key Return; sleep 3
[ "$(val launched)" = Notepad ] && [ "$(val visible)" = 0 ] && pass "Enter runs the best match and closes Start" || fail "Enter: launched '$(val launched)' visible $(val visible)"
xdotool search --name 'Notepad' >/dev/null 2>&1 && pass "Notepad is running" || fail "no Notepad window"

# --- context menu: pin and unpin ------------------------------------------------------
poke; xdotool type --delay 80 zeta; sleep 1.5
# the best match row: below the search field and its header, at 96 DPI
click 110 $((panel_y + 112)) 3
[ "$(val menu)" = context ] && pass "right-click opens the app's menu: $(val menu_items)" || fail "no context menu: $(val menu)"
case "$(val menu_items)" in "Pin to Start,Pin to taskbar,Start at sign-in,Run as administrator,Run with debugging,Open file location,Uninstall") pass "Pin to Start, Pin to taskbar, Start at sign-in, Run as administrator, Run with debugging, Open file location, Uninstall" ;; *) fail "context items: $(val menu_items)" ;; esac
shot context
xdotool key p; sleep 1.2
has "tile Zeta Test App" && pass "Pin to Start adds a tile" || fail "not pinned: $(d | grep '^tile')"
"$WINE" reg query 'HKCU\Software\Stained Glass\Start' /v Pinned 2>/dev/null | grep -q 'Zeta Test App' && pass "the pins are kept in HKCU\\Software\\Stained Glass\\Start" || fail "Pinned not in the registry"
xdotool key Escape; sleep 0.8; [ "$(val visible)" = 1 ] || poke
# the new tile: the fourth pinned (File Explorer, Control Panel, Notepad, RDC, Zeta) -> second row, second column
n=$(d | grep -c '^tile')
col=$(( (n - 1) % 3 )); row=$(( (n - 1) / 3 ))
click $((384 + col * 104 + 50)) $((panel_y + 40 + row * 104 + 50)) 3
case "$(val menu_items)" in "Unpin from Start,"*) pass "a tile's menu offers Unpin" ;; *) fail "tile menu: $(val menu_items)" ;; esac
xdotool key p; sleep 1.2
has "tile Zeta Test App" && fail "still pinned" || pass "Unpin from Start removes the tile"
# Run with debugging: Report a problem runs the app with Wine's debug log (David 2026-09-29)
[ "$(val visible)" = 1 ] || poke
xdotool key Escape; sleep 0.5; [ "$(val visible)" = 1 ] || poke
xdotool type --delay 80 zeta; sleep 1.5
click 110 $((panel_y + 112)) 3
xdotool key d; sleep 3
dbg=$(sg_own_pids sg-bugreport64.exe ' --run ' | head -1)   # this gate's, never the person's
[ "$(val launched)" = "debug Zeta Test App" ] && [ -n "$dbg" ] \
    && pass "Run with debugging starts Report a problem's --run on the app" || fail "debugging: launched '$(val launched)', run '$dbg'"
sg_kill_own sg-bugreport64.exe; sg_kill_own sg-debug-run; sleep 1
[ "$(val visible)" = 1 ] || poke
# Pin to taskbar: a shortcut where the taskbar keeps its pins (wine-sg 0485), in its order
TBPINS="$WINEPREFIX/drive_c/users/$(id -un)/AppData/Roaming/Microsoft/Internet Explorer/Quick Launch/User Pinned/TaskBar"
[ "$(val visible)" = 1 ] || poke
xdotool key Escape; sleep 0.5; [ "$(val visible)" = 1 ] || poke
xdotool type --delay 80 zeta; sleep 1.5
click 110 $((panel_y + 112)) 3
xdotool key k; sleep 1.5
[ -f "$TBPINS/Zeta Test App.lnk" ] && "$WINE" reg query 'HKCU\Software\Stained Glass\Taskbar' /v PinOrder 2>/dev/null | grep -q 'Zeta Test App.lnk' \
    && pass "Pin to taskbar: a shortcut in User Pinned\\TaskBar, last in PinOrder" || fail "taskbar pin: $(ls "$TBPINS" 2>&1 | tr '\n' ' ')"
[ "$(val visible)" = 1 ] || poke
xdotool key Escape; sleep 0.5; [ "$(val visible)" = 1 ] || poke
xdotool type --delay 80 zeta; sleep 1.5
click 110 $((panel_y + 112)) 3
case "$(val menu_items)" in *"Unpin from taskbar"*) pass "then its menu offers Unpin from taskbar" ;; *) fail "taskbar unpin item: $(val menu_items)" ;; esac
xdotool key k; sleep 1.5
[ -f "$TBPINS/Zeta Test App.lnk" ] && fail "Unpin from taskbar left the shortcut" || pass "Unpin from taskbar removes it"
# Start at sign-in (David 2026-10-03: a startup item turned off could not be
# turned on again): a shortcut in the user's Startup folder; for one in the
# common Startup folder (an installer's), its StartupApproved mark in HKLM
USTARTUP="$WINEPREFIX/drive_c/users/$(id -un)/AppData/Roaming/Microsoft/Windows/Start Menu/Programs/Startup"
CSTARTUP="$WINEPREFIX/drive_c/ProgramData/Microsoft/Windows/Start Menu/Programs/StartUp"
APPROVED='Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\StartupFolder'
zmenu() { [ "$(val visible)" = 1 ] || poke; xdotool key Escape; sleep 0.5; [ "$(val visible)" = 1 ] || poke
          xdotool type --delay 80 zeta; sleep 1.5; click 110 $((panel_y + 112)) 3; }
zmenu
xdotool key g; sleep 1.5
ls "$USTARTUP"/Zeta* "$WINEPREFIX"/drive_c/users/*/AppData/Roaming/Microsoft/Windows/Start\ Menu/Programs/[Ss]tart[Uu]p/Zeta* 2>/dev/null | grep -q . \
    && pass "Start at sign-in: a shortcut in the user's Startup folder" || fail "no Startup shortcut: launched '$(val launched)'"
zmenu
case "$(val menu_items)" in *"Don't start at sign-in"*) pass "then its menu offers Don't start at sign-in" ;; *) fail "startup item: $(val menu_items)" ;; esac
xdotool key g; sleep 1.5
ls "$WINEPREFIX"/drive_c/users/*/AppData/Roaming/Microsoft/Windows/Start\ Menu/Programs/[Ss]tart[Uu]p/Zeta* 2>/dev/null | grep -q . \
    && fail "Don't start at sign-in left the shortcut" || pass "Don't start at sign-in removes it"
# everyone's, turned off (as Task Manager does): turned on again where it is
mkdir -p "$CSTARTUP"
find "$WINEPREFIX/drive_c" -name 'Zeta Test App.lnk' -path '*Deepest*' -exec cp {} "$CSTARTUP/" \;
"$WINE" reg add "HKLM\\$APPROVED" /v 'Zeta Test App.lnk' /t REG_BINARY /d 030000000000000000000000 /f >/dev/null 2>&1
zmenu
case "$(val menu_items)" in *"Pin to taskbar,Start at sign-in"*) pass "everyone's startup shortcut turned off: Start at sign-in offered" ;; *) fail "off item: $(val menu_items)" ;; esac
xdotool key g; sleep 2
"$WINE" reg query "HKLM\\$APPROVED" /v 'Zeta Test App.lnk' 2>/dev/null | grep -q 'REG_BINARY *02' \
    && ! ls "$WINEPREFIX"/drive_c/users/*/AppData/Roaming/Microsoft/Windows/Start\ Menu/Programs/[Ss]tart[Uu]p/Zeta* >/dev/null 2>&1 \
    && pass "and it turns it on again (its HKLM mark 02, no second shortcut)" \
    || fail "everyone's item not turned on: $("$WINE" reg query "HKLM\\$APPROVED" /v 'Zeta Test App.lnk' 2>&1 | tr -d '\r' | grep Zeta)"
rm -f "$CSTARTUP/Zeta Test App.lnk"
xdotool key Escape; sleep 0.8; [ "$(val visible)" = 1 ] || poke   # Escape closed it; the rail needs it open

# --- the rail -----------------------------------------------------------------------
click 24 $((panel_y + 28))
[ "$(val rail_open)" = 1 ] && pass "the menu button opens the rail with its labels" || fail "rail did not open"
shot rail
click 24 $((panel_y + 28))
click 24 $((panel_y + 640 - 28))
[ "$(val menu)" = power ] && pass "Power opens its menu: $(val menu_items)" || fail "no power menu"
case "$(val menu_items)" in "Lock,Sign out,Sleep,Restart,Shut down") pass "Lock, Sign out, Sleep (logind allows it; not Hibernate), Restart, Shut down" ;; *) fail "power items: $(val menu_items)" ;; esac
shot power
: > "$T/ctl.log"
xdotool key s; sleep 2
grep -qx 'sleep suspend' "$T/ctl.log" && pass "Sleep asks sg-settingsctl to lock and suspend" || fail "Sleep did not ask: $(cat "$T/ctl.log")"
[ "$(val launched)" = Sleep ] && [ "$(val visible)" = 0 ] && pass "Sleep closes Start" || fail "after Sleep: launched '$(val launched)' visible $(val visible)"
touch "$T/cannot-sleep"
poke
click 24 $((panel_y + 640 - 28))
xdotool key Escape; sleep 2          # the menu closing asks logind again
click 24 $((panel_y + 640 - 28))
case "$(val menu_items)" in "Lock,Sign out,Restart,Shut down") pass "Sleep leaves the menu when logind says no (asked again after each menu)" ;; *) fail "with no suspend: $(val menu_items)" ;; esac
xdotool key Escape; sleep 0.8
# an update installed that finishes at the next start (Install now, apt: reboot-required): the
# restart says so, as Windows' "Update and restart" (i1295). Mutant: START_REBOOT_REQUIRED_PLAIN.
echo '*** System restart required ***' > "$T/reboot-required"
click 24 $((panel_y + 640 - 28))
case "$(val menu_items)" in *",Update and restart,Shut down") pass "an update waiting for a restart: Update and restart" ;; *) fail "with reboot-required: $(val menu_items)" ;; esac
xdotool key Escape; sleep 0.8
rm -f "$T/reboot-required"
rm -f "$T/cannot-sleep"
click 24 $((panel_y + 640 - 28))
xdotool key Escape; sleep 2
"$WINE" reg add 'HKLM\Software\Microsoft\Windows\CurrentVersion\Policies\Explorer' /v NoClose /t REG_DWORD /d 1 /f >/dev/null 2>&1
click 24 $((panel_y + 640 - 28))
case "$(val menu_items)" in "Lock,Sign out") pass "machine policy NoClose takes Restart and Shut down away" ;; *) fail "with NoClose: $(val menu_items)" ;; esac
xdotool key Escape; sleep 0.8

# --- Settings > Personalization > Start ------------------------------------------------------
xdotool key Escape; sleep 0.5
[ "$(val visible)" = 1 ] && { poke; }
START_REG='HKCU\Software\Stained Glass\Start'
setreg() { "$WINE" reg add "$1" /v "$2" /t REG_DWORD /d "$3" /f >/dev/null 2>&1; }
setreg "$START_REG\\Usage" Quasar 50   # the leftover, started often before its program was uninstalled
poke
d | sed -n '/^header Most used$/,/^header [^M]/p' | grep -qxF "item Quasar" \
    && fail "Most used offers a shortcut whose program is gone (Dropbox's, Wireshark's leftovers)" \
    || pass "Most used leaves out a shortcut whose program is gone"
d | sed -n '/^header Most used$/{n;p;}' | grep -qxF "item Notepad" && pass "Most used: Notepad, started from Start earlier" || fail "Most used: $(d | grep -A1 '^header Most used' | tr '\n' '|')"
has "header Suggested" && pass "a suggestion: an app that came with the system, never started" || fail "no Suggested group"
poke
setreg 'HKCU\Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager' SubscribedContent-338388Enabled 0
setreg 'HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced' Start_TrackProgs 0
poke
has "header Suggested" && fail "suggestions still shown when turned off" || pass "suggestions off: none"
has "header Most used" && fail "most used still shown when turned off" || pass "most used off: none"
poke
setreg "$START_REG" ShowAppList 0
poke
[ "$(val list | cut -d' ' -f1)" = 0 ] && [ "$(val rect)" = "0,$panel_y,388,$((H - BAR))" ] && pass "app list off: tiles only, narrower ($(val rect))" || fail "app list off: $(val list) $(val rect)"
shot nolist
xdotool type --delay 80 note; sleep 1.5
[ "$(val list | cut -d' ' -f1)" = 1 ] && [ "$(d | sed -n 's/^best //p')" = Notepad ] && pass "and typing still searches, in a list that appears" || fail "search without the list: $(val list) $(d | grep '^best')"
xdotool key Escape; sleep 0.8; xdotool key Escape; sleep 0.8
setreg "$START_REG" ShowAppList 1
setreg "$START_REG" MoreTiles 1
poke
case "$(val list)" in *"tile_cols=4"*) [ "$(val rect)" = "0,$panel_y,812,$((H - BAR))" ] && pass "more tiles: four columns ($(val rect))" || fail "more tiles rect: $(val rect)" ;; *) fail "more tiles: $(val list)" ;; esac
poke
setreg "$START_REG" MoreTiles 0
setreg "$START_REG" FullScreen 1
poke
[ "$(val rect)" = "0,0,$W,$((H - BAR))" ] && pass "full screen: all of the screen above the taskbar" || fail "full screen: $(val rect)"
shot fullscreen
poke
setreg "$START_REG" FullScreen 0
"$WINE" "$T/poke.exe" search >/dev/null 2>&1; sleep 2
[ "$(val visible)" = 1 ] && pass "the taskbar's search opens Start" || fail "search did not open Start"
"$WINE" "$T/poke.exe" search >/dev/null 2>&1; sleep 2
[ "$(val visible)" = 1 ] && pass "and a second search keeps it open (it does not toggle)" || fail "search toggled Start closed"
poke
if [ -n "${SG_TASKBAR_POSITIONS:-}" ]; then
    # a wine-sg whose taskbar moves (0164): Start stands beside it
    setreg 'HKCU\Software\Stained Glass\Taskbar' Position 1; "$WINE" "$T/poke.exe" tray >/dev/null 2>&1; sleep 2
    poke
    [ "$(val rect)" = "0,$BAR,708,$((BAR + 640))" ] && pass "taskbar at the top: Start opens below it" || fail "top: $(val rect)"
    poke
    setreg 'HKCU\Software\Stained Glass\Taskbar' Position 2; "$WINE" "$T/poke.exe" tray >/dev/null 2>&1; sleep 2
    poke
    [ "$(val rect)" = "$((W - 62 - 708)),0,$((W - 62)),640" ] && pass "taskbar on the right: Start opens at the top right, beside it" || fail "right: $(val rect)"
    poke
    setreg 'HKCU\Software\Stained Glass\Taskbar' Position 3; "$WINE" "$T/poke.exe" tray >/dev/null 2>&1; sleep 2
fi

# --- the centred layout (Settings > Personalization > Start > Start layout) -------------------
[ "$(val visible)" = 1 ] && poke
setreg "$START_REG" Centered 1
setreg 'HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced' Start_TrackProgs 1
poke
cx=$(( (W - 640) / 2 )); cy=$((H - BAR - 12 - 624))
[ "$(val centered)" = 1 ] && [ "$(val rect)" = "$cx,$cy,$((cx + 640)),$((H - BAR - 12))" ] && pass "centred: in the middle, above the taskbar ($(val rect))" || fail "centred: $(val centered) $(val rect)"
# taskbar aligned Left: the centred Start anchors over the left Start button, not the middle (David 2026-09-29)
[ "$(val visible)" = 1 ] && poke
setreg 'HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced' TaskbarAl 0
poke
[ "$(val rect)" = "12,$cy,$((12 + 640)),$((H - BAR - 12))" ] && pass "centred + Left alignment: Start on the left ($(val rect))" || fail "centred Left: $(val rect)"
[ "$(val visible)" = 1 ] && poke
setreg 'HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced' TaskbarAl 1
poke
[ "$(val list | cut -d' ' -f1)" = 0 ] && has "tile File Explorer" && pass "Pinned apps, no list until asked" || fail "centred content: $(val list) $(d | grep '^tile' | tr '\n' '|')"
shot centered
colors=$(import -window "$P" -depth 4 "$T/c.gif" 2>/dev/null; identify -format '%k' "$T/c.gif" 2>/dev/null || echo 1)
[ "${colors:-1}" -ge 8 ] && pass "it paints the search box, icons and names ($colors colours)" || fail "flat centred panel ($colors colours)"
xdotool type --delay 80 zeta; sleep 1.5
[ "$(val list | cut -d' ' -f1)" = 1 ] && [ "$(d | sed -n 's/^best //p')" = "Zeta Test App" ] && pass "typing searches in the centred layout" || fail "centred search: $(val list) $(d | grep '^best')"
xdotool key Return; sleep 3
[ "$(val launched)" = "Zeta Test App" ] && [ "$(val visible)" = 0 ] && pass "Enter runs it and closes Start" || fail "centred Enter: '$(val launched)' $(val visible)"
poke
d | grep -qxF "rec Zeta Test App" && pass "Recommended: the app just used ($(d | sed -n 's/^rec //p' | tr '\n' ',' ))" || fail "Recommended: $(d | grep '^rec' | tr '\n' '|')"
click $((cx + 640 - 91)) $((cy + 82))
[ "$(val list | cut -d' ' -f1)" = 1 ] && has "header Z" && pass "All apps shows the whole list" || fail "All apps: $(val list)"
xdotool key Escape; sleep 1
[ "$(val visible)" = 1 ] && [ "$(val list | cut -d' ' -f1)" = 0 ] && pass "Escape goes back to Pinned" || fail "Escape from All apps: $(val visible) $(val list)"
click $((cx + 640 - 48)) $((cy + 624 - 32))
case "$(val menu_items)" in Lock,Sign\ out*) pass "the power button opens its menu" ;; *) fail "centred power: $(val menu) $(val menu_items)" ;; esac
xdotool key Escape; sleep 0.8
[ "$(val visible)" = 1 ] || poke
click $((cx + 32 + 48)) $((cy + 104 + 42))
[ "$(val launched)" = "File Explorer" ] && pass "a click on a pinned app runs it" || fail "pinned click: '$(val launched)'"
setreg "$START_REG" Centered 0
poke
[ "$(val centered)" = 0 ] && [ "$(val rect)" = "0,$panel_y,708,$((H - BAR))" ] && pass "and back to the tiles (the default)" || fail "back: $(val rect)"
# the tiles layout is rebuilt with fresh settings, not left in the centred state's stale list (David 2026-09-29)
[ "$(d | grep -c '^item')" -ge 5 ] && d | grep -q '^header ' && pass "back to Tiles restores the full app list (not blank/cut off)" || fail "tiles after centred: items=$(d | grep -c '^item') headers=$(d | grep -c '^header')"

# --- the screen's scale ---------------------------------------------------------------
# The looks size the title bars by the screen (Style\Scale8, here as on a
# 1200-line screen: 12 eighths); Start, like the taskbar and Windows' own,
# follows the display scale only: at 100% it stays as it is (David
# 2026-10-05: "really big now on 1080p screens").
[ "$(val visible)" = 1 ] && { xdotool key Escape; sleep 0.5; xdotool key Escape; sleep 0.8; }
SG_FAKE_SCREEN_HEIGHT=1200 "$WINE" "$HERE/build/sg-control64.exe" --set metrics >/dev/null 2>&1; sleep 2
poke
set -- $(val rect | tr ',' ' ')
[ $# = 4 ] && [ $(( $3 - $1 )) = 708 ] \
    && pass "the title bars' screen scale (12 eighths) leaves Start as it is at 100%: $(val rect)" || fail "Start at Scale8 12: $(val rect) (want 708 wide)"
xdotool key Escape; sleep 0.8
SG_FAKE_SCREEN_HEIGHT=800 "$WINE" "$HERE/build/sg-control64.exe" --set metrics >/dev/null 2>&1; sleep 2
# Settings > Display > Scale changed while Start runs: Start follows at once,
# as Windows' does (David 2026-10-05: "changing that does not seem to
# actually change the task bar size"; it waited for the next sign-in).
# Mutants: SG_MUTANT_SCALE_NO_BROADCAST (sg-control), SG_MUTANT_START_SCALE_ONCE.
"$WINE" "$HERE/build/sg-control64.exe" --set scale 150 >/dev/null 2>&1; sleep 2
poke
set -- $(val rect | tr ',' ' ')
[ $# = 4 ] && [ $(( $3 - $1 )) -ge 1000 ] \
    && pass "Scale 150% applies to a running Start at once: $(val rect)" || fail "Start after Scale 150%: $(val rect) (want ~1062 wide)"
xdotool key Escape; sleep 0.8
"$WINE" "$HERE/build/sg-control64.exe" --set scale 100 >/dev/null 2>&1; sleep 2
poke
set -- $(val rect | tr ',' ' ')
[ $# = 4 ] && [ $(( $3 - $1 )) = 708 ] && pass "and back at 100%: $(val rect)" || fail "Start back at 100%: $(val rect)"
xdotool key Escape; sleep 0.8

# --- click away --------------------------------------------------------------------------
[ "$(val visible)" = 1 ] || poke
click 1000 300
[ "$(val visible)" = 0 ] && pass "clicking outside closes Start" || fail "still open after clicking away"

# --- Alt+F4 ----------------------------------------------------------------------------------
# Alt+F4 with Start open closes Start, and Start opens again next time, as on
# Windows (apps11 2026-11-23: the panel was destroyed and Start never opened
# again until the next sign-in). Mutant: SG_MUTANT_START_ALTF4_DESTROYS.
poke
if [ "$(val visible)" = 1 ]; then
    xdotool key alt+F4; sleep 1.5
    [ "$(val visible)" = 0 ] && pass "Alt+F4 closes Start" || fail "Alt+F4: visible $(val visible)"
    poke
    [ "$(val visible)" = 1 ] && xdotool search --name '^Start$' >/dev/null 2>&1 \
        && pass "and Start opens again after Alt+F4" || fail "Start did not open again after Alt+F4 (visible $(val visible))"
    xdotool key Escape; sleep 0.8
else
    fail "Start did not open before the Alt+F4 check"
fi

echo
[ "$RC" -eq 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit "$RC"
