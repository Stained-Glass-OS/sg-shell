/* classic-probe: drives the Control Panel's classic tabbed applets (File
 * Explorer Options, Sound, Indexing Options: src/control/classic.c, sound.c,
 * indexing.c) from another process, for test/classic-check.sh. Each command
 * finds the property sheet by its title and works on the page it shows.
 *
 *   classic-probe wait TITLE             the sheet is up: "up"
 *   classic-probe tab TITLE N            show its Nth tab
 *   classic-probe click TITLE TEXT       BM_CLICK the page's button (check box,
 *                                        radio, push button) whose text is TEXT
 *                                        (without '&')
 *   classic-probe checked TITLE TEXT     checked=0|1 (and enabled=0|1)
 *   classic-probe tree TITLE N           the page's tree: its Nth visible item
 *                                        chosen and Space pressed on it
 *   classic-probe combo TITLE K N        the page's Kth combo box (0-based) set to
 *                                        item N, as a choice the user made
 *   classic-probe combotext TITLE K      text=<the Kth combo box's choice>
 *   classic-probe list TITLE KEY...      the page's list: keys (home, end, down)
 *   classic-probe count TITLE            count=<items in the page's list>
 *   classic-probe slider TITLE POS       the page's slider moved to POS
 *   classic-probe ok|apply|cancel TITLE  the sheet's button
 *   classic-probe dlgtext TITLE ID       text=<the text of the page's (or dialog's) control ID>
 *   classic-probe gone TITLE             the sheet closed: "gone"
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>

static HWND sheet(const WCHAR *title, int tries)
{
    HWND w = NULL;
    int i;
    for (i = 0; i < tries && !(w = FindWindowW(NULL, title)); i++) Sleep(200);
    return w;
}

static HWND page(HWND s)
{
    return (HWND)SendMessageW(s, PSM_GETCURRENTPAGEHWND, 0, 0);
}

struct find { const WCHAR *cls, *text; int index, seen; HWND found; };

static void strip(const WCHAR *in, WCHAR *out, int cch)
{
    int n = 0;
    for (; *in && n < cch - 1; in++) if (*in != L'&') out[n++] = *in;
    out[n] = 0;
}

static BOOL CALLBACK find_proc(HWND hwnd, LPARAM lp)
{
    struct find *f = (struct find *)lp;
    WCHAR cls[64], text[512], plain[512];
    GetClassNameW(hwnd, cls, 64);
    if (lstrcmpiW(cls, f->cls)) return TRUE;
    if (f->text) {
        GetWindowTextW(hwnd, text, 512);
        strip(text, plain, 512);
        if (!lstrcmpW(plain, f->text)) { f->found = hwnd; return FALSE; }
        return TRUE;
    }
    if (f->seen++ == f->index) { f->found = hwnd; return FALSE; }
    return TRUE;
}

static HWND child(HWND parent, const WCHAR *cls, const WCHAR *text, int index)
{
    struct find f = { cls, text, index, 0, NULL };
    EnumChildWindows(parent, find_proc, (LPARAM)&f);
    return f.found;
}

static void key(HWND w, UINT vk)
{
    SendMessageW(w, WM_KEYDOWN, vk, 1);
    SendMessageW(w, WM_KEYUP, vk, 0xc0000001);
}

int wmain(int argc, WCHAR **argv)
{
    HWND s, p, c;
    if (argc < 3) { printf("usage\n"); return 2; }
    if (!lstrcmpW(argv[1], L"gone")) {
        int i;
        for (i = 0; i < 50 && FindWindowW(NULL, argv[2]); i++) Sleep(200);
        printf(FindWindowW(NULL, argv[2]) ? "still there\n" : "gone\n");
        return 0;
    }
    if (!(s = sheet(argv[2], !lstrcmpW(argv[1], L"wait") ? 150 : 25))) { wprintf(L"no window %ls\n", argv[2]); return 1; }
    if (!lstrcmpW(argv[1], L"wait")) { Sleep(500); printf("up\n"); return 0; }
    if (!lstrcmpW(argv[1], L"ok")) { SendMessageW(s, PSM_PRESSBUTTON, PSBTN_OK, 0); return 0; }
    if (!lstrcmpW(argv[1], L"apply")) { SendMessageW(s, PSM_PRESSBUTTON, PSBTN_APPLYNOW, 0); return 0; }
    if (!lstrcmpW(argv[1], L"cancel")) { SendMessageW(s, PSM_PRESSBUTTON, PSBTN_CANCEL, 0); return 0; }
    if (!lstrcmpW(argv[1], L"tab") && argc > 3) { SendMessageW(s, PSM_SETCURSEL, _wtoi(argv[3]), 0); Sleep(300); return 0; }
    p = page(s);
    if (!p) p = s;     /* a plain dialog (Indexing Options): its own controls */
    if (!lstrcmpW(argv[1], L"dlgtext") && argc > 3) {
        WCHAR t[512] = L"";
        GetDlgItemTextW(p, _wtoi(argv[3]), t, 512);
        wprintf(L"text=%ls\n", t);
        return 0;
    }
    if (!lstrcmpW(argv[1], L"click") && argc > 3) {
        if (!(c = child(p, L"Button", argv[3], 0))) { wprintf(L"no button %ls\n", argv[3]); return 1; }
        /* posted: a button may open a modal window of its own (Properties) */
        PostMessageW(c, BM_CLICK, 0, 0);
        Sleep(700);
        return 0;
    }
    if (!lstrcmpW(argv[1], L"checked") && argc > 3) {
        if (!(c = child(p, L"Button", argv[3], 0))) { wprintf(L"no button %ls\n", argv[3]); return 1; }
        printf("checked=%d enabled=%d\n", SendMessageW(c, BM_GETCHECK, 0, 0) == BST_CHECKED, IsWindowEnabled(c) ? 1 : 0);
        return 0;
    }
    if (!lstrcmpW(argv[1], L"tree") && argc > 3) {
        HTREEITEM h;
        int n = _wtoi(argv[3]);
        if (!(c = child(p, L"SysTreeView32", NULL, 0))) { printf("no tree\n"); return 1; }
        h = (HTREEITEM)SendMessageW(c, TVM_GETNEXTITEM, TVGN_ROOT, 0);
        while (h && n-- > 0) h = (HTREEITEM)SendMessageW(c, TVM_GETNEXTITEM, TVGN_NEXTVISIBLE, (LPARAM)h);
        if (!h) { printf("no such item\n"); return 1; }
        SendMessageW(c, TVM_SELECTITEM, TVGN_CARET, (LPARAM)h);
        key(c, VK_SPACE);
        Sleep(200);
        return 0;
    }
    if (!lstrcmpW(argv[1], L"combo") && argc > 4) {
        if (!(c = child(p, L"ComboBox", NULL, _wtoi(argv[3])))) { printf("no combo\n"); return 1; }
        SendMessageW(c, CB_SETCURSEL, _wtoi(argv[4]), 0);
        SendMessageW(p, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(c), CBN_SELCHANGE), (LPARAM)c);
        Sleep(300);
        return 0;
    }
    if (!lstrcmpW(argv[1], L"combotext") && argc > 3) {
        WCHAR t[512] = L"";
        int i;
        if (!(c = child(p, L"ComboBox", NULL, _wtoi(argv[3])))) { printf("no combo\n"); return 1; }
        i = (int)SendMessageW(c, CB_GETCURSEL, 0, 0);
        if (i >= 0 && SendMessageW(c, CB_GETLBTEXTLEN, i, 0) < 511) SendMessageW(c, CB_GETLBTEXT, i, (LPARAM)t);
        wprintf(L"text=%ls\n", t);
        return 0;
    }
    if (!lstrcmpW(argv[1], L"list")) {
        int i;
        if (!(c = child(p, L"SysListView32", NULL, 0))) { printf("no list\n"); return 1; }
        for (i = 3; i < argc; i++) {
            if (!lstrcmpW(argv[i], L"home")) key(c, VK_HOME);
            else if (!lstrcmpW(argv[i], L"end")) key(c, VK_END);
            else if (!lstrcmpW(argv[i], L"down")) key(c, VK_DOWN);
            Sleep(150);
        }
        return 0;
    }
    if (!lstrcmpW(argv[1], L"count")) {
        if (!(c = child(p, L"SysListView32", NULL, 0))) { printf("no list\n"); return 1; }
        printf("count=%d\n", (int)SendMessageW(c, LVM_GETITEMCOUNT, 0, 0));
        return 0;
    }
    if (!lstrcmpW(argv[1], L"slider") && argc > 3) {
        if (!(c = child(p, L"msctls_trackbar32", NULL, 0))) { printf("no slider\n"); return 1; }
        SendMessageW(c, TBM_SETPOS, TRUE, _wtoi(argv[3]));
        SendMessageW(p, WM_HSCROLL, MAKEWPARAM(TB_THUMBPOSITION, _wtoi(argv[3])), (LPARAM)c);
        Sleep(200);
        return 0;
    }
    printf("unknown command\n");
    return 2;
}
