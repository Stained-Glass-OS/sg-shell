#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate (ledger i1134): Windows programs that ask for a Windows font by name get a font FILE carrying
# that name. Chromium's renderer reads the family from the file DirectWrite found and refuses a face
# whose own names are not the family asked for, so every Electron/Chromium program (VS Code's
# editor and terminal) drew Consolas, Courier New, Arial and Segoe UI in its default font while our
# aliases pointed at Cascadia Mono, Liberation and Inter files. src/wine-fonts/sg-wine-fonts.py
# makes renamed copies for Wine's own fonts directory (debian/rules), never fontconfig's.
#
# 1. the generator makes every listed file, with the listed family, version 1.0 (the real font,
#    once installed, wins), and no Reserved Font Name (OFL condition 3) in any name;
# 2. the package puts them in Wine's fonts directory only;
# 3. in a prefix that loads them as Wine loads its data directory (an external font directory),
#    DirectWrite's family's file says the family (the renderer's view) and GDI's selected face's
#    name table says it, for each family -- winefonts-probe.c; and DirectWrite's again once the
#    shell's FontSubstitutes and Replacements (theme/52-sg-fonts.reg) are in the prefix.
#
# Mutants: SG_MUTANT_WINEFONTS_KEEP_CFF=1 keeps the CFF outlines (1b). SG_MUTANT_WINEFONTS_KEEP_EMOJI=1
# keeps the emoji Segoe UI lacks in the Segoe UI copies (1c). SG_MUTANT_WINEFONTS_KEEP_NAMES=1 makes the copies without renaming them (the files keep
# Liberation/Cascadia/Inter names): DirectWrite still finds the families through the aliases, but
# their files say "Cascadia Mono", "Liberation Sans"... -- as before the fix.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE="${SG_WINE:-${SG_WINE_DIR:-/opt/wine-sg}/bin/wine}"
export WINESERVER="${SG_WINESERVER:-$(dirname "$WINE")/wineserver}"
[ -x "$WINESERVER" ] || WINESERVER="$(dirname "$WINE")/server/wineserver"
RC=0
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
GEN="$HERE/src/wine-fonts/sg-wine-fonts.py"
python3 -c 'import fontTools' 2>/dev/null || { echo "SKIP: python3-fonttools missing"; exit 77; }
for f in /usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf /usr/share/fonts/truetype/crosextra/Carlito-Regular.ttf \
         /usr/share/fonts/truetype/crosextra/Caladea-Regular.ttf /usr/share/fonts/truetype/cascadia-code/CascadiaMono.ttf \
         /usr/share/fonts/opentype/inter/Inter-Regular.otf; do
    [ -f "$f" ] || { echo "SKIP: $f missing (Build-Depends)"; exit 77; }
done
T=$(mktemp -d /var/tmp/sg-winefonts.XXXXXX)
export WINEPREFIX="$T/pfx" WINEDLLOVERRIDES='mscoree,mshtml=;winemenubuilder.exe=d' WINEDEBUG=-all DISPLAY=
cleanup() { [ -d "$T/pfx" ] && { "$WINESERVER" -k 2>/dev/null; sg_kill_prefix "$WINEPREFIX"; }; rm -rf "$T"; }
trap cleanup EXIT INT TERM

# 1. the files
python3 "$GEN" "$T/fonts" || { fail "the generator failed"; exit 1; }
python3 "$GEN" --list > "$T/list"
n=$(wc -l < "$T/list")
python3 - "$T/fonts" "$T/list" <<'EOF' > "$T/files.txt"
import sys
from fontTools.ttLib import TTFont
d, lst = sys.argv[1], sys.argv[2]
for line in open(lst):
    fname, family, style = line.rstrip("\n").split("\t")
    try:
        f = TTFont(d + "/" + fname, lazy=True)
    except Exception as e:
        print("FAIL %s: cannot open (%s)" % (fname, e)); continue
    name = f["name"]
    fam, sty = name.getDebugName(1), name.getDebugName(2)
    bad = [r.nameID for r in name.names if r.nameID not in (0, 13, 14)
           and any(w in r.toUnicode().lower() for w in ("liberation", "arimo", "tinos", "cousine", "carlito"))]
    ok = fam == family and sty == style and abs(f["head"].fontRevision - 1.0) < 1e-6 and not bad
    print("%s %s: family %r style %r version %.3f%s" % ("PASS" if ok else "FAIL", fname, fam, sty,
          f["head"].fontRevision, " reserved name in names %s" % bad if bad else ""))
EOF
if grep -q '^FAIL' "$T/files.txt"; then
    grep '^FAIL' "$T/files.txt" | head -8; fail "$(grep -c '^FAIL' "$T/files.txt") of $n copies are wrong"
else
    pass "$n copies carry their Windows family names, version 1.0, no Reserved Font Name"
fi

# 1b. TrueType outlines (ledger i1542): Java 8's font engine lays out OpenType-CFF fonts whose units
# per em are not 1000 at about twice their widths (Swing's "F i l e  E d i t"); Windows' fonts of
# these names are TrueType. And the interface font Java reads from FontSubstitutes ("MS Shell Dlg 2")
# is one of them, not the system's CFF Inter. Mutant SG_MUTANT_WINEFONTS_KEEP_CFF=1.
python3 - "$T/fonts" "$T/list" <<'EOF' > "$T/outlines.txt"
import sys
from fontTools.ttLib import TTFont
d, lst = sys.argv[1], sys.argv[2]
for line in open(lst):
    fname = line.split("\t")[0]
    f = TTFont(d + "/" + fname, lazy=True)
    ok = "glyf" in f and "CFF " not in f and f.sfntVersion == "\0\1\0\0"
    print("%s %s: %s" % ("PASS" if ok else "FAIL", fname, "TrueType" if ok else "CFF outlines"))
EOF
if grep -q '^FAIL' "$T/outlines.txt"; then
    grep '^FAIL' "$T/outlines.txt" | head -4; fail "$(grep -c '^FAIL' "$T/outlines.txt") copies have CFF outlines, not TrueType"
else
    pass "every copy has TrueType outlines (Java 8 lays them out right)"
fi
src=$(python3 -c "from fontTools.ttLib import TTFont; f=TTFont('/usr/share/fonts/opentype/inter/Inter-Regular.otf'); print(f['hmtx']['B'][0])")
cpy=$(python3 -c "from fontTools.ttLib import TTFont; f=TTFont('$T/fonts/segoeui.ttf'); print(f['hmtx']['B'][0])")
[ "$src" = "$cpy" ] && pass "the TrueType copy keeps Inter's advance widths ($cpy)" || fail "advance width of B: $cpy, Inter's $src"
ms2=$(sed -n 's/^"MS Shell Dlg 2"="\(.*\)"\r*$/\1/p' "$HERE/theme/52-sg-fonts.reg")
cut -f2 "$T/list" | grep -qx "$ms2" && pass "MS Shell Dlg 2 is one of the TrueType copies ($ms2)" || fail "MS Shell Dlg 2 is '$ms2', not a TrueType copy"

# 1c. emoji Windows' Segoe UI lacks (GitHub #46, ledger i1663): Inter has text glyphs for U+2764,
# U+2600, U+26A0..., and Chromium drew GitHub's red heart reaction (U+2764 U+FE0F, font-family
# "Segoe UI", ...) as the copy's white text heart. The Segoe UI copies leave them out, as Segoe UI
# does, and keep the WGL4 symbols Segoe UI has (heart suit, TM, (C), (R), !!, <->, small square).
# Mutant SG_MUTANT_WINEFONTS_KEEP_EMOJI=1.
python3 - "$T/fonts" "$T/list" <<'EOF2' > "$T/emoji.txt"
import sys
from fontTools.ttLib import TTFont
d, lst = sys.argv[1], sys.argv[2]
LACKS = (0x2049, 0x2195, 0x2196, 0x2198, 0x21A9, 0x21AA, 0x23CF, 0x24C2, 0x25B6, 0x25C0,
         0x2600, 0x26A0, 0x2764, 0x2B06, 0x2B1C)
HAS = (0x00A9, 0x00AE, 0x203C, 0x2122, 0x2194, 0x25AA, 0x2665)
src = TTFont("/usr/share/fonts/opentype/inter/Inter-Regular.otf").getBestCmap()
missing_src = [c for c in LACKS + HAS if c not in src]
if missing_src:
    print("FAIL Inter lacks %s: the check tests nothing" % " ".join("U+%04X" % c for c in missing_src))
for line in open(lst):
    fname, family = line.split("\t")[:2]
    if not family.startswith("Segoe UI"):
        continue
    f = TTFont(d + "/" + fname)
    for t in f["cmap"].tables:
        m = set(t.cmap) if t.format != 14 else set(u for s in t.uvsDict.values() for u, g in s)
        kept = [c for c in LACKS if c in m]
        if kept:
            print("FAIL %s: cmap format %d still maps %s" % (fname, t.format, " ".join("U+%04X" % c for c in kept)))
    lost = [c for c in HAS if c not in f.getBestCmap()]
    print("%s %s: %s" % ("FAIL" if lost else "PASS", fname,
          "lost %s" % " ".join("U+%04X" % c for c in lost) if lost else "no U+2764/U+2600/U+26A0..., keeps U+2665"))
EOF2
if grep -q '^FAIL' "$T/emoji.txt"; then
    grep '^FAIL' "$T/emoji.txt" | head -6; fail "the Segoe UI copies map emoji Segoe UI lacks (white heart in Chromium)"
else
    pass "the Segoe UI copies leave out the emoji Segoe UI lacks (U+2764, U+2600, U+26A0...), keep its WGL4 symbols"
fi

# 2. the package: Wine's fonts directory, not fontconfig's
if grep -q 'sg-wine-fonts.py debian/sg-shell/opt/wine-sg/share/wine/fonts' "$HERE/debian/rules" &&
   ! grep -n 'sg-wine-fonts.py' "$HERE/debian/rules" | grep -q 'usr/share/fonts'; then
    pass "debian/rules installs the copies into Wine's fonts directory only"
else
    fail "debian/rules does not install the copies into /opt/wine-sg/share/wine/fonts (only)"
fi

# 3. what programs get
command -v x86_64-w64-mingw32-gcc >/dev/null || { echo "SKIP: mingw-w64 missing"; exit 77; }
[ -x "$WINE" ] || { echo "SKIP: no wine-sg at $WINE"; exit 77; }
x86_64-w64-mingw32-gcc -O2 -municode -o "$T/probe.exe" "$HERE/test/winefonts-probe.c" -ldwrite -lgdi32 ||
    { fail "probe did not build"; exit 1; }
"$WINE" wineboot --init >/dev/null 2>&1; "$WINESERVER" -w
# Wine loads its data directory's fonts as external fonts; HKCU\Software\Wine\Fonts\Path is the
# same loader (load_directory_fonts, ADDFONT_EXTERNAL_FONT) for a directory of our choosing
"$WINE" reg add 'HKCU\Software\Wine\Fonts' /v Path /t REG_SZ /d "$("$WINE" winepath -w "$T/fonts" 2>/dev/null)" /f >/dev/null 2>&1
"$WINESERVER" -w
timeout 180 "$WINE" "$T/probe.exe" Consolas "Segoe UI" Arial "Courier New" "Times New Roman" Calibri Cambria \
    "Lucida Console" 2>/dev/null | tr -d '\r' > "$T/out.txt"
cat "$T/out.txt"
grep -q '^RESULT: PASS' "$T/out.txt" || RC=1
# and beside the shell's own font names (theme/52-sg-fonts.reg: FontSubstitutes, Replacements):
# the aliases give way to the files (DirectWrite adds an alias only for a family that is missing)
"$WINE" regedit /s "$("$WINE" winepath -w "$HERE/theme/52-sg-fonts.reg" 2>/dev/null)" >/dev/null 2>&1; "$WINESERVER" -w
timeout 180 "$WINE" "$T/probe.exe" -dw Consolas "Segoe UI" Arial "Courier New" "Times New Roman" Calibri Cambria \
    "Lucida Console" 2>/dev/null | tr -d '\r' > "$T/out2.txt"
sed 's/^/with 52-sg-fonts.reg: /' "$T/out2.txt"
grep -q '^RESULT: PASS' "$T/out2.txt" || RC=1
[ $RC = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit $RC
