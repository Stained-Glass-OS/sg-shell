/* sg-menuname.h: a menu entry that is a name (a device, a profile, a value): its "&" is an "&", not the mark of the
 * letter after it (ledger i1877; wine-sg 8955 does the same for the shell's own menus).
 * SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef SG_MENUNAME_H
#define SG_MENUNAME_H
static inline BOOL sg_append_name(HMENU menu, UINT flags, UINT_PTR id, const WCHAR *name)
{
    WCHAR buf[512], *p = buf;
    while (*name && p < buf + ARRAYSIZE(buf) - 2) {
        if (*name == '&') *p++ = '&';
        *p++ = *name++;
    }
    *p = 0;
    return AppendMenuW(menu, flags, id, buf);
}
#endif
