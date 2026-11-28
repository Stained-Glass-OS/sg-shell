/* sg-clipboard -- clipboard history (Windows 10/11's Win+V).
 *
 * With clipboard history on (Settings > System > Clipboard; off until the
 * person turns it on, as on Windows: HKCU\Software\Microsoft\Clipboard,
 * EnableClipboardHistory), this program runs in the background from sign-in
 * and keeps the last 25 things copied -- text, HTML (with its text) and
 * pictures, up to 4 MB each -- as Windows' does. Win+V opens the panel at the
 * text cursor of the program in front: the items newest first, a click (or
 * Up/Down and Enter) pastes one into that program; each item's "..." has
 * Delete, Pin/Unpin and Clear all; Esc closes it. With history off, Win+V
 * opens the panel with "Turn on".
 *
 * What is copied is private. The history is this person's, in this process
 * only: it never leaves the computer (there is no sync), other users never
 * see it, and it is gone when they sign out -- except pinned items, which
 * are kept in %LOCALAPPDATA%\Stained Glass\Clipboard\pinned.dat, a file only
 * its owner may open. Content a program marks as not for history is never
 * kept (the clipboard formats ExcludeClipboardContentFromMonitorProcessing,
 * and CanIncludeInClipboardHistory = 0, which password managers set), nor
 * anything copied while history is off. The policy AllowClipboardHistory = 0
 * (HKLM\Software\Policies\Microsoft\Windows\System) turns it off for all.
 *
 *   sg-clipboard /background   at sign-in (the machine's Run key) and when
 *                              Settings turns history on: keeps the history;
 *                              exits at once while history is off
 *   sg-clipboard [/toggle]     explorer's Win+V: opens the panel (in the
 *                              running one), or closes it if it is open
 *   sg-clipboard /clear        Settings' "Clear": everything but the pinned
 *                              items, and the clipboard itself
 *   sg-clipboard /do pin|unpin|delete|paste N   an item, by its place (0: the
 *                              newest); gates and scripts
 *
 * SG_CLIPBOARD_DUMP=<file> (gates only) writes the history's state after
 * every change. SG_XDOTOOL: the gate's stand-in for xdotool (a Linux
 * program's window gets the paste through it).
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <shlobj.h>
#include <sddl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sg-dpi.h"

#define MAX_ITEMS 25                /* unpinned ones, as Windows keeps */
#define MAX_PINNED 25
#define MAX_ITEM_BYTES (4u << 20)   /* an item bigger than 4 MB is not kept, as on Windows */
#define PANEL_W 360
#define PANEL_H 440
#define PAD 12
#define HEAD_H 44
#define GAP 8
#define TEXT_LINES 4
#define IMG_H 110
#define MORE_W 28

#define WM_CLIP_TOGGLE (WM_APP + 1)
#define WM_CLIP_CLEAR  (WM_APP + 2)
#define WM_CLIP_DO     (WM_APP + 3)  /* wParam: action, lParam: item index */
#define WM_KEYCMD      (WM_APP + 4)
enum { DO_PIN = 1, DO_UNPIN, DO_DELETE, DO_PASTE, DO_CLEARALL };
enum { MENU_DELETE = 1, MENU_PIN, MENU_CLEARALL };

static const WCHAR CLIP_KEY[] = L"Software\\Microsoft\\Clipboard";
static const WCHAR POLICY_KEY[] = L"Software\\Policies\\Microsoft\\Windows\\System";

struct item
{
    BOOL pinned;
    WCHAR *text;            /* CF_UNICODETEXT, or NULL */
    BYTE *html; DWORD html_len;   /* "HTML Format" */
    BYTE *dib; DWORD dib_len;     /* CF_DIB */
};

static struct item g_items[MAX_ITEMS + MAX_PINNED];
static int g_count;
static HWND g_monitor, g_panel, g_target;
static BOOL g_monitoring;           /* history is on and kept here */
static BOOL g_linux;
static DWORD g_own_seq;             /* the clipboard sequence of our own paste */
static int g_selected = 0, g_hover = -1, g_hover_more = -1, g_scroll;
static float g_scale = 1.0f;
static HFONT g_font, g_font_bold, g_font_head;
static HHOOK g_key_hook, g_mouse_hook;
static HWINEVENTHOOK g_fg_hook;
static UINT g_cf_html, g_cf_exclude, g_cf_caninclude;
static BOOL g_in_menu;

/* ---- the settings ---------------------------------------------------------- */

static DWORD reg_dword(HKEY root, const WCHAR *key, const WCHAR *name, DWORD def)
{
    DWORD v = def, size = sizeof(v);
    if (RegGetValueW(root, key, name, RRF_RT_REG_DWORD, NULL, &v, &size)) return def;
    return v;
}

static BOOL policy_off(void)
{
    return reg_dword(HKEY_LOCAL_MACHINE, POLICY_KEY, L"AllowClipboardHistory", 1) == 0;
}

static BOOL history_on(void)
{
    if (policy_off()) return FALSE;
#ifdef SG_MUTANT_CLIP_ALWAYS_ON
    return TRUE;
#endif
    return reg_dword(HKEY_CURRENT_USER, CLIP_KEY, L"EnableClipboardHistory", 0) != 0;
}

static void set_history(BOOL on)
{
    HKEY k;
    DWORD v = on;
    if (!RegCreateKeyExW(HKEY_CURRENT_USER, CLIP_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL))
    {
        RegSetValueExW(k, L"EnableClipboardHistory", 0, REG_DWORD, (BYTE *)&v, sizeof(v));
        RegCloseKey(k);
    }
}

/* ---- the items ------------------------------------------------------------------ */

static void item_free(struct item *it)
{
    free(it->text); free(it->html); free(it->dib);
    memset(it, 0, sizeof(*it));
}

static void remove_at(int i)
{
    if (i < 0 || i >= g_count) return;
    item_free(&g_items[i]);
    memmove(&g_items[i], &g_items[i + 1], (g_count - i - 1) * sizeof(g_items[0]));
    g_count--;
    memset(&g_items[g_count], 0, sizeof(g_items[0]));
    if (g_selected >= g_count) g_selected = g_count - 1;
    if (g_selected < 0) g_selected = 0;
}

static BOOL item_same(const struct item *a, const struct item *b)
{
    if (!a->text != !b->text || (a->text && wcscmp(a->text, b->text))) return FALSE;
    if (a->dib_len != b->dib_len || (a->dib_len && memcmp(a->dib, b->dib, a->dib_len))) return FALSE;
    return TRUE;
}

static void to_top(int i)
{
    struct item it;
    if (i <= 0 || i >= g_count) return;
    it = g_items[i];
    memmove(&g_items[1], &g_items[0], i * sizeof(g_items[0]));
    g_items[0] = it;
}

static int unpinned_count(void)
{
    int i, n = 0;
    for (i = 0; i < g_count; i++) if (!g_items[i].pinned) n++;
    return n;
}

/* ---- the pinned items' file: only its owner may open it ---------------------- */

static BOOL pinned_path(WCHAR *path, BOOL make_dirs, SECURITY_ATTRIBUTES *sa)
{
    WCHAR base[MAX_PATH];
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, base))) return FALSE;
    swprintf(path, MAX_PATH, L"%ls\\Stained Glass", base);
    if (make_dirs) CreateDirectoryW(path, NULL);
    swprintf(path, MAX_PATH, L"%ls\\Stained Glass\\Clipboard", base);
    if (make_dirs) CreateDirectoryW(path, sa);
    swprintf(path, MAX_PATH, L"%ls\\Stained Glass\\Clipboard\\pinned.dat", base);
    return TRUE;
}

/* the security a new pinned file (or, with dir, its folder) gets: its owner alone (OWNER RIGHTS), protected
 * from inheriting anything wider -- as Windows keeps a person's clipboard their own. On the disk: 0600, 0700.
 * (An ACE for the person's own SID would give their group the same, as Wine maps a SID of the token.) */
static BOOL owner_only(SECURITY_ATTRIBUTES *sa, BOOL dir)
{
    memset(sa, 0, sizeof(*sa));
    sa->nLength = sizeof(*sa);
#ifdef SG_MUTANT_CLIP_WORLD_READABLE
    return FALSE;
#endif
    return ConvertStringSecurityDescriptorToSecurityDescriptorW(dir ? L"D:P(A;OICI;FA;;;OW)" : L"D:P(A;;FRFWSD;;;OW)",
                                                                SDDL_REVISION_1, &sa->lpSecurityDescriptor, NULL);
}

static void put_blob(HANDLE f, const void *p, DWORD n)
{
    DWORD w;
    WriteFile(f, &n, sizeof(n), &w, NULL);
    if (n) WriteFile(f, p, n, &w, NULL);
}

static void pinned_save(void)
{
    SECURITY_ATTRIBUTES sa, dsa;
    WCHAR path[MAX_PATH], tmp[MAX_PATH + 8];
    BOOL secured = owner_only(&sa, FALSE), dsecured = owner_only(&dsa, TRUE);
    HANDLE f;
    DWORD n = 0, w;
    int i;

    if (!pinned_path(path, TRUE, dsecured ? &dsa : NULL)) goto done;
    for (i = 0; i < g_count; i++) if (g_items[i].pinned) n++;
    if (!n) { DeleteFileW(path); goto done; }
    swprintf(tmp, ARRAYSIZE(tmp), L"%ls.new", path);
    f = CreateFileW(tmp, GENERIC_WRITE, 0, secured ? &sa : NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) goto done;
    WriteFile(f, "SGCLIP1\n", 8, &w, NULL);
    WriteFile(f, &n, sizeof(n), &w, NULL);
    for (i = 0; i < g_count; i++)
    {
        const struct item *it = &g_items[i];
        if (!it->pinned) continue;
        put_blob(f, it->text, it->text ? (DWORD)((wcslen(it->text) + 1) * sizeof(WCHAR)) : 0);
        put_blob(f, it->html, it->html_len);
        put_blob(f, it->dib, it->dib_len);
    }
    CloseHandle(f);
    if (!MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING)) DeleteFileW(tmp);
done:
    if (secured) LocalFree(sa.lpSecurityDescriptor);
    if (dsecured) LocalFree(dsa.lpSecurityDescriptor);
}

static BYTE *get_blob(HANDLE f, DWORD *n)
{
    DWORD r;
    BYTE *p;
    *n = 0;
    if (!ReadFile(f, n, sizeof(*n), &r, NULL) || r != sizeof(*n) || *n > MAX_ITEM_BYTES) { *n = 0; return NULL; }
    if (!*n) return NULL;
    if (!(p = malloc(*n))) { *n = 0; return NULL; }
    if (!ReadFile(f, p, *n, &r, NULL) || r != *n) { free(p); *n = 0; return NULL; }
    return p;
}

static void pinned_load(void)
{
    WCHAR path[MAX_PATH];
    char magic[8];
    DWORD n = 0, r, i;
    HANDLE f;

    if (!pinned_path(path, FALSE, NULL)) return;
    f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    if (ReadFile(f, magic, 8, &r, NULL) && r == 8 && !memcmp(magic, "SGCLIP1\n", 8) &&
        ReadFile(f, &n, sizeof(n), &r, NULL) && r == sizeof(n))
    {
        for (i = 0; i < n && g_count < MAX_PINNED; i++)
        {
            struct item it = { TRUE };
            DWORD tl;
            it.text = (WCHAR *)get_blob(f, &tl);
            if (it.text && (tl < sizeof(WCHAR) || it.text[tl / sizeof(WCHAR) - 1])) { free(it.text); it.text = NULL; }
            it.html = get_blob(f, &it.html_len);
            it.dib = get_blob(f, &it.dib_len);
            if (it.text || it.dib) g_items[g_count++] = it;
            else item_free(&it);
        }
    }
    CloseHandle(f);
}

/* ---- the gate's view ---------------------------------------------------------------- */

static void dump(void)
{
    WCHAR path[MAX_PATH];
    FILE *f;
    RECT r = { 0 };
    int i;

    if (!GetEnvironmentVariableW(L"SG_CLIPBOARD_DUMP", path, MAX_PATH) || !(f = _wfopen(path, L"ab"))) return;
    if (g_panel && IsWindowVisible(g_panel)) GetWindowRect(g_panel, &r);
    fprintf(f, "STATE on=%d monitoring=%d panel=%d at %ld,%ld items=%d selected=%d policy=%d\n",
            history_on(), g_monitoring, g_panel && IsWindowVisible(g_panel), r.left, r.top, g_count, g_selected, policy_off());
    for (i = 0; i < g_count; i++)
    {
        char u[200] = "";
        if (g_items[i].text) WideCharToMultiByte(CP_UTF8, 0, g_items[i].text, -1, u, sizeof(u) - 1, NULL, NULL);
        u[sizeof(u) - 1] = 0;
        fprintf(f, "ITEM %d pinned=%d text=%d html=%d image=%d [%s]\n", i, g_items[i].pinned, g_items[i].text != NULL,
                g_items[i].html_len > 0, g_items[i].dib_len > 0, u);
    }
    fprintf(f, "END\n");
    fclose(f);
}

/* ---- keeping what is copied --------------------------------------------------------- */

static BYTE *copy_format(UINT fmt, DWORD *len)
{
    HANDLE h = GetClipboardData(fmt);
    SIZE_T n;
    BYTE *p, *src;
    *len = 0;
    if (!h || !(n = GlobalSize(h)) || n > MAX_ITEM_BYTES) return NULL;
    if (!(src = GlobalLock(h))) return NULL;
    if ((p = malloc(n))) { memcpy(p, src, n); *len = (DWORD)n; }
    GlobalUnlock(h);
    return p;
}

/* a program's "not for the history" marks, as Windows honours them */
static BOOL excluded(void)
{
#ifdef SG_MUTANT_CLIP_NO_EXCLUDE
    return FALSE;
#endif
    if (IsClipboardFormatAvailable(g_cf_exclude)) return TRUE;
    if (IsClipboardFormatAvailable(g_cf_caninclude))
    {
        HANDLE h = GetClipboardData(g_cf_caninclude);
        DWORD *v;
        BOOL no = FALSE;
        if (h && GlobalSize(h) >= sizeof(DWORD) && (v = GlobalLock(h))) { no = (*v == 0); GlobalUnlock(h); }
        if (no) return TRUE;
    }
    return FALSE;
}

static void clipboard_changed(void)
{
    struct item it = { 0 };
    DWORD seq = GetClipboardSequenceNumber(), tl;
    int i, tries;
    BOOL open = FALSE;

    if (!g_monitoring || !history_on()) return;
    for (tries = 0; tries < 10 && !(open = OpenClipboard(g_monitor)); tries++) Sleep(30);
    if (!open) return;
    if (!excluded())
    {
        if (IsClipboardFormatAvailable(CF_UNICODETEXT))
        {
            it.text = (WCHAR *)copy_format(CF_UNICODETEXT, &tl);
            if (it.text)
            {
                /* the text as far as its end (a handle can be bigger than what is in it) */
                WCHAR *t = realloc(it.text, tl + sizeof(WCHAR));
                if (t) { it.text = t; it.text[tl / sizeof(WCHAR)] = 0; }
            }
        }
        if (g_cf_html && IsClipboardFormatAvailable(g_cf_html)) it.html = copy_format(g_cf_html, &it.html_len);
        if (IsClipboardFormatAvailable(CF_DIB)) it.dib = copy_format(CF_DIB, &it.dib_len);
    }
    CloseClipboard();
    if (it.text && !it.text[0] && !it.dib) { item_free(&it); return; }
    if (!it.text && !it.dib) { item_free(&it); return; }
    if ((DWORD64)(it.text ? wcslen(it.text) * 2 : 0) + it.html_len + it.dib_len > MAX_ITEM_BYTES) { item_free(&it); return; }

    /* the same thing again (our own paste, copying it twice): it comes to the top, not twice */
    for (i = 0; i < g_count; i++)
        if (item_same(&g_items[i], &it))
        {
            item_free(&it);
            to_top(i);
            goto done;
        }
    if (seq == g_own_seq) { item_free(&it); goto done; }
    /* room: the oldest unpinned one goes */
    if (unpinned_count() >= MAX_ITEMS)
        for (i = g_count - 1; i >= 0; i--) if (!g_items[i].pinned) { remove_at(i); break; }
    if (g_count >= (int)ARRAYSIZE(g_items)) { item_free(&it); goto done; }
    memmove(&g_items[1], &g_items[0], g_count * sizeof(g_items[0]));
    g_items[0] = it;
    g_count++;
done:
    g_selected = 0;
    if (g_panel && IsWindowVisible(g_panel)) InvalidateRect(g_panel, NULL, FALSE);
    dump();
}

static void clear_history(BOOL and_clipboard)
{
    int i;
    for (i = g_count - 1; i >= 0; i--) if (!g_items[i].pinned) remove_at(i);
    if (and_clipboard && OpenClipboard(g_monitor)) { EmptyClipboard(); CloseClipboard(); }
    g_selected = 0; g_scroll = 0;
    if (g_panel) InvalidateRect(g_panel, NULL, FALSE);
    dump();
}

static void start_monitoring(void)
{
    if (g_monitoring) return;
    g_monitoring = TRUE;
    AddClipboardFormatListener(g_monitor);
}

static void stop_monitoring(void)
{
    if (!g_monitoring) return;
    g_monitoring = FALSE;
    RemoveClipboardFormatListener(g_monitor);
    /* turned off: what it kept goes, the pinned items stay (as Windows keeps them) */
    clear_history(FALSE);
}

/* ---- pasting ----------------------------------------------------------------------------- */

static HGLOBAL global_of(const void *p, DWORD n)
{
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n);
    void *d;
    if (h && (d = GlobalLock(h))) { memcpy(d, p, n); GlobalUnlock(h); }
    return h;
}

static void press_paste(void)
{
    INPUT in[4];
    memset(in, 0, sizeof(in));
    in[0].type = in[1].type = in[2].type = in[3].type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_CONTROL;
    in[1].ki.wVk = 'V';
    in[2].ki.wVk = 'V'; in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].ki.wVk = VK_CONTROL; in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof(INPUT));
}

static void press_paste_linux(void)
{
    static char *(CDECL *unix_name)(const WCHAR *);
    LONG (WINAPI *spawnvp)(char * const argv[], int wait) =
        (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    WCHAR tool[MAX_PATH] = L"";
    char *argv[5] = { NULL };
    if (!unix_name) unix_name = (void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "wine_get_unix_file_name");
    if (GetEnvironmentVariableW(L"SG_XDOTOOL", tool, MAX_PATH) && unix_name) argv[0] = unix_name(tool);
    if (!argv[0]) argv[0] = (char *)"/usr/bin/xdotool";
    argv[1] = (char *)"key"; argv[2] = (char *)"--clearmodifiers"; argv[3] = (char *)"ctrl+v";
    if (spawnvp) spawnvp(argv, TRUE);
}

static void hide_panel(void);

static void paste(int i)
{
    const struct item *it;
    BOOL ok = FALSE;
    if (i < 0 || i >= g_count) return;
    it = &g_items[i];
    if (OpenClipboard(g_monitor))
    {
        EmptyClipboard();
        if (it->text) SetClipboardData(CF_UNICODETEXT, global_of(it->text, (DWORD)((wcslen(it->text) + 1) * sizeof(WCHAR))));
        if (it->html_len && g_cf_html) SetClipboardData(g_cf_html, global_of(it->html, it->html_len));
        if (it->dib_len) SetClipboardData(CF_DIB, global_of(it->dib, it->dib_len));
        CloseClipboard();
        g_own_seq = GetClipboardSequenceNumber();
        ok = TRUE;
    }
    if (!g_monitoring) return;
    to_top(i);
    hide_panel();
    if (!ok) return;
    /* into the program that was in front: it kept the keyboard all along (the panel never takes it) */
    if (g_target && IsWindow(g_target) && GetForegroundWindow() != g_target) SetForegroundWindow(g_target);
    Sleep(50);
    if (g_linux) press_paste_linux();
    else press_paste();
    dump();
}

/* ---- the panel ---------------------------------------------------------------------------- */

static BOOL dark_mode(void)
{
    return reg_dword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"SystemUsesLightTheme", 0) == 0;
}

static COLORREF accent(void)
{
    DWORD c = reg_dword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor", 0xffd77800);
    return RGB(c & 0xff, (c >> 8) & 0xff, (c >> 16) & 0xff);   /* ABGR */
}

static int S(int v) { return (int)(v * g_scale + 0.5f); }

static void make_fonts(void)
{
    if (g_font) DeleteObject(g_font);
    if (g_font_bold) DeleteObject(g_font_bold);
    if (g_font_head) DeleteObject(g_font_head);
    g_font = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font_bold = CreateFontW(-S(14), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font_head = CreateFontW(-S(18), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
}

static int line_h(void) { return S(19); }

/* the inner width a card's content gets */
static int inner_w(void)
{
    return S(PANEL_W) - 2 * S(PAD) - S(12) - S(MORE_W) - S(10) - 2;
}

/* a card is as tall as what it shows: up to four lines of text, a picture up to IMG_H */
static int card_h(const struct item *it)
{
    if (it->dib_len >= sizeof(BITMAPINFOHEADER))
    {
        const BITMAPINFOHEADER *bi = (const BITMAPINFOHEADER *)it->dib;
        int w = bi->biWidth, h = abs(bi->biHeight), dh;
        if (w <= 0 || h <= 0) return S(40);
        dh = min(h, S(IMG_H));
        if (MulDiv(w, dh, h) > inner_w()) dh = MulDiv(h, inner_w(), w);
        return max(dh, S(16)) + S(20);
    }
    if (it->text)
    {
        WCHAR preview[400];
        const WCHAR *t = it->text;
        RECT r = { 0, 0, inner_w(), 0 };
        HDC dc = GetDC(NULL);
        HGDIOBJ old = SelectObject(dc, g_font);
        int lines;
        while (*t == ' ' || *t == '\t' || *t == '\r' || *t == '\n') t++;
        lstrcpynW(preview, t, ARRAYSIZE(preview));
        DrawTextW(dc, preview, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
        SelectObject(dc, old);
        ReleaseDC(NULL, dc);
        lines = (r.bottom + line_h() - 1) / max(1, line_h());
        lines = max(1, min(lines, TEXT_LINES));
        return max(lines * line_h(), S(24)) + S(20);
    }
    return S(40);
}

/* the cards' rectangles in client coordinates; returns how many fit (the rest are scrolled away) */
static void card_rect(int i, RECT *r)
{
    int k, y = S(HEAD_H) - g_scroll;
    RECT c;
    GetClientRect(g_panel, &c);
    for (k = 0; k < i; k++) y += card_h(&g_items[k]) + S(GAP);
    SetRect(r, S(PAD), y, c.right - S(PAD), y + card_h(&g_items[i]));
}

static void more_rect(const RECT *card, RECT *r)
{
    SetRect(r, card->right - S(MORE_W) - S(4), card->top + S(4), card->right - S(4), card->top + S(4) + S(24));
}

static void turn_on_rect(RECT *r)
{
    RECT c;
    GetClientRect(g_panel, &c);
    SetRect(r, S(PAD), S(HEAD_H) + S(96), S(PAD) + S(110), S(HEAD_H) + S(96) + S(32));
}

static void clear_all_rect(RECT *r)
{
    RECT c;
    GetClientRect(g_panel, &c);
    SetRect(r, c.right - S(PAD) - S(80), S(10), c.right - S(PAD), S(HEAD_H) - S(10));
}

static void fill(HDC dc, const RECT *r, COLORREF c)
{
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, r, b);
    DeleteObject(b);
}

static void draw_dib(HDC dc, const struct item *it, RECT *r)
{
    const BITMAPINFOHEADER *bi = (const BITMAPINFOHEADER *)it->dib;
    DWORD colours, off;
    int w, h, dw, dh;
    if (it->dib_len < sizeof(*bi) || bi->biSize < sizeof(*bi) || bi->biSize > it->dib_len) return;
    colours = bi->biClrUsed ? bi->biClrUsed : (bi->biBitCount <= 8 ? 1u << bi->biBitCount : 0);
    off = bi->biSize + colours * 4 + (bi->biCompression == BI_BITFIELDS && bi->biSize == sizeof(*bi) ? 12 : 0);
    if (off >= it->dib_len) return;
    w = bi->biWidth; h = abs(bi->biHeight);
    if (w <= 0 || h <= 0) return;
    /* fitted into the card, never enlarged */
    dh = min(r->bottom - r->top, h);
    dw = MulDiv(w, dh, h);
    if (dw > r->right - r->left) { dw = r->right - r->left; dh = MulDiv(h, dw, w); }
    SetStretchBltMode(dc, HALFTONE);
    StretchDIBits(dc, r->left, r->top, dw, dh, 0, 0, w, h, it->dib + off, (const BITMAPINFO *)bi, DIB_RGB_COLORS, SRCCOPY);
}

static void draw_pin(HDC dc, int x, int y, COLORREF c)
{
    /* a push pin: a head, a collar and the point */
    HBRUSH b = CreateSolidBrush(c), ob = SelectObject(dc, b);
    HPEN p = CreatePen(PS_SOLID, max(1, S(2)), c), op = SelectObject(dc, p);
    Rectangle(dc, x + S(3), y, x + S(11), y + S(6));
    Rectangle(dc, x, y + S(6), x + S(14), y + S(8));
    MoveToEx(dc, x + S(7), y + S(8), NULL);
    LineTo(dc, x + S(7), y + S(15));
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(b); DeleteObject(p);
}

static void paint(HDC dc)
{
    BOOL dark = dark_mode();
    COLORREF bg = dark ? RGB(0x2b, 0x2b, 0x2b) : RGB(0xf3, 0xf3, 0xf3), fg = dark ? RGB(255, 255, 255) : RGB(0x1b, 0x1b, 0x1b),
             dim = dark ? RGB(0xa0, 0xa0, 0xa0) : RGB(0x60, 0x60, 0x60), card = dark ? RGB(0x3a, 0x3a, 0x3a) : RGB(255, 255, 255),
             hover = dark ? RGB(0x46, 0x46, 0x46) : RGB(0xe8, 0xe8, 0xe8), acc = accent();
    RECT c, r;
    int i;

    GetClientRect(g_panel, &c);
    fill(dc, &c, bg);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_font_head);
    SetTextColor(dc, fg);
    SetRect(&r, S(PAD), 0, c.right - S(PAD), S(HEAD_H));
    DrawTextW(dc, L"Clipboard", -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

    if (policy_off() || !g_monitoring)
    {
        SelectObject(dc, g_font_bold);
        SetRect(&r, S(PAD), S(HEAD_H) + S(8), c.right - S(PAD), S(HEAD_H) + S(30));
        DrawTextW(dc, L"Clipboard history", -1, &r, DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, g_font);
        SetTextColor(dc, dim);
        SetRect(&r, S(PAD), S(HEAD_H) + S(32), c.right - S(PAD), S(HEAD_H) + S(92));
        DrawTextW(dc, policy_off() ? L"Your organization has turned off clipboard history."
                                   : L"Copy more than one thing and paste from them later. Turn it on to see what you copy here.",
                  -1, &r, DT_WORDBREAK | DT_NOPREFIX);
        if (!policy_off())
        {
            turn_on_rect(&r);
            fill(dc, &r, acc);
            SetTextColor(dc, RGB(255, 255, 255));
            SelectObject(dc, g_font_bold);
            DrawTextW(dc, L"Turn on", -1, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
        }
        return;
    }
    if (unpinned_count())
    {
        SelectObject(dc, g_font);
        SetTextColor(dc, acc);
        clear_all_rect(&r);
        DrawTextW(dc, L"Clear all", -1, &r, DT_SINGLELINE | DT_RIGHT | DT_VCENTER | DT_NOPREFIX);
    }
    if (!g_count)
    {
        SelectObject(dc, g_font_bold);
        SetTextColor(dc, fg);
        SetRect(&r, S(PAD), S(HEAD_H) + S(8), c.right - S(PAD), S(HEAD_H) + S(30));
        DrawTextW(dc, L"Nothing here", -1, &r, DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, g_font);
        SetTextColor(dc, dim);
        SetRect(&r, S(PAD), S(HEAD_H) + S(32), c.right - S(PAD), S(HEAD_H) + S(92));
        DrawTextW(dc, L"You'll see your clipboard history here once you've copied something.", -1, &r, DT_WORDBREAK | DT_NOPREFIX);
        return;
    }
    IntersectClipRect(dc, 0, S(HEAD_H), c.right, c.bottom);
    for (i = 0; i < g_count; i++)
    {
        const struct item *it = &g_items[i];
        RECT cr, inner, m;
        card_rect(i, &cr);
        if (cr.bottom < S(HEAD_H) || cr.top > c.bottom) continue;
        fill(dc, &cr, i == g_hover ? hover : card);
        if (i == g_selected)
        {
            RECT bar = cr;
            bar.right = bar.left + S(3);
            fill(dc, &bar, acc);
        }
        SetRect(&inner, cr.left + S(12), cr.top + S(10), cr.right - S(MORE_W) - S(10), cr.bottom - S(10));
        if (it->dib_len) draw_dib(dc, it, &inner);
        else if (it->text)
        {
            WCHAR preview[400];
            const WCHAR *t = it->text;
            while (*t == ' ' || *t == '\t' || *t == '\r' || *t == '\n') t++;
            lstrcpynW(preview, t, ARRAYSIZE(preview));
            SelectObject(dc, g_font);
            SetTextColor(dc, fg);
            DrawTextW(dc, preview, -1, &inner, DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
        more_rect(&cr, &m);
        if (i == g_hover || i == g_selected)
        {
            if (g_hover_more == i) fill(dc, &m, dark ? RGB(0x55, 0x55, 0x55) : RGB(0xd8, 0xd8, 0xd8));
            SelectObject(dc, g_font_bold);
            SetTextColor(dc, fg);
            DrawTextW(dc, L"...", -1, &m, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
        }
        if (it->pinned) draw_pin(dc, m.left + S(7), m.bottom + S(6), dim);
    }
}

static int content_h(void)
{
    int i, h = 0;
    for (i = 0; i < g_count; i++) h += card_h(&g_items[i]) + S(GAP);
    return h;
}

static void clamp_scroll(void)
{
    RECT c;
    int max_scroll;
    GetClientRect(g_panel, &c);
    max_scroll = content_h() - (c.bottom - S(HEAD_H));
    if (g_scroll > max_scroll) g_scroll = max_scroll;
    if (g_scroll < 0) g_scroll = 0;
}

static void ensure_visible(void)
{
    RECT c, r;
    if (g_selected < 0 || g_selected >= g_count) return;
    GetClientRect(g_panel, &c);
    card_rect(g_selected, &r);
    if (r.top < S(HEAD_H)) g_scroll -= S(HEAD_H) - r.top;
    else if (r.bottom > c.bottom) g_scroll += r.bottom - c.bottom + S(GAP);
    clamp_scroll();
}

static int hit_card(int x, int y, BOOL *more)
{
    int i;
    *more = FALSE;
    if (y < S(HEAD_H) || !g_monitoring) return -1;
    for (i = 0; i < g_count; i++)
    {
        RECT r, m;
        POINT pt = { x, y };
        card_rect(i, &r);
        if (!PtInRect(&r, pt)) continue;
        more_rect(&r, &m);
        *more = PtInRect(&m, pt);
        return i;
    }
    return -1;
}

static void item_menu(int i, const RECT *at)
{
    HMENU m = CreatePopupMenu();
    POINT pt = { at->left, at->bottom };
    int cmd;
    AppendMenuW(m, MF_STRING, MENU_DELETE, L"Delete");
    AppendMenuW(m, MF_STRING, MENU_PIN, g_items[i].pinned ? L"Unpin" : L"Pin");
    AppendMenuW(m, MF_STRING | (unpinned_count() ? 0 : MF_GRAYED), MENU_CLEARALL, L"Clear all");
    ClientToScreen(g_panel, &pt);
    g_in_menu = TRUE;
    cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, g_panel, NULL);
    g_in_menu = FALSE;
    DestroyMenu(m);
    switch (cmd)
    {
    case MENU_DELETE: PostMessageW(g_monitor, WM_CLIP_DO, DO_DELETE, i); break;
    case MENU_PIN: PostMessageW(g_monitor, WM_CLIP_DO, g_items[i].pinned ? DO_UNPIN : DO_PIN, i); break;
    case MENU_CLEARALL: PostMessageW(g_monitor, WM_CLIP_DO, DO_CLEARALL, 0); break;
    }
}

static BOOL linux_window(HWND hwnd)
{
    WCHAR cls[32] = L"";
    return hwnd && GetClassNameW(hwnd, cls, ARRAYSIZE(cls)) && !lstrcmpW(cls, L"SgLinuxWindow");
}

static LRESULT CALLBACK key_hook(int code, WPARAM wp, LPARAM lp)
{
    const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)lp;
    if (code == HC_ACTION && !(k->flags & LLKHF_INJECTED) && g_panel && IsWindowVisible(g_panel) && !g_in_menu &&
        GetAsyncKeyState(VK_CONTROL) >= 0 && GetAsyncKeyState(VK_MENU) >= 0)
    {
        switch (k->vkCode)
        {
        case VK_ESCAPE: case VK_RETURN: case VK_UP: case VK_DOWN: case VK_DELETE: case VK_HOME: case VK_END:
            if (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN) PostMessageW(g_panel, WM_KEYCMD, k->vkCode, 0);
            return 1;
        }
    }
    return CallNextHookEx(g_key_hook, code, wp, lp);
}

/* a click anywhere else closes the panel, as Windows' does */
static LRESULT CALLBACK mouse_hook(int code, WPARAM wp, LPARAM lp)
{
    const MSLLHOOKSTRUCT *m = (const MSLLHOOKSTRUCT *)lp;
    if (code == HC_ACTION && (wp == WM_LBUTTONDOWN || wp == WM_RBUTTONDOWN || wp == WM_MBUTTONDOWN) &&
        g_panel && IsWindowVisible(g_panel) && !g_in_menu)
    {
        RECT r;
        GetWindowRect(g_panel, &r);
        if (!PtInRect(&r, m->pt)) PostMessageW(g_panel, WM_KEYCMD, VK_ESCAPE, 1);
    }
    return CallNextHookEx(g_mouse_hook, code, wp, lp);
}

static void CALLBACK foreground_changed(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG obj, LONG child, DWORD thread, DWORD time)
{
    (void)hook; (void)event; (void)obj; (void)child; (void)thread; (void)time;
    if (g_in_menu) return;
    if (hwnd && hwnd != g_panel && hwnd != g_target && GetAncestor(hwnd, GA_ROOT) != g_panel) hide_panel();
}

static void hide_panel(void)
{
    if (!g_panel || !IsWindowVisible(g_panel)) return;
    ShowWindow(g_panel, SW_HIDE);
    if (g_key_hook) { UnhookWindowsHookEx(g_key_hook); g_key_hook = NULL; }
    if (g_mouse_hook) { UnhookWindowsHookEx(g_mouse_hook); g_mouse_hook = NULL; }
    if (g_fg_hook) { UnhookWinEvent(g_fg_hook); g_fg_hook = NULL; }
    dump();
    /* history off: nothing keeps this one */
    if (!g_monitoring) PostQuitMessage(0);
}

static void show_panel(void)
{
    GUITHREADINFO gti = { sizeof(gti) };
    RECT anchor, work;
    MONITORINFO mi = { sizeof(mi) };
    HMONITOR mon;
    int w, h, x, y;

    g_target = GetForegroundWindow();
    g_linux = linux_window(g_target);
    if (g_target && GetGUIThreadInfo(GetWindowThreadProcessId(g_target, NULL), &gti) && gti.hwndCaret)
    {
        anchor = gti.rcCaret;
        MapWindowPoints(gti.hwndCaret, NULL, (POINT *)&anchor, 2);
    }
    else if (g_target && GetWindowRect(g_target, &anchor))
    {
        anchor.left = anchor.right = (anchor.left + anchor.right) / 2 - PANEL_W / 2;
        anchor.top = anchor.bottom = (anchor.top + anchor.bottom) / 2 - PANEL_H / 2;
    }
    else
    {
        GetCursorPos((POINT *)&anchor);
        anchor.right = anchor.left; anchor.bottom = anchor.top;
    }
    mon = MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST);
    GetMonitorInfoW(mon, &mi);
    work = mi.rcWork;
    g_scale = sg_dpi_for(NULL) / 96.0f;
    make_fonts();
    w = S(PANEL_W); h = S(PANEL_H);
    x = anchor.left;
    y = anchor.bottom + 4;
    if (y + h > work.bottom) y = anchor.top - h - 4;
    if (y < work.top) y = work.top;
    if (x + w > work.right) x = work.right - w;
    if (x < work.left) x = work.left;
    g_selected = 0; g_scroll = 0; g_hover = g_hover_more = -1;
    SetWindowPos(g_panel, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_panel, NULL, TRUE);
    /* the keys go to the panel only while a Windows program is in front: a Linux one has the keyboard itself */
    if (!g_linux && !g_key_hook) g_key_hook = SetWindowsHookExW(WH_KEYBOARD_LL, key_hook, GetModuleHandleW(NULL), 0);
    if (!g_mouse_hook) g_mouse_hook = SetWindowsHookExW(WH_MOUSE_LL, mouse_hook, GetModuleHandleW(NULL), 0);
    if (!g_fg_hook) g_fg_hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, foreground_changed, 0, 0, WINEVENT_OUTOFCONTEXT);
    dump();
}

static void key_command(WPARAM vk, LPARAM outside)
{
    switch (vk)
    {
    case VK_ESCAPE: hide_panel(); return;
    case VK_RETURN: if (g_monitoring) paste(g_selected); return;
    case VK_UP: if (g_selected > 0) g_selected--; break;
    case VK_DOWN: if (g_selected + 1 < g_count) g_selected++; break;
    case VK_HOME: g_selected = 0; break;
    case VK_END: if (g_count) g_selected = g_count - 1; break;
    case VK_DELETE: if (g_monitoring && g_count) PostMessageW(g_monitor, WM_CLIP_DO, DO_DELETE, g_selected); break;
    }
    (void)outside;
    ensure_visible();
    InvalidateRect(g_panel, NULL, FALSE);
    dump();
}

static LRESULT CALLBACK panel_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps), mem;
        RECT c;
        HBITMAP bmp, old;
        GetClientRect(hwnd, &c);
        mem = CreateCompatibleDC(dc);
        bmp = CreateCompatibleBitmap(dc, c.right, c.bottom);
        old = SelectObject(mem, bmp);
        paint(mem);
        BitBlt(dc, 0, 0, c.right, c.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE:
    {
        BOOL more;
        int i = hit_card((short)LOWORD(lp), (short)HIWORD(lp), &more), hm = more ? i : -1;
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        if (i != g_hover || hm != g_hover_more) { g_hover = i; g_hover_more = hm; InvalidateRect(hwnd, NULL, FALSE); }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_hover = g_hover_more = -1;
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_LBUTTONUP:
    {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        RECT r;
        BOOL more;
        int i;
        if (!g_monitoring)
        {
            turn_on_rect(&r);
            if (!policy_off() && PtInRect(&r, pt))
            {
                /* Turn on: from now on what is copied is kept, by this one */
                set_history(TRUE);
                start_monitoring();
                InvalidateRect(hwnd, NULL, FALSE);
                dump();
            }
            return 0;
        }
        clear_all_rect(&r);
        if (PtInRect(&r, pt) && unpinned_count()) { PostMessageW(g_monitor, WM_CLIP_DO, DO_CLEARALL, 0); return 0; }
        if ((i = hit_card(pt.x, pt.y, &more)) < 0) return 0;
        g_selected = i;
        if (more)
        {
            RECT cr, m;
            card_rect(i, &cr);
            more_rect(&cr, &m);
            item_menu(i, &m);
        }
        else paste(i);
        return 0;
    }
    case WM_RBUTTONUP:
    {
        BOOL more;
        int i = hit_card((short)LOWORD(lp), (short)HIWORD(lp), &more);
        if (i >= 0)
        {
            RECT r;
            SetRect(&r, (short)LOWORD(lp), (short)HIWORD(lp), (short)LOWORD(lp), (short)HIWORD(lp));
            g_selected = i;
            item_menu(i, &r);
        }
        return 0;
    }
    case WM_MOUSEWHEEL:
        g_scroll -= GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * S(60);
        clamp_scroll();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_KEYCMD:
        key_command(wp, lp);
        return 0;
    case WM_DPICHANGED:
        g_scale = sg_dpi_new(wp) / 96.0f;
        make_fonts();
        sg_dpi_apply_rect(hwnd, lp);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ---- the background window: what is copied, and what others ask ------------------------- */

static LRESULT CALLBACK monitor_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CLIPBOARDUPDATE:
        clipboard_changed();
        return 0;
    case WM_CLIP_TOGGLE:
        if (g_panel && IsWindowVisible(g_panel)) hide_panel();
        else show_panel();
        return 0;
    case WM_CLIP_CLEAR:
        clear_history(TRUE);
        return 0;
    case WM_CLIP_DO:
    {
        int i = (int)lp;
        switch (wp)
        {
        case DO_PIN: case DO_UNPIN:
            if (i >= 0 && i < g_count && g_monitoring)
            {
                g_items[i].pinned = (wp == DO_PIN);
                /* an unpinned one that no longer fits goes */
                if (wp == DO_UNPIN && unpinned_count() > MAX_ITEMS)
                {
                    int k;
                    for (k = g_count - 1; k >= 0; k--) if (!g_items[k].pinned && k != i) { remove_at(k); break; }
                }
                pinned_save();
            }
            break;
        case DO_DELETE:
            if (i >= 0 && i < g_count)
            {
                BOOL was_pinned = g_items[i].pinned;
                remove_at(i);
                if (was_pinned) pinned_save();
            }
            break;
        case DO_PASTE:
            if (!g_panel || !IsWindowVisible(g_panel)) g_target = GetForegroundWindow(), g_linux = linux_window(g_target);
            paste(i);
            break;
        case DO_CLEARALL:
            clear_history(FALSE);
            break;
        }
        if (g_panel) { clamp_scroll(); InvalidateRect(g_panel, NULL, FALSE); }
        dump();
        return 0;
    }
    case WM_SETTINGCHANGE:
        if (g_panel) InvalidateRect(g_panel, NULL, FALSE);
        return 0;
    case WM_ENDSESSION:
        if (wp) ExitProcess(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void allow_foreground(HWND to)
{
    DWORD pid;
    if (to && GetWindowThreadProcessId(to, &pid)) AllowSetForegroundWindow(pid);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, WCHAR *cmdline, int show)
{
    WNDCLASSW wc = { 0 };
    HWND running;
    HKEY key = NULL;
    HANDLE changed = NULL;
    BOOL background, toggle = TRUE;
    int argc;
    WCHAR **argv = CommandLineToArgvW(cmdline && *cmdline ? cmdline : L"x", &argc);
    const WCHAR *mode = cmdline && *cmdline && argc >= 1 ? argv[0] : L"/toggle";
    (void)prev; (void)show;

    background = !lstrcmpiW(mode, L"/background");
    running = FindWindowW(L"SgClipboardMonitor", NULL);
    if (!lstrcmpiW(mode, L"/clear"))
    {
        if (running) SendMessageTimeoutW(running, WM_CLIP_CLEAR, 0, 0, SMTO_ABORTIFHUNG, 5000, NULL);
        else if (OpenClipboard(NULL)) { EmptyClipboard(); CloseClipboard(); }
        return 0;
    }
    if (!lstrcmpiW(mode, L"/do"))
    {
        static const WCHAR *const names[] = { NULL, L"pin", L"unpin", L"delete", L"paste", L"clearall" };
        int a;
        if (!running || argc < 2) return 1;
        for (a = 1; a < (int)ARRAYSIZE(names); a++)
            if (!lstrcmpiW(argv[1], names[a]))
            {
                PostMessageW(running, WM_CLIP_DO, a, argc > 2 ? _wtoi(argv[2]) : 0);
                return 0;
            }
        return 1;
    }
    if (running)
    {
        /* Win+V while it runs: its panel opens (or closes) */
        if (!background)
        {
            allow_foreground(running);
            PostMessageW(running, WM_CLIP_TOGGLE, 0, 0);
        }
        return 0;
    }
    if (background) toggle = FALSE;
    if (background && !history_on()) return 0;     /* off: nothing to keep */

    sg_dpi_init();
    g_cf_html = RegisterClipboardFormatW(L"HTML Format");
    g_cf_exclude = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
    g_cf_caninclude = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");

    wc.lpfnWndProc = monitor_proc;
    wc.hInstance = inst;
    wc.lpszClassName = L"SgClipboardMonitor";
    RegisterClassW(&wc);
    g_monitor = CreateWindowExW(WS_EX_TOOLWINDOW, L"SgClipboardMonitor", L"Clipboard history", WS_POPUP, 0, 0, 0, 0, NULL, NULL, inst, NULL);
    wc.lpfnWndProc = panel_proc;
    wc.hCursor = LoadCursorW(NULL, (const WCHAR *)IDC_ARROW);
    wc.lpszClassName = L"SgClipboardPanel";
    RegisterClassW(&wc);
    g_panel = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"SgClipboardPanel", L"Clipboard",
                              WS_POPUP | WS_BORDER, 0, 0, PANEL_W, PANEL_H, NULL, NULL, inst, NULL);
    pinned_load();
    if (history_on()) start_monitoring();
    if (toggle) show_panel();
    else dump();

    /* history turned off in Settings (or by policy): it stops keeping, and goes */
    if (!RegCreateKeyExW(HKEY_CURRENT_USER, CLIP_KEY, 0, NULL, 0, KEY_NOTIFY | KEY_QUERY_VALUE, NULL, &key, NULL))
    {
        changed = CreateEventW(NULL, FALSE, FALSE, NULL);
        RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET, changed, TRUE);
    }
    for (;;)
    {
        MSG msg;
        DWORD r = MsgWaitForMultipleObjects(changed ? 1 : 0, &changed, FALSE, 5000, QS_ALLINPUT);
        if (r == WAIT_OBJECT_0 && changed)
            RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET, changed, TRUE);
        if (r == WAIT_OBJECT_0 || r == WAIT_TIMEOUT)
        {
            BOOL on = history_on();
            if (on && !g_monitoring) start_monitoring(), dump();
            else if (!on && g_monitoring)
            {
                stop_monitoring();
                if (!g_panel || !IsWindowVisible(g_panel)) break;
            }
        }
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT) goto out;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
out:
    if (key) RegCloseKey(key);
    LocalFree(argv);
    return 0;
}
