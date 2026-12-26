/* sg-control -- the keyboard's accessibility features: Sticky Keys, Filter
 * Keys, Toggle Keys, Mouse Keys.
 *
 * Windows keeps them in SPI_SETSTICKYKEYS & co. and acts on them in its input
 * stack; on Stained Glass the compositor sees every key first (sg-compositor's
 * accessx.c), so Settings writes both: SystemParametersInfo for the programs
 * that ask, and input.conf through sg-settingsctl input access for the
 * compositor (`access_apply`). `--set access sync` does the latter from what
 * SPI says (explorer runs it when a program changed a setting itself).
 *
 * The shortcut keys (Shift five times, the right Shift held 8 s, Num Lock
 * held 5 s, Left Alt+Left Shift+Num Lock) are the compositor's; it runs
 * `SystemSettings --sethc FEATURE` (sg-session's sg-accessx), and this asks
 * as Windows' sethc.exe does -- "Do you want to turn on Sticky Keys?" -- when
 * the feature's CONFIRMHOTKEY flag says so, or turns it off when it is on.
 * `--sethc tone-high|tone-low` are Toggle Keys' tones; `sticky-latch`,
 * `sticky-lock`, `sticky-off` Sticky Keys' (SKF_AUDIBLEFEEDBACK: a modifier
 * latching, locking, letting go); `sticky-twokeys` turns Sticky Keys off
 * because two keys were pressed at once (SKF_TWOKEYSOFF).
 *
 * `--sticky-indicator` is Sticky Keys' icon in the notification area
 * (SKF_INDICATOR, "Show the Sticky Keys icon on the taskbar"): Shift, Ctrl,
 * Alt and the Start key as four keys, latched ones filled, locked ones
 * filled and underlined, from the compositor's $XDG_RUNTIME_DIR/sg-sticky-state;
 * a click opens Settings' keyboard page. It runs while Sticky Keys is on
 * (started by turning it on, and at sign-in from the Run key, `/background`:
 * gone at once when it is off).
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include "settings.h"
#include "../sg-mode.h"
#include <mmsystem.h>
#include <math.h>
#include "../sg-hostenv.h"

/* the compositor: input.conf through sg-settingsctl input access (waited for, briefly) */
void access_apply(void)
{
    LONG (WINAPI *spawnvp)(char * const argv[], int wait) =
        (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    STICKYKEYS sk = { sizeof(sk) };
    FILTERKEYS fk = { sizeof(fk) };
    TOGGLEKEYS tk = { sizeof(tk) };
    MOUSEKEYS mk = { sizeof(mk) };
    char tool[MAX_PATH] = "/usr/bin/sg-settingsctl", a[9][16];
    char *argv[13] = { tool, (char *)"input", (char *)"access" };
    DWORD n = GetEnvironmentVariableA("SG_SETTINGSCTL", tool, sizeof(tool));
    int i;
    if (!n || n >= sizeof(tool) || tool[0] != '/') strcpy(tool, "/usr/bin/sg-settingsctl");
    SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof(sk), &sk, 0);
    SystemParametersInfoW(SPI_GETFILTERKEYS, sizeof(fk), &fk, 0);
    SystemParametersInfoW(SPI_GETTOGGLEKEYS, sizeof(tk), &tk, 0);
    SystemParametersInfoW(SPI_GETMOUSEKEYS, sizeof(mk), &mk, 0);
    snprintf(a[0], 16, "%lu", sk.dwFlags);
    snprintf(a[1], 16, "%lu", fk.dwFlags);
    snprintf(a[2], 16, "%lu", fk.iWaitMSec);
    snprintf(a[3], 16, "%lu", fk.iDelayMSec);
    snprintf(a[4], 16, "%lu", fk.iRepeatMSec);
    snprintf(a[5], 16, "%lu", fk.iBounceMSec);
    snprintf(a[6], 16, "%lu", tk.dwFlags);
    snprintf(a[7], 16, "%lu", mk.dwFlags);
    for (i = 0; i < 8; i++) argv[3 + i] = a[i];
    argv[11] = NULL;
    if (spawnvp) spawnvp(argv, TRUE);
}

static const WCHAR *feature_name(int f)
{
    static const WCHAR *names[] = { L"Sticky Keys", L"Filter Keys", L"Toggle Keys", L"Mouse Keys" };
    return names[f];
}

/* a feature's flags: get (set: FALSE) or set (TRUE) */
static DWORD feature_flags(int f, BOOL set, DWORD flags)
{
    const UINT F = SPIF_UPDATEINIFILE | SPIF_SENDCHANGE;
    switch (f) {
    case 0: { STICKYKEYS s = { sizeof(s) }; SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof(s), &s, 0);
              if (set) { s.dwFlags = flags; SystemParametersInfoW(SPI_SETSTICKYKEYS, sizeof(s), &s, F); } return s.dwFlags; }
    case 1: { FILTERKEYS s = { sizeof(s) }; SystemParametersInfoW(SPI_GETFILTERKEYS, sizeof(s), &s, 0);
              if (set) { s.dwFlags = flags; SystemParametersInfoW(SPI_SETFILTERKEYS, sizeof(s), &s, F); } return s.dwFlags; }
    case 2: { TOGGLEKEYS s = { sizeof(s) }; SystemParametersInfoW(SPI_GETTOGGLEKEYS, sizeof(s), &s, 0);
              if (set) { s.dwFlags = flags; SystemParametersInfoW(SPI_SETTOGGLEKEYS, sizeof(s), &s, F); } return s.dwFlags; }
    case 3: { MOUSEKEYS s = { sizeof(s) }; SystemParametersInfoW(SPI_GETMOUSEKEYS, sizeof(s), &s, 0);
              if (set) { s.dwFlags = flags; SystemParametersInfoW(SPI_SETMOUSEKEYS, sizeof(s), &s, F); } return s.dwFlags; }
    }
    return 0;
}

static int feature_index(const WCHAR *name)
{
    if (!lstrcmpiW(name, L"sticky")) return 0;
    if (!lstrcmpiW(name, L"filter")) return 1;
    if (!lstrcmpiW(name, L"toggle")) return 2;
    if (!lstrcmpiW(name, L"mouse")) return 3;
    return -1;
}

static void start_indicator(void);

/* the ON flag is bit 0 and the shortcut/confirm bits 2/3 in all four structures */
const WCHAR *access_set(const WCHAR *name, BOOL on)
{
    int f = feature_index(name);
    DWORD flags;
    if (f < 0) return L"unknown feature (sticky, filter, toggle, mouse)";
    flags = feature_flags(f, FALSE, 0);
    feature_flags(f, TRUE, on ? flags | 1 : flags & ~1u);
    access_apply();
    if (f == 0 && on && (flags & SKF_INDICATOR)) start_indicator();
    return NULL;
}

/* ---- the tones (Toggle Keys; the shortcuts' sounds) ---------------------------------------------- */
static void tone(int hz, int ms, BOOL rising)
{
    static BYTE buf[44 + 22050 * 2];
    int rate = 22050, n = rate * ms / 1000, i;
    DWORD data = n * 2;
    short *s = (short *)(buf + 44);
    if (n > 22050) n = 22050;
    memcpy(buf, "RIFF", 4); *(DWORD *)(buf + 4) = 36 + data; memcpy(buf + 8, "WAVEfmt ", 8);
    *(DWORD *)(buf + 16) = 16; *(WORD *)(buf + 20) = 1; *(WORD *)(buf + 22) = 1; *(DWORD *)(buf + 24) = rate;
    *(DWORD *)(buf + 28) = rate * 2; *(WORD *)(buf + 32) = 2; *(WORD *)(buf + 34) = 16;
    memcpy(buf + 36, "data", 4); *(DWORD *)(buf + 40) = data;
    for (i = 0; i < n; i++)
    {
        double f = rising ? hz * (1.0 + (double)i / n) : hz;
        double env = i < 200 ? i / 200.0 : (n - i < 200 ? (n - i) / 200.0 : 1.0);
        s[i] = (short)(9000 * env * sin(2 * M_PI * f * i / rate));
    }
    PlaySoundW((LPCWSTR)buf, NULL, SND_MEMORY | SND_SYNC | SND_NODEFAULT);
}

/* ---- the prompt (Windows' sethc.exe) ------------------------------------------------------------- */
static const WCHAR *feature_shortcut(int f)
{
    static const WCHAR *k[] = { L"press the Shift key five times", L"hold the right Shift key for eight seconds",
                                L"hold the Num Lock key for five seconds", L"press left Alt + left Shift + Num Lock" };
    return k[f];
}

static const WCHAR *feature_what(int f)
{
    static const WCHAR *w[] = {
        L"Sticky Keys lets you use the Shift, Ctrl, Alt, or Start keys by pressing one key at a time.",
        L"Filter Keys ignores brief or repeated keystrokes and slows the keyboard repeat rate.",
        L"Toggle Keys plays a tone when you press Caps Lock, Num Lock, or Scroll Lock.",
        L"Mouse Keys lets you move the pointer with the keys on the numeric keypad.",
    };
    return w[f];
}

int access_sethc(const WCHAR *what)
{
    WCHAR text[600];
    DWORD flags;
    int f;
    if (!lstrcmpiW(what, L"tone-high")) { tone(1200, 120, FALSE); return 0; }
    if (!lstrcmpiW(what, L"tone-low")) { tone(500, 120, FALSE); return 0; }
    /* Sticky Keys: a modifier latched (a short low click), locked (higher), let go (lower) */
    if (!lstrcmpiW(what, L"sticky-latch")) { tone(700, 60, FALSE); return 0; }
    if (!lstrcmpiW(what, L"sticky-lock")) { tone(1100, 80, FALSE); return 0; }
    if (!lstrcmpiW(what, L"sticky-off")) { tone(400, 80, FALSE); return 0; }
    if (!lstrcmpiW(what, L"sticky-twokeys"))
    {
        /* two keys pressed at once (SKF_TWOKEYSOFF): off, with the falling sound */
        flags = feature_flags(0, FALSE, 0);
        if (!(flags & 1) || !(flags & SKF_TWOKEYSOFF)) return 0;
        access_set(L"sticky", FALSE);
        if (flags & SKF_HOTKEYSOUND) tone(900, 250, FALSE);
        return 0;
    }
    if ((f = feature_index(what)) < 0) return 2;
    flags = feature_flags(f, FALSE, 0);
    if (!(flags & 4)) return 0;                 /* the shortcut is off */
    if (flags & 1)
    {
        /* on: the shortcut turns it off, with the falling sound */
        access_set(what, FALSE);
        if (flags & 0x10) tone(900, 250, FALSE);
        return 0;
    }
#ifndef SG_MUTANT_SETHC_NO_CONFIRM
    if (flags & 8)
    {
        WCHAR title[64];
        int r;
        if (flags & 0x10) tone(600, 250, TRUE);
        swprintf(text, ARRAYSIZE(text), L"Do you want to turn on %ls?\n\n%ls The keyboard shortcut to turn on %ls is to %ls.\n\n"
                 L"You can turn this keyboard shortcut off in Settings > Ease of Access > Keyboard.",
                 feature_name(f), feature_what(f), feature_name(f), feature_shortcut(f));
        lstrcpynW(title, feature_name(f), ARRAYSIZE(title));
        r = MessageBoxW(NULL, text, title, MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST);
        if (r != IDYES) return 1;
    }
#endif
    access_set(what, TRUE);
    return 0;
}

/* the compositor follows what SPI says (a program changed it: explorer) */
const WCHAR *access_sync(void)
{
    access_apply();
    return NULL;
}

/* ---- Sticky Keys' indicator (SKF_INDICATOR) -------------------------------------------------------- */
#define STICKY_TIMER 1
#define WM_STICKY_TRAY (WM_APP + 1)
static const WCHAR *sticky_keys[4] = { L"Shift", L"Ctrl", L"Alt", L"Start" };
static unsigned g_sticky_latched, g_sticky_locked;
static NOTIFYICONDATAW g_sticky_nid;

static void start_indicator(void)
{
    WCHAR self[MAX_PATH];
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    WCHAR cmd[MAX_PATH + 32];
    if (!GetModuleFileNameW(NULL, self, ARRAYSIZE(self))) return;
    swprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\" --sticky-indicator", self);
    if (CreateProcessW(self, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
}

/* the compositor's state: "latched=MASK locked=MASK on=N" (accessx.c) */
static BOOL sticky_read(unsigned *latched, unsigned *locked)
{
    WCHAR dir[MAX_PATH], path[MAX_PATH + 40];
    char buf[96];
    DWORD got = 0;
    HANDLE h;
    *latched = *locked = 0;
    if (!GetEnvironmentVariableW(L"SG_STICKY_STATE", path, ARRAYSIZE(path)))
    {
        if (!sg_host_env(L"XDG_RUNTIME_DIR", dir, ARRAYSIZE(dir)) || dir[0] != '/') return FALSE;
        swprintf(path, ARRAYSIZE(path), L"\\\\?\\unix%ls/sg-sticky-state", dir);
    }
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    ReadFile(h, buf, sizeof(buf) - 1, &got, NULL);
    CloseHandle(h);
    buf[got] = 0;
    return sscanf(buf, "latched=%u locked=%u", latched, locked) == 2;
}

/* four keys in a 2x2 grid: outlined, filled when latched, filled and barred when locked */
static HICON sticky_icon(unsigned latched, unsigned locked)
{
    int size = GetSystemMetrics(SM_CXSMICON), i, cell = size / 2;
    HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
    HBITMAP color = CreateCompatibleBitmap(screen, size, size), mask = CreateBitmap(size, size, 1, 1, NULL);
    COLORREF fg = sg_system_dark() ? RGB(0xFF, 0xFF, 0xFF) : RGB(0, 0, 0);
    ICONINFO ii = { TRUE };
    HICON icon;
    RECT r;
    HGDIOBJ old;
    if (sg_high_contrast()) fg = GetSysColor(COLOR_WINDOWTEXT);
    /* the mask: everything transparent but what is drawn */
    old = SelectObject(dc, mask);
    SetRect(&r, 0, 0, size, size);
    FillRect(dc, &r, GetStockObject(WHITE_BRUSH));
    SelectObject(dc, color);
    FillRect(dc, &r, GetStockObject(BLACK_BRUSH));
    for (i = 0; i < 4; i++)
    {
        RECT k = { (i % 2) * cell + 1, (i / 2) * cell + 1, (i % 2) * cell + cell - 1, (i / 2) * cell + cell - 1 };
        HBRUSH b = CreateSolidBrush(fg);
        BOOL on = ((latched | locked) >> i) & 1;
        HDC m = CreateCompatibleDC(screen);
        HGDIOBJ mo = SelectObject(m, mask);
        if (on) { FillRect(dc, &k, b); FillRect(m, &k, GetStockObject(BLACK_BRUSH)); }
        else { FrameRect(dc, &k, b); FrameRect(m, &k, GetStockObject(BLACK_BRUSH)); }
        if ((locked >> i) & 1)
        {
            RECT bar = { k.left, k.bottom, k.right, k.bottom + 1 };
            FillRect(dc, &bar, b); FillRect(m, &bar, GetStockObject(BLACK_BRUSH));
        }
        SelectObject(m, mo); DeleteDC(m);
        DeleteObject(b);
    }
    SelectObject(dc, old);
    DeleteDC(dc);
    ReleaseDC(NULL, screen);
    ii.hbmColor = color; ii.hbmMask = mask;
    icon = CreateIconIndirect(&ii);
    DeleteObject(color); DeleteObject(mask);
    return icon;
}

static void sticky_tip(WCHAR *tip, int cap, unsigned latched, unsigned locked)
{
    int i;
    lstrcpynW(tip, L"Sticky Keys", cap);
    for (i = 0; i < 4; i++)
        if (((latched | locked) >> i) & 1)
        {
            int n = lstrlenW(tip);
            swprintf(tip + n, cap - n, L"%ls %ls %ls", n > 11 ? L"," : L":", sticky_keys[i], (locked >> i) & 1 ? L"locked" : L"pressed");
        }
}

static void sticky_update(BOOL add)
{
    HICON old = g_sticky_nid.hIcon;
    g_sticky_nid.hIcon = sticky_icon(g_sticky_latched, g_sticky_locked);
    g_sticky_nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    sticky_tip(g_sticky_nid.szTip, ARRAYSIZE(g_sticky_nid.szTip), g_sticky_latched, g_sticky_locked);
    {   /* what it shows, on its hidden window (test/access-check.sh reads it) */
        WCHAR title[ARRAYSIZE(g_sticky_nid.szTip) + 16];
        swprintf(title, ARRAYSIZE(title), L"Indicator: %ls", g_sticky_nid.szTip);
        SetWindowTextW(g_sticky_nid.hWnd, title);
    }
    Shell_NotifyIconW(add ? NIM_ADD : NIM_MODIFY, &g_sticky_nid);
    if (old) DestroyIcon(old);
}

static LRESULT CALLBACK sticky_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    static UINT taskbar_created;
    static int ticks;
    if (!taskbar_created) taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    if (msg == taskbar_created) { sticky_update(TRUE); return 0; }
    switch (msg) {
    case WM_TIMER: {
        unsigned la, lo;
        /* Sticky Keys turned off: the icon goes, as Windows' */
        if (++ticks % 8 == 0 && !(feature_flags(0, FALSE, 0) & 1)) { DestroyWindow(hwnd); return 0; }
        sticky_read(&la, &lo);
        if (la != g_sticky_latched || lo != g_sticky_locked) { g_sticky_latched = la; g_sticky_locked = lo; sticky_update(FALSE); }
        return 0;
    }
    case WM_STICKY_TRAY:
        if (LOWORD(lp) == WM_LBUTTONUP || LOWORD(lp) == WM_LBUTTONDBLCLK || LOWORD(lp) == NIN_SELECT || LOWORD(lp) == NIN_KEYSELECT)
            ShellExecuteW(NULL, NULL, L"ms-settings:easeofaccess-keyboard", NULL, NULL, SW_SHOWNORMAL);
        return 0;
    case WM_SETTINGCHANGE: case WM_SYSCOLORCHANGE:
        sticky_update(FALSE);     /* the mode or high contrast: the keys' colour */
        return 0;
    case WM_DESTROY:
        Shell_NotifyIconW(NIM_DELETE, &g_sticky_nid);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int access_sticky_indicator(BOOL background)
{
    WNDCLASSW wc = { 0 };
    HANDLE one;
    HWND hwnd;
    MSG msg;
    DWORD flags = feature_flags(0, FALSE, 0);
    (void)background;
    if (!(flags & 1) || !(flags & SKF_INDICATOR)) return 0;      /* off, or no icon wanted */
    one = CreateMutexW(NULL, TRUE, L"Local\\StainedGlassStickyIndicator");
    if (!one || GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    wc.lpfnWndProc = sticky_proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"SgStickyIndicator";
    RegisterClassW(&wc);
    /* untitled: "Sticky Keys" is the question's title (the gates look for it) */
    hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);
    if (!hwnd) return 1;
    g_sticky_nid.cbSize = sizeof(g_sticky_nid);
    g_sticky_nid.hWnd = hwnd;
    g_sticky_nid.uID = 1;
    g_sticky_nid.uCallbackMessage = WM_STICKY_TRAY;
    sticky_read(&g_sticky_latched, &g_sticky_locked);
    sticky_update(TRUE);
    SetTimer(hwnd, STICKY_TIMER, 150, NULL);
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    CloseHandle(one);
    return 0;
}
