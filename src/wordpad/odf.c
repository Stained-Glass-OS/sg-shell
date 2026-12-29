/* sg-wordpad -- OpenDocument Text (.odt): our own reader and writer of the
 * subset WordPad's model has, written from OASIS OpenDocument 1.2/1.3.
 *
 * Read: text:p and text:h with their paragraph styles (automatic styles in
 * content.xml, named ones in styles.xml, following parent-style-name):
 * alignment, margins, text indent, spacing, line height, tab stops; text:span
 * text properties (weight, style, underline, line-through, position, size,
 * font, colour, background); text:s, text:tab, text:line-break; lists
 * (text:list with its list style's first level: bullet or number format);
 * draw:frame/draw:image pictures from the package; tables flattened.
 *
 * Write: mimetype first and stored, the manifest, content.xml with an
 * automatic style per distinct paragraph and text format, list styles,
 * pictures as PNG in Pictures/.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include "wordpad.h"
#include "../zip/zipcore.h"

static int zfind(zarchive *z, const char *name)
{
    WCHAR w[MAX_PATH];
    MultiByteToWideChar(CP_UTF8, 0, name, -1, w, MAX_PATH);
    for (int i = 0; i < z->n; i++) if (!lstrcmpW(z->e[i].name, w)) return i;
    return -1;
}

static char *zget(zarchive *z, const char *name, size_t *len)
{
    int i = zfind(z, name);
    BYTE *p = NULL;
    size_t n = 0;
    if (i < 0 || zip_read(z, i, &p, &n)) return NULL;
    p = realloc(p, n + 1);
    p[n] = 0;
    if (len) *len = n;
    return (char *)p;
}

static XNode *zxml(zarchive *z, const char *name)
{
    size_t n;
    char *s = zget(z, name, &n);
    XNode *x;
    if (!s) return NULL;
    x = xml_parse(s, n);
    free(s);
    return x;
}

/* "1.5in", "2.54cm", "12pt", "10mm", "1pc", "96px" -> twips */
static int length_twips(const char *v)
{
    double d;
    char *end;
    if (!v) return 0;
    d = strtod(v, &end);
    if (!strncmp(end, "in", 2)) return (int)(d * 1440 + (d < 0 ? -0.5 : 0.5));
    if (!strncmp(end, "cm", 2)) return (int)(d * 1440 / 2.54 + (d < 0 ? -0.5 : 0.5));
    if (!strncmp(end, "mm", 2)) return (int)(d * 144 / 2.54 + (d < 0 ? -0.5 : 0.5));
    if (!strncmp(end, "pt", 2)) return (int)(d * 20 + (d < 0 ? -0.5 : 0.5));
    if (!strncmp(end, "pc", 2)) return (int)(d * 240 + (d < 0 ? -0.5 : 0.5));
    if (!strncmp(end, "px", 2)) return (int)(d * 15 + (d < 0 ? -0.5 : 0.5));
    return (int)(d * 20);
}

typedef struct {
    const XNode *node;
    const char *name, *family, *parent;
} OStyle;

/* a list while it is read: its style, how deep, and the last number of every level */
typedef struct { const char *style; int level, cnt[LIST_LEVELS + 1], on[LIST_LEVELS + 1]; } OList;

typedef struct {
    zarchive *z;
    Doc *d;
    OStyle *st; int nst;
    XNode *content, *styles;
    int in_table;
    OList *lists; int nlists;   /* the outermost lists so far, by style: one can go on */
} OReader;

static void collect(OReader *r, const XNode *x)
{
    if (!x) return;
    for (int i = 0; i < x->nkids; i++)
    {
        const XNode *k = x->kids[i];
        const char *n = k->name ? xml_local(k->name) : NULL;
        if (!n) continue;
        if (!strcmp(n, "style") || !strcmp(n, "list-style") || !strcmp(n, "default-style"))
        {
            r->st = realloc(r->st, (r->nst + 1) * sizeof(OStyle));
            r->st[r->nst].node = k;
            r->st[r->nst].name = xml_attr(k, "name");
            r->st[r->nst].family = !strcmp(n, "list-style") ? "list" : xml_attr(k, "family");
            r->st[r->nst].parent = xml_attr(k, "parent-style-name");
            if (!strcmp(n, "default-style")) r->st[r->nst].name = "#default";
            r->nst++;
        }
        else if (!strcmp(n, "styles") || !strcmp(n, "automatic-styles") || !strcmp(n, "document-styles") ||
                 !strcmp(n, "document-content"))
            collect(r, k);
    }
}

static const OStyle *find(OReader *r, const char *name, const char *family)
{
    if (!name) return NULL;
    /* the last one wins: automatic styles (content.xml) are collected last */
    for (int i = r->nst - 1; i >= 0; i--)
        if (r->st[i].name && !strcmp(r->st[i].name, name) && (!family || !r->st[i].family || !strcmp(r->st[i].family, family)))
            return &r->st[i];
    return NULL;
}

static void text_props(const XNode *tp, CharProps *cp)
{
    const char *v;
    if (!tp) return;
    if ((v = xml_attr(tp, "font-weight"))) cp->bold = !strcmp(v, "bold") || atoi(v) >= 600;
    if ((v = xml_attr(tp, "font-style"))) cp->italic = !strcmp(v, "italic") || !strcmp(v, "oblique");
    if ((v = xml_attr(tp, "text-underline-style"))) cp->underline = strcmp(v, "none") != 0;
    if ((v = xml_attr(tp, "text-line-through-style"))) cp->strike = strcmp(v, "none") != 0;
    if ((v = xml_attr(tp, "text-position")))
    {
        if (!strncmp(v, "super", 5)) cp->script = 1;
        else if (!strncmp(v, "sub", 3)) cp->script = -1;
        else { int p = atoi(v); cp->script = p > 0 ? 1 : p < 0 ? -1 : 0; }
    }
    if ((v = xml_attr(tp, "font-size")) && !strchr(v, '%')) { int t = length_twips(v); if (t > 0) cp->hps = t / 10; }
    if ((v = xml_attr(tp, "font-name")) || (v = xml_attr(tp, "font-family")))
    {
        char f[64];
        size_t n = strlen(v);
        if (n && (v[0] == '\'' || v[0] == '"')) { v++; n -= 2; }
        if (n > 63) n = 63;
        memcpy(f, v, n); f[n] = 0;
        MultiByteToWideChar(CP_UTF8, 0, f, -1, cp->font, 64);
    }
    if ((v = xml_attr(tp, "color")) && v[0] == '#')
    {
        unsigned c = (unsigned)strtoul(v + 1, NULL, 16);
        cp->has_color = 1; cp->color = RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
    }
    if ((v = xml_attr(tp, "background-color")))
    {
        if (v[0] == '#')
        {
            unsigned c = (unsigned)strtoul(v + 1, NULL, 16);
            cp->has_hl = 1; cp->hl = RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
        }
        else cp->has_hl = 0;
    }
}

static void para_props(const XNode *pp, Para *p)
{
    const char *v;
    if (!pp) return;
    if ((v = xml_attr(pp, "text-align")))
    {
        if (!strcmp(v, "center")) p->align = AL_CENTER;
        else if (!strcmp(v, "end") || !strcmp(v, "right")) p->align = AL_RIGHT;
        else if (!strcmp(v, "justify")) p->align = AL_JUSTIFY;
        else p->align = AL_LEFT;
    }
    if ((v = xml_attr(pp, "margin-left"))) p->left = length_twips(v);
    if ((v = xml_attr(pp, "margin-right"))) p->right = length_twips(v);
    if ((v = xml_attr(pp, "text-indent"))) p->first = length_twips(v);
    if ((v = xml_attr(pp, "margin-top"))) p->before = length_twips(v);
    if ((v = xml_attr(pp, "margin-bottom"))) p->after = length_twips(v);
    if ((v = xml_attr(pp, "line-height")))
    {
        if (strchr(v, '%')) p->line = atoi(v) * 240 / 100;
        else if (strcmp(v, "normal")) { p->line = -length_twips(v); p->atleast = 0; }
        if (!p->line) p->line = 240;
    }
    if ((v = xml_attr(pp, "line-height-at-least")) && length_twips(v) > 0) { p->line = -length_twips(v); p->atleast = 1; }
    {
        const XNode *tabs = xml_child(pp, "tab-stops");
        if (tabs)
        {
            p->ntabs = 0;
            for (int i = 0; i < tabs->nkids && p->ntabs < 32; i++)
                if (tabs->kids[i]->name && !strcmp(xml_local(tabs->kids[i]->name), "tab-stop"))
                    p->tabs[p->ntabs++] = length_twips(xml_attr(tabs->kids[i], "position"));
        }
    }
}

static void style_text(OReader *r, const char *name, const char *family, CharProps *cp, int depth)
{
    const OStyle *s = find(r, name, family);
    if (!s || depth > 10) return;
    if (s->parent) style_text(r, s->parent, family, cp, depth + 1);
    text_props(xml_child(s->node, "text-properties"), cp);
}

static void style_para(OReader *r, const char *name, Para *p, int depth)
{
    const OStyle *s = find(r, name, "paragraph");
    if (!s || depth > 10) return;
    if (s->parent) style_para(r, s->parent, p, depth + 1);
    para_props(xml_child(s->node, "paragraph-properties"), p);
}

static const XNode *list_level(OReader *r, const char *name, int level)
{
    const OStyle *s = find(r, name, "list");
    for (int i = 0; s && i < s->node->nkids; i++)
    {
        const XNode *k = s->node->kids[i];
        const char *lv = xml_attr(k, "level");
        if (k->name && !strncmp(xml_local(k->name), "list-level-style-", 17) && (lv ? atoi(lv) : 1) == level) return k;
    }
    return NULL;
}

/* a list item's first paragraph: kind, label, number, indent */
static void item_label(OReader *r, OList *o, Para *p, const char *restart)
{
    const XNode *l = list_level(r, o->style, o->level), *props;
    const char *n = l ? xml_local(l->name) : "", *v, *before, *after;
    int left = 0, first = 0;

    if (!strcmp(n, "list-level-style-number"))
    {
        v = xml_attr(l, "num-format");
        before = xml_attr(l, "num-prefix"); after = xml_attr(l, "num-suffix");
        p->list = !v || !*v ? LS_NONE : !strcmp(v, "a") ? LS_LALPHA : !strcmp(v, "A") ? LS_UALPHA : !strcmp(v, "i") ? LS_LROMAN :
                  !strcmp(v, "I") ? LS_UROMAN : LS_DECIMAL;
        if (p->list == LS_DECIMAL && strcmp(v, "1")) r->d->lost = 1;
        if (!before) before = "";
        if (!after) after = "";
        p->label = *after == ')' ? (*before == '(' ? LT_PARENS : LT_PAREN) : *after ? LT_PERIOD : LT_PLAIN;
        if ((*before && strcmp(before, "(")) || (*before && p->label != LT_PARENS) || (*after && strcmp(after, ".") && strcmp(after, ")")) ||
            ((v = xml_attr(l, "display-levels")) && atoi(v) > 1)) r->d->lost = 1;
        o->cnt[o->level] = restart ? atoi(restart) : o->on[o->level] ? o->cnt[o->level] + 1 : (v = xml_attr(l, "start-value")) ? atoi(v) : 1;
        o->on[o->level] = 1;
        p->num = min(max(o->cnt[o->level], 0), 32767);
        p->has_num = p->list != LS_NONE;
    }
    else
    {
        p->list = LS_BULLET;
        if (!strcmp(n, "list-level-style-image")) r->d->lost = 1;
    }
    if ((props = xml_child(l, "list-level-properties")))
    {
        const XNode *a = xml_child(props, "list-level-label-alignment");
        if (a) { left = length_twips(xml_attr(a, "margin-left")); first = length_twips(xml_attr(a, "text-indent")); }
        else { first = -length_twips(xml_attr(props, "min-label-width")); left = length_twips(xml_attr(props, "space-before")) - first; }
    }
    if (!left && !first) { left = 720 * o->level; first = -360; }
    if (!p->left && !p->first) { p->left = left; p->first = first; }
}

/* what this program knows of, or what it does not matter to lose; anything else is said to be lost */
static void check_props(OReader *r, const XNode *props)
{
    static const char *const known[] = { "font-weight", "font-style", "text-underline-style", "text-underline-width", "text-underline-color",
        "text-underline-type", "text-underline-mode", "text-line-through-style", "text-line-through-type", "text-line-through-mode", "text-line-through-width",
        "text-line-through-color", "text-position", "font-size", "font-name", "font-family", "font-family-generic", "font-pitch", "font-style-name",
        "font-charset", "color", "use-window-font-color", "background-color", "opacity", "language", "country", "script", "rfc-language-tag",
        "letter-kerning", "text-align", "justify-single-word", "text-align-last", "margin", "margin-left", "margin-right", "margin-top", "margin-bottom",
        "text-indent", "auto-text-indent", "line-height", "line-height-at-least", "orphans", "widows", "keep-with-next", "keep-together",
        "hyphenate", "hyphenation-remain-char-count", "hyphenation-push-char-count", "hyphenation-ladder-count", "hyphenation-zone", "hyphenation-keep",
        "hyphenation-keep-type", "hyphenation-word-char-count", "hyphenation-no-caps", "hyphenation-no-last-word", "tab-stop-distance",
        "text-autospace", "punctuation-wrap", "line-break", "snap-to-layout-grid", "vertical-align", "number-lines", "line-number",
        "contextual-spacing", "register-true", "page-number", "rsid", "paragraph-rsid", "text-combine", "text-emphasize", "text-scale",
        "font-relief", "text-rotation-angle", "text-rotation-scale", "padding", "shadow", "join-border", "font-variant", "text-transform",
        "letter-spacing", "text-outline", "text-shadow", "text-overline-style", "border", "writing-mode", NULL };
    /* of those, these say nothing only with one of these values */
    static const char *const off[] = { "none", "normal", "auto", "0", "0in", "0cm", "0pt", "false", "100%", "lr-tb", "page", "0deg", "fixed",
        "line-height", "true", "transparent", "solid", "single", "continuous", "font-color", NULL };
    static const char *const strict[] = { "text-combine", "text-emphasize", "text-scale", "font-relief", "text-rotation-angle", "shadow",
        "font-variant", "text-transform", "letter-spacing", "text-outline", "text-shadow", "text-overline-style", "border", "writing-mode",
        "text-underline-style", "text-underline-type", "break-before", "break-after", NULL };
    if (!props) return;
    for (int i = 0; i < props->nattr; i++)
    {
        const char *n = xml_local(props->attr[2 * i]), *v = props->attr[2 * i + 1];
        int k, o;
        if (!strncmp(props->attr[2 * i], "loext:", 6)) continue;
        for (k = 0; known[k] && strcmp(known[k], n); k++) ;
        for (o = 0; off[o] && strcmp(off[o], v); o++) ;
        if (!known[k]) { if (!off[o]) r->d->lost = 1; continue; }
        for (k = 0; strict[k] && strcmp(strict[k], n); k++) ;
        if (strict[k] && !off[o]) r->d->lost = 1;
    }
    for (int i = 0; i < props->nkids; i++)
    {
        const XNode *k = props->kids[i];
        const char *n = k->name ? xml_local(k->name) : NULL;
        if (!n) continue;
        if (!strcmp(n, "tab-stops"))
        {
            for (int j = 0; j < k->nkids; j++)
            {
                const char *t = xml_attr(k->kids[j], "type"), *ls = xml_attr(k->kids[j], "leader-style");
                if ((t && strcmp(t, "left")) || (ls && strcmp(ls, "none"))) r->d->lost = 1;
            }
        }
        else if (strcmp(n, "background-image") || k->nattr) r->d->lost = 1;     /* a drop cap, columns, a picture behind */
    }
}

static void check_style(OReader *r, const char *name, const char *family, int depth)
{
    const OStyle *s = find(r, name, family);
    if (!s || depth > 10) return;
    check_props(r, xml_child(s->node, "text-properties"));
    check_props(r, xml_child(s->node, "paragraph-properties"));
    if (xml_child(s->node, "map") || (xml_attr(s->node, "master-page-name") && *xml_attr(s->node, "master-page-name"))) r->d->lost = 1;
    if (s->parent) check_style(r, s->parent, family, depth + 1);
}

static void add_utf8(Para *p, const CharProps *cp, const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    WCHAR *w = malloc(n * sizeof(WCHAR)), *o = w;
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    /* white space collapses as ODF says: runs of spaces/newlines are one space */
    for (WCHAR *i = w; *i; i++)
    {
        WCHAR c = *i;
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        if (c == ' ' && o > w && o[-1] == ' ') continue;
        *o++ = c;
    }
    para_add_text(p, cp, w, (int)(o - w));
    free(w);
}

static void inline_content(OReader *r, const XNode *x, Para *p, const CharProps *cp, int depth)
{
    if (depth > 32) return;
    for (int i = 0; i < x->nkids; i++)
    {
        const XNode *k = x->kids[i];
        const char *n = k->name ? xml_local(k->name) : NULL;
        if (!n) { if (k->text) add_utf8(p, cp, k->text); continue; }
        if (!strcmp(n, "span") || !strcmp(n, "a"))
        {
            CharProps c2 = *cp;
            style_text(r, xml_attr(k, "style-name"), "text", &c2, 0);
            check_style(r, xml_attr(k, "style-name"), "text", 0);
            if (!strcmp(n, "a")) r->d->lost = 1;
            inline_content(r, k, p, &c2, depth + 1);
        }
        else if (!strcmp(n, "s"))
        {
            int c = xml_attr(k, "c") ? atoi(xml_attr(k, "c")) : 1;
            for (int j = 0; j < c && j < 1000; j++) para_add_text(p, cp, L" ", 1);
        }
        else if (!strcmp(n, "tab")) para_add_text(p, cp, L"\t", 1);
        else if (!strcmp(n, "line-break")) para_add_text(p, cp, L"\v", 1);
        else if (!strcmp(n, "frame"))
        {
            const XNode *img = xml_child(k, "image");
            const char *href = img ? xml_attr(img, "href") : NULL, *an = xml_attr(k, "anchor-type");
            if (!img || (an && strcmp(an, "as-char"))) r->d->lost = 1;      /* a text frame, an object; the text goes around it */
            size_t sz;
            char *data;
            if (href && (data = zget(r->z, href, &sz)))
            {
                Run *run = para_add_run(p);
                const char *ext = strrchr(href, '.');
                run->pic = ext && (!_stricmp(ext, ".jpg") || !_stricmp(ext, ".jpeg")) ? PIC_JPEG :
                           ext && !_stricmp(ext, ".emf") ? PIC_EMF : ext && !_stricmp(ext, ".wmf") ? PIC_WMF : PIC_PNG;
                run->data = (BYTE *)data; run->size = (DWORD)sz;
                run->w = length_twips(xml_attr(k, "width"));
                run->h = length_twips(xml_attr(k, "height"));
                run->cp = *cp;
            }
        }
        else if (!strcmp(n, "soft-page-break") || !strncmp(n, "bookmark", 8) || !strcmp(n, "sequence-decls")) ;
        else
        {
            r->d->lost = 1;             /* a foot note, a comment, a field, a drawing */
            if (strcmp(n, "note") && strcmp(n, "annotation") && strcmp(n, "annotation-end")) inline_content(r, k, p, cp, depth + 1);
        }
    }
}

static void blocks(OReader *r, const XNode *x, OList *list, const XNode *item, int depth);

/* a column's width from its style */
static int column_width(OReader *r, const char *style)
{
    const OStyle *s = find(r, style, "table-column");
    const XNode *p = s ? xml_child(s->node, "table-column-properties") : NULL;
    const char *w = p ? xml_attr(p, "column-width") : NULL;
    return w ? length_twips(w) : 0;
}

/* the rows of a table or of a row group (header rows, rows) */
static void read_rows(OReader *r, const XNode *g, const int *widths, int nw, int depth)
{
    if (depth > 8) return;
    for (int i = 0; i < g->nkids; i++)
    {
        const XNode *tr = g->kids[i];
        const char *n = tr->name ? xml_local(tr->name) : NULL;
        Row row;
        int x = 0, col = 0, first = r->d->n, cell = 0, num;
        if (!n) continue;
        if (!strcmp(n, "table-header-rows") || !strcmp(n, "table-rows") || !strcmp(n, "table-row-group"))
        {
            read_rows(r, tr, widths, nw, depth + 1);
            continue;
        }
        if (strcmp(n, "table-row")) continue;
        memset(&row, 0, sizeof(row));
        for (int j = 0; j < tr->nkids && row.ncells < MAX_CELLS; j++)
        {
            const XNode *tc = tr->kids[j];
            const char *cn = tc->name ? xml_local(tc->name) : NULL;
            int span = 1, width = 0, start = r->d->n;
            if (!cn || strcmp(cn, "table-cell")) continue;
            if (xml_attr(tc, "number-columns-spanned")) span = max(1, atoi(xml_attr(tc, "number-columns-spanned")));
            for (int k = 0; k < span; k++) width += col + k < nw ? widths[col + k] : 0;
            if (width <= 0) width = 2000 * span;
            col += span;
            x += width;
            row.cellx[row.ncells++] = x;
            if (span > 1 || (xml_attr(tc, "number-rows-spanned") && atoi(xml_attr(tc, "number-rows-spanned")) > 1) || xml_child(tc, "table"))
                r->d->lost = 1;
            blocks(r, tc, NULL, NULL, depth + 1);
            if (r->d->n == start) doc_add_para(r->d);
            for (int k = start; k < r->d->n; k++) { r->d->p[k].cell = cell; r->d->p[k].cell_end = k == r->d->n - 1; r->d->p[k].row = -1; }
            cell++;
        }
        if (!row.ncells) continue;
        num = doc_add_row(r->d, &row);
        for (int k = first; k < r->d->n; k++) if (r->d->p[k].row == -1) r->d->p[k].row = num;
    }
}

/* table:table -- its rows become Rows, each cell's paragraphs are marked */
static void read_table(OReader *r, const XNode *t, int depth)
{
    int widths[MAX_CELLS], nw = 0;
    for (int i = 0; i < t->nkids && nw < MAX_CELLS; i++)
    {
        const XNode *k = t->kids[i];
        if (k->name && !strcmp(xml_local(k->name), "table-column"))
        {
            int rep = xml_attr(k, "number-columns-repeated") ? atoi(xml_attr(k, "number-columns-repeated")) : 1;
            int w = column_width(r, xml_attr(k, "style-name"));
            for (int j = 0; j < rep && nw < MAX_CELLS; j++) widths[nw++] = w;
        }
    }
    read_rows(r, t, widths, nw, depth);
}

/* item: x is this list-item, whose first paragraph has the label */
static void blocks(OReader *r, const XNode *x, OList *list, const XNode *item, int depth)
{
    if (depth > 32) return;
    for (int i = 0; i < x->nkids; i++)
    {
        const XNode *k = x->kids[i];
        const char *n = k->name ? xml_local(k->name) : NULL;
        if (!n) continue;
        if (!strcmp(n, "p") || !strcmp(n, "h"))
        {
            Para *p = doc_add_para(r->d);
            CharProps cp;
            const char *sn = xml_attr(k, "style-name");
            cp_default(&cp);
            style_text(r, "#default", "paragraph", &cp, 0);
            style_para(r, "#default", p, 0);
            if (!strcmp(n, "h") && !sn) { cp.bold = 1; cp.hps = 32; }
            style_para(r, sn, p, 0);
            style_text(r, sn, "paragraph", &cp, 0);
            check_style(r, sn, "paragraph", 0);
            if (!strcmp(n, "h")) r->d->lost = 1;        /* only its look afterwards */
            if (list && item) { item_label(r, list, p, xml_attr(item, "start-value")); item = NULL; }
            else if (list)
            {
                /* a further paragraph of the item: under its text, without a label (each had one) */
                Para q = *p;
                OList o = *list;
                int lost = r->d->lost;
                item_label(r, &o, &q, NULL);
                r->d->lost = lost;
                if (!p->left && !p->first) p->left = q.left;
            }
            inline_content(r, k, p, &cp, 0);
        }
        else if (!strcmp(n, "list"))
        {
            const char *sn = xml_attr(k, "style-name"), *cont = xml_attr(k, "continue-numbering");
            OList o, *b = NULL;
            memset(&o, 0, sizeof(o));
            if (list) o = *list;
            else for (int j = 0; sn && j < r->nlists; j++) if (!strcmp(r->lists[j].style, sn)) b = &r->lists[j];
            /* a list goes on from an earlier one of its style only when it says so */
            if (b && ((cont && !strcmp(cont, "true")) || xml_attr(k, "continue-list"))) o = *b;
            if (sn) o.style = sn;
            if (!list) o.level = 0;
            if (o.level < LIST_LEVELS) o.level++;
            if (list) o.on[o.level] = 0;
            blocks(r, k, &o, NULL, depth + 1);
            o.level--;
            if (list) for (int j = 1; j < o.level + 1; j++) { list->cnt[j] = o.cnt[j]; list->on[j] = o.on[j]; }
            else if (sn)
            {
                if (!b)
                {
                    r->lists = realloc(r->lists, (r->nlists + 1) * sizeof(OList));
                    b = &r->lists[r->nlists++];
                }
                *b = o;
            }
        }
        else if (!strcmp(n, "list-item")) blocks(r, k, list, list ? k : NULL, depth + 1);
        else if (!strcmp(n, "table") && !r->in_table) { r->in_table++; read_table(r, k, depth + 1); r->in_table--; }
        else if (!strcmp(n, "list-header") || !strcmp(n, "section") || !strcmp(n, "table") ||
                 !strcmp(n, "table-row") || !strcmp(n, "table-cell") || !strcmp(n, "table-header-rows") ||
                 !strcmp(n, "table-rows") || !strcmp(n, "text") || !strcmp(n, "body") || !strcmp(n, "document-content"))
        {
            if (!strcmp(n, "section")) { const OStyle *s = find(r, xml_attr(k, "style-name"), "section"); if (s && xml_child(xml_child(s->node, "section-properties"), "columns")) r->d->lost = 1; }
            blocks(r, k, list, NULL, depth + 1);
        }
        else if (!strcmp(n, "tracked-changes") || !strcmp(n, "table-of-content") || !strcmp(n, "frame") ||
                 (!strncmp(k->name, "draw:", 5) && strcmp(n, "frame"))) r->d->lost = 1;
        else if (strstr(n, "index")) { r->d->lost = 1; if (!strcmp(n, "index-body")) blocks(r, k, NULL, NULL, depth + 1); }
    }
}

/* the page of the document's first master page (it was printed and saved with the program's own) */
static void read_page(OReader *r)
{
    const XNode *root = xml_child(r->styles, "document-styles"), *ms = xml_child(root, "master-styles"), *mp = xml_child(ms, "master-page"), *au;
    const char *name = mp ? xml_attr(mp, "page-layout-name") : NULL;
    for (int i = 0; mp && i < mp->nkids; i++) if (mp->kids[i]->name) r->d->lost = 1;        /* a header, a footer */
    au = xml_child(root, "automatic-styles");
    for (int i = 0; au && name && i < au->nkids; i++)
    {
        const XNode *k = au->kids[i], *p;
        int w, h;
        if (!k->name || strcmp(xml_local(k->name), "page-layout") || !xml_attr(k, "name") || strcmp(xml_attr(k, "name"), name)) continue;
        if (!(p = xml_child(k, "page-layout-properties"))) return;
        w = length_twips(xml_attr(p, "page-width")); h = length_twips(xml_attr(p, "page-height"));
        if (w < 1440 || h < 1440 || w > 44640 || h > 44640) return;
        r->d->pagew = w; r->d->pageh = h;
        SetRect(&r->d->margins, length_twips(xml_attr(p, "margin-left")), length_twips(xml_attr(p, "margin-top")),
                length_twips(xml_attr(p, "margin-right")), length_twips(xml_attr(p, "margin-bottom")));
        if (xml_child(p, "columns")) { const char *c = xml_attr(xml_child(p, "columns"), "column-count"); if (c && atoi(c) > 1) r->d->lost = 1; }
        return;
    }
}

BOOL odt_read(const WCHAR *path, Doc *d, WCHAR *err, int cch)
{
    zarchive z;
    OReader r;
    memset(&r, 0, sizeof(r));
    if (zip_open(&z, path)) { lstrcpynW(err, L"It is not an OpenDocument file.", cch); return FALSE; }
    r.z = &z; r.d = d;
    if (!(r.content = zxml(&z, "content.xml")))
    {
        zip_close(&z);
        lstrcpynW(err, L"The document has no content (content.xml).", cch);
        return FALSE;
    }
    r.styles = zxml(&z, "styles.xml");
    collect(&r, r.styles);
    collect(&r, r.content);
    read_page(&r);
    blocks(&r, r.content, NULL, NULL, 0);
    if (!d->n) doc_add_para(d);
    free(r.st); free(r.lists);
    xml_free(r.content); xml_free(r.styles);
    zip_close(&z);
    return TRUE;
}

/* ---------------------------------------------------------------- writing */

/* a signed length that prints right for negatives too */
static void len_in(Buf *b, const char *attr, int twips)
{
    double in = twips / 1440.0;
    char t[32];
    snprintf(t, sizeof(t), "%.4f", in);
    buf_printf(b, " %s=\"%sin\"", attr, t);
}

static BOOL para_same(const Para *a, const Para *b)
{
    return a->align == b->align && a->left == b->left && a->right == b->right && a->first == b->first &&
           a->before == b->before && a->after == b->after && a->line == b->line && a->atleast == b->atleast && a->ntabs == b->ntabs &&
           !memcmp(a->tabs, b->tabs, a->ntabs * sizeof(int));
}

static BOOL cp_same(const CharProps *a, const CharProps *b)
{
    return !lstrcmpiW(a->font, b->font) && a->hps == b->hps && a->bold == b->bold && a->italic == b->italic &&
           a->underline == b->underline && a->strike == b->strike && a->script == b->script &&
           a->has_color == b->has_color && (!a->has_color || a->color == b->color) &&
           a->has_hl == b->has_hl && (!a->has_hl || a->hl == b->hl);
}

static void write_text(Buf *b, const WCHAR *s, int n)
{
    int st = 0;
    for (int i = 0; i <= n; i++)
    {
        BOOL sp2 = i < n && s[i] == ' ' && (i == 0 || s[i - 1] == ' ' || i == n - 1);
        if (i == n || s[i] == '\t' || s[i] == '\v' || sp2)
        {
            if (i > st) buf_xml(b, s + st, i - st);
            if (i < n) buf_str(b, s[i] == '\t' ? "<text:tab/>" : s[i] == '\v' ? "<text:line-break/>" : "<text:s/>");
            st = i + 1;
        }
    }
}

static void close_lists(Buf *b, int *open, int to)
{
    for (; *open > to; --*open) buf_str(b, "</text:list-item></text:list>");
}

BOOL odt_write(const WCHAR *path, const Doc *d, WCHAR *err, int cch)
{
    Buf body = { 0 }, autos = { 0 }, c = { 0 }, man = { 0 };
    const Para **pstyles = calloc(d->n + 1, sizeof(Para *));
    const CharProps **tstyles = NULL;
    int np = 0, nt = 0, nimg = 0, r = 0, open = 0, inlist = -1;
    BOOL skipped[LIST_LEVELS] = { 0 };
    Lists lists;
    struct { BYTE *png; DWORD size; } *imgs = NULL;
    zwriter *w;
    static const char *numfmt[] = { "", "", "1", "a", "A", "i", "I" };
    int ntables = 0;

    doc_lists(d, &lists);
    for (int i = 0; i < d->n; i++)
    {
        const Para *p = &d->p[i];
        int ps = -1;
        for (int j = 0; j < np; j++) if (para_same(pstyles[j], p)) { ps = j; break; }
        if (ps < 0) { ps = np; pstyles[np++] = p; }
        if (p->row > 0 && p->row <= d->nrows)
        {
            const Row *row = &d->rows[p->row - 1];
            BOOL row_start = i == 0 || d->p[i - 1].row != p->row;
            if (i == 0 || !(d->p[i - 1].row > 0))
            {
                close_lists(&body, &open, 0);
                ntables++;
                buf_printf(&body, "<table:table table:name=\"Table%d\" table:style-name=\"Tb%d\">", ntables, ntables);
                buf_printf(&autos, "<style:style style:name=\"Tb%d\" style:family=\"table\"><style:table-properties", ntables);
                len_in(&autos, "style:width", row->cellx[row->ncells - 1]);
                buf_str(&autos, " table:align=\"left\"/></style:style>");
                for (int c = 0; c < row->ncells; c++)
                {
                    buf_printf(&autos, "<style:style style:name=\"Tb%d.C%d\" style:family=\"table-column\"><style:table-column-properties", ntables, c + 1);
                    len_in(&autos, "style:column-width", row->cellx[c] - (c ? row->cellx[c - 1] : 0));
                    buf_str(&autos, "/></style:style>");
                    buf_printf(&body, "<table:table-column table:style-name=\"Tb%d.C%d\"/>", ntables, c + 1);
                }
            }
            if (row_start) buf_str(&body, "<table:table-row>");
            if (row_start || d->p[i - 1].cell_end)
                buf_str(&body, "<table:table-cell table:style-name=\"TbCell\" office:value-type=\"string\">");
        }
        /* an inner list is inside the item it belongs to, which stays open until the next one of its level */
        close_lists(&body, &open, lists.list[i] < 0 || lists.list[i] != inlist ? 0 : lists.level[i] + 1);
        if (lists.list[i] >= 0)
        {
            int lv = lists.level[i], start = lists.defs[lists.list[i]].lv[lv].start;
            BOOL first = open <= lv;
            if (!first) buf_str(&body, "</text:list-item>");
            for (; open <= lv; open++)
            {
                if (open) buf_str(&body, "<text:list>"); else buf_printf(&body, "<text:list text:style-name=\"L%d\">", lists.list[i] + 1);
                skipped[open] = open < lv;
                if (open < lv) buf_str(&body, "<text:list-item>");
            }
            if (p->list != LS_BULLET && ((first && p->num != start) || skipped[lv]))
                buf_printf(&body, "<text:list-item text:start-value=\"%d\">", p->num);
            else buf_str(&body, "<text:list-item>");
            skipped[lv] = FALSE;
            inlist = lists.list[i];
        }
        buf_printf(&body, "<text:p text:style-name=\"P%d\">", ps + 1);
        for (int j = 0; j < p->nruns; j++)
        {
            const Run *run = &p->runs[j];
            int ts = -1;
            if (run->pic)
            {
                BYTE *png;
                DWORD size;
                int wpx, hpx, wt, ht;
                if (!pic_to_png(run->pic, run->data, run->size, run->w, run->h, &png, &size, &wpx, &hpx)) continue;
                imgs = realloc(imgs, (nimg + 1) * sizeof(*imgs));
                imgs[nimg].png = png; imgs[nimg].size = size;
                nimg++;
                wt = run->w ? run->w : wpx * 15; ht = run->h ? run->h : hpx * 15;
                buf_printf(&body, "<draw:frame draw:name=\"Picture %d\" text:anchor-type=\"as-char\"", nimg);
                len_in(&body, "svg:width", wt); len_in(&body, "svg:height", ht);
                buf_printf(&body, " draw:z-index=\"0\"><draw:image xlink:href=\"Pictures/image%d.png\" xlink:type=\"simple\" "
                                  "xlink:show=\"embed\" xlink:actuate=\"onLoad\"/></draw:frame>", nimg);
                continue;
            }
            for (int k = 0; k < nt; k++) if (cp_same(tstyles[k], &run->cp)) { ts = k; break; }
            if (ts < 0) { tstyles = realloc(tstyles, (nt + 1) * sizeof(*tstyles)); ts = nt; tstyles[nt++] = &run->cp; }
            buf_printf(&body, "<text:span text:style-name=\"T%d\">", ts + 1);
            write_text(&body, run->text, run->len);
            buf_str(&body, "</text:span>");
        }
        buf_str(&body, "</text:p>");
        if (p->row > 0 && p->row <= d->nrows)
        {
            const Row *row = &d->rows[p->row - 1];
            BOOL last = i == d->n - 1 || d->p[i + 1].row != p->row;
            if (p->cell_end || last) close_lists(&body, &open, 0);
            if (p->cell_end || last) buf_str(&body, "</table:table-cell>");
            if (last)
            {
                for (int c = p->cell + 1; c < row->ncells; c++)
                    buf_str(&body, "<table:table-cell table:style-name=\"TbCell\" office:value-type=\"string\"><text:p/></table:table-cell>");
                buf_str(&body, "</table:table-row>");
                if (i == d->n - 1 || !(d->p[i + 1].row > 0)) buf_str(&body, "</table:table>");
            }
        }
    }
    close_lists(&body, &open, 0);

    for (int i = 0; i < np; i++)
    {
        const Para *p = pstyles[i];
        static const char *al[] = { "start", "center", "end", "justify" };
        buf_printf(&autos, "<style:style style:name=\"P%d\" style:family=\"paragraph\"><style:paragraph-properties fo:text-align=\"%s\"",
                   i + 1, al[p->align & 3]);
        len_in(&autos, "fo:margin-left", p->left);
        len_in(&autos, "fo:margin-right", p->right);
        len_in(&autos, "fo:text-indent", p->first);
        len_in(&autos, "fo:margin-top", p->before);
        len_in(&autos, "fo:margin-bottom", p->after);
        if (p->line > 0) buf_printf(&autos, " fo:line-height=\"%d%%\"", p->line * 100 / 240);
        else if (p->line < 0) len_in(&autos, p->atleast ? "style:line-height-at-least" : "fo:line-height", -p->line);
        if (p->ntabs)
        {
            buf_str(&autos, "><style:tab-stops>");
            for (int t = 0; t < p->ntabs; t++) { buf_str(&autos, "<style:tab-stop"); len_in(&autos, "style:position", p->tabs[t]); buf_str(&autos, "/>"); }
            buf_str(&autos, "</style:tab-stops></style:paragraph-properties></style:style>");
        }
        else buf_str(&autos, "/></style:style>");
    }
    for (int i = 0; i < nt; i++)
    {
        const CharProps *cp = tstyles[i];
        buf_printf(&autos, "<style:style style:name=\"T%d\" style:family=\"text\"><style:text-properties", i + 1);
        if (cp->font[0])
        {
            buf_str(&autos, " style:font-name=\""); buf_xml(&autos, cp->font, lstrlenW(cp->font));
            buf_str(&autos, "\" fo:font-family=\"'"); buf_xml(&autos, cp->font, lstrlenW(cp->font)); buf_str(&autos, "'\"");
        }
        if (cp->hps) buf_printf(&autos, " fo:font-size=\"%d%spt\"", cp->hps / 2, cp->hps % 2 ? ".5" : "");
        if (cp->bold) buf_str(&autos, " fo:font-weight=\"bold\"");
        if (cp->italic) buf_str(&autos, " fo:font-style=\"italic\"");
        if (cp->underline) buf_str(&autos, " style:text-underline-style=\"solid\" style:text-underline-width=\"auto\" style:text-underline-color=\"font-color\"");
        if (cp->strike) buf_str(&autos, " style:text-line-through-style=\"solid\"");
        if (cp->script) buf_printf(&autos, " style:text-position=\"%s 58%%\"", cp->script > 0 ? "super" : "sub");
        if (cp->has_color) buf_printf(&autos, " fo:color=\"#%02x%02x%02x\"", GetRValue(cp->color), GetGValue(cp->color), GetBValue(cp->color));
        if (cp->has_hl) buf_printf(&autos, " fo:background-color=\"#%02x%02x%02x\"", GetRValue(cp->hl), GetGValue(cp->hl), GetBValue(cp->hl));
        buf_str(&autos, "/></style:style>");
    }
    buf_str(&autos, "<style:style style:name=\"TbCell\" style:family=\"table-cell\"><style:table-cell-properties "
                    "fo:padding=\"0.04in\" fo:border=\"0.5pt solid #000000\"/></style:style>");
    for (int l = 0; l < lists.ndefs; l++)
    {
        buf_printf(&autos, "<text:list-style style:name=\"L%d\">", l + 1);
        for (int k = 0; k < LIST_LEVELS; k++)
        {
            static const char *const bullets[] = { "\xE2\x80\xA2", "o", "\xE2\x96\xAA" };
            int kind = lists.defs[l].lv[k].kind, label = lists.defs[l].lv[k].label, start = lists.defs[l].lv[k].start;
            int left = lists.defs[l].lv[k].left, first = lists.defs[l].lv[k].first;
            if (!kind) { kind = lists.defs[l].lv[0].kind == LS_BULLET ? LS_BULLET : LS_DECIMAL; label = LT_PERIOD; start = 1; left = 720 * (k + 1); first = -360; }
            if (kind == LS_BULLET) buf_printf(&autos, "<text:list-level-style-bullet text:level=\"%d\" text:bullet-char=\"%s\">", k + 1, bullets[k % 3]);
            else buf_printf(&autos, "<text:list-level-style-number text:level=\"%d\"%s%s style:num-format=\"%s\" text:start-value=\"%d\">", k + 1,
                            label == LT_PARENS ? " style:num-prefix=\"(\"" : "", label == LT_PERIOD ? " style:num-suffix=\".\"" : label == LT_PLAIN ? "" : " style:num-suffix=\")\"",
                            numfmt[kind], start);
            buf_str(&autos, "<style:list-level-properties text:list-level-position-and-space-mode=\"label-alignment\">"
                            "<style:list-level-label-alignment text:label-followed-by=\"listtab\"");
            len_in(&autos, "fo:text-indent", first); len_in(&autos, "fo:margin-left", left);
            buf_printf(&autos, "/></style:list-level-properties></text:list-level-style-%s>", kind == LS_BULLET ? "bullet" : "number");
        }
        buf_str(&autos, "</text:list-style>");
    }
    lists_free(&lists);

    buf_str(&c, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<office:document-content xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
                "xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\" "
                "xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" "
                "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" "
                "xmlns:draw=\"urn:oasis:names:tc:opendocument:xmlns:drawing:1.0\" "
                "xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" "
                "xmlns:xlink=\"http://www.w3.org/1999/xlink\" "
                "xmlns:svg=\"urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0\" office:version=\"1.3\">"
                "<office:automatic-styles>");
    buf_add(&c, autos.p ? autos.p : "", autos.n);
    buf_str(&c, "</office:automatic-styles><office:body><office:text>");
    buf_add(&c, body.p ? body.p : "", body.n);
    buf_str(&c, "</office:text></office:body></office:document-content>");

    buf_str(&man, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                  "<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" manifest:version=\"1.3\">"
                  "<manifest:file-entry manifest:full-path=\"/\" manifest:version=\"1.3\" manifest:media-type=\"application/vnd.oasis.opendocument.text\"/>"
                  "<manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/>"
                  "<manifest:file-entry manifest:full-path=\"styles.xml\" manifest:media-type=\"text/xml\"/>"
                  "<manifest:file-entry manifest:full-path=\"meta.xml\" manifest:media-type=\"text/xml\"/>");
    for (int i = 1; i <= nimg; i++)
        buf_printf(&man, "<manifest:file-entry manifest:full-path=\"Pictures/image%d.png\" manifest:media-type=\"image/png\"/>", i);
    buf_str(&man, "</manifest:manifest>");

    if (!(w = zw_open(path))) { lstrcpynW(err, L"The file cannot be created.", cch); goto fail; }
    {
        static const char mime[] = "application/vnd.oasis.opendocument.text";
        Buf styles = { 0 };
        static const char meta[] = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<office:document-meta xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
            "xmlns:meta=\"urn:oasis:names:tc:opendocument:xmlns:meta:1.0\" office:version=\"1.3\">"
            "<office:meta><meta:generator>Stained Glass WordPad</meta:generator></office:meta></office:document-meta>";
        buf_str(&styles, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<office:document-styles xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
            "xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" "
            "xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" office:version=\"1.3\">"
            "<office:styles><style:default-style style:family=\"paragraph\">"
            "<style:text-properties style:font-name=\"Calibri\" fo:font-family=\"Calibri\" fo:font-size=\"11pt\"/>"
            "</style:default-style></office:styles><office:automatic-styles><style:page-layout style:name=\"pm1\">"
            "<style:page-layout-properties");
        len_in(&styles, "fo:page-width", g_pagew); len_in(&styles, "fo:page-height", g_pageh);
        len_in(&styles, "fo:margin-top", g_margins.top); len_in(&styles, "fo:margin-bottom", g_margins.bottom);
        len_in(&styles, "fo:margin-left", g_margins.left); len_in(&styles, "fo:margin-right", g_margins.right);
        buf_str(&styles, "/></style:page-layout></office:automatic-styles><office:master-styles>"
            "<style:master-page style:name=\"Standard\" style:page-layout-name=\"pm1\"/></office:master-styles></office:document-styles>");
        r |= zw_add_mem(w, L"mimetype", mime, sizeof(mime) - 1, TRUE);
        r |= zw_add_mem(w, L"META-INF/manifest.xml", man.p, (DWORD)man.n, FALSE);
        r |= zw_add_mem(w, L"content.xml", c.p, (DWORD)c.n, FALSE);
        r |= zw_add_mem(w, L"styles.xml", styles.p, (DWORD)styles.n, FALSE);
        r |= zw_add_mem(w, L"meta.xml", meta, sizeof(meta) - 1, FALSE);
        free(styles.p);
        for (int i = 0; i < nimg; i++)
        {
            WCHAR nm[64];
            swprintf(nm, 64, L"Pictures/image%d.png", i + 1);
            r |= zw_add_mem(w, nm, imgs[i].png, imgs[i].size, TRUE);
        }
        if (zw_close(w, !r) || r) { lstrcpynW(err, L"The file cannot be written.", cch); goto fail; }
    }
    for (int i = 0; i < nimg; i++) free(imgs[i].png);
    free(imgs); free(body.p); free(autos.p); free(c.p); free(man.p); free(pstyles); free(tstyles);
    return TRUE;
fail:
    for (int i = 0; i < nimg; i++) free(imgs[i].png);
    free(imgs); free(body.p); free(autos.p); free(c.p); free(man.p); free(pstyles); free(tstyles);
    return FALSE;
}
