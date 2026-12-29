#!/usr/bin/python3
# Documents for test/wordpad-keep-check.sh, made here from the formats' specifications -- nothing third-party.
#   wordpad-mkkeep.py OUTDIR
# keep.docx, keep.odt: lists of three levels that start at 3, go on after a plain paragraph and begin again, line
# spacing of every kind, an A4 landscape page. w-NAME.docx/.odt/.rtf: one thing each that WordPad cannot hold.
# SPDX-License-Identifier: AGPL-3.0-or-later
import sys
import zipfile

out = sys.argv[1]
W = 'xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"'
HEAD = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
CT = HEAD + '''<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/>
<Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/>
<Override PartName="/word/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml"/>
<Override PartName="/word/numbering.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml"/></Types>'''
R = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
RELS = HEAD + f'<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="{R}/officeDocument" Target="word/document.xml"/></Relationships>'
DRELS = HEAD + f'<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="{R}/styles" Target="styles.xml"/><Relationship Id="rId2" Type="{R}/numbering" Target="numbering.xml"/><Relationship Id="rId3" Type="{R}/hyperlink" Target="https://example.org/" TargetMode="External"/></Relationships>'
STYLES = HEAD + f'''<w:styles {W}><w:style w:type="paragraph" w:default="1" w:styleId="Normal"><w:name w:val="Normal"/></w:style>
<w:style w:type="paragraph" w:styleId="Heading1"><w:name w:val="heading 1"/><w:basedOn w:val="Normal"/><w:pPr><w:outlineLvl w:val="0"/></w:pPr><w:rPr><w:b/></w:rPr></w:style></w:styles>'''


def lvl(i, fmt, text, left, start=1):
    return f'<w:lvl w:ilvl="{i}"><w:start w:val="{start}"/><w:numFmt w:val="{fmt}"/><w:lvlText w:val="{text}"/><w:lvlJc w:val="left"/><w:pPr><w:ind w:left="{left}" w:hanging="360"/></w:pPr></w:lvl>'


NUM = HEAD + f'''<w:numbering {W}><w:abstractNum w:abstractNumId="0"><w:multiLevelType w:val="hybridMultilevel"/>{lvl(0, "decimal", "%1.", 720, 3)}{lvl(1, "lowerLetter", "%2)", 1440)}{lvl(2, "lowerRoman", "(%3)", 2160)}</w:abstractNum>
<w:abstractNum w:abstractNumId="1"><w:multiLevelType w:val="hybridMultilevel"/>{lvl(0, "bullet", "&#8226;", 720)}{lvl(1, "bullet", "o", 1440)}</w:abstractNum>
<w:abstractNum w:abstractNumId="2"><w:multiLevelType w:val="multilevel"/>{lvl(0, "decimal", "%1.", 720)}{lvl(1, "decimal", "%1.%2.", 1440)}</w:abstractNum>
<w:num w:numId="1"><w:abstractNumId w:val="0"/></w:num><w:num w:numId="2"><w:abstractNumId w:val="0"/><w:lvlOverride w:ilvl="0"><w:startOverride w:val="1"/></w:lvlOverride></w:num>
<w:num w:numId="3"><w:abstractNumId w:val="1"/></w:num><w:num w:numId="4"><w:abstractNumId w:val="2"/></w:num></w:numbering>'''


def p(text, ppr=""):
    return f'<w:p><w:pPr>{ppr}</w:pPr><w:r><w:t xml:space="preserve">{text}</w:t></w:r></w:p>'


def item(text, num, level):
    return p(text, f'<w:numPr><w:ilvl w:val="{level}"/><w:numId w:val="{num}"/></w:numPr>')


def docx(name, body, sect=""):
    with zipfile.ZipFile(f"{out}/{name}.docx", "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", CT)
        z.writestr("_rels/.rels", RELS)
        z.writestr("word/document.xml", HEAD + f"<w:document {W}><w:body>{body}<w:sectPr>{sect}</w:sectPr></w:body></w:document>")
        z.writestr("word/styles.xml", STYLES)
        z.writestr("word/numbering.xml", NUM)
        z.writestr("word/_rels/document.xml.rels", DRELS)


docx("keep", item("one", 1, 0) + item("sub", 1, 1) + item("sub two", 1, 1) + item("deep", 1, 2) + item("two", 1, 0) + item("again", 1, 1) +
     p("Between.") + item("three", 1, 0) + p("Then.") + item("fresh", 2, 0) + item("fresh two", 2, 0) + p("Dots.") +
     item("dot", 3, 0) + item("inner dot", 3, 1) + item("outer dot", 3, 0) +
     p("half", '<w:spacing w:line="360" w:lineRule="auto"/>') + p("fifteen", '<w:spacing w:line="276" w:lineRule="auto"/>') +
     p("exact", '<w:spacing w:line="600" w:lineRule="exact"/>') + p("least", '<w:spacing w:line="500" w:lineRule="atLeast"/>') + p("The end."),
     '<w:pgSz w:w="16838" w:h="11906" w:orient="landscape"/><w:pgMar w:top="1000" w:right="1100" w:bottom="1200" w:left="1300" w:header="720" w:footer="720" w:gutter="0"/>')
CELL = '<w:tbl><w:tblPr><w:tblW w:w="0" w:type="auto"/></w:tblPr><w:tblGrid><w:gridCol w:w="2000"/></w:tblGrid><w:tr><w:tc><w:tcPr><w:tcW w:w="2000" w:type="dxa"/><w:shd w:val="clear" w:fill="FF0000"/></w:tcPr><w:p/></w:tc></w:tr></w:tbl>'
docx("w-pagebreak", p("a") + '<w:p><w:r><w:br w:type="page"/></w:r></w:p>' + p("b"))
docx("w-capitals", '<w:p><w:r><w:rPr><w:caps/></w:rPr><w:t>a</w:t></w:r></w:p>')
docx("w-border", p("a", '<w:pBdr><w:top w:val="single" w:sz="4"/></w:pBdr>'))
docx("w-heading", p("a", '<w:pStyle w:val="Heading1"/>'))
docx("w-link", '<w:p><w:hyperlink r:id="rId3"><w:r><w:t>a</w:t></w:r></w:hyperlink></w:p>')
docx("w-cell", CELL + p("a"))
docx("w-columns", p("a"), '<w:cols w:num="2"/>')
docx("w-outline-numbers", item("a", 4, 0) + item("b", 4, 1))

NS = " ".join(f'xmlns:{a}="urn:oasis:names:tc:opendocument:xmlns:{b}:1.0"' for a, b in (("office", "office"), ("style", "style"), ("text", "text"),
              ("table", "table"), ("draw", "drawing"), ("fo", "xsl-fo-compatible"), ("svg", "svg-compatible"))) + ' xmlns:xlink="http://www.w3.org/1999/xlink"'


def olvl(i, fmt, pre, suf, left, start=1):
    a = f'<style:list-level-properties text:list-level-position-and-space-mode="label-alignment"><style:list-level-label-alignment text:label-followed-by="listtab" fo:text-indent="-0.25in" fo:margin-left="{left}in"/></style:list-level-properties>'
    if fmt is None:
        return f'<text:list-level-style-bullet text:level="{i}" text:bullet-char="{suf}">{a}</text:list-level-style-bullet>'
    return f'<text:list-level-style-number text:level="{i}" style:num-prefix="{pre}" style:num-suffix="{suf}" style:num-format="{fmt}" text:start-value="{start}">{a}</text:list-level-style-number>'


def odt(name, body, autos="", master=""):
    with zipfile.ZipFile(f"{out}/{name}.odt", "w") as z:
        z.writestr(zipfile.ZipInfo("mimetype"), "application/vnd.oasis.opendocument.text", zipfile.ZIP_STORED)
        z.writestr("META-INF/manifest.xml", '<?xml version="1.0"?><manifest:manifest xmlns:manifest="urn:oasis:names:tc:opendocument:xmlns:manifest:1.0">'
                   '<manifest:file-entry manifest:full-path="/" manifest:media-type="application/vnd.oasis.opendocument.text"/><manifest:file-entry manifest:full-path="content.xml" manifest:media-type="text/xml"/>'
                   '<manifest:file-entry manifest:full-path="styles.xml" manifest:media-type="text/xml"/></manifest:manifest>')
        z.writestr("content.xml", f'<?xml version="1.0" encoding="UTF-8"?><office:document-content {NS} office:version="1.3"><office:automatic-styles>{autos}</office:automatic-styles><office:body><office:text>{body}</office:text></office:body></office:document-content>')
        z.writestr("styles.xml", f'<?xml version="1.0" encoding="UTF-8"?><office:document-styles {NS} office:version="1.3"><office:styles/><office:automatic-styles><style:page-layout style:name="pm"><style:page-layout-properties fo:page-width="11.6931in" fo:page-height="8.2681in" fo:margin-top="0.6944in" fo:margin-bottom="0.8333in" fo:margin-left="0.9028in" fo:margin-right="0.7639in"/></style:page-layout></office:automatic-styles><office:master-styles><style:master-page style:name="Standard" style:page-layout-name="pm">{master}</style:master-page></office:master-styles></office:document-styles>')


def tp(t, s=""):
    return f'<text:p{s and f" text:style-name={chr(34)}{s}{chr(34)}"}>{t}</text:p>'


def li(*x):
    return "<text:list-item>" + "".join(x) + "</text:list-item>"


L = f'<text:list-style style:name="N">{olvl(1, "1", "", ".", 0.5, 3)}{olvl(2, "a", "", ")", 1)}{olvl(3, "i", "(", ")", 1.5)}</text:list-style><text:list-style style:name="B">{olvl(1, None, "", "&#8226;", 0.5)}{olvl(2, None, "", "o", 1)}</text:list-style>'
SP = "".join(f'<style:style style:name="{n}" style:family="paragraph"><style:paragraph-properties {a}/></style:style>' for n, a in
             (("half", 'fo:line-height="150%"'), ("fifteen", 'fo:line-height="115%"'), ("exact", 'fo:line-height="30pt"'), ("least", 'style:line-height-at-least="25pt"')))
odt("keep", '<text:list text:style-name="N">' + li(tp("one"), "<text:list>" + li(tp("sub")) + li(tp("sub two"), "<text:list>" + li(tp("deep")) + "</text:list>") + "</text:list>") +
    li(tp("two"), "<text:list>" + li(tp("again")) + "</text:list>") + "</text:list>" + tp("Between.") +
    '<text:list text:style-name="N" text:continue-numbering="true">' + li(tp("three")) + "</text:list>" + tp("Then.") +
    '<text:list text:style-name="N"><text:list-item text:start-value="1">' + tp("fresh") + "</text:list-item>" + li(tp("fresh two")) + "</text:list>" + tp("Dots.") +
    '<text:list text:style-name="B">' + li(tp("dot"), "<text:list>" + li(tp("inner dot")) + "</text:list>") + li(tp("outer dot")) + "</text:list>" +
    tp("half", "half") + tp("fifteen", "fifteen") + tp("exact", "exact") + tp("least", "least") + tp("The end."), L + SP)
odt("w-note", tp('a<text:note text:note-class="footnote"><text:note-citation>1</text:note-citation><text:note-body><text:p>n</text:p></text:note-body></text:note>'))
odt("w-footer", tp("a"), master="<style:footer><text:p>f</text:p></style:footer>")
odt("w-shadow", tp('<text:span text:style-name="X">a</text:span>'), '<style:style style:name="X" style:family="text"><style:text-properties fo:text-shadow="1pt 1pt"/></style:style>')

F = "{\\rtf1\\ansi{\\fonttbl{\\f0 Arial;}}"
for n, b in (("header", "{\\header\\pard h\\par}\\pard a\\par}"), ("wordlist", "\\pard{\\listtext\\pard 1.\\tab}\\ls1\\ilvl0 a\\par}"), ("shape", "\\pard {\\shp{\\*\\shpinst}}a\\par}")):
    open(f"{out}/w-{n}.rtf", "w").write(F + b)
open(f"{out}/plain.rtf", "w").write(F + "\\paperw11906\\paperh16838\\margl1000\\margr1000\\margt1000\\margb1000{\\stylesheet{\\s1 heading 1;}}\\pard\\b a\\b0  b\\par}")
