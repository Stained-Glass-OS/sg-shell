/* sg-control -- Windows' classic tabbed applets: File Explorer Options
 * (Folder Options: control folders, rundll32 shell32.dll,Options_RunDLL N),
 * Sound (control mmsys.cpl: Playback, Recording, Sounds, Communications) and
 * Indexing Options (control srchadmin.dll).
 *
 * Each is a property sheet as Windows has it, writing what Windows writes
 * where Windows keeps it, so that File Explorer, the common file dialogs and
 * any Windows program reading those values (SHGetSetSettings, PlaySound's
 * AppEvents scheme ...) follow.  The pages are empty dialog templates whose
 * controls are made in WM_INITDIALOG, in dialog units, so the Control Panel
 * and Settings (one program, two resource sets) share them.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include "control.h"
#include "classic.h"
#include <shlobj.h>
#include <shlwapi.h>

/* ---- the pages' frame --------------------------------------------------------------- */
/* an empty page: DS_SETFONT with Windows' dialog font, controls made later */
#pragma pack(push, 4)
static struct {
    DLGTEMPLATE t;
    WORD menu, cls, title;
    WORD pt;
    WCHAR font[14];
} g_empty_page = {
    { WS_CHILD | WS_DISABLED | WS_CAPTION | DS_SETFONT | DS_3DLOOK | DS_CONTROL, 0, 0, 0, 0, 252, 218 },
    0, 0, 0, 8, L"MS Shell Dlg"
};
#pragma pack(pop)

HWND cl_ctl(HWND dlg, const WCHAR *cls, const WCHAR *text, DWORD style, int x, int y, int w, int h, int id)
{
    RECT r = { x, y, x + w, y + h };
    DWORD ex = 0;
    HWND c;
    MapDialogRect(dlg, &r);
    if (!wcscmp(cls, WC_LISTVIEWW) || !wcscmp(cls, WC_TREEVIEWW) || (!wcscmp(cls, L"EDIT") && !(style & ES_READONLY)))
        ex = WS_EX_CLIENTEDGE;
    c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, r.left, r.top, r.right - r.left,
                        r.bottom - r.top, dlg, (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(c, WM_SETFONT, SendMessageW(dlg, WM_GETFONT, 0, 0), FALSE);
    return c;
}

HWND cl_check(HWND dlg, const WCHAR *text, int x, int y, int w, int id, BOOL on)
{
    HWND c = cl_ctl(dlg, L"BUTTON", text, WS_TABSTOP | BS_AUTOCHECKBOX, x, y, w, 10, id);
    SendMessageW(c, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    return c;
}

HWND cl_radio(HWND dlg, const WCHAR *text, int x, int y, int w, int id, BOOL first, BOOL on)
{
    HWND c = cl_ctl(dlg, L"BUTTON", text, BS_AUTORADIOBUTTON | (first ? WS_GROUP | WS_TABSTOP : 0), x, y, w, 10, id);
    SendMessageW(c, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    return c;
}

BOOL cl_checked(HWND dlg, int id) { return IsDlgButtonChecked(dlg, id) == BST_CHECKED; }

void cl_changed(HWND dlg) { SendMessageW(GetParent(dlg), PSM_CHANGED, (WPARAM)dlg, 0); }

void cl_page(PROPSHEETPAGEW *p, const WCHAR *title, DLGPROC proc)
{
    memset(p, 0, sizeof(*p));
    p->dwSize = sizeof(*p);
    p->dwFlags = PSP_DLGINDIRECT | PSP_USETITLE;
    p->hInstance = g_inst;
    p->pResource = &g_empty_page.t;
    p->pszTitle = title;
    p->pfnDlgProc = proc;
}

int cl_sheet(const WCHAR *caption, PROPSHEETPAGEW *pages, int n, int start)
{
    PROPSHEETHEADERW h = { sizeof(h) };
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_TAB_CLASSES | ICC_LISTVIEW_CLASSES | ICC_TREEVIEW_CLASSES | ICC_BAR_CLASSES |
                                 ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    h.dwFlags = PSH_PROPSHEETPAGE | PSH_USEICONID | PSH_NOCONTEXTHELP;
    h.hInstance = g_inst;
    h.pszIcon = MAKEINTRESOURCEW(1);
    h.pszCaption = caption;
    h.nPages = n;
    h.nStartPage = start >= 0 && start < n ? start : 0;
    h.ppsp = pages;
    return (int)PropertySheetW(&h);
}

/* WM_SETTINGCHANGE to every top-level window, as Windows' applets announce */
void cl_announce(const WCHAR *what)
{
    DWORD_PTR r;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)what, SMTO_ABORTIFHUNG, 2000, &r);
}

/* ======================================================================================
 * File Explorer Options (Folder Options)
 * ====================================================================================== */
#define EXPLORER  L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer"
#define ADVANCED  EXPLORER L"\\Advanced"
#define CABINET   EXPLORER L"\\CabinetState"
#define SEARCHPREF EXPLORER L"\\Search\\Preferences"
#define SEARCHPRIM EXPLORER L"\\Search\\PrimaryProperties\\UnindexedLocations"
#define SG_EXPLORER L"Software\\Stained Glass\\Explorer"
#define LIBRARIES_NS L"Software\\Classes\\CLSID\\{031E4825-7B94-4dc3-B131-E946B44C8DD5}"

enum {
    FO_LAUNCHTO = 100, FO_SAMEWIN, FO_OWNWIN, FO_SINGLE, FO_UL_ALWAYS, FO_UL_POINT, FO_DOUBLE,
    FO_RECENT, FO_FREQUENT, FO_CLEAR, FO_GEN_DEFAULTS,
    FO_APPLYFOLDERS = 200, FO_RESETFOLDERS, FO_TREE, FO_VIEW_DEFAULTS,
    FO_NOINDEX = 300, FO_SYSDIRS, FO_ARCHIVES, FO_CONTENTS, FO_SEARCH_DEFAULTS,
};

/* the View tab's Advanced settings: Windows 10's list, its values and defaults */
enum fo_kind { K_GROUP, K_CHECK, K_RADIOS, K_RADIO };
enum fo_where { W_ADV, W_EXPLORER, W_CABFULL, W_LIBRARIES };
struct fo_item {
    enum fo_kind kind;
    const WCHAR *text;
    enum fo_where where;
    const WCHAR *value;
    DWORD on, off;          /* the value when checked / unchecked (a radio: its value in on) */
    DWORD def;              /* the default value */
    int level;
};
static const struct fo_item FO_ITEMS[] = {
    { K_GROUP, L"Files and Folders", 0, NULL, 0, 0, 0, 0 },
    { K_CHECK, L"Always show icons, never thumbnails", W_ADV, L"IconsOnly", 1, 0, 0, 1 },
    { K_CHECK, L"Always show menus", W_ADV, L"AlwaysShowMenus", 1, 0, 0, 1 },
    { K_CHECK, L"Display file icon on thumbnails", W_ADV, L"ShowTypeOverlay", 1, 0, 1, 1 },
    { K_CHECK, L"Display file size information in folder tips", W_ADV, L"FolderContentsInfoTip", 1, 0, 1, 1 },
    { K_CHECK, L"Display the full path in the title bar", W_CABFULL, L"FullPath", 1, 0, 0, 1 },
    { K_RADIOS, L"Hidden files and folders", W_ADV, L"Hidden", 0, 0, 2, 1 },
    { K_RADIO, L"Don't show hidden files, folders, or drives", W_ADV, L"Hidden", 2, 0, 2, 2 },
    { K_RADIO, L"Show hidden files, folders, and drives", W_ADV, L"Hidden", 1, 0, 2, 2 },
    { K_CHECK, L"Hide empty drives", W_ADV, L"HideDrivesWithNoMedia", 1, 0, 1, 1 },
    { K_CHECK, L"Hide extensions for known file types", W_ADV, L"HideFileExt", 1, 0, 0, 1 },
    { K_CHECK, L"Hide folder merge conflicts", W_ADV, L"HideMergeConflicts", 1, 0, 1, 1 },
    { K_CHECK, L"Hide protected operating system files (Recommended)", W_ADV, L"ShowSuperHidden", 0, 1, 0, 1 },
    { K_CHECK, L"Launch folder windows in a separate process", W_ADV, L"SeparateProcess", 1, 0, 0, 1 },
    { K_CHECK, L"Restore previous folder windows at logon", W_ADV, L"PersistBrowsers", 1, 0, 0, 1 },
    { K_CHECK, L"Show drive letters", W_EXPLORER, L"ShowDriveLettersFirst", 0, 2, 0, 1 },
    { K_CHECK, L"Show encrypted or compressed NTFS files in color", W_ADV, L"ShowEncryptCompressedColor", 1, 0, 0, 1 },
    { K_CHECK, L"Show pop-up description for folder and desktop items", W_ADV, L"ShowInfoTip", 1, 0, 1, 1 },
    { K_CHECK, L"Show preview handlers in preview pane", W_ADV, L"ShowPreviewHandlers", 1, 0, 1, 1 },
    { K_CHECK, L"Show status bar", W_ADV, L"ShowStatusBar", 1, 0, 1, 1 },
    { K_CHECK, L"Show sync provider notifications", W_ADV, L"ShowSyncProviderNotifications", 1, 0, 1, 1 },
    { K_CHECK, L"Use check boxes to select items", W_ADV, L"AutoCheckSelect", 1, 0, 0, 1 },
    { K_CHECK, L"Use Sharing Wizard (Recommended)", W_ADV, L"SharingWizardOn", 1, 0, 1, 1 },
    { K_RADIOS, L"When typing into list view", W_ADV, L"TypeAhead", 0, 0, 1, 1 },
    { K_RADIO, L"Automatically type into the Search Box", W_ADV, L"TypeAhead", 0, 0, 1, 2 },
    { K_RADIO, L"Select the typed item in the view", W_ADV, L"TypeAhead", 1, 0, 1, 2 },
    { K_GROUP, L"Navigation pane", 0, NULL, 0, 0, 0, 0 },
    { K_CHECK, L"Always show availability status", W_ADV, L"NavPaneShowAllCloudStates", 1, 0, 0, 1 },
    { K_CHECK, L"Expand to open folder", W_ADV, L"NavPaneExpandToCurrentFolder", 1, 0, 0, 1 },
    { K_CHECK, L"Show all folders", W_ADV, L"NavPaneShowAllFolders", 1, 0, 0, 1 },
    { K_CHECK, L"Show libraries", W_LIBRARIES, L"System.IsPinnedToNameSpaceTree", 1, 0, 0, 1 },
};
#define FO_N ARRAYSIZE(FO_ITEMS)

static struct {
    DWORD value[FO_N];      /* each item's value as the dialog has it now */
    BOOL dirty;
    HTREEITEM tree[FO_N];
    HIMAGELIST states;
} fo;

static const WCHAR *fo_key(enum fo_where w)
{
    switch (w) {
    case W_EXPLORER: return EXPLORER;
    case W_CABFULL: return CABINET;
    case W_LIBRARIES: return LIBRARIES_NS;
    default: return ADVANCED;
    }
}

/* the tree's state images: 1 check off, 2 check on, 3 radio off, 4 radio on */
static HIMAGELIST fo_state_images(int size)
{
    HIMAGELIST il = ImageList_Create(size, size, ILC_COLOR32 | ILC_MASK, 5, 0);
    HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
    int i;
    for (i = 0; i < 5; i++) {
        HBITMAP bm = CreateCompatibleBitmap(screen, size, size), mask = CreateBitmap(size, size, 1, 1, NULL);
        HGDIOBJ old = SelectObject(dc, bm);
        RECT r = { 0, 0, size, size };
        FillRect(dc, &r, GetSysColorBrush(COLOR_WINDOW));
        InflateRect(&r, -1, -1);
        if (i == 1 || i == 2) DrawFrameControl(dc, &r, DFC_BUTTON, DFCS_BUTTONCHECK | (i == 2 ? DFCS_CHECKED : 0));
        if (i == 3 || i == 4) DrawFrameControl(dc, &r, DFC_BUTTON, DFCS_BUTTONRADIO | (i == 4 ? DFCS_CHECKED : 0));
        SelectObject(dc, old);
        ImageList_Add(il, bm, NULL);
        DeleteObject(bm); DeleteObject(mask);
    }
    DeleteDC(dc);
    ReleaseDC(NULL, screen);
    return il;
}

static DWORD fo_read(const struct fo_item *it)
{
    if (it->where == W_LIBRARIES) return reg_dword(HKEY_CURRENT_USER, LIBRARIES_NS, it->value, it->def);
    return reg_dword(HKEY_CURRENT_USER, fo_key(it->where), it->value, it->def);
}

static BOOL fo_item_on(size_t i)
{
    const struct fo_item *it = &FO_ITEMS[i];
    if (it->kind == K_RADIO) return fo.value[i] == it->on;
    if (it->kind == K_CHECK) return fo.value[i] == it->on;
    return FALSE;
}

static void fo_tree_state(HWND tree, size_t i)
{
    TVITEMW tv = { TVIF_STATE | TVIF_HANDLE };
    int img = 0;
    if (!fo.tree[i]) return;
    if (FO_ITEMS[i].kind == K_CHECK) img = fo_item_on(i) ? 2 : 1;
    if (FO_ITEMS[i].kind == K_RADIO) img = fo_item_on(i) ? 4 : 3;
    tv.hItem = fo.tree[i];
    tv.stateMask = TVIS_STATEIMAGEMASK;
    tv.state = INDEXTOSTATEIMAGEMASK(img);
    SendMessageW(tree, TVM_SETITEMW, 0, (LPARAM)&tv);
}

static void fo_tree_fill(HWND tree)
{
    HTREEITEM parent[3] = { TVI_ROOT, TVI_ROOT, TVI_ROOT };
    size_t i;
    SendMessageW(tree, TVM_DELETEITEM, 0, (LPARAM)TVI_ROOT);
    for (i = 0; i < FO_N; i++) {
        const struct fo_item *it = &FO_ITEMS[i];
        TVINSERTSTRUCTW ins = { 0 };
        int level = it->kind == K_GROUP ? 0 : it->level;
        ins.hParent = level ? parent[level - 1] : TVI_ROOT;
        ins.hInsertAfter = TVI_LAST;
        ins.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_STATE;
        ins.item.pszText = (WCHAR *)it->text;
        ins.item.lParam = (LPARAM)i;
        ins.item.stateMask = TVIS_EXPANDED;
        ins.item.state = TVIS_EXPANDED;
        fo.tree[i] = (HTREEITEM)SendMessageW(tree, TVM_INSERTITEMW, 0, (LPARAM)&ins);
        if (level < 2) parent[level] = fo.tree[i];
        fo_tree_state(tree, i);
    }
    for (i = 0; i < FO_N; i++) if (FO_ITEMS[i].kind != K_RADIO) SendMessageW(tree, TVM_EXPAND, TVE_EXPAND, (LPARAM)fo.tree[i]);
    SendMessageW(tree, TVM_ENSUREVISIBLE, 0, (LPARAM)fo.tree[0]);
}

/* a click or Space on an item: a check box turns over, a radio is chosen */
static void fo_toggle(HWND dlg, HWND tree, HTREEITEM h)
{
    TVITEMW tv = { TVIF_PARAM | TVIF_HANDLE };
    size_t i, j;
    tv.hItem = h;
    if (!h || !SendMessageW(tree, TVM_GETITEMW, 0, (LPARAM)&tv)) return;
    i = (size_t)tv.lParam;
    if (i >= FO_N) return;
    if (FO_ITEMS[i].kind == K_CHECK) fo.value[i] = fo_item_on(i) ? FO_ITEMS[i].off : FO_ITEMS[i].on;
    else if (FO_ITEMS[i].kind == K_RADIO) {
        for (j = 0; j < FO_N; j++)
            if (FO_ITEMS[j].kind == K_RADIO && !wcscmp(FO_ITEMS[j].value, FO_ITEMS[i].value)) fo.value[j] = FO_ITEMS[i].on;
    } else return;
    for (j = 0; j < FO_N; j++) fo_tree_state(tree, j);
    cl_changed(dlg);
}

static WNDPROC fo_tree_default;
static LRESULT CALLBACK fo_tree_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_KEYDOWN && wp == VK_SPACE) {
        fo_toggle(GetParent(hwnd), hwnd, (HTREEITEM)SendMessageW(hwnd, TVM_GETNEXTITEM, TVGN_CARET, 0));
        return 0;
    }
    if (msg == WM_CHAR && wp == L' ') return 0;
    if (msg == WM_LBUTTONDOWN) {
        TVHITTESTINFO ht = { { (short)LOWORD(lp), (short)HIWORD(lp) } };
        HTREEITEM h = (HTREEITEM)SendMessageW(hwnd, TVM_HITTEST, 0, (LPARAM)&ht);
        LRESULT r = CallWindowProcW(fo_tree_default, hwnd, msg, wp, lp);
        if (h && (ht.flags & (TVHT_ONITEMSTATEICON | TVHT_ONITEMLABEL | TVHT_ONITEMICON))) fo_toggle(GetParent(hwnd), hwnd, h);
        return r;
    }
    if (msg == WM_LBUTTONDBLCLK) return 0;     /* not expand/collapse */
    return CallWindowProcW(fo_tree_default, hwnd, msg, wp, lp);
}

/* CabinetState\Settings (CABINETSTATE): the browse-folders choice */
static void cab_read(CABINETSTATE *cs)
{
    DWORD size = sizeof(*cs);
    memset(cs, 0, sizeof(*cs));
    if (RegGetValueW(HKEY_CURRENT_USER, CABINET, L"Settings", RRF_RT_REG_BINARY, NULL, cs, &size) || size < sizeof(*cs) ||
        cs->cLength < sizeof(*cs)) {
        memset(cs, 0, sizeof(*cs));
        cs->cLength = sizeof(*cs);
        cs->nVersion = CABINETSTATE_VERSION;
        cs->fSaveLocalView = TRUE;
        cs->fSimpleDefault = TRUE;
        cs->fAdminsCreateCommonGroups = TRUE;
        cs->fMenuEnumFilter = SHCONTF_FOLDERS | SHCONTF_NONFOLDERS;
    }
}

static void cab_write(const CABINETSTATE *cs)
{
    RegSetKeyValueW(HKEY_CURRENT_USER, CABINET, L"Settings", REG_BINARY, cs, sizeof(*cs));
}

static void fo_all_changed(void)
{
    /* as Windows' Folder Options: every folder window and program reads the shell's state again */
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    cl_announce(L"ShellState");
}

/* Apply: each page writes its own; the folder windows hear of it once, after
 * the pages are done (a message posted to the sheet), or when it closes */
#define WM_FO_ANNOUNCE (WM_APP + 71)
static void fo_applied(HWND page)
{
    fo.dirty = TRUE;
    PostMessageW(page, WM_FO_ANNOUNCE, 0, 0);
}

static BOOL fo_announce_msg(UINT msg)
{
    if (msg != WM_FO_ANNOUNCE) return FALSE;
    if (fo.dirty) { fo.dirty = FALSE; fo_all_changed(); }
    return TRUE;
}

/* -- General ---------------------------------------------------------------------- */
static void fo_general_load(HWND dlg, BOOL defaults)
{
    CABINETSTATE cs;
    SHELLSTATEW ss = { 0 };
    DWORD launch = defaults ? 1 : reg_dword(HKEY_CURRENT_USER, ADVANCED, L"LaunchTo", 1);   /* This PC, as our File Explorer opens */
    DWORD ul = defaults ? 3 : reg_dword(HKEY_CURRENT_USER, EXPLORER, L"IconUnderline", 3);
    BOOL dbl = TRUE, own = FALSE;
    if (!defaults) {
        cab_read(&cs);
        own = cs.fNewWindowMode;
        SHGetSetSettings(&ss, SSF_DOUBLECLICKINWEBVIEW, FALSE);
        dbl = ss.fDoubleClickInWebView;
    }
    SendDlgItemMessageW(dlg, FO_LAUNCHTO, CB_SETCURSEL, launch == 1 ? 1 : 0, 0);
    CheckRadioButton(dlg, FO_SAMEWIN, FO_OWNWIN, own ? FO_OWNWIN : FO_SAMEWIN);
    CheckRadioButton(dlg, FO_SINGLE, FO_DOUBLE, dbl ? FO_DOUBLE : FO_SINGLE);
    CheckDlgButton(dlg, FO_SINGLE, dbl ? BST_UNCHECKED : BST_CHECKED);
    CheckDlgButton(dlg, FO_DOUBLE, dbl ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, FO_UL_ALWAYS, ul != 2 ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, FO_UL_POINT, ul == 2 ? BST_CHECKED : BST_UNCHECKED);
    EnableWindow(GetDlgItem(dlg, FO_UL_ALWAYS), !dbl);
    EnableWindow(GetDlgItem(dlg, FO_UL_POINT), !dbl);
    CheckDlgButton(dlg, FO_RECENT, (defaults || reg_dword(HKEY_CURRENT_USER, EXPLORER, L"ShowRecent", 1)) ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, FO_FREQUENT, (defaults || reg_dword(HKEY_CURRENT_USER, EXPLORER, L"ShowFrequent", 1)) ? BST_CHECKED : BST_UNCHECKED);
}

static void fo_general_save(HWND dlg)
{
    CABINETSTATE cs;
    SHELLSTATEW ss = { 0 };
    reg_set_dword(HKEY_CURRENT_USER, ADVANCED, L"LaunchTo",
                  SendDlgItemMessageW(dlg, FO_LAUNCHTO, CB_GETCURSEL, 0, 0) == 1 ? 1 : 2);
    cab_read(&cs);
#ifndef SG_MUTANT_FOLDEROPTS_NEWWINDOW_NOOP
    cs.fNewWindowMode = cl_checked(dlg, FO_OWNWIN);
#endif
    cab_write(&cs);
    ss.fDoubleClickInWebView = !cl_checked(dlg, FO_SINGLE);
#ifndef SG_MUTANT_FOLDEROPTS_SINGLECLICK_NOOP
    SHGetSetSettings(&ss, SSF_DOUBLECLICKINWEBVIEW, TRUE);
#endif
    reg_set_dword(HKEY_CURRENT_USER, EXPLORER, L"IconUnderline", cl_checked(dlg, FO_UL_POINT) ? 2 : 3);
    reg_set_dword(HKEY_CURRENT_USER, EXPLORER, L"ShowRecent", cl_checked(dlg, FO_RECENT));
    reg_set_dword(HKEY_CURRENT_USER, EXPLORER, L"ShowFrequent", cl_checked(dlg, FO_FREQUENT));
}

/* Clear File Explorer history: Quick access's frequent folders and recent
 * files, the address bar's typed paths and Run's list -- as Windows' button */
static void fo_clear_history(void)
{
    WCHAR *recent = NULL, pattern[MAX_PATH], path[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    RegDeleteTreeW(HKEY_CURRENT_USER, SG_EXPLORER L"\\QuickAccess\\Frequent");
    RegDeleteTreeW(HKEY_CURRENT_USER, EXPLORER L"\\RecentDocs");
    RegDeleteTreeW(HKEY_CURRENT_USER, EXPLORER L"\\TypedPaths");
    RegDeleteTreeW(HKEY_CURRENT_USER, EXPLORER L"\\RunMRU");
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_Recent, 0, NULL, &recent))) {
        _snwprintf(pattern, MAX_PATH, L"%ls\\*.lnk", recent);
        pattern[MAX_PATH - 1] = 0;
        if ((h = FindFirstFileW(pattern, &fd)) != INVALID_HANDLE_VALUE) {
            do {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                _snwprintf(path, MAX_PATH, L"%ls\\%ls", recent, fd.cFileName);
                path[MAX_PATH - 1] = 0;
                DeleteFileW(path);
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        CoTaskMemFree(recent);
    }
    SHAddToRecentDocs(SHARD_PIDL, NULL);       /* and the shell's own list */
}

static INT_PTR CALLBACK fo_general_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    if (fo_announce_msg(msg)) return TRUE;
    switch (msg) {
    case WM_INITDIALOG: {
        HWND c;
        cl_ctl(dlg, L"STATIC", L"Open File Explorer to:", SS_LEFT, 7, 9, 80, 9, -1);
        c = cl_ctl(dlg, L"COMBOBOX", NULL, WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 90, 7, 155, 60, FO_LAUNCHTO);
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"Quick access");
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"This PC");
        cl_ctl(dlg, L"BUTTON", L"Browse folders", BS_GROUPBOX, 7, 24, 238, 42, -1);
        cl_radio(dlg, L"Open each folder in the &same window", 46, 37, 190, FO_SAMEWIN, TRUE, FALSE);
        cl_radio(dlg, L"Open each folder in its o&wn window", 46, 50, 190, FO_OWNWIN, FALSE, FALSE);
        cl_ctl(dlg, L"BUTTON", L"Click items as follows", BS_GROUPBOX, 7, 70, 238, 66, -1);
        cl_radio(dlg, L"Single-click to open an item (point to select)", 46, 82, 195, FO_SINGLE, TRUE, FALSE);
        cl_radio(dlg, L"Underline icon titles consistent with my &browser", 58, 94, 185, FO_UL_ALWAYS, TRUE, FALSE);
        cl_radio(dlg, L"Underline icon titles only when I &point at them", 58, 106, 185, FO_UL_POINT, FALSE, FALSE);
        cl_radio(dlg, L"&Double-click to open an item (single-click to select)", 46, 120, 195, FO_DOUBLE, TRUE, FALSE);
        cl_ctl(dlg, L"BUTTON", L"Privacy", BS_GROUPBOX, 7, 140, 238, 56, -1);
        cl_check(dlg, L"Show recently used files in Quick access", 46, 152, 195, FO_RECENT, TRUE);
        cl_check(dlg, L"Show frequently used folders in Quick access", 46, 164, 195, FO_FREQUENT, TRUE);
        cl_ctl(dlg, L"STATIC", L"Clear File Explorer history", SS_LEFT, 46, 180, 130, 9, -1);
        cl_ctl(dlg, L"BUTTON", L"&Clear", WS_TABSTOP, 186, 177, 50, 14, FO_CLEAR);
        cl_ctl(dlg, L"BUTTON", L"&Restore Defaults", WS_TABSTOP, 170, 200, 75, 14, FO_GEN_DEFAULTS);
        fo_general_load(dlg, FALSE);
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case FO_SINGLE: case FO_DOUBLE:
            /* the two click choices are one group; the underline pair belongs to single-click */
            CheckDlgButton(dlg, FO_SINGLE, LOWORD(wp) == FO_SINGLE ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dlg, FO_DOUBLE, LOWORD(wp) == FO_DOUBLE ? BST_CHECKED : BST_UNCHECKED);
            EnableWindow(GetDlgItem(dlg, FO_UL_ALWAYS), LOWORD(wp) == FO_SINGLE);
            EnableWindow(GetDlgItem(dlg, FO_UL_POINT), LOWORD(wp) == FO_SINGLE);
            cl_changed(dlg);
            return TRUE;
        case FO_CLEAR:
            fo_clear_history();
            EnableWindow(GetDlgItem(dlg, FO_CLEAR), FALSE);
            return TRUE;
        case FO_GEN_DEFAULTS:
            fo_general_load(dlg, TRUE);
            cl_changed(dlg);
            return TRUE;
        case FO_LAUNCHTO:
            if (HIWORD(wp) == CBN_SELCHANGE) cl_changed(dlg);
            return TRUE;
        default:
            if (HIWORD(wp) == BN_CLICKED) cl_changed(dlg);
        }
        break;
    case WM_NOTIFY:
        if (((NMHDR *)lp)->code == PSN_APPLY) {
            fo_general_save(dlg);
            fo_applied(dlg);
            SetWindowLongPtrW(dlg, DWLP_MSGRESULT, PSNRET_NOERROR);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

/* -- View --------------------------------------------------------------------------- */
static void fo_view_load(BOOL defaults)
{
    size_t i;
    for (i = 0; i < FO_N; i++)
        fo.value[i] = FO_ITEMS[i].kind == K_GROUP ? 0 : defaults ? FO_ITEMS[i].def : fo_read(&FO_ITEMS[i]);
    /* the full path in the title bar is CabinetState's FullPath (and CABINETSTATE's fFullPathTitle) */
}

static void fo_view_save(void)
{
    size_t i;
    for (i = 0; i < FO_N; i++) {
        const struct fo_item *it = &FO_ITEMS[i];
        if (it->kind != K_CHECK && it->kind != K_RADIO) continue;
#ifdef SG_MUTANT_FOLDEROPTS_HIDDEN_NOOP
        if (!wcscmp(it->value, L"Hidden") || !wcscmp(it->value, L"HideFileExt")) continue;
#endif
        reg_set_dword(HKEY_CURRENT_USER, fo_key(it->where), it->value, fo.value[i]);
        if (it->where == W_CABFULL) {
            CABINETSTATE cs;
            cab_read(&cs);
            cs.fFullPathTitle = fo.value[i] != 0;
            cab_write(&cs);
        }
    }
    /* the SHELLSTATE that SHGetSetSettings keeps follows (Windows writes both) */
    {
        SHELLSTATEW ss = { 0 };
        for (i = 0; i < FO_N; i++) {
            const WCHAR *v = FO_ITEMS[i].value;
            /* a radio group's choice is in its radios (every radio of the group holds it) */
            if (!v || FO_ITEMS[i].kind == K_RADIOS || FO_ITEMS[i].kind == K_GROUP) continue;
            if (!wcscmp(v, L"Hidden")) ss.fShowAllObjects = fo.value[i] == 1;
            else if (!wcscmp(v, L"HideFileExt")) ss.fShowExtensions = fo.value[i] == 0;
            else if (!wcscmp(v, L"ShowSuperHidden")) ss.fShowSuperHidden = fo.value[i] != 0;
            else if (!wcscmp(v, L"SeparateProcess")) ss.fSepProcess = fo.value[i] != 0;
            else if (!wcscmp(v, L"AutoCheckSelect")) ss.fAutoCheckSelect = fo.value[i] != 0;
            else if (!wcscmp(v, L"IconsOnly")) ss.fIconsOnly = fo.value[i] != 0;
            else if (!wcscmp(v, L"ShowTypeOverlay")) ss.fShowTypeOverlay = fo.value[i] != 0;
            else if (!wcscmp(v, L"ShowStatusBar")) ss.fShowStatusBar = fo.value[i] != 0;
            else if (!wcscmp(v, L"ShowInfoTip")) ss.fShowInfoTip = fo.value[i] != 0;
            else if (!wcscmp(v, L"ShowEncryptCompressedColor")) ss.fShowCompColor = fo.value[i] != 0;
        }
#ifndef SG_MUTANT_FOLDEROPTS_HIDDEN_NOOP
        SHGetSetSettings(&ss, SSF_SHOWALLOBJECTS | SSF_SHOWEXTENSIONS | SSF_SHOWSUPERHIDDEN | SSF_SEPPROCESS |
                         SSF_AUTOCHECKSELECT | SSF_ICONSONLY | SSF_SHOWTYPEOVERLAY | SSF_SHOWSTATUSBAR | SSF_SHOWINFOTIP |
                         SSF_SHOWCOMPCOLOR, TRUE);
#endif
    }
}

static INT_PTR CALLBACK fo_view_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    if (fo_announce_msg(msg)) return TRUE;
    switch (msg) {
    case WM_INITDIALOG: {
        HWND tree;
        cl_ctl(dlg, L"BUTTON", L"Folder views", BS_GROUPBOX, 7, 5, 238, 58, -1);
        cl_ctl(dlg, L"STATIC", L"You can apply this view (such as Details or Icons) to all folders of this type.",
               SS_LEFT, 46, 17, 192, 20, -1);
        cl_ctl(dlg, L"BUTTON", L"Apply to Fo&lders", WS_TABSTOP | WS_DISABLED, 46, 41, 74, 14, FO_APPLYFOLDERS);
        cl_ctl(dlg, L"BUTTON", L"&Reset Folders", WS_TABSTOP, 126, 41, 74, 14, FO_RESETFOLDERS);
        cl_ctl(dlg, L"STATIC", L"Advanced settings:", SS_LEFT, 7, 68, 120, 9, -1);
        tree = cl_ctl(dlg, WC_TREEVIEWW, NULL, WS_TABSTOP | WS_VSCROLL | TVS_HASLINES | TVS_SHOWSELALWAYS |
                      TVS_DISABLEDRAGDROP | TVS_NONEVENHEIGHT, 7, 79, 238, 115, FO_TREE);
        fo.states = fo_state_images(GetSystemMetrics(SM_CXSMICON) > 16 ? GetSystemMetrics(SM_CXSMICON) - 2 : 14);
        SendMessageW(tree, TVM_SETIMAGELIST, TVSIL_STATE, (LPARAM)fo.states);
        fo_tree_default = (WNDPROC)SetWindowLongPtrW(tree, GWLP_WNDPROC, (LONG_PTR)fo_tree_proc);
        cl_ctl(dlg, L"BUTTON", L"Restore &Defaults", WS_TABSTOP, 170, 200, 75, 14, FO_VIEW_DEFAULTS);
        fo_view_load(FALSE);
        fo_tree_fill(tree);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == FO_VIEW_DEFAULTS) {
            fo_view_load(TRUE);
            fo_tree_fill(GetDlgItem(dlg, FO_TREE));
            cl_changed(dlg);
            return TRUE;
        }
        if (LOWORD(wp) == FO_RESETFOLDERS) {
            /* every folder back to its type's view: our File Explorer's views and Windows' Bags */
            if (MessageBoxW(dlg, L"Do you want all folders of this type to match this folder's view settings?\n\n"
                            L"All folders will be reset to their default view settings.", L"Folder Views",
                            MB_YESNO | MB_ICONQUESTION) == IDYES) {
                RegDeleteTreeW(HKEY_CURRENT_USER, SG_EXPLORER L"\\FolderViews");
                RegDeleteTreeW(HKEY_CURRENT_USER, SG_EXPLORER L"\\FolderSorts");
                RegDeleteTreeW(HKEY_CURRENT_USER, SG_EXPLORER L"\\FolderGroups");
                RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\Shell\\Bags");
                RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\Shell\\BagMRU");
                fo.dirty = TRUE;
            }
            return TRUE;
        }
        break;
    case WM_NOTIFY: {
        NMHDR *nm = (NMHDR *)lp;
        if (nm->code == PSN_APPLY) {
            fo_view_save();
            fo_applied(dlg);
            SetWindowLongPtrW(dlg, DWLP_MSGRESULT, PSNRET_NOERROR);
            return TRUE;
        }
        break;
    }
    case WM_DESTROY:
        if (fo.states) ImageList_Destroy(fo.states);
        fo.states = NULL;
        break;
    }
    return FALSE;
}

/* -- Search ------------------------------------------------------------------------- */
static void fo_search_load(HWND dlg, BOOL defaults)
{
    CheckDlgButton(dlg, FO_NOINDEX, !defaults && reg_dword(HKEY_CURRENT_USER, SEARCHPREF, L"WholeFileSystem", 0));
    CheckDlgButton(dlg, FO_SYSDIRS, defaults || reg_dword(HKEY_CURRENT_USER, SEARCHPREF, L"SystemFolders", 1));
    CheckDlgButton(dlg, FO_ARCHIVES, !defaults && reg_dword(HKEY_CURRENT_USER, SEARCHPREF, L"ArchivedFiles", 0));
    CheckDlgButton(dlg, FO_CONTENTS, !defaults && !reg_dword(HKEY_CURRENT_USER, SEARCHPRIM, L"SearchOnly", 1));
}

static INT_PTR CALLBACK fo_search_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    if (fo_announce_msg(msg)) return TRUE;
    switch (msg) {
    case WM_INITDIALOG:
        cl_ctl(dlg, L"BUTTON", L"How to search", BS_GROUPBOX, 7, 5, 238, 36, -1);
        cl_ctl(dlg, L"BUTTON", L"Don't use the inde&x when searching in file folders for system files (searches might take longer)",
               WS_TABSTOP | BS_AUTOCHECKBOX | BS_MULTILINE, 14, 15, 225, 20, FO_NOINDEX);
        cl_ctl(dlg, L"BUTTON", L"When searching non-indexed locations", BS_GROUPBOX, 7, 46, 238, 64, -1);
        cl_check(dlg, L"Include s&ystem directories", 14, 58, 225, FO_SYSDIRS, TRUE);
        cl_check(dlg, L"Include &compressed files (ZIP, CAB...)", 14, 72, 225, FO_ARCHIVES, FALSE);
        cl_ctl(dlg, L"BUTTON", L"&Always search file names and contents (this might take several minutes)",
               WS_TABSTOP | BS_AUTOCHECKBOX | BS_MULTILINE, 14, 84, 225, 20, FO_CONTENTS);
        cl_ctl(dlg, L"BUTTON", L"Restore &Defaults", WS_TABSTOP, 170, 200, 75, 14, FO_SEARCH_DEFAULTS);
        fo_search_load(dlg, FALSE);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == FO_SEARCH_DEFAULTS) fo_search_load(dlg, TRUE);
        if (HIWORD(wp) == BN_CLICKED) cl_changed(dlg);
        return TRUE;
    case WM_NOTIFY:
        if (((NMHDR *)lp)->code == PSN_APPLY) {
            reg_set_dword(HKEY_CURRENT_USER, SEARCHPREF, L"WholeFileSystem", cl_checked(dlg, FO_NOINDEX));
            reg_set_dword(HKEY_CURRENT_USER, SEARCHPREF, L"SystemFolders", cl_checked(dlg, FO_SYSDIRS));
            reg_set_dword(HKEY_CURRENT_USER, SEARCHPREF, L"ArchivedFiles", cl_checked(dlg, FO_ARCHIVES));
            reg_set_dword(HKEY_CURRENT_USER, SEARCHPRIM, L"SearchOnly", !cl_checked(dlg, FO_CONTENTS));
            fo_applied(dlg);
            SetWindowLongPtrW(dlg, DWLP_MSGRESULT, PSNRET_NOERROR);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

/* Options_RunDLL's numbers: 0 General, 7 View, 2 Search (Windows 10's) */
int folderopts_main(int which)
{
    PROPSHEETPAGEW p[3];
    int start = which == 7 ? 1 : which == 2 ? 2 : 0;
    CoInitialize(NULL);
    cl_page(&p[0], L"General", fo_general_proc);
    cl_page(&p[1], L"View", fo_view_proc);
    cl_page(&p[2], L"Search", fo_search_proc);
    fo.dirty = FALSE;
    cl_sheet(L"File Explorer Options", p, 3, start);
    if (fo.dirty) fo_all_changed();
    return 0;
}
