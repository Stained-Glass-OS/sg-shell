#!/usr/bin/env python3
# sg-wine-fonts.py OUTDIR [--list]: the fonts Windows programs ask for by name, as open
# metric-compatible fonts carrying those names, for Wine's own fonts directory only
# (/opt/wine-sg/share/wine/fonts): Linux programs keep seeing the fonts' real names.
#
# Why files and not only names: FontSubstitutes and Replacements (theme/52-sg-fonts.reg) and
# DirectWrite's aliases (wine-sg 1220, 7715) map "Consolas", "Arial", "Segoe UI"... to the fonts we
# ship, and GDI and DirectWrite find them. Chromium does not: its browser process finds the family
# by name, its renderer builds a collection of the font's FILE and takes the file's own family,
# and Blink refuses a face whose name table is not the family asked for. Every Electron and
# Chromium program (VS Code, Postman, ...) drew Consolas, Courier New, Arial and Segoe UI in its
# default font -- VS Code's editor and terminal proportional (ledger i1134). Valve's Proton ships
# the same kind of renamed copies; David decided on 2026-11-28 that we do too.
#
# Licences (each font's copyright file): all are SIL OFL 1.1. Liberation ("Liberation"; its Google
# outlines "Arimo", "Tinos", "Cousine") and Carlito ("Carlito") declare Reserved Font Names; OFL condition 3 forbids a Modified Version to USE that
# name, so a renamed copy must not carry it in any of its names -- the check below fails the build
# if one does. Inter, Cascadia and Caladea declare none. The copyright (name 0) and licence (13,
# 14) records are kept; the trademark record (7) is dropped (the copy is not the trademarked font);
# the description (10) says what the copy is. The copies stay under the OFL (debian/copyright).
#
# The family names are Microsoft's and Monotype's; they are used only as font family names, so
# programs find a font -- the trademark gate's compatibility exception (tools/trademark-allow.txt).
#
# Each copy says version 1.0 (head.fontRevision): Wine keeps, of two faces of one name, the one of
# the higher version, so the real font, when someone installs it, always wins.
#
# SPDX-License-Identifier: AGPL-3.0-or-later OR LGPL-2.1-or-later
import os
import sys

from fontTools.ttLib import TTFont

LIB = "/usr/share/fonts/truetype/liberation/"
CRX = "/usr/share/fonts/truetype/crosextra/"
CAS = "/usr/share/fonts/truetype/cascadia-code/"
INT = "/usr/share/fonts/opentype/inter/"

# file, source, (variable-font weight or None), legacy family (name 1), style (name 2),
# typographic family/style (16/17, None when they are 1/2), PostScript name, weight class
R, B, I, BI = "Regular", "Bold", "Italic", "Bold Italic"
FONTS = [
    ("arial.ttf",    LIB + "LiberationSans-Regular.ttf",    None, "Arial", R,  None, "ArialMT", 400),
    ("arialbd.ttf",  LIB + "LiberationSans-Bold.ttf",       None, "Arial", B,  None, "Arial-BoldMT", 700),
    ("ariali.ttf",   LIB + "LiberationSans-Italic.ttf",     None, "Arial", I,  None, "Arial-ItalicMT", 400),
    ("arialbi.ttf",  LIB + "LiberationSans-BoldItalic.ttf", None, "Arial", BI, None, "Arial-BoldItalicMT", 700),
    ("times.ttf",    LIB + "LiberationSerif-Regular.ttf",    None, "Times New Roman", R,  None, "TimesNewRomanPSMT", 400),
    ("timesbd.ttf",  LIB + "LiberationSerif-Bold.ttf",       None, "Times New Roman", B,  None, "TimesNewRomanPS-BoldMT", 700),
    ("timesi.ttf",   LIB + "LiberationSerif-Italic.ttf",     None, "Times New Roman", I,  None, "TimesNewRomanPS-ItalicMT", 400),
    ("timesbi.ttf",  LIB + "LiberationSerif-BoldItalic.ttf", None, "Times New Roman", BI, None, "TimesNewRomanPS-BoldItalicMT", 700),
    ("cour.ttf",     LIB + "LiberationMono-Regular.ttf",    None, "Courier New", R,  None, "CourierNewPSMT", 400),
    ("courbd.ttf",   LIB + "LiberationMono-Bold.ttf",       None, "Courier New", B,  None, "CourierNewPS-BoldMT", 700),
    ("couri.ttf",    LIB + "LiberationMono-Italic.ttf",     None, "Courier New", I,  None, "CourierNewPS-ItalicMT", 400),
    ("courbi.ttf",   LIB + "LiberationMono-BoldItalic.ttf", None, "Courier New", BI, None, "CourierNewPS-BoldItalicMT", 700),
    ("calibri.ttf",  CRX + "Carlito-Regular.ttf",    None, "Calibri", R,  None, "Calibri", 400),
    ("calibrib.ttf", CRX + "Carlito-Bold.ttf",       None, "Calibri", B,  None, "Calibri-Bold", 700),
    ("calibrii.ttf", CRX + "Carlito-Italic.ttf",     None, "Calibri", I,  None, "Calibri-Italic", 400),
    ("calibriz.ttf", CRX + "Carlito-BoldItalic.ttf", None, "Calibri", BI, None, "Calibri-BoldItalic", 700),
    ("cambria.ttf",  CRX + "Caladea-Regular.ttf",    None, "Cambria", R,  None, "Cambria", 400),
    ("cambriab.ttf", CRX + "Caladea-Bold.ttf",       None, "Cambria", B,  None, "Cambria-Bold", 700),
    ("cambriai.ttf", CRX + "Caladea-Italic.ttf",     None, "Cambria", I,  None, "Cambria-Italic", 400),
    ("cambriaz.ttf", CRX + "Caladea-BoldItalic.ttf", None, "Cambria", BI, None, "Cambria-BoldItalic", 700),
    ("consola.ttf",  CAS + "CascadiaMono.ttf",       400, "Consolas", R,  None, "Consolas", 400),
    ("consolab.ttf", CAS + "CascadiaMono.ttf",       700, "Consolas", B,  None, "Consolas-Bold", 700),
    ("consolai.ttf", CAS + "CascadiaMonoItalic.ttf", 400, "Consolas", I,  None, "Consolas-Italic", 400),
    ("consolaz.ttf", CAS + "CascadiaMonoItalic.ttf", 700, "Consolas", BI, None, "Consolas-BoldItalic", 700),
    ("lucon.ttf",    CAS + "CascadiaMono.ttf",       400, "Lucida Console", R, None, "LucidaConsole", 400),
    # Segoe UI: Inter, the interface font Stained Glass already gives the name (52-sg-fonts.reg)
    ("segoeui.ttf",   INT + "Inter-Regular.otf",    None, "Segoe UI", R,  None, "SegoeUI", 400),
    ("segoeuib.ttf",  INT + "Inter-Bold.otf",       None, "Segoe UI", B,  None, "SegoeUI-Bold", 700),
    ("segoeuii.ttf",  INT + "Inter-Italic.otf",     None, "Segoe UI", I,  None, "SegoeUI-Italic", 400),
    ("segoeuiz.ttf",  INT + "Inter-BoldItalic.otf", None, "Segoe UI", BI, None, "SegoeUI-BoldItalic", 700),
    ("seguisb.ttf",   INT + "Inter-SemiBold.otf",       None, "Segoe UI Semibold", R, ("Segoe UI", "Semibold"), "SegoeUI-Semibold", 600),
    ("seguisbi.ttf",  INT + "Inter-SemiBoldItalic.otf", None, "Segoe UI Semibold", I, ("Segoe UI", "Semibold Italic"), "SegoeUI-SemiboldItalic", 600),
    ("segoeuil.ttf",  INT + "Inter-Light.otf",          None, "Segoe UI Light", R, ("Segoe UI", "Light"), "SegoeUI-Light", 300),
    ("seguili.ttf",   INT + "Inter-LightItalic.otf",    None, "Segoe UI Light", I, ("Segoe UI", "Light Italic"), "SegoeUI-LightItalic", 300),
    ("segoeuisl.ttf", INT + "Inter-Light.otf",          None, "Segoe UI Semilight", R, ("Segoe UI", "Semilight"), "SegoeUI-Semilight", 350),
    ("seguisli.ttf",  INT + "Inter-LightItalic.otf",    None, "Segoe UI Semilight", I, ("Segoe UI", "Semilight Italic"), "SegoeUI-SemilightItalic", 350),
    ("seguibl.ttf",   INT + "Inter-Black.otf",          None, "Segoe UI Black", R, ("Segoe UI", "Black"), "SegoeUI-Black", 900),
    ("seguibli.ttf",  INT + "Inter-BlackItalic.otf",    None, "Segoe UI Black", I, ("Segoe UI", "Black Italic"), "SegoeUI-BlackItalic", 900),
]

# the Reserved Font Names of the sources (their copyright files): never in a copy's names
RESERVED = ("Liberation", "Arimo", "Tinos", "Cousine", "Carlito")
# Emoji characters (Unicode's emoji-data.txt, Emoji=Yes) that Inter draws as text glyphs and
# Windows' Segoe UI does not have (the character lists of fileformat.info's font-support pages,
# which list Segoe UI for the neighbouring WGL4 characters (C) (R) !! TM <-> small square, heart
# suit, and not for these). Chromium takes a character from the first font in the page's list
# that has it; with our copy first, Brave drew GitHub's red heart reaction (U+2764 U+FE0F,
# font-family "Segoe UI", ...) as the copy's white text heart, even with "Segoe UI" alone, where
# Windows draws it red from Segoe UI Emoji because Segoe UI lacks it (GitHub #46, ledger i1663).
# Left out of the Segoe UI copies' character maps, they fall back as on Windows: plain to the
# symbol font, with U+FE0F to the colour emoji font.
SEGOE_UI_LACKS = (0x2049, 0x2195, 0x2196, 0x2198, 0x21A9, 0x21AA, 0x23CF, 0x24C2, 0x25B6, 0x25C0,
                  0x2600, 0x26A0, 0x2764, 0x2B06, 0x2B1C)
# every record that names the font; all are replaced
NAME_IDS = (1, 2, 3, 4, 5, 6, 7, 10, 16, 17, 18, 21, 22, 25)
DESCRIPTION = ("An open font with the metrics of the font of this name, which Stained Glass OS ships under "
               "this name so that Windows programs find it. It is not that font; it is a "
               "modified version of an SIL Open Font License font and remains under that licence.")


def set_names(font, family, style, typo, psname):
    name = font["name"]
    name.names = [r for r in name.names if r.nameID not in NAME_IDS]
    full = family if style == "Regular" else family + " " + style
    records = {1: family, 2: style, 3: "Stained Glass OS: " + full, 4: full, 5: "Version 1.000",
               6: psname, 10: DESCRIPTION}
    if typo:
        records[16], records[17] = typo
    for nid, text in records.items():
        name.setName(text, nid, 3, 1, 0x409)
        name.setName(text, nid, 1, 0, 0)
    font["head"].fontRevision = 1.0
    if "CFF " in font:
        cff = font["CFF "].cff
        cff.fontNames = [psname]
        top = cff.topDictIndex[0]
        top.FullName, top.FamilyName = full, typo[0] if typo else family
        if hasattr(top, "Notice"):
            for rfn in RESERVED:
                top.Notice = top.Notice.replace(rfn, "")
        top.version = "1.000"


def set_style(font, style, weight):
    os2, head = font["OS/2"], font["head"]
    bold, italic = "Bold" in style.split(), "Italic" in style.split()
    os2.usWeightClass = weight
    sel = os2.fsSelection & ~(0x01 | 0x20 | 0x40)
    sel |= (0x01 if italic else 0) | (0x20 if bold else 0) | (0x40 if not bold and not italic else 0)
    os2.fsSelection = sel
    head.macStyle = (head.macStyle & ~3) | (1 if bold else 0) | (2 if italic else 0)


def check(font, path, family):
    for r in font["name"].names:
        if r.nameID in (0, 13, 14):
            continue                  # copyright and licence: kept as the licence requires
        text = r.toUnicode()
        for rfn in RESERVED:
            if rfn.lower() in text.lower():
                sys.exit("%s: name %d still says the Reserved Font Name %r: %r" % (path, r.nameID, rfn, text))
    if font["name"].getDebugName(1) != family:
        sys.exit("%s: family is %r, not %r" % (path, font["name"].getDebugName(1), family))


def cff_to_glyf(font):
    """CFF (cubic) outlines to TrueType (quadratic) ones, as fontTools' otf2ttf snippet does.

    Our Inter-based copies ("Segoe UI"...) came from Inter's OpenType-CFF files. Java 8's font
    engine, which many Windows programs bundle (Sweet Home 3D's), lays such a font out at about
    twice its advance widths when its units per em are not 1000 (Inter's are 2048): Swing menus
    and labels read "F i l e  E d i t" (ledger i1542). On Windows these names are TrueType
    fonts, which Java lays out right. The advance widths are kept; the outlines are within half
    a unit of the cubic ones."""
    from fontTools.pens.cu2quPen import Cu2QuPen
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    from fontTools.ttLib import newTable

    order = font.getGlyphOrder()
    glyphset = font.getGlyphSet()
    glyphs = {}
    for gname in order:
        tt = TTGlyphPen(glyphset)
        glyphset[gname].draw(Cu2QuPen(tt, 0.5, reverse_direction=True))
        glyphs[gname] = tt.glyph()
    font["loca"] = newTable("loca")
    font["glyf"] = glyf = newTable("glyf")
    glyf.glyphOrder = order
    glyf.glyphs = glyphs
    del font["CFF "]
    if "VORG" in font:
        del font["VORG"]
    glyf.compile(font)
    hmtx = font["hmtx"]
    for gname, glyph in glyphs.items():
        hmtx[gname] = (hmtx[gname][0], getattr(glyph, "xMin", 0))
    maxp = font["maxp"] = newTable("maxp")
    maxp.tableVersion = 0x00010000
    maxp.maxZones, maxp.maxTwilightPoints, maxp.maxStorage = 1, 0, 0
    maxp.maxFunctionDefs = maxp.maxInstructionDefs = maxp.maxStackElements = 0
    maxp.maxSizeOfInstructions = maxp.maxComponentElements = 0
    font["head"].glyphDataFormat = 0
    post = font["post"]
    post.formatType, post.extraNames, post.mapping, post.glyphOrder = 2.0, [], {}, order
    font.sfntVersion = "\0\1\0\0"


def drop_chars(font, chars):
    """Leave chars out of every character map (the glyphs stay; nothing maps to them)."""
    for table in font["cmap"].tables:
        if table.format == 14:                    # variation sequences of a dropped base go too
            table.uvsDict = {vs: [(u, g) for u, g in seqs if u not in chars]
                             for vs, seqs in table.uvsDict.items()}
            continue
        for c in chars:
            table.cmap.pop(c, None)


def make(entry, outdir):
    fname, src, wght, family, style, typo, psname, weight = entry
    font = TTFont(src)
    if wght is not None and "fvar" in font:
        from fontTools.varLib import instancer
        font = instancer.instantiateVariableFont(font, {"wght": wght})
    for tag in ("STAT", "fvar", "gvar", "avar", "HVAR", "MVAR"):
        if tag in font:
            del font[tag]
    if "CFF " in font and os.environ.get("SG_MUTANT_WINEFONTS_KEEP_CFF") != "1":
        cff_to_glyf(font)
    if family.startswith("Segoe UI") and os.environ.get("SG_MUTANT_WINEFONTS_KEEP_EMOJI") != "1":
        drop_chars(font, SEGOE_UI_LACKS)
    if os.environ.get("SG_MUTANT_WINEFONTS_KEEP_NAMES") != "1":
        set_names(font, family, style, typo, psname)
        set_style(font, style, weight)
        check(font, fname, family)
    path = os.path.join(outdir, fname)
    font.save(path)
    os.chmod(path, 0o644)
    return path


def main():
    if len(sys.argv) == 2 and sys.argv[1] == "--list":
        for e in FONTS:
            print("%s\t%s\t%s" % (e[0], e[3], e[4]))
        return
    if len(sys.argv) != 2:
        sys.exit("usage: sg-wine-fonts.py OUTDIR | --list")
    os.makedirs(sys.argv[1], exist_ok=True)
    for e in FONTS:
        make(e, sys.argv[1])


if __name__ == "__main__":
    main()
