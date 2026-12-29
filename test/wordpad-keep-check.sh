#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate: what WordPad (sg-wordpad) keeps of a document it opens and saves (ledger i1868), and that it says so when it cannot.
#
#  - keep.docx and keep.odt (test/wordpad-mkkeep.py: lists of three levels starting at 3, going on after a plain
#    paragraph and beginning again at 1, "a)" and "(i)" labels, bullets of two levels, line spacing of 1.5 and 1.15
#    lines, exact and least heights, an A4 landscape page) are saved as .docx, .odt and .rtf, and the .rtf as .docx:
#    LibreOffice reads every number, the levels, spacing and page are read here;
#  - the bar "WordPad can't show all of this document's formatting" is there for each of a page break, capitals, a
#    border, a heading, a link, a shaded cell, columns, "1.1." numbers, a foot note, a footer, text effects, an RTF
#    header, list and shape -- and not for keep.*, what WordPad saved itself, or a plain file; its cross and File >
#    New take it away.
#
# The line spacing needs wine-sg 8956. SG_WINE_DIR, SG_WORDPAD_EXE, SG_WORDPAD_DPY as in test/wordpad-check.sh.
# Mutants: SG_MUTANT_LIST_FLAT, SG_MUTANT_LIST_START_ONE (docmodel.c), SG_MUTANT_NO_WARNING (main.c).
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_WORDPAD_EXE:-$HERE/build/sg-wordpad64.exe}"
OUT="$HERE/build"
RC=0; DPY="${SG_WORDPAD_DPY:-198}"; XP=""
# every row that can be there is counted: one that did not run is a failure at the end (WANT_ROWS)
ROWS=0; WANT_ROWS=53
pass() { echo "PASS  $*"; ROWS=$((ROWS + 1)); }
fail() { echo "FAIL  $*"; RC=1; ROWS=$((ROWS + 1)); }

MINGW="${MINGW:-x86_64-w64-mingw32-gcc}"
for need in Xvfb xdotool xwininfo unzip import python3 soffice "$MINGW"; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
if [ -x "$WINE_DIR/bin/wine" ]; then WINE="$WINE_DIR/bin/wine"; WINESERVER="$WINE_DIR/bin/wineserver"
elif [ -x "$WINE_DIR/wine" ]; then WINE="$WINE_DIR/wine"; WINESERVER="$WINE_DIR/server/wineserver"
else echo "SKIP: no wine in $WINE_DIR"; exit 77; fi
[ -f "$EXE" ] || { echo "SKIP: $EXE missing"; exit 77; }
mkdir -p "$OUT"

T=$(mktemp -d /var/tmp/sg-wordpad-keep.XXXXXX); chmod 755 "$T"
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WINESERVER" -k 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    rm -f "/tmp/.X${DPY}-lock"; rm -rf "$T"
}
trap cleanup EXIT INT TERM

Xvfb ":$DPY" -screen 0 1280x800x24 -nolisten tcp >/dev/null 2>&1 & XP=$!
mkdir -p "$T/home" "$T/pfx"
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=' WINEDEBUG=-all HOME="$T/home" WINESERVER
w() { "$WINE" "$@"; }
w wineboot --init >/dev/null 2>&1; "$WINESERVER" -w
C="$WINEPREFIX/drive_c"
"$MINGW" -O2 -municode -o "$C/probe.exe" "$HERE/test/sg-wordpad-probe.c" -lgdi32 -luser32 || { echo "FAIL  probe did not build"; exit 1; }
for r in "$HERE"/theme/5*.reg; do w regedit /S "$(w winepath -w "$r" 2>/dev/null | tr -d '\r')" >/dev/null 2>&1; done
reg() { w reg add "$@" /f >/dev/null 2>&1; }
reg 'HKCU\Software\Wine\Explorer' /v Desktop /d shell
reg 'HKCU\Software\Wine\Explorer\Desktops' /v shell /d 1280x800
# programs are started here from the script, not by the person: the foreground lock (wine-sg 9930, on in a new
# account) would keep one that starts just after keys were typed behind the desktop, and its keys went nowhere
reg 'HKCU\Control Panel\Desktop' /v ForegroundLockTimeout /t REG_DWORD /d 0
WEXE=$(w winepath -w "$EXE" 2>/dev/null | tr -d '\r')
# App Paths as defaults/68-sg-wordpad.reg has them, pointing at this build.
reg 'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\wordpad.exe' /ve /d "$WEXE"
reg 'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\write.exe' /ve /d "$WEXE"
"$WINESERVER" -w
WINEDEBUG=trace+explorer w explorer /desktop=shell,1280x800 > "$T/explorer.out" 2>&1 &
i=0; while ! grep -q 'desktop message loop starting' "$T/explorer.out" 2>/dev/null && [ $i -lt 60 ]; do sleep 0.5; i=$((i + 1)); done
mkdir -p "$C/t" "$C/pr"
python3 "$HERE/test/wordpad-mkkeep.py" "$C/t"

D="$C/wp.dump"
shot() { import -window root "$OUT/wordpad-keep-$1.png" 2>/dev/null; }
dv() { sed -n "s/^$1 //p" "$D" 2>/dev/null | head -1 | tr -d '\r'; }
wait_dump() {       # key value [seconds]
    i=0; while [ "$(dv "$1")" != "$2" ] && [ $i -lt $(( ${3:-15} * 2 )) ]; do sleep 0.5; i=$((i + 1)); done
    [ "$(dv "$1")" = "$2" ]
}
# the centre of the ribbon item with this label; +dx for the arrow part
item() { tr -d '\r' < "$D" | awk -v l="$1" '$1 == "item" { n = $8; for (i = 9; i <= NF; i++) n = n " " $i; if (n == l) { print int(($3 + $5) / 2), int(($4 + $6) / 2), $5; exit } }'; }
click() { lbl=$1; set -- $(item "$1"); [ $# -eq 3 ] || { echo "  (no item $lbl)"; return 1; }; xdotool mousemove "$1" "$2" click 1; sleep 0.6; }
click_arrow() { set -- $(item "$1"); [ $# -eq 3 ] || return 1; xdotool mousemove $(( $3 - 5 )) "$2" click 1; sleep 0.8; }
running() { [ -n "$(sg_own_pids sg-wordpad64.exe)" ]; }   # this gate's, never the person's WordPad
quit() { sg_kill_own sg-wordpad64.exe; i=0; while running && [ $i -lt 20 ]; do sleep 0.3; i=$((i + 1)); done; rm -f "$D"; }
start() { quit; SG_WORDPAD_DUMP='C:\wp.dump' w "$@" >/dev/null 2>&1 & }
front() { w 'C:\probe.exe' activate "$1" >/dev/null 2>&1; sleep 0.6; }
box() { xwininfo -root -tree | grep -c "\"$1\""; }
wait_box() {        # title 1|0: until that dialog is there, or gone (30 s)
    i=0; while [ "$(box "$1")" != "$2" ] && [ $i -lt 150 ]; do sleep 0.2; i=$((i + 1)); done; [ "$(box "$1")" = "$2" ]
}
savebox() {         # the open Save As box: type the Windows path, Enter, and wait for the file
    wait_box "Save As" 1 || { fail "no Save As box for $1"; return; }
    sleep 0.7; xdotool key ctrl+a; xdotool type --delay 30 "$1"; sleep 0.3; xdotool key Return
    wait_box "Save As" 0 || { fail "the Save As box stays open for $1"; shot fail-saveas; xdotool key Escape; sleep 1; return; }
    f="$C/$(printf '%s' "${1#c:}" | tr '\\' /)"
    case $1 in *.txt) ;; *) i=0; while [ ! -s "$f" ] && [ $i -lt 75 ]; do sleep 0.2; i=$((i + 1)); done ;; esac
    sleep 0.8
}
saveas() { xdotool key F12; savebox "$1"; }
# rows FILE OUTPUT WHAT NAME...: one row for each NAME, "NAME yes" in OUTPUT; a FILE that is not there fails them all
rows() {
    file=$1; o=$2; what=$3; shift 3
    for k in "$@"; do
        [ -s "$file" ] || { fail "$what: $k (nothing was saved)"; continue; }
        grep -q "^$k yes" "$o" && pass "$what: $k" || fail "$what: $k missing"
    done
}

# labels FILE: every line LibreOffice makes of it, with the lists' labels
labels() { ( cd "$C/t" && rm -rf "$T/txt" && HOME="$T/lo" timeout 120 soffice --headless --convert-to txt:Text --outdir "$T/txt" "$1" >/dev/null 2>&1 ); sed 's/^\xef\xbb\xbf//; s/^[[:space:]]*//; s/[[:space:]]\{1,\}/ /g' "$T/txt/"*.txt 2>/dev/null | tr -d '\r' | grep -v '^$'; }
cat > "$T/want" <<'EOF'
3. one
a) sub
b) sub two
(i) deep
4. two
a) again
Between.
5. three
Then.
1. fresh
2. fresh two
EOF
cat > "$T/look.py" <<'EOF'
# levels, line spacing and page of a .docx or .odt
import re, sys, zipfile
f = sys.argv[1]
z = zipfile.ZipFile(f)
def tw(v):
    n = float(re.match(r"-?[\d.]+", v).group(0))
    return round(n * (1440 if v.endswith("in") else 20))
if f.endswith(".docx"):
    d = z.read("word/document.xml").decode()
    ps = re.findall(r"<w:p>.*?</w:p>", d, re.S)
    text = lambda p: "".join(re.findall(r"<w:t[^>]*>([^<]*)</w:t>", p))
    lv = {text(p): re.search(r'<w:ilvl w:val="(\d)"', p) for p in ps}
    level = {k: int(v.group(1)) if v else -1 for k, v in lv.items()}
    sp = {text(p): re.search(r'w:line="(\d+)" w:lineRule="(\w+)"', p).groups() for p in ps}
    want = dict(half=("360", "auto"), fifteen=("276", "auto"), exact=("600", "exact"), least=("500", "atLeast"))
    page = [int(re.search(x, d).group(1)) for x in (r'<w:pgSz w:w="(\d+)"', r'<w:pgSz[^>]*w:h="(\d+)"', r'<w:pgMar[^>]*w:left="(\d+)"', r'<w:pgMar w:top="(\d+)"', r'<w:pgMar[^>]*w:right="(\d+)"', r'<w:pgMar[^>]*w:bottom="(\d+)"')]
else:
    d = z.read("content.xml").decode()
    level, depth = {}, 0
    for m in re.finditer(r"<(/?)text:(list|p)(?=[ >])[^>]*>(?:<text:span[^>]*>([^<]*))?", d):
        if m.group(2) == "list": depth += -1 if m.group(1) else 1
        elif not m.group(1) and m.group(3): level[m.group(3)] = depth - 1
    st = {m.group(1): m.group(2) for m in re.finditer(r'<style:style style:name="(P\d+)"[^>]*>(.*?)</style:style>', d)}
    pst = {m.group(2): st[m.group(1)] for m in re.finditer(r'<text:p text:style-name="(P\d+)"><text:span[^>]*>([^<]*)', d)}
    def spacing(s):
        m = re.search(r'fo:line-height="([^"]+)"', s)
        if m: return ("auto", m.group(1)) if "%" in m.group(1) else ("exact", tw(m.group(1)))
        return ("atLeast", tw(re.search(r'line-height-at-least="([^"]+)"', s).group(1)))
    sp = {k: spacing(v) for k, v in pst.items()}
    want = dict(half=("auto", "150%"), fifteen=("auto", "115%"), exact=("exact", 600), least=("atLeast", 500))
    s = z.read("styles.xml").decode()
    page = [tw(re.search(f'fo:{x}="([^"]+)"', s).group(1)) for x in ("page-width", "page-height", "margin-left", "margin-top", "margin-right", "margin-bottom")]
wl = {"one": 0, "sub": 1, "sub two": 1, "deep": 2, "two": 0, "again": 1, "Between.": -1, "three": 0, "fresh": 0, "fresh two": 0, "dot": 0, "inner dot": 1, "outer dot": 0, "The end.": -1}
print("levels", "yes" if all(level.get(k) == v for k, v in wl.items()) else "no", {k: level.get(k) for k, v in wl.items() if level.get(k) != v})
print("spacing", "yes" if all(sp.get(k) == v for k, v in want.items()) else "no", {k: sp.get(k) for k in want})
print("page", "yes" if all(abs(a - b) <= 2 for a, b in zip(page, (16838, 11906, 1300, 1000, 1100, 1200))) else "no", page)
EOF
kept() {            # FILE FROM: the saved FILE has all of what FROM had
    [ -s "$C/t/$1" ] || { for k in numbers levels spacing page; do fail "$2 as $1: $k (nothing was saved)"; done; return; }
    labels "$1" > "$T/got"
    if head -11 "$T/got" | cmp -s - "$T/want"; then pass "$2 as $1: every number"; else fail "$2 as $1: the numbers are $(head -11 "$T/got" | tr '\n' '|')"; fi
    python3 "$T/look.py" "$C/t/$1" > "$T/look.out" 2>&1
    for k in levels spacing page; do
        grep -q "^$k yes" "$T/look.out" && pass "$2 as $1: $k" || fail "$2 as $1: $(grep "^$k" "$T/look.out" || tail -1 "$T/look.out")"
    done
}
opened() { start "$EXE" "C:\\t\\$1"; wait_dump title "$1 - WordPad" 30 || fail "$1 did not open: '$(dv title)'"; sleep 1.5; }
warned() { if [ "$(dv warning)" = "$2" ]; then pass "$1: $3"; else fail "$1: the bar is '$(dv warning)', not $2"; fi; }

# --- 1. lists, spacing and page through every format ---------------------------------------------------
for from in docx odt; do
    opened "keep.$from"
    shot "$from"
    warned "keep.$from" 0 "nothing is lost, no bar"
    [ "$(dv page)" = "16838 11906 1300 1000 1100 1200" ] && pass "keep.$from: its page is the document's" || fail "keep.$from: page $(dv page)"
    for o in docx odt rtf; do saveas "c:\\t\\k$from.$o"; done
    kept "k$from.docx" "keep.$from"
    kept "k$from.odt" "keep.$from"
    opened "k$from.rtf"
    warned "k$from.rtf" 0 "our own RTF, no bar"
    saveas "c:\\t\\r$from.docx"
    kept "r$from.docx" "k$from.rtf"
done
opened keep.docx
xdotool key alt+F4; i=0; while running && [ $i -lt 30 ]; do sleep 0.3; i=$((i + 1)); done     # closed by itself: it saves its settings
[ "$(w reg query 'HKCU\Software\Microsoft\Windows\CurrentVersion\Applets\Wordpad\Options' /v PageWidth 2>/dev/null | grep -c 0x2fd0)" = 1 ] && pass "new documents keep their own page" || fail "the document's page became the program's"
for doc in kdocx.docx kodt.odt; do opened $doc; warned $doc 0 "saved here, no bar"; done

# --- 2. the warning bar --------------------------------------------------------------------------------
for doc in w-pagebreak.docx w-capitals.docx w-border.docx w-heading.docx w-link.docx w-cell.docx w-columns.docx w-outline-numbers.docx \
         w-note.odt w-footer.odt w-shadow.odt w-header.rtf w-wordlist.rtf w-shape.rtf; do
    opened "$doc"
    warned "$doc" 1 "the bar says so"
done
shot bar
[ "$(dv dirty)" = 0 ] && pass "nothing changed or was saved by that" || fail "dirty $(dv dirty)"
set -- $(dv warnclose)
if [ $# -eq 2 ]; then xdotool mousemove "$1" "$2" click 1; wait_dump warning 0 5; fi
warned "the cross" 0 "takes the bar away"
opened w-header.rtf
xdotool key ctrl+n; wait_dump title "Document - WordPad" 10
warned "File > New" 0 "no bar"
[ "$(dv page)" = "12240 15840 1800 1440 1800 1440" ] && pass "File > New: the program's page" || fail "File > New: page $(dv page)"
opened plain.rtf
warned plain.rtf 0 "a plain file, no bar"
[ "$(dv page)" = "11906 16838 1000 1000 1000 1000" ] && pass "plain.rtf: its page" || fail "plain.rtf: page $(dv page)"
quit

echo
[ "$ROWS" = "$WANT_ROWS" ] || { echo "FAIL  $ROWS rows ran, of $WANT_ROWS"; RC=1; }
[ $RC -eq 0 ] && echo "wordpad-keep-check: all passed" || echo "wordpad-keep-check: FAILED"
exit $RC
