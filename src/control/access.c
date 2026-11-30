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
 * `--sethc tone-high|tone-low` are Toggle Keys' tones.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include "settings.h"
#include <mmsystem.h>
#include <math.h>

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

/* the ON flag is bit 0 and the shortcut/confirm bits 2/3 in all four structures */
const WCHAR *access_set(const WCHAR *name, BOOL on)
{
    int f = feature_index(name);
    DWORD flags;
    if (f < 0) return L"unknown feature (sticky, filter, toggle, mouse)";
    flags = feature_flags(f, FALSE, 0);
    feature_flags(f, TRUE, on ? flags | 1 : flags & ~1u);
    access_apply();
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
