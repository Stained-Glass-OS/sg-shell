/* sg-control -- Settings > Ease of Access, Privacy, Update & Security.
 *
 * Ease of Access is SystemParametersInfo and the Accessibility keys, as on
 * Windows. Privacy keeps Windows' ConsentStore values: the device switch in
 * HKLM (an administrator's, written by the elevated copy of this program)
 * and the per-user switches in HKCU -- voice typing (sg-dictate) does not
 * listen when either says Deny. Windows Update is sg-session's staged
 * updates: apt's list of what is pending (sg-settingsctl), a check through
 * sg-admind, the installation at the next restart.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#define COBJMACROS
#include "settings.h"
#include "restore.h"
#include <sapi.h>

/* ---- Ease of Access --------------------------------------------------------------------------- */
static const WCHAR ACCESS[] = L"Software\\Microsoft\\Accessibility";
static const WCHAR PERSONALIZE[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
enum {
    CMD_TEXTSIZE = CMD_PAGE_FIRST + 1, CMD_ANIM, CMD_TRANSP, CMD_SCROLLBARS, CMD_STICKY, CMD_TOGGLE, CMD_FILTER,
    CMD_UNDERLINE, CMD_PRTSC, CMD_CURSOR, CMD_TRAILS, CMD_APPLYTEXT, CMD_CARETWIDTH, CMD_CARETBLINK,
    CMD_MAG_ON, CMD_MAG_ZOOM, CMD_MAG_INC, CMD_MAG_START, CMD_MAG_INVERT, CMD_MAG_VIEW, CMD_MAG_FMOUSE,
    CMD_MAG_FFOCUS, CMD_MAG_FCARET, CMD_OSK,
    CMD_NAR_ON, CMD_NAR_KEY, CMD_NAR_START, CMD_NAR_VOICE, CMD_NAR_SPEED, CMD_NAR_PITCH, CMD_NAR_VOLUME,
    CMD_NAR_CHARS, CMD_NAR_WORDS,
    CMD_HC_ON, CMD_HC_THEME, CMD_HC_APPLY, CMD_HC_KEY,
    CMD_MK_ON, CMD_MK_NUMLOCK,
};

void set_build_eoa_display(void)
{
    BOOL anim = TRUE;
    int y = st_title(L"Display");
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &anim, 0);
    y = st_head(y, L"Make text bigger");
    st_slider(&y, L"Drag the slider until the sample text is easy to read", 100, 225,
              (int)reg_dword(HKEY_CURRENT_USER, ACCESS, L"TextScaleFactor", 100), CMD_TEXTSIZE);
    st_button(&y, L"Apply", CMD_APPLYTEXT);
    y = st_head(y, L"Simplify and personalize Stained Glass");
    st_toggle(&y, L"Show animations", anim, CMD_ANIM);
    st_toggle(&y, L"Show transparency", reg_dword(HKEY_CURRENT_USER, PERSONALIZE, L"EnableTransparency", 1) != 0, CMD_TRANSP);
    st_toggle(&y, L"Automatically hide scroll bars",
              reg_dword(HKEY_CURRENT_USER, L"Control Panel\\Accessibility", L"DynamicScrollbars", 0) != 0, CMD_SCROLLBARS);
}

/* ---- Ease of Access > Text cursor: its thickness (SPI_SETCARETWIDTH, which
 * edit and rich edit controls draw, wine-sg 9365) and its blink rate
 * (SetCaretBlinkTime, Control Panel\Desktop CursorBlinkRate; the slider's
 * right end: no blinking) --------------------------------------------------------------------- */
#define BLINK_STEPS 10
static int blink_pos(UINT ms) { return ms == INFINITE || ms == (UINT)-1 ? BLINK_STEPS : ms >= 1200 ? 0 : (int)(1200 - ms) / 100; }
static UINT blink_ms(int pos) { return pos >= BLINK_STEPS ? (UINT)-1 : (UINT)(1200 - pos * 100); }

void set_build_eoa_textcursor(void)
{
    DWORD width = 1;
    int y = st_title(L"Text cursor");
    SystemParametersInfoW(SPI_GETCARETWIDTH, 0, &width, 0);
    y = st_head(y, L"Change text cursor thickness");
    st_slider(&y, L"Text cursor thickness", 1, 20, width ? (int)width : 1, CMD_CARETWIDTH);
    y = st_para(y - S(6), L"Text boxes use the new thickness the next time you click in them.");
    y = st_head(y, L"Cursor blink rate");
    st_slider(&y, L"Slower to faster; at the right end, no blinking", 0, BLINK_STEPS, blink_pos(GetCaretBlinkTime()), CMD_CARETBLINK);
}

/* ---- Ease of Access > Magnifier (sg-shell's magnify.exe) and the On-Screen Keyboard ----------- */
static const WCHAR MAGKEY[] = L"Software\\Microsoft\\ScreenMagnifier";
static const WCHAR RUNKEY[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const DWORD MAG_ZOOMS[] = { 100, 125, 150, 200, 250, 300, 400, 500, 600, 800, 1000, 1200, 1600 };
static const DWORD MAG_INCS[] = { 25, 50, 100, 150, 200, 400 };
static const DWORD MAG_VIEWS[] = { 2, 1, 3 };  /* Docked, Full screen, Lens: MagnificationMode */

static HWND magnifier_window(void) { return FindWindowW(L"SgMagnifier", NULL); }

/* a running Magnifier takes the command (and reads its settings again) */
static void magnifier_run(const WCHAR *args)
{
    ShellExecuteW(NULL, NULL, L"magnify.exe", args, NULL, SW_SHOWNORMAL);
}

static void magnifier_reload(void)
{
    if (magnifier_window()) magnifier_run(L"/reload");
}

static BOOL run_value(const WCHAR *name)
{
    HKEY k;
    BOOL ret = FALSE;
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, RUNKEY, 0, KEY_QUERY_VALUE, &k))
    {
        ret = !RegQueryValueExW(k, name, NULL, NULL, NULL, NULL);
        RegCloseKey(k);
    }
    return ret;
}

void set_build_eoa_magnifier(void)
{
    static const WCHAR *views[] = { L"Docked", L"Full screen", L"Lens" };
    static WCHAR zoom_text[ARRAYSIZE(MAG_ZOOMS)][8], inc_text[ARRAYSIZE(MAG_INCS)][8];
    const WCHAR *zooms[ARRAYSIZE(MAG_ZOOMS)], *incs[ARRAYSIZE(MAG_INCS)];
    DWORD zoom = reg_dword(HKEY_CURRENT_USER, MAGKEY, L"Magnification", 200);
    DWORD inc = reg_dword(HKEY_CURRENT_USER, MAGKEY, L"ZoomIncrement", 100);
    DWORD mode = reg_dword(HKEY_CURRENT_USER, MAGKEY, L"MagnificationMode", 1);
    int i, zsel = 3, isel = 2, vsel = 1;
    int y = st_title(L"Magnifier");

    for (i = 0; i < (int)ARRAYSIZE(MAG_ZOOMS); i++)
    {
        _snwprintf(zoom_text[i], 8, L"%lu%%", (unsigned long)MAG_ZOOMS[i]);
        zooms[i] = zoom_text[i];
        if (MAG_ZOOMS[i] == zoom) zsel = i;
    }
    for (i = 0; i < (int)ARRAYSIZE(MAG_INCS); i++)
    {
        _snwprintf(inc_text[i], 8, L"%lu%%", (unsigned long)MAG_INCS[i]);
        incs[i] = inc_text[i];
        if (MAG_INCS[i] == inc) isel = i;
    }
    for (i = 0; i < 3; i++) if (MAG_VIEWS[i] == mode) vsel = i;
    y = st_para(y, L"Magnifier makes part or all of your screen bigger so you can see words and images better.");
    y = st_head(y, L"Use Magnifier");
    st_toggle(&y, L"Turn on Magnifier", magnifier_window() != NULL, CMD_MAG_ON);
    y = st_para(y - S(6), L"Press the Start key + Plus (+) to turn on Magnifier. Press the Start key + Esc to turn it off.");
    st_combo(&y, L"Change zoom level", zooms, ARRAYSIZE(MAG_ZOOMS), zsel, CMD_MAG_ZOOM);
    st_combo(&y, L"Change zoom increments", incs, ARRAYSIZE(MAG_INCS), isel, CMD_MAG_INC);
    st_toggle(&y, L"Start Magnifier after sign-in", run_value(L"Magnifier"), CMD_MAG_START);
    st_toggle(&y, L"Invert colors (Ctrl + Alt + I)", reg_dword(HKEY_CURRENT_USER, MAGKEY, L"Invert", 0) != 0, CMD_MAG_INVERT);
    y = st_head(y, L"Change Magnifier view");
    st_combo(&y, L"Choose a view", views, 3, vsel, CMD_MAG_VIEW);
    y = st_para(y - S(6), L"Full screen: Ctrl + Alt + F. Lens: Ctrl + Alt + L. Docked: Ctrl + Alt + D.");
    y = st_head(y, L"Have Magnifier follow");
    st_checkbox(&y, L"The mouse pointer", reg_dword(HKEY_CURRENT_USER, MAGKEY, L"FollowMouse", 1) != 0, CMD_MAG_FMOUSE);
    st_checkbox(&y, L"The keyboard focus", reg_dword(HKEY_CURRENT_USER, MAGKEY, L"FollowFocus", 1) != 0, CMD_MAG_FFOCUS);
    st_checkbox(&y, L"The text cursor", reg_dword(HKEY_CURRENT_USER, MAGKEY, L"FollowCaret", 1) != 0, CMD_MAG_FCARET);
}

static BOOL set_cmd_magnifier(int id, int code, HWND ctl, BOOL on)
{
    int i;
    switch (id) {
    case CMD_MAG_ON:
        if (on && !magnifier_window()) magnifier_run(NULL);
        else if (!on && magnifier_window()) PostMessageW(magnifier_window(), WM_CLOSE, 0, 0);
        return TRUE;
    case CMD_MAG_ZOOM:
        if (code == CBN_SELCHANGE && (i = (int)SendMessageW(ctl, CB_GETCURSEL, 0, 0)) >= 0) {
            reg_set_dword(HKEY_CURRENT_USER, MAGKEY, L"Magnification", MAG_ZOOMS[i]);
            magnifier_reload();
        }
        return TRUE;
    case CMD_MAG_INC:
        if (code == CBN_SELCHANGE && (i = (int)SendMessageW(ctl, CB_GETCURSEL, 0, 0)) >= 0) {
            reg_set_dword(HKEY_CURRENT_USER, MAGKEY, L"ZoomIncrement", MAG_INCS[i]);
            magnifier_reload();
        }
        return TRUE;
    case CMD_MAG_VIEW:
        if (code == CBN_SELCHANGE && (i = (int)SendMessageW(ctl, CB_GETCURSEL, 0, 0)) >= 0) {
            reg_set_dword(HKEY_CURRENT_USER, MAGKEY, L"MagnificationMode", MAG_VIEWS[i]);
            magnifier_reload();
        }
        return TRUE;
    case CMD_MAG_START:
    {
        HKEY k;
        if (!RegCreateKeyExW(HKEY_CURRENT_USER, RUNKEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL)) {
            if (on) RegSetValueExW(k, L"Magnifier", 0, REG_SZ, (const BYTE *)L"magnify.exe", sizeof(L"magnify.exe"));
            else RegDeleteValueW(k, L"Magnifier");
            RegCloseKey(k);
        }
        return TRUE;
    }
    case CMD_MAG_INVERT: reg_set_dword(HKEY_CURRENT_USER, MAGKEY, L"Invert", on); magnifier_reload(); return TRUE;
    case CMD_MAG_FMOUSE: reg_set_dword(HKEY_CURRENT_USER, MAGKEY, L"FollowMouse", on); magnifier_reload(); return TRUE;
    case CMD_MAG_FFOCUS: reg_set_dword(HKEY_CURRENT_USER, MAGKEY, L"FollowFocus", on); magnifier_reload(); return TRUE;
    case CMD_MAG_FCARET: reg_set_dword(HKEY_CURRENT_USER, MAGKEY, L"FollowCaret", on); magnifier_reload(); return TRUE;
    case CMD_OSK:
    {
        HWND osk = FindWindowW(L"OSKMainClass", NULL);
        if (on && !osk) ShellExecuteW(NULL, NULL, L"osk.exe", NULL, NULL, SW_SHOWNORMAL);
        else if (!on && osk) PostMessageW(osk, WM_CLOSE, 0, 0);
        return TRUE;
    }
    }
    return FALSE;
}

/* ---- Ease of Access > Narrator (sg-shell's narrator.exe) ------------------------------------- */
static const WCHAR NARKEY[] = L"Software\\Microsoft\\Narrator";
static WCHAR g_voice_ids[16][256];
static int g_nvoices;
static WCHAR g_default_voice[256];

static HWND narrator_window(void) { return FindWindowW(L"SgNarrator", NULL); }

static void narrator_reload(void)
{
    if (narrator_window()) ShellExecuteW(NULL, NULL, L"narrator.exe", L"/reload", NULL, SW_SHOWNORMAL);
}

/* the installed SAPI voices: ids into g_voice_ids, names into NAMES */
static int narrator_voices(WCHAR names[16][128])
{
    ISpObjectTokenCategory *cat = NULL;
    IEnumSpObjectTokens *en = NULL;
    ISpObjectToken *tok;
    g_nvoices = 0;
    if (FAILED(CoCreateInstance(&CLSID_SpObjectTokenCategory, NULL, CLSCTX_ALL, &IID_ISpObjectTokenCategory, (void **)&cat)))
        return 0;
    if (SUCCEEDED(ISpObjectTokenCategory_SetId(cat, SPCAT_VOICES, FALSE)) &&
        SUCCEEDED(ISpObjectTokenCategory_EnumTokens(cat, NULL, NULL, &en)))
    {
        WCHAR *def = NULL;
        if (SUCCEEDED(ISpObjectTokenCategory_GetDefaultTokenId(cat, &def)) && def)
        {
            lstrcpynW(g_default_voice, def, ARRAYSIZE(g_default_voice));
            CoTaskMemFree(def);
        }
        while (g_nvoices < 16 && IEnumSpObjectTokens_Next(en, 1, &tok, NULL) == S_OK)
        {
            WCHAR *id = NULL, *name = NULL;
            if (SUCCEEDED(ISpObjectToken_GetId(tok, &id)) && id)
            {
                lstrcpynW(g_voice_ids[g_nvoices], id, 256);
                if (FAILED(ISpObjectToken_GetStringValue(tok, NULL, &name)) || !name)
                {
                    const WCHAR *slash = wcsrchr(id, '\\');
                    lstrcpynW(names[g_nvoices], slash ? slash + 1 : id, 128);
                }
                else lstrcpynW(names[g_nvoices], name, 128);
                g_nvoices++;
            }
            CoTaskMemFree(id);
            CoTaskMemFree(name);
            ISpObjectToken_Release(tok);
        }
        IEnumSpObjectTokens_Release(en);
    }
    ISpObjectTokenCategory_Release(cat);
    return g_nvoices;
}

void set_build_eoa_narrator(void)
{
    static WCHAR names[16][128];
    const WCHAR *items[16];
    WCHAR cur[256] = L"";
    int i, n, sel = 0;
    int y = st_title(L"Narrator");
    y = st_para(y, L"Narrator is a screen reader that describes what is on your screen: it reads the item that has the "
                   L"keyboard focus, the windows you switch to and what you type.");
    y = st_head(y, L"Use Narrator");
    st_toggle(&y, L"Turn on Narrator", narrator_window() != NULL, CMD_NAR_ON);
    st_checkbox(&y, L"Allow the shortcut key to start Narrator",
                reg_dword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Narrator\\NoRoam", L"WinEnterLaunchEnabled", 1) != 0,
                CMD_NAR_KEY);
    y = st_para(y - S(6), L"Press the Start key + Ctrl + Enter to turn Narrator on and off. Insert is the Narrator key: "
                          L"Insert + F1 lists its commands, Ctrl stops it reading.");
    st_toggle(&y, L"Start Narrator after sign-in", run_value(L"Narrator"), CMD_NAR_START);
    y = st_head(y, L"Personalize Narrator's voice");
    n = narrator_voices(names);
    reg_sz(HKEY_CURRENT_USER, NARKEY, L"SpeechVoice", cur, ARRAYSIZE(cur));
    if (!cur[0]) lstrcpynW(cur, g_default_voice, ARRAYSIZE(cur));   /* SAPI's default voice, the language's */
    for (i = 0; i < n; i++)
    {
        items[i] = names[i];
        if (cur[0] && (!lstrcmpiW(cur, g_voice_ids[i]) ||
                       (wcsrchr(cur, '\\') && wcsrchr(g_voice_ids[i], '\\') &&
                        !lstrcmpiW(wcsrchr(cur, '\\'), wcsrchr(g_voice_ids[i], '\\')))))
            sel = i;
    }
    if (n) st_combo(&y, L"Choose a voice", items, n, sel, CMD_NAR_VOICE);
    else y = st_text(y, L"No voices are installed.");
    st_slider(&y, L"Change voice speed", 0, 20, (int)reg_dword(HKEY_CURRENT_USER, NARKEY, L"SpeechSpeed", 10), CMD_NAR_SPEED);
    st_slider(&y, L"Change voice pitch", 0, 20, (int)reg_dword(HKEY_CURRENT_USER, NARKEY, L"SpeechPitch", 10), CMD_NAR_PITCH);
    st_slider(&y, L"Change voice volume", 0, 100, (int)reg_dword(HKEY_CURRENT_USER, NARKEY, L"SpeechVolume", 100), CMD_NAR_VOLUME);
    y = st_head(y, L"Change what you hear when typing");
    st_checkbox(&y, L"Hear letters, numbers, and punctuation as you type",
                reg_dword(HKEY_CURRENT_USER, NARKEY, L"EchoChars", 1) != 0, CMD_NAR_CHARS);
    st_checkbox(&y, L"Hear words as you type", reg_dword(HKEY_CURRENT_USER, NARKEY, L"EchoWords", 1) != 0, CMD_NAR_WORDS);
}

static BOOL set_cmd_narrator(int id, int code, HWND ctl, BOOL on)
{
    int i;
    switch (id) {
    case CMD_NAR_ON:
        if (on && !narrator_window()) ShellExecuteW(NULL, NULL, L"narrator.exe", NULL, NULL, SW_SHOWNORMAL);
        else if (!on && narrator_window()) PostMessageW(narrator_window(), WM_CLOSE, 0, 0);
        return TRUE;
    case CMD_NAR_KEY:
        reg_set_dword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Narrator\\NoRoam", L"WinEnterLaunchEnabled", on);
        return TRUE;
    case CMD_NAR_START:
    {
        HKEY k;
        if (!RegCreateKeyExW(HKEY_CURRENT_USER, RUNKEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL)) {
            if (on) RegSetValueExW(k, L"Narrator", 0, REG_SZ, (const BYTE *)L"narrator.exe", sizeof(L"narrator.exe"));
            else RegDeleteValueW(k, L"Narrator");
            RegCloseKey(k);
        }
        return TRUE;
    }
    case CMD_NAR_VOICE:
        if (code == CBN_SELCHANGE && (i = (int)SendMessageW(ctl, CB_GETCURSEL, 0, 0)) >= 0 && i < g_nvoices) {
            reg_set_sz(HKEY_CURRENT_USER, NARKEY, L"SpeechVoice", g_voice_ids[i]);
            narrator_reload();
        }
        return TRUE;
    case CMD_NAR_SPEED: case CMD_NAR_PITCH: case CMD_NAR_VOLUME:
        if (code == (PG_SCROLL_CODE | TB_ENDTRACK)) {
            reg_set_dword(HKEY_CURRENT_USER, NARKEY, id == CMD_NAR_SPEED ? L"SpeechSpeed" : id == CMD_NAR_PITCH ? L"SpeechPitch" :
                          L"SpeechVolume", (DWORD)SendMessageW(ctl, TBM_GETPOS, 0, 0));
            narrator_reload();
        }
        return TRUE;
    case CMD_NAR_CHARS: reg_set_dword(HKEY_CURRENT_USER, NARKEY, L"EchoChars", on); narrator_reload(); return TRUE;
    case CMD_NAR_WORDS: reg_set_dword(HKEY_CURRENT_USER, NARKEY, L"EchoWords", on); narrator_reload(); return TRUE;
    }
    return FALSE;
}

/* ---- Ease of Access > High contrast (contrast.c) --------------------------------------------- */
void set_build_eoa_contrast(void)
{
    const WCHAR *names[8];
    HIGHCONTRASTW hc = { sizeof(hc) };
    int i, n = contrast_scheme_count();
    int y = st_title(L"High contrast");
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
    y = st_para(y, L"High contrast themes use a few distinct colours, to make text and apps easier to see.");
    y = st_head(y, L"Use high contrast");
    st_toggle(&y, L"Turn on high contrast", contrast_on(), CMD_HC_ON);
    st_checkbox(&y, L"Allow the shortcut key to start high contrast", (hc.dwFlags & HCF_HOTKEYACTIVE) != 0, CMD_HC_KEY);
    y = st_para(y - S(6), L"Press left Alt + left Shift + Print Screen to turn high contrast on and off.");
    for (i = 0; i < n && i < 8; i++) names[i] = contrast_scheme_name(i);
    st_combo(&y, L"Choose a theme", names, n, contrast_current_scheme(), CMD_HC_THEME);
    st_button(&y, L"Apply", CMD_HC_APPLY);
}

static BOOL set_cmd_contrast(int id, int code, HWND ctl, BOOL on)
{
    (void)code;
    switch (id) {
    case CMD_HC_ON:
    {
        HWND combo = GetDlgItem(g_page, CMD_HC_THEME);
        contrast_set(on, combo ? (int)SendMessageW(combo, CB_GETCURSEL, 0, 0) : -1);
        return TRUE;
    }
    case CMD_HC_APPLY:
    {
        HWND combo = GetDlgItem(g_page, CMD_HC_THEME), tog = GetDlgItem(g_page, CMD_HC_ON);
        contrast_set(TRUE, combo ? (int)SendMessageW(combo, CB_GETCURSEL, 0, 0) : -1);
        if (tog) SendMessageW(tog, BM_SETCHECK, BST_CHECKED, 0);
        return TRUE;
    }
    case CMD_HC_THEME: return TRUE;
    case CMD_HC_KEY:
    {
        HIGHCONTRASTW hc = { sizeof(hc) };
        SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
        hc.dwFlags = on ? hc.dwFlags | HCF_HOTKEYACTIVE : hc.dwFlags & ~HCF_HOTKEYACTIVE;
        hc.lpszDefaultScheme = NULL;
        SystemParametersInfoW(SPI_SETHIGHCONTRAST, sizeof(hc), &hc, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
        (void)ctl;
        return TRUE;
    }
    }
    return FALSE;
}

void set_build_eoa_keyboard(void)
{
    STICKYKEYS sk = { sizeof(sk) };
    TOGGLEKEYS tk = { sizeof(tk) };
    FILTERKEYS fk = { sizeof(fk) };
    BOOL cues = FALSE;
    int y = st_title(L"Keyboard");
    SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof(sk), &sk, 0);
    SystemParametersInfoW(SPI_GETTOGGLEKEYS, sizeof(tk), &tk, 0);
    SystemParametersInfoW(SPI_GETFILTERKEYS, sizeof(fk), &fk, 0);
    SystemParametersInfoW(SPI_GETKEYBOARDCUES, 0, &cues, 0);
    y = st_head(y, L"Use the On-Screen Keyboard");
    st_toggle(&y, L"Turns on the On-Screen Keyboard", FindWindowW(L"OSKMainClass", NULL) != NULL, CMD_OSK);
    y = st_para(y - S(6), L"Press the Start key + Ctrl + O to turn the On-Screen Keyboard on or off.");
    y = st_head(y, L"Use Sticky Keys");
    st_toggle(&y, L"Press one key at a time for keyboard shortcuts", (sk.dwFlags & SKF_STICKYKEYSON) != 0, CMD_STICKY);
    y = st_head(y, L"Use Toggle Keys");
    st_toggle(&y, L"Play a sound whenever you press Caps Lock, Num Lock, or Scroll Lock", (tk.dwFlags & TKF_TOGGLEKEYSON) != 0, CMD_TOGGLE);
    y = st_head(y, L"Use Filter Keys");
    st_toggle(&y, L"Ignore brief or repeated keystrokes and change keyboard repeat rates", (fk.dwFlags & FKF_FILTERKEYSON) != 0, CMD_FILTER);
    y = st_head(y, L"Make it easier to use keyboard shortcuts");
    st_toggle(&y, L"Underline access keys when available", cues, CMD_UNDERLINE);
    y = st_head(y, L"Print Screen shortcut");
    st_toggle(&y, L"Use the PrtScn button to open screen snipping",
              reg_dword(HKEY_CURRENT_USER, L"Control Panel\\Keyboard", L"PrintScreenKeyForSnippingEnabled", 1) != 0, CMD_PRTSC);
}

void set_build_eoa_mouse(void)
{
    UINT trails = 0;
    int y = st_title(L"Mouse pointer");
    SystemParametersInfoW(SPI_GETMOUSETRAILS, 0, &trails, 0);
    y = st_head(y, L"Change pointer size");
    st_slider(&y, NULL, 1, 15, ((int)reg_dword(HKEY_CURRENT_USER, L"Control Panel\\Cursors", L"CursorBaseSize", 32) - 16) / 16, CMD_CURSOR);
    y = st_para(y - S(6), L"Programs use the new size the next time they start.");
    y = st_head(y, L"Pointer trails");
    st_toggle(&y, L"Show pointer trails", trails > 1, CMD_TRAILS);
    {
        /* Mouse Keys act in the compositor (access.c): the keypad moves the pointer */
        MOUSEKEYS mk = { sizeof(mk) };
        SystemParametersInfoW(SPI_GETMOUSEKEYS, sizeof(mk), &mk, 0);
        y = st_head(y, L"Control your mouse with a keypad");
        st_toggle(&y, L"Turn on Mouse Keys to use the numeric keypad to move the mouse pointer",
                  (mk.dwFlags & MKF_MOUSEKEYSON) != 0, CMD_MK_ON);
        y = st_para(y - S(6), L"Press left Alt + left Shift + Num Lock to turn Mouse Keys on and off. 5 clicks, + double-clicks, "
                              L"0 holds the button down and . lets it go; / chooses the left button and - the right.");
        st_checkbox(&y, L"Only use Mouse Keys when Num Lock is on", (mk.dwFlags & MKF_REPLACENUMBERS) != 0, CMD_MK_NUMLOCK);
    }
}

/* "Make text bigger", as Windows 10 does it for Win32 programs: the system's
 * fonts -- title bars, menus, message boxes, status bars, tooltips, icon
 * labels (SPI_SETNONCLIENTMETRICS, SPI_SETICONTITLELOGFONT) -- at the factor,
 * from their size at 100% (kept in HKCU\Software\Stained Glass\TextScale the
 * first time, so going back to 100% gives them back exactly); UWP programs
 * read TextScaleFactor itself (windows.ui UISettings). Not the display scale. */
static void text_scale_apply(DWORD old_pct, DWORD pct)
{
    static const WCHAR KEY[] = L"Software\\Stained Glass\\TextScale";
    static const WCHAR *names[6] = { L"Caption", L"SmCaption", L"Menu", L"Status", L"Message", L"IconTitle" };
    NONCLIENTMETRICSW ncm;
    LOGFONTW icon;
    LOGFONTW *fonts[6];
    int i;
#ifdef SG_MUTANT_TEXTSCALE_REG_ONLY
    return;
#endif
    if (old_pct < 100 || old_pct > 225) old_pct = 100;
    if (pct < 100 || pct > 225 || pct == old_pct) return;
    ncm.cbSize = sizeof(ncm);
    if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0) ||
        !SystemParametersInfoW(SPI_GETICONTITLELOGFONT, sizeof(icon), &icon, 0)) return;
    fonts[0] = &ncm.lfCaptionFont; fonts[1] = &ncm.lfSmCaptionFont; fonts[2] = &ncm.lfMenuFont;
    fonts[3] = &ncm.lfStatusFont; fonts[4] = &ncm.lfMessageFont; fonts[5] = &icon;
    for (i = 0; i < 6; i++) {
        /* the size at 100%: kept, or worked back from now (first change) */
        LONG base = (LONG)reg_dword(HKEY_CURRENT_USER, KEY, names[i], 0);
        if (!base) {
            base = MulDiv(fonts[i]->lfHeight, 100, (int)old_pct);
            reg_set_dword(HKEY_CURRENT_USER, KEY, names[i], (DWORD)base);
        }
        fonts[i]->lfHeight = MulDiv(base, (int)pct, 100);
        fonts[i]->lfWidth = 0;
    }
    SystemParametersInfoW(SPI_SETICONTITLELOGFONT, sizeof(icon), &icon, SPIF_UPDATEINIFILE);
    SystemParametersInfoW(SPI_SETNONCLIENTMETRICS, sizeof(ncm), &ncm, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

const WCHAR *eoa_set_text_size(DWORD pct)
{
    DWORD_PTR r;
    if (pct < 100 || pct > 225) return L"the text size is 100 to 225 (percent)";
    text_scale_apply(reg_dword(HKEY_CURRENT_USER, ACCESS, L"TextScaleFactor", 100), pct);
    if (!reg_set_dword(HKEY_CURRENT_USER, ACCESS, L"TextScaleFactor", pct)) return L"the setting could not be saved";
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"WindowMetrics", SMTO_ABORTIFHUNG, 2000, &r);
    return NULL;
}

const WCHAR *eoa_set_caret_width(DWORD px)
{
    if (px < 1 || px > 20) return L"the text cursor is 1 to 20 pixels thick";
    return SystemParametersInfoW(SPI_SETCARETWIDTH, 0, (void *)(DWORD_PTR)px, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)
               ? NULL : L"the setting could not be saved";
}

BOOL set_cmd_eoa(int id, int code, HWND ctl)
{
    const UINT F = SPIF_UPDATEINIFILE | SPIF_SENDCHANGE;
    BOOL on = st_checked(ctl);
    if (set_cmd_magnifier(id, code, ctl, on)) return TRUE;
    if (set_cmd_narrator(id, code, ctl, on)) return TRUE;
    if (set_cmd_contrast(id, code, ctl, on)) return TRUE;
    switch (id) {
    case CMD_TEXTSIZE: return TRUE;
    case CMD_APPLYTEXT: {
        HWND s = GetDlgItem(g_page, CMD_TEXTSIZE);
        DWORD_PTR r;
        if (s) {
            DWORD pct = (DWORD)SendMessageW(s, TBM_GETPOS, 0, 0);
            text_scale_apply(reg_dword(HKEY_CURRENT_USER, ACCESS, L"TextScaleFactor", 100), pct);
            reg_set_dword(HKEY_CURRENT_USER, ACCESS, L"TextScaleFactor", pct);
        }
        SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"WindowMetrics", SMTO_ABORTIFHUNG, 2000, &r);
        st_status(L"Some apps won't show the new text size until you close and open them again.");
        return TRUE;
    }
    /* as Personalization's switches: the compositor's effects and the taskbar
     * follow at once (it wrote the setting alone: nothing changed until restarted) */
    case CMD_ANIM: { const WCHAR *e = effects_set(L"animations", on); if (e) st_status(e); return TRUE; }
    case CMD_TRANSP: { const WCHAR *e = effects_set(L"transparency", on); if (e) st_status(e); return TRUE; }
    case CMD_CARETWIDTH:
        if (code == (PG_SCROLL_CODE | TB_ENDTRACK))
            SystemParametersInfoW(SPI_SETCARETWIDTH, 0, (void *)(INT_PTR)SendMessageW(ctl, TBM_GETPOS, 0, 0), F);
        return TRUE;
    case CMD_CARETBLINK:
        if (code == (PG_SCROLL_CODE | TB_ENDTRACK)) {
            UINT ms = blink_ms((int)SendMessageW(ctl, TBM_GETPOS, 0, 0));
            WCHAR v[16];
            DWORD_PTR r;
            SetCaretBlinkTime(ms);
            swprintf(v, ARRAYSIZE(v), L"%d", ms == (UINT)-1 ? -1 : (int)ms);
            RegSetKeyValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"CursorBlinkRate", REG_SZ, v, (lstrlenW(v) + 1) * sizeof(WCHAR));
            SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"WindowMetrics", SMTO_ABORTIFHUNG, 2000, &r);
        }
        return TRUE;
    case CMD_SCROLLBARS: reg_set_dword(HKEY_CURRENT_USER, L"Control Panel\\Accessibility", L"DynamicScrollbars", on); return TRUE;
    case CMD_STICKY: {
        STICKYKEYS sk = { sizeof(sk) };
        SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof(sk), &sk, 0);
        sk.dwFlags = on ? sk.dwFlags | SKF_STICKYKEYSON : sk.dwFlags & ~SKF_STICKYKEYSON;
        SystemParametersInfoW(SPI_SETSTICKYKEYS, sizeof(sk), &sk, F);
        access_apply();   /* the compositor: Sticky/Filter/Toggle Keys act on every program */
        return TRUE;
    }
    case CMD_TOGGLE: {
        TOGGLEKEYS tk = { sizeof(tk) };
        SystemParametersInfoW(SPI_GETTOGGLEKEYS, sizeof(tk), &tk, 0);
        tk.dwFlags = on ? tk.dwFlags | TKF_TOGGLEKEYSON : tk.dwFlags & ~TKF_TOGGLEKEYSON;
        SystemParametersInfoW(SPI_SETTOGGLEKEYS, sizeof(tk), &tk, F);
        access_apply();   /* the compositor: Sticky/Filter/Toggle Keys act on every program */
        return TRUE;
    }
    case CMD_FILTER: {
        FILTERKEYS fk = { sizeof(fk) };
        SystemParametersInfoW(SPI_GETFILTERKEYS, sizeof(fk), &fk, 0);
        fk.dwFlags = on ? fk.dwFlags | FKF_FILTERKEYSON : fk.dwFlags & ~FKF_FILTERKEYSON;
        SystemParametersInfoW(SPI_SETFILTERKEYS, sizeof(fk), &fk, F);
        access_apply();   /* the compositor: Sticky/Filter/Toggle Keys act on every program */
        return TRUE;
    }
    case CMD_UNDERLINE: SystemParametersInfoW(SPI_SETKEYBOARDCUES, 0, (void *)(INT_PTR)on, F); return TRUE;
    case CMD_PRTSC: reg_set_dword(HKEY_CURRENT_USER, L"Control Panel\\Keyboard", L"PrintScreenKeyForSnippingEnabled", on); return TRUE;
    case CMD_CURSOR:
        if (code == (PG_SCROLL_CODE | TB_ENDTRACK)) {
            reg_set_dword(HKEY_CURRENT_USER, L"Control Panel\\Cursors", L"CursorBaseSize", 16 + 16 * (DWORD)SendMessageW(ctl, TBM_GETPOS, 0, 0));
            SystemParametersInfoW(SPI_SETCURSORS, 0, NULL, F);
        }
        return TRUE;
    case CMD_TRAILS: SystemParametersInfoW(SPI_SETMOUSETRAILS, on ? 7 : 0, NULL, F); return TRUE;
    case CMD_MK_ON: case CMD_MK_NUMLOCK: {
        MOUSEKEYS mk = { sizeof(mk) };
        DWORD bit = id == CMD_MK_ON ? MKF_MOUSEKEYSON : MKF_REPLACENUMBERS;
        SystemParametersInfoW(SPI_GETMOUSEKEYS, sizeof(mk), &mk, 0);
        mk.dwFlags = on ? mk.dwFlags | bit : mk.dwFlags & ~bit;
        SystemParametersInfoW(SPI_SETMOUSEKEYS, sizeof(mk), &mk, F);
        access_apply();
        return TRUE;
    }
    }
    return FALSE;
}

/* ---- Privacy ---------------------------------------------------------------------------------- */
#define CONSENT L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\"
enum { CMD_DEVICE = SHIELD_ID(CMD_PAGE_FIRST + 1), CMD_APPS = CMD_PAGE_FIRST + 2, CMD_DESKTOP = CMD_PAGE_FIRST + 3,
       CMD_ADID = CMD_PAGE_FIRST + 4, CMD_LANGLIST = CMD_PAGE_FIRST + 5, CMD_TRACK = CMD_PAGE_FIRST + 6,
       CMD_SUGGEST = CMD_PAGE_FIRST + 7 };
static const WCHAR *g_cap;      /* the page's capability: microphone, webcam, location */

static BOOL consent(HKEY root, const WCHAR *cap, const WCHAR *sub)
{
    WCHAR key[300], v[16] = L"";
    _snwprintf(key, ARRAYSIZE(key), CONSENT L"%ls%ls%ls", cap, sub ? L"\\" : L"", sub ? sub : L"");
    reg_sz(root, key, L"Value", v, ARRAYSIZE(v));
    return lstrcmpiW(v, L"Deny") != 0;
}

static void set_consent(HKEY root, const WCHAR *cap, const WCHAR *sub, BOOL allow)
{
    WCHAR key[300];
    _snwprintf(key, ARRAYSIZE(key), CONSENT L"%ls%ls%ls", cap, sub ? L"\\" : L"", sub ? sub : L"");
    reg_set_sz(root, key, L"Value", allow ? L"Allow" : L"Deny");
}

/* what voice typing and Sound ask: may a desktop program use the microphone? */
BOOL privacy_mic_allowed(void)
{
    return consent(HKEY_LOCAL_MACHINE, L"microphone", NULL) && consent(HKEY_CURRENT_USER, L"microphone", NULL) &&
           consent(HKEY_CURRENT_USER, L"microphone", L"NonPackaged");
}

/* /admin consent CAP on|off: the device-wide switch, by the elevated copy */
int privacy_admin_consent(const WCHAR *cap, const WCHAR *v)
{
    if (lstrcmpW(cap, L"microphone") && lstrcmpW(cap, L"webcam") && lstrcmpW(cap, L"location")) return 2;
    /* location: GeoClue, the Linux location service, runs only while the device's switch is on (sg-location),
     * for Linux programs too; the switch is not changed when that fails */
    if (!lstrcmpW(cap, L"location")) {
        const WCHAR *req[] = { L"location", !lstrcmpW(v, L"on") ? L"on" : L"off" };
        WCHAR msg[512];
        if (!admin_request(req, 2, msg, ARRAYSIZE(msg), 60000)) {
            message(NULL, L"Location", msg, TRUE);
            return 1;
        }
    }
    set_consent(HKEY_LOCAL_MACHINE, cap, NULL, !lstrcmpW(v, L"on"));
    return consent(HKEY_LOCAL_MACHINE, cap, NULL) == !lstrcmpW(v, L"on") ? 0 : 1;
}

static void build_capability(const WCHAR *title, const WCHAR *cap, const WCHAR *what)
{
    WCHAR line[300];
    BOOL device = consent(HKEY_LOCAL_MACHINE, cap, NULL);
    int y = st_title(title);
    HWND c;
    g_cap = cap;
    _snwprintf(line, ARRAYSIZE(line), L"Allow access to the %ls on this device", what);
    y = st_head(y, line);
    _snwprintf(line, ARRAYSIZE(line), L"%ls access for this device is %ls", title, device ? L"on" : L"off");
    y = st_text(y, line);
    st_button(&y, L"Change", CMD_DEVICE);
    _snwprintf(line, ARRAYSIZE(line), L"Allow apps to access your %ls", what);
    y = st_head(y, line);
    c = st_toggle(&y, NULL, consent(HKEY_CURRENT_USER, cap, NULL), CMD_APPS);
    EnableWindow(c, device);
    _snwprintf(line, ARRAYSIZE(line), L"Allow desktop apps to access your %ls", what);
    y = st_head(y, line);
    c = st_toggle(&y, NULL, consent(HKEY_CURRENT_USER, cap, L"NonPackaged"), CMD_DESKTOP);
    EnableWindow(c, device && consent(HKEY_CURRENT_USER, cap, NULL));
    if (!lstrcmpW(cap, L"microphone"))
        y = st_para(y, L"Voice typing (Win+H) is a desktop app: with any of these off, it does not listen.");
    if (!lstrcmpW(cap, L"location"))
        y = st_para(y, L"This PC's location comes from GeoClue, the Linux location service: from the Wi-Fi networks nearby, "
                       L"looked up in beaconDB, an open database. With access for this device off, the service does not run, "
                       L"for Linux programs either.");
}

void set_build_priv_mic(void) { build_capability(L"Microphone", L"microphone", L"microphone"); }
void set_build_priv_camera(void) { build_capability(L"Camera", L"webcam", L"camera"); }
void set_build_priv_location(void) { build_capability(L"Location", L"location", L"location"); }

void set_build_priv_general(void)
{
    int y = st_title(L"General");
    y = st_head(y, L"Change privacy options");
    st_toggle(&y, L"Let apps use advertising ID to make ads more interesting to you based on your app activity",
              reg_dword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\AdvertisingInfo", L"Enabled", 0) != 0, CMD_ADID);
    st_toggle(&y, L"Let websites provide locally relevant content by accessing my language list",
              reg_dword(HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile", L"HttpAcceptLanguageOptOut", 0) == 0, CMD_LANGLIST);
    st_toggle(&y, L"Let Stained Glass track app launches to improve Start and search results",
              reg_dword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", L"Start_TrackProgs", 1) != 0, CMD_TRACK);
    st_toggle(&y, L"Show me suggested content in the Settings app",
              reg_dword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\ContentDeliveryManager",
                        L"SubscribedContent-338393Enabled", 0) != 0, CMD_SUGGEST);
    y = st_para(y, L"Stained Glass OS sends no usage data anywhere. These switches are kept for programs that read them.");
}

BOOL set_cmd_privacy(int id, int code, HWND ctl)
{
    WCHAR args[80];
    (void)code;
    switch (id) {
    case CMD_DEVICE:
        _snwprintf(args, ARRAYSIZE(args), L"/admin consent %ls %ls", g_cap, consent(HKEY_LOCAL_MACHINE, g_cap, NULL) ? L"off" : L"on");
        if (run_elevated(args)) refresh_when_back();
        return TRUE;
    case CMD_APPS: set_consent(HKEY_CURRENT_USER, g_cap, NULL, st_checked(ctl)); refresh_page(); break;
    case CMD_DESKTOP: set_consent(HKEY_CURRENT_USER, g_cap, L"NonPackaged", st_checked(ctl)); break;
    case CMD_ADID: reg_set_dword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\AdvertisingInfo", L"Enabled", st_checked(ctl)); return TRUE;
    case CMD_LANGLIST: reg_set_dword(HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile", L"HttpAcceptLanguageOptOut", !st_checked(ctl)); return TRUE;
    case CMD_TRACK: reg_set_dword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", L"Start_TrackProgs", st_checked(ctl)); return TRUE;
    case CMD_SUGGEST:
        reg_set_dword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\ContentDeliveryManager",
                      L"SubscribedContent-338393Enabled", st_checked(ctl));
        return TRUE;
    default: return FALSE;
    }
    /* voice typing re-reads its settings when told */
    {
        HWND bar = FindWindowW(L"SgDictateBar", NULL);
        if (bar && !privacy_mic_allowed()) PostMessageW(bar, WM_CLOSE, 0, 0);
    }
    return TRUE;
}

/* ---- Windows Update ------------------------------------------------------------------------------ */
/* Check for updates needs no administrator (sg-settingsctl updates check); changing the sources does */
enum { CMD_CHECK = CMD_PAGE_FIRST + 1, CMD_RESTART = CMD_PAGE_FIRST + 2, CMD_REFRESH = CMD_PAGE_FIRST + 3,
       CMD_SOURCES = SHIELD_ID(CMD_PAGE_FIRST + 4), CMD_DOWNLOAD_METERED = CMD_PAGE_FIRST + 5,
       CMD_INSTALL = CMD_PAGE_FIRST + 6, CMD_HISTORY = CMD_PAGE_FIRST + 7 };

/* "12.5 MB", "830 KB" */
static void fmt_bytes(double b, WCHAR *out, int cch)
{
    if (b >= 1024.0 * 1024 * 1024) _snwprintf(out, cch, L"%.1f GB", b / (1024.0 * 1024 * 1024));
    else if (b >= 1024.0 * 1024) _snwprintf(out, cch, L"%.1f MB", b / (1024.0 * 1024));
    else _snwprintf(out, cch, L"%.0f KB", b / 1024.0);
}

/* the download of each update (David: "it should show the download progress
 * of each update. and when they are ready to be installed offer a reboot
 * button"): sg-update-prepare publishes it, sg-settingsctl reads it. While it
 * downloads the page re-reads only that ("updates progress") each second and
 * a half; the list of updates (apt, slower) is kept from the last full read. */
static char *g_upd_list;        /* the last full "updates" answer */
static BOOL g_upd_fast;         /* this rebuild is the timer's: progress only */
static int g_upd_watch;         /* ticks left to watch after "Check for updates" */
static BOOL g_upd_shown;        /* the page as built shows a download under way */

static BOOL upd_download(const char *prog, const WCHAR *pkg, double *size, double *done)
{
    const char *pos = NULL;
    char buf[512];
    WCHAR name[128], f[32];
    while (prog && ctl_line(prog, "DOWNLOAD", &pos, buf, sizeof(buf))) {
        ctl_field(buf, 0, name, ARRAYSIZE(name));
        if (lstrcmpW(name, pkg)) continue;
        ctl_field(buf, 1, f, ARRAYSIZE(f)); *size = _wtof(f);
        ctl_field(buf, 2, f, ARRAYSIZE(f)); *done = _wtof(f);
        return *size > 0;
    }
    return FALSE;
}

static void upd_bar(int y, double frac)
{
    int w = st_w();
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    pg_fill(st_x(), y, w, S(4), COL_RULE);
    if (frac > 0) pg_fill(st_x(), y, (int)(w * frac + 0.5), S(4), COL_LINK);
}

void set_build_update(void)
{
    struct ufacts u;
    struct hentry h[8];
    WCHAR line[400], err[256] = L"";
    BOOL ok = TRUE, staged = FALSE, downloading = FALSE, metered = FALSE, installing = FALSE, restart = FALSE;
    char installed[16] = "";
    char *ans, *prog = NULL, buf[512];
    const char *pos = NULL;
    double all = 0, here = 0;
    int y = st_title(L"Updates"), n = 0, i, nh, ninst = 0, ndone = 0;
    update_gather(&u);
    if (g_upd_fast && g_upd_list) {
        ans = g_upd_list;
        prog = ctl_run(L"updates progress", &ok, NULL, 0, 10000);
        /* the download or installation ended between the timer's look and this one: the list
         * kept from before is stale (an installation's updates are gone) -- read it all again */
        if (prog && !(ctl_line(prog, "DOWNLOADING", NULL, buf, sizeof(buf)) && !strcmp(buf, "yes")) &&
            !(ctl_line(prog, "INSTALLING", NULL, buf, sizeof(buf)) && !strcmp(buf, "yes"))) {
            free(prog);
            prog = NULL;
            g_upd_fast = FALSE;
        }
    }
    if (!g_upd_fast || !g_upd_list) {
        free(g_upd_list);
        g_upd_list = ans = ctl_run(L"updates", &ok, err, ARRAYSIZE(err), 60000);
        prog = NULL;
    }
    g_upd_fast = FALSE;
    if (!prog) prog = ans;              /* a full answer carries the progress too */
    if (prog && ctl_line(prog, "STAGED", NULL, buf, sizeof(buf))) staged = !strcmp(buf, "yes");
    if (prog && ctl_line(prog, "DOWNLOADING", NULL, buf, sizeof(buf))) downloading = !strcmp(buf, "yes");
    /* (vpn2) the last check found the network metered: the updates wait, as Windows Update's */
#ifndef SG_MUTANT_UPD_NO_METERED
    if (prog && ctl_line(prog, "METERED", NULL, buf, sizeof(buf))) metered = !strcmp(buf, "yes");
#endif
    staged = staged || u.pending;
    /* Install now (GitHub #25): under way, how the last one ended, and a restart it waits for */
    if (prog && ctl_line(prog, "INSTALLING", NULL, buf, sizeof(buf))) installing = !strcmp(buf, "yes");
    if (prog && ctl_line(prog, "INSTALLED", NULL, buf, sizeof(buf))) lstrcpynA(installed, buf, sizeof(installed));
    if (prog && ctl_line(prog, "RESTART", NULL, buf, sizeof(buf))) restart = !strcmp(buf, "yes");
    if (installing) downloading = FALSE;
    while (ans && ctl_line(ans, "UPDATE", &pos, buf, sizeof(buf))) {
        WCHAR pkg[128];
        double size, done;
        ctl_field(buf, 0, pkg, ARRAYSIZE(pkg));
        if (upd_download(prog, pkg, &size, &done)) { all += size; here += done; }
        n++;
    }
    /* Install now's own list (GitHub #43): what it installs, each one's state -- apt lists an
     * update no more once dpkg has unpacked it, so the list above empties while it installs */
    pos = NULL;
    while (installing && prog && ctl_line(prog, "INSTALL", &pos, buf, sizeof(buf))) {
        WCHAR st[16];
        ctl_field(buf, 1, st, ARRAYSIZE(st));
        ninst++;
        if (!lstrcmpW(st, L"done")) ndone++;
    }
    pos = NULL;
    if (installing) {
        WCHAR a[32], b[32];
        fmt_bytes(here, a, ARRAYSIZE(a)); fmt_bytes(all, b, ARRAYSIZE(b));
        if (all > 0 && here < all) _snwprintf(line, ARRAYSIZE(line), L"Downloading: %ls of %ls (%d%%)", a, b, (int)(here * 100 / all));
#ifndef SG_MUTANT_UPD_NO_INSTALL_PROGRESS
        /* how far, as Windows Update says it (GitHub #43: nothing showed until it was over) */
        else if (ninst) _snwprintf(line, ARRAYSIZE(line), L"Installing: %d of %d updates installed (%d%%). You can keep using your PC.",
                                   ndone, ninst, ndone * 100 / ninst);
#endif
        else lstrcpyW(line, L"You can keep using your PC while the updates are installed.");
        y = st_card(y, IC_G_UPDATE, L"Installing updates", line);
#ifndef SG_MUTANT_UPD_NO_INSTALL_PROGRESS
        /* and a bar for it, as the line says: the download, then the installation */
        if (all > 0 && here < all) { upd_bar(y, here / all); y += S(14); }
        else if (ninst) { upd_bar(y, (double)ndone / ninst); y += S(14); }
#endif
    } else if (staged) y = st_card(y, IC_G_UPDATE, L"Restart required", L"Updates are downloaded and ready. Restart to install them.");
#ifndef SG_MUTANT_UPD_NO_RESTART_AFTER
    else if (restart && !n)
        y = st_card(y, IC_G_UPDATE, L"Restart required", L"Updates are installed. Restart your PC to finish updating.");
#endif
    else if (!strcmp(installed, "failed") && n)
        y = st_card(y, IC_G_UPDATE, L"Some updates couldn't be installed", L"Try again with Install now, or restart to install them before anyone signs in.");
    else if (downloading) {
        WCHAR a[32], b[32];
        fmt_bytes(here, a, ARRAYSIZE(a)); fmt_bytes(all, b, ARRAYSIZE(b));
        if (all > 0) _snwprintf(line, ARRAYSIZE(line), L"%ls of %ls (%d%%)", a, b, (int)(here * 100 / all));
        else lstrcpyW(line, L"Preparing the download");
        y = st_card(y, IC_G_UPDATE, L"Downloading updates", line);
    } else if (n && metered) {
        _snwprintf(line, ARRAYSIZE(line), L"%d update%ls available. They download as soon as you're connected to a network "
                   L"that isn't metered, or you can download them now using this connection (charges may apply).",
                   n, n == 1 ? L" is" : L"s are");
        y = st_card(y, IC_G_UPDATE, L"Updates available", line);
    } else if (n) {
        /* found, not downloaded yet: a restart now installs nothing (David,
         * 2026-10-07: "it says it has 8 updates but rebooting does not
         * install them") -- say so, and offer the download now */
        _snwprintf(line, ARRAYSIZE(line), L"%d update%ls available. They download in the background; "
                   L"when they are ready, restart to install them.", n, n == 1 ? L" is" : L"s are");
        y = st_card(y, IC_G_UPDATE, L"Updates available", line);
    } else y = st_card(y, IC_G_UPDATE, L"You're up to date", u.checked ? u.last : L"Stained Glass OS checks for updates every day.");
    if (u.checked) { _snwprintf(line, ARRAYSIZE(line), L"Last checked: %ls", u.last); y = st_text(y, line); }
    if (u.managed) y = st_para(y, L"*Some settings are managed by your organization.");
    /* a package source the last check could not use (an expired or replaced
     * signing key, a server out of reach): named, and the others go on */
    pos = NULL;
#ifndef SG_MUTANT_UPD_NO_PROBLEMS
    while (ans && ctl_line(ans, "PROBLEM", &pos, buf, sizeof(buf))) {
        WCHAR host[200], why[200];
        ctl_field(buf, 0, host, ARRAYSIZE(host));
        ctl_field(buf, 1, why, ARRAYSIZE(why));
        if (!lstrcmpW(host, L"apt"))
            _snwprintf(line, ARRAYSIZE(line), L"Updates could not be checked: %ls.", why);
        else
            _snwprintf(line, ARRAYSIZE(line), L"Updates from %ls could not be checked: %ls. Updates from the other sources are not affected.", host, why);
        y = st_para(y, line);
    }
#endif
    pos = NULL;
    y += S(4);
    if (staged || (restart && !n && !installing)) st_button(&y, L"Restart now", CMD_RESTART);
    /* Install now (David 2026-12-01, GitHub #25): the updates installed on the running PC, no
     * restart in between; what takes effect only at the next start asks for one afterwards */
#ifndef SG_MUTANT_UPD_NO_INSTALL
    if (n && !installing && !downloading) st_button(&y, L"Install now", CMD_INSTALL);
#endif
    if (!installing && !downloading) {
        if (n && !staged && metered) st_button(&y, L"Download", CMD_DOWNLOAD_METERED);
        else st_button(&y, (n && !staged) ? L"Download now" : L"Check for updates", CMD_CHECK);
    }
    st_button(&y, L"Advanced options", CMD_SOURCES);
#ifndef SG_MUTANT_UPD_NO_INSTALL_PROGRESS
    if (installing && ninst && !(all > 0 && here < all)) {
        /* each update Install now is installing, as Windows Update lists them */
        y = st_head(y, L"Installing updates");
        pos = NULL;
        for (i = 0; i < 12 && ctl_line(prog, "INSTALL", &pos, buf, sizeof(buf)); i++) {
            WCHAR pkg[128], st[16];
            const WCHAR *state;
            ctl_field(buf, 0, pkg, ARRAYSIZE(pkg)); ctl_field(buf, 1, st, ARRAYSIZE(st));
            state = !lstrcmpW(st, L"done") ? L"Installed" : !lstrcmpW(st, L"now") ? L"Installing" : L"Waiting to install";
            pg_text(st_x(), y, st_w() - S(170), S(22), g_font_body, COL_TEXT, pkg, DT_SINGLELINE | DT_END_ELLIPSIS);
            pg_text(st_x() + st_w() - S(160), y, S(160), S(22), g_font_small, COL_SUBTLE, state, DT_SINGLELINE | DT_RIGHT);
            upd_bar(y + S(24), !lstrcmpW(st, L"done") ? 1.0 : !lstrcmpW(st, L"now") ? 0.5 : 0.0);
            y += S(36);
        }
        if (ninst > 12) { _snwprintf(line, ARRAYSIZE(line), L"... and %d more", ninst - 12); y = st_text(y, line); }
        y = st_para(y, L"The updates are being installed now. A restart may be needed to finish.");
    } else
#endif
    if (n) {
        y = st_head(y, staged ? L"Ready to install" : L"Available updates");
        pos = NULL;
        for (i = 0; i < 12 && ctl_line(ans, "UPDATE", &pos, buf, sizeof(buf)); i++) {
            WCHAR pkg[128], from[64], to[64], state[80], b[32];
            double size = 0, done = 0;
            BOOL known;
            ctl_field(buf, 0, pkg, ARRAYSIZE(pkg)); ctl_field(buf, 1, from, ARRAYSIZE(from)); ctl_field(buf, 2, to, ARRAYSIZE(to));
            _snwprintf(line, ARRAYSIZE(line), L"%ls %ls (installed: %ls)", pkg, to, from);
            known = upd_download(prog, pkg, &size, &done);
            if (staged || (known && done >= size)) lstrcpyW(state, staged ? L"Ready to install" : L"Downloaded");
            else if (known && downloading) {
                fmt_bytes(size, b, ARRAYSIZE(b));
                _snwprintf(state, ARRAYSIZE(state), L"Downloading - %d%% of %ls", (int)(done * 100 / size), b);
            } else if (downloading) lstrcpyW(state, L"Waiting to download");
            else lstrcpyW(state, known ? L"Download pending" : L"");
            pg_text(st_x(), y, st_w() - S(170), S(22), g_font_body, COL_TEXT, line, DT_SINGLELINE | DT_END_ELLIPSIS);
            if (state[0])
                pg_text(st_x() + st_w() - S(160), y, S(160), S(22), g_font_small, COL_SUBTLE, state, DT_SINGLELINE | DT_RIGHT);
            if (downloading || staged || known) { upd_bar(y + S(24), staged ? 1.0 : known ? done / size : 0.0); y += S(36); }
            else y += S(26);
        }
        if (n > 12) { _snwprintf(line, ARRAYSIZE(line), L"... and %d more", n - 12); y = st_text(y, line); }
        y = st_para(y, installing ? L"The updates are being installed now. A restart may be needed to finish."
                       : staged ? L"The updates install the next time you restart, before anyone signs in, or now with Install now."
                              : L"Updates download in the background and install the next time you restart, or now with Install now.");
    } else if (!ok && err[0]) y = st_para(y, err);
    if (prog != ans) free(prog);
    g_upd_shown = downloading || installing;
    if (downloading || installing || g_upd_watch > 0) pg_timer(1500);
    y = st_head(y, L"Update history");
    nh = update_history(h, ARRAYSIZE(h));
    for (i = 0; i < nh; i++) {
        pg_text(st_x(), y, st_w(), S(22), g_font_body, COL_TEXT, h[i].what, DT_SINGLELINE | DT_END_ELLIPSIS);
        pg_text(st_x(), y + S(22), st_w(), S(18), g_font_small, COL_SUBTLE, h[i].when, DT_SINGLELINE);
        y += S(46);
    }
    if (!nh) y = st_para(y, L"No updates have been installed recently.");
    st_link(&y, L"View all update history", CMD_HISTORY);
    if (u.nsources) {
        y = st_head(y, L"Where updates come from");
        for (i = 0; i < u.nsources; i++) y = st_text(y, u.sources[i]);
    }
}

/* each tick while downloading (or just after a check): the progress again;
 * the whole list when the download starts or ends. Measured against what
 * the page shows, not what the last tick saw: a check that finds nothing
 * is over within a tick of the page showing it started, and the page then
 * said "Preparing the download" for good (David 2026-10-03). */
void set_timer_update(void)
{
    BOOL ok = FALSE;
    char *prog = ctl_run(L"updates progress", &ok, NULL, 0, 10000), buf[64];
    BOOL downloading = prog && ((ctl_line(prog, "DOWNLOADING", NULL, buf, sizeof(buf)) && !strcmp(buf, "yes")) ||
                                (ctl_line(prog, "INSTALLING", NULL, buf, sizeof(buf)) && !strcmp(buf, "yes")));
    free(prog);
    if (g_upd_watch > 0) g_upd_watch--;
#ifdef SG_MUTANT_UPD_TICK_MEMORY
    {
        static BOOL was;
        BOOL shown = was;
        was = downloading;
        if (!downloading && !shown) { if (!g_upd_watch) KillTimer(g_page, 1); return; }
        g_upd_fast = downloading && shown;
        refresh_page();
        return;
    }
#endif
    if (!ok) return;                    /* not answered this time: ask again next tick */
    if (!downloading && !g_upd_shown) { /* nothing started yet: no rebuild */
        if (!g_upd_watch) KillTimer(g_page, 1);
        return;
    }
    g_upd_fast = downloading && g_upd_shown;    /* a start or an end re-reads the list */
    refresh_page();
}

BOOL set_cmd_update(int id, int code, HWND ctl)
{
    (void)code; (void)ctl;
    switch (id) {
    case CMD_CHECK: g_upd_watch = 20; update_check_now(); return TRUE;   /* watch the download start */
    case CMD_SOURCES: if (run_elevated(L"/admin update-sources")) refresh_when_back(); return TRUE;
    case CMD_RESTART:
        if (MessageBoxW(g_main, L"Restart now to finish updating? Save your work first.", L"Updates",
                        MB_OKCANCEL | MB_ICONQUESTION) == IDOK)
            ExitWindowsEx(EWX_REBOOT, SHTDN_REASON_MAJOR_OPERATINGSYSTEM | SHTDN_REASON_FLAG_PLANNED);
        return TRUE;
    case CMD_REFRESH: refresh_page(); return TRUE;
    case CMD_HISTORY: navigate(PG_S_UPDHIST); return TRUE;
    case CMD_INSTALL:
    {
        /* anyone at the PC may (polkit, as the check): sg-update-install.service */
        WCHAR err[256] = L"";
        BOOL ok = FALSE;
        free(ctl_run(L"updates install", &ok, err, ARRAYSIZE(err), 30000));
        if (!ok) st_status(err[0] ? err : L"The installation could not be started.");
        g_upd_watch = 20;
        refresh_page();
        return TRUE;
    }
    case CMD_DOWNLOAD_METERED:
    {
        /* the person asks for the download on a metered network (sg-update-download) */
        WCHAR err[256] = L"";
        BOOL ok = FALSE;
        free(ctl_run(L"updates download", &ok, err, ARRAYSIZE(err), 30000));
        if (!ok) st_status(err[0] ? err : L"The download could not be started.");
        g_upd_watch = 20;
        refresh_page();
        return TRUE;
    }
    }
    return FALSE;
}

/* ---- Update history (GitHub #25) ------------------------------------------------------------------
 * Every update apt has recorded on this PC, newest first, with each package's version before and
 * after (sg-settingsctl updates history: history.log and its rotated copies), and the versions of
 * Stained Glass OS's own packages now -- so "fixed in sg-shell 0.1.0-357" can be checked here.
 * The list is a list view: thousands of rows (the first installation) scroll in it, and the box
 * above it filters by package name or version without rebuilding the page. */
enum { CMD_HIST_FILTER = CMD_PAGE_FIRST + 20, ID_HIST_LIST = CMD_PAGE_FIRST + 21 };
static char *g_hist;                    /* the last "updates history" answer */
static WCHAR g_hist_filter[128];
static HWND g_hist_list;

static BOOL hist_match(const WCHAR *const *f, int n)
{
    int i;
    if (!g_hist_filter[0]) return TRUE;
    for (i = 0; i < n; i++) {
        WCHAR a[256], b[128];
        lstrcpynW(a, f[i], ARRAYSIZE(a)); lstrcpynW(b, g_hist_filter, ARRAYSIZE(b));
        CharLowerW(a); CharLowerW(b);
        if (wcsstr(a, b)) return TRUE;
    }
    return FALSE;
}

static void hist_fill(void)
{
    const char *p = g_hist;
    WCHAR when[64] = L"";
    int row = 0;
    if (!g_hist_list) return;
    SendMessageW(g_hist_list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(g_hist_list, LVM_DELETEALLITEMS, 0, 0);
    while (p && *p) {
        const char *nl = strchr(p, '\n');
        char line[1024];
        int len = nl ? (int)(nl - p) : lstrlenA(p);
        if (len >= (int)sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len); line[len] = 0;
        p = nl ? nl + 1 : NULL;
        if (!strncmp(line, "ENTRY ", 6)) {
            WCHAR *d;
            ctl_field(line + 6, 0, when, ARRAYSIZE(when));
            while ((d = wcsstr(when, L"  "))) memmove(d, d + 1, (lstrlenW(d + 1) + 1) * sizeof(WCHAR));
        } else if (!strncmp(line, "CHANGE ", 7) || !strncmp(line, "MORE ", 5)) {
            WCHAR act[32], pkg[128], from[96], to[96];
            const WCHAR *f[5];
            LVITEMW it = { LVIF_TEXT, row };
            int c;
            if (line[0] == 'M') {
                lstrcpyW(act, L""); _snwprintf(pkg, ARRAYSIZE(pkg), L"... and %S more", line + 5);
                from[0] = to[0] = 0;
            } else {
                ctl_field(line + 7, 0, act, ARRAYSIZE(act)); ctl_field(line + 7, 1, pkg, ARRAYSIZE(pkg));
                ctl_field(line + 7, 2, from, ARRAYSIZE(from)); ctl_field(line + 7, 3, to, ARRAYSIZE(to));
                if (!lstrcmpW(from, L"-")) from[0] = 0;
                if (!lstrcmpW(to, L"-")) to[0] = 0;
            }
            f[0] = when; f[1] = act; f[2] = pkg; f[3] = from; f[4] = to;
            if (!hist_match(f + 2, 3) && !hist_match(f, 1)) continue;
            it.pszText = (WCHAR *)f[0];
            if (SendMessageW(g_hist_list, LVM_INSERTITEMW, 0, (LPARAM)&it) < 0) continue;
            for (c = 1; c < 5; c++) {
                LVITEMW sub = { LVIF_TEXT, row, c };
                sub.pszText = (WCHAR *)f[c];
                SendMessageW(g_hist_list, LVM_SETITEMTEXTW, row, (LPARAM)&sub);
            }
            row++;
        }
    }
    SendMessageW(g_hist_list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_hist_list, NULL, TRUE);
}

void set_build_updhist(void)
{
    static const WCHAR *const cols[] = { L"Date", L"Change", L"Package", L"From version", L"To version" };
    static const int widths[] = { 20, 13, 31, 18, 18 };
    WCHAR err[256] = L"", name[128], ver[128];
    BOOL ok = FALSE;
    const char *pos = NULL;
    char buf[512];
    int y = st_title(L"Update history"), w = st_w(), i, n = 0, h;
    LVCOLUMNW col = { LVCF_TEXT | LVCF_WIDTH };

    free(g_hist);
    g_hist = ctl_run(L"updates history", &ok, err, ARRAYSIZE(err), 60000);
    y = st_para(y, L"Every update installed on this PC, newest first, with each package's version before and after. "
                   L"Type a package name or a version to find it.");
    y = st_head(y, L"Stained Glass OS components installed now");
    while (g_hist && ctl_line(g_hist, "VERSION", &pos, buf, sizeof(buf))) {
        ctl_field(buf, 0, name, ARRAYSIZE(name)); ctl_field(buf, 1, ver, ARRAYSIZE(ver));
        y = st_row(y, name, ver);
        n++;
    }
    if (!n) y = st_para(y, ok ? L"(none found)" : (err[0] ? err : L"The installed versions could not be read."));
    y = st_head(y, L"All updates");
    st_edit(&y, NULL, g_hist_filter, CMD_HIST_FILTER);
    h = pg_height() - y - S(24);
    if (h < S(260)) h = S(260);
    g_hist_list = pg_control(WC_LISTVIEWW, L"", WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                             st_x(), y, w, h, ID_HIST_LIST);
    SendMessageW(g_hist_list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    for (i = 0; i < (int)ARRAYSIZE(cols); i++) {
        col.cx = w * widths[i] / 100 - S(2); col.pszText = (WCHAR *)cols[i];
        SendMessageW(g_hist_list, LVM_INSERTCOLUMNW, i, (LPARAM)&col);
    }
    hist_fill();
    if (!ok && err[0]) st_status(err);
}

BOOL set_cmd_updhist(int id, int code, HWND ctl)
{
    if (id == CMD_HIST_FILTER && code == EN_CHANGE) {
        /* the list only: the edit keeps its focus and caret */
        GetWindowTextW(ctl, g_hist_filter, ARRAYSIZE(g_hist_filter));
#ifndef SG_MUTANT_UPDHIST_NO_FILTER
        hist_fill();
#endif
        settings_dump();                /* the gates read the list as it is now */
        return TRUE;
    }
    return FALSE;
}

/* ---- Recovery ------------------------------------------------------------------------------------- */
/* "Go back to the previous version of Stained Glass OS", as Windows 10 words
 * it: restore points (btrfs: sg-snapshot keeps one from before each update)
 * or, on an ext4 system drive, Undo the last update (the previous versions of
 * our own packages). The changes are an administrator's (restore.c). */
enum { CMD_ADV_RESTART = CMD_PAGE_FIRST + 1, CMD_RESET_INFO = CMD_PAGE_FIRST + 2, CMD_RP_GETSTARTED = CMD_PAGE_FIRST + 3,
       CMD_RP_RESTART = CMD_PAGE_FIRST + 4, CMD_RP_KEEP_THIS = CMD_PAGE_FIRST + 5, CMD_RP_CREATE = CMD_PAGE_FIRST + 6,
       CMD_RP_UNDO_CANCEL = CMD_PAGE_FIRST + 7, CMD_RP_CPL = CMD_PAGE_FIRST + 8, CMD_RP_GO_FIRST = CMD_PAGE_FIRST + 20 };
static struct rp_status g_rp;

static const WCHAR *rp_when_of(const WCHAR *id)
{
    int i;
    for (i = 0; i < g_rp.n; i++) if (!lstrcmpW(g_rp.snap[i].id, id)) return g_rp.snap[i].when;
    return id;
}

/* "the update of <date>" or "the SG Store change of <date>" for a restore point's id */
static const WCHAR *rp_before_of(const WCHAR *id, WCHAR *buf, int cch)
{
    int i;
    BOOL store = FALSE;
    for (i = 0; i < g_rp.n; i++) if (!lstrcmpW(g_rp.snap[i].id, id)) store = g_rp.snap[i].store;
    rp_before_text(store, rp_when_of(id), buf, cch);
    return buf;
}

/* the restore point to go back to with "Get started": the newest one taken
 * before an update, else the newest by hand -- never one taken for an SG Store
 * change (that one is for going back from a bad app, chosen in the list) */
static int rp_previous(void)
{
    int i;
#ifdef SG_MUTANT_RP_PREVIOUS_STORE
    for (i = 0; i < g_rp.n; i++) if (g_rp.snap[i].bootable) return i;
#endif
    for (i = 0; i < g_rp.n; i++) if (!lstrcmpW(g_rp.snap[i].kind, L"auto") && g_rp.snap[i].bootable && !g_rp.snap[i].store) return i;
    for (i = 0; i < g_rp.n; i++) if (g_rp.snap[i].bootable && !g_rp.snap[i].store) return i;
    return -1;
}

void set_build_recovery(void)
{
    WCHAR line[600], what[96];
    int y = st_title(L"Recovery"), i;
    rp_read(&g_rp);
    if (g_rp.booted[0]) {
        _snwprintf(line, ARRAYSIZE(line), L"Stained Glass OS is running as it was before %ls. To keep this version, "
                   L"make it the system; to go back to the current version, restart.", rp_before_of(g_rp.booted, what, ARRAYSIZE(what)));
        y = st_card(y, IC_G_UPDATE, L"You started an earlier version", line);
        st_button(&y, L"Keep this version", CMD_RP_KEEP_THIS);
        st_button(&y, L"Restart", CMD_RP_RESTART);
    } else if (g_rp.pending_rollback || g_rp.pending_undo) {
        y = st_card(y, IC_G_UPDATE, L"Restart required", g_rp.pending_rollback
                    ? L"Stained Glass OS goes back to the earlier version when you restart."
                    : L"The last update is undone when you restart, before anyone signs in.");
        st_button(&y, L"Restart now", CMD_RP_RESTART);
        if (g_rp.pending_undo) st_button(&y, L"Cancel", CMD_RP_UNDO_CANCEL);
    }
    y = st_head(y, L"Go back to the previous version of Stained Glass OS");
    if (g_rp.ok && g_rp.layout) {
        int prev = rp_previous();
        y = st_para(y, L"If this version isn't working for you, try going back to the previous one. Your files, and the "
                       L"Windows programs you installed, are kept.");
        if (!g_rp.booted[0] && !g_rp.pending_rollback && prev >= 0) st_button(&y, L"Get started", CMD_RP_GETSTARTED);
        if (g_rp.wentback[0]) {
            rp_before_text(g_rp.wentback_store, g_rp.wentback, what, ARRAYSIZE(what));
            _snwprintf(line, ARRAYSIZE(line), L"Stained Glass OS went back to the version from before %ls.", what);
            y = st_para(y, line);
        }
        y = st_head(y, L"Restore points");
        rp_retention_text(line, ARRAYSIZE(line));
        y = st_para(y, line);
        if (!g_rp.n) y = st_para(y, L"There are no restore points yet.");
        for (i = 0; i < g_rp.n; i++) {
            const struct rp_snap *p = &g_rp.snap[i];
            rp_snap_title(p, line, ARRAYSIZE(line));
            y = st_text(y, line);
            if (p->label[0]) y = st_para(y, p->label);
            if (!p->bootable) y = st_para(y, L"This restore point cannot be started: its Linux kernel is no longer installed.");
            else if (!g_rp.booted[0] && !g_rp.pending_rollback && i < 16) st_link(&y, L"Go back to this version", CMD_RP_GO_FIRST + i);
            y += S(6);
        }
        rp_menu_hint_text(line, ARRAYSIZE(line));
        y = st_para(y, line);
        y = st_para(y, L"Advanced startup, below, shows the boot menu at the next start and waits for you.");
        if (!g_rp.booted[0]) st_button(&y, L"Create a restore point now", CMD_RP_CREATE);
    } else if (g_rp.ok && !lstrcmpW(g_rp.fs, L"ext4")) {
        if (g_rp.has_undo && !g_rp.pending_undo) {
            _snwprintf(line, ARRAYSIZE(line), L"If this version isn't working for you, undo the last update of Stained Glass OS's own "
                       L"programs (%ls): their previous versions are installed again when you restart.", g_rp.undo_when);
            y = st_para(y, line);
            if (g_rp.undo_label[0]) y = st_para(y, g_rp.undo_label);
            st_button(&y, L"Get started", CMD_RP_GETSTARTED);
        } else if (!g_rp.pending_undo) y = st_para(y, L"There is no earlier version to go back to.");
        if (g_rp.undone >= 0) {
            _snwprintf(line, ARRAYSIZE(line), g_rp.undone ? L"The update of %ls was undone." : L"Undoing the update of %ls failed.", g_rp.undone_when);
            y = st_para(y, line);
        }
        y = st_para(y, L"This PC keeps no restore points of the whole system: its system drive uses ext4. To turn them on, "
                       L"convert the system drive in Control Panel > System and Security > Recovery.");
        st_link(&y, L"Turn on system restore points", CMD_RP_CPL);
    } else y = st_para(y, L"This PC keeps no restore points.");
    y = st_head(y, L"Reset this PC");
    y = st_para(y, L"To start again with a clean system, reinstall Stained Glass OS from its installation media: "
                   L"Setup can keep your other partitions. Back up your files first.");
    y = st_head(y, L"Advanced startup");
    y = st_para(y, L"Start up from a device or disc (such as a USB drive or DVD), or choose another system or a restore point to "
                   L"start: the boot menu is shown when your PC restarts.");
    st_button(&y, L"Restart now", CMD_ADV_RESTART);
    y = st_head(y, L"More recovery options");
    y = st_para(y, L"Updates are installed before anyone signs in, at the next restart, so an interrupted update does not "
                   L"leave programs half replaced.");
}

/* Advanced startup: the boot menu (systemd-boot) waits a minute at the next
 * start instead of starting the default at once -- logind sets the loader's
 * one-shot menu timeout, as `systemctl reboot --boot-loader-menu` does (an
 * active session may, polkit's default). The restart itself is Windows',
 * so programs are asked to close first. It only restarted: David, "Advanced
 * setup does not seem to do anything but reboot". */
static BOOL boot_menu_next_start(void)
{
    static char busctl[] = "/usr/bin/busctl", call[] = "call", dest[] = "org.freedesktop.login1",
                path[] = "/org/freedesktop/login1", iface[] = "org.freedesktop.login1.Manager",
                method[] = "SetRebootToBootLoaderMenu", sig[] = "t", usec[] = "60000000";
    char *argv[] = { busctl, call, dest, path, iface, method, sig, usec, NULL };
    LONG (WINAPI *spawnvp)(char * const argv[], int wait) =
        (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    return spawnvp && !spawnvp(argv, TRUE);
}

static void rp_go_back(int i)
{
    WCHAR q[600];
    if (i < 0 || i >= g_rp.n) return;
    _snwprintf(q, ARRAYSIZE(q), L"Go back to the version of Stained Glass OS from before the update of %ls?\n\n"
               L"Your files, and the Windows programs you installed since, are kept. The system as it is now is kept as a "
               L"restore point, so you can return to it. You'll be asked to restart.", g_rp.snap[i].when);
    if (MessageBoxW(g_main, q, L"Go back to the previous version", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    if (rp_elevated(L"rollback", g_rp.snap[i].id)) refresh_when_back();
}

BOOL set_cmd_recovery(int id, int code, HWND ctl)
{
    (void)code; (void)ctl;
    if (id >= CMD_RP_GO_FIRST && id < CMD_RP_GO_FIRST + RP_MAX_SNAP) { rp_go_back(id - CMD_RP_GO_FIRST); return TRUE; }
    switch (id) {
    case CMD_RP_GETSTARTED:
        if (g_rp.layout) { rp_go_back(rp_previous()); return TRUE; }
        if (MessageBoxW(g_main, L"Undo the last update? The previous versions of Stained Glass OS's own programs are installed "
                        L"again when you restart, before anyone signs in. Your files and Windows programs are kept.",
                        L"Go back to the previous version", MB_OKCANCEL | MB_ICONQUESTION) == IDOK && rp_elevated(L"undo-update", NULL))
            refresh_when_back();
        return TRUE;
    case CMD_RP_KEEP_THIS:
        if (MessageBoxW(g_main, L"Make this version the system? The version you were running before is kept as a restore point.",
                        L"Recovery", MB_OKCANCEL | MB_ICONQUESTION) == IDOK && rp_elevated(L"rollback", g_rp.booted))
            refresh_when_back();
        return TRUE;
    case CMD_RP_RESTART:
        rp_restart(g_rp.booted[0] ? L"to go back to the current version" : g_rp.pending_rollback ? L"to go back to the earlier version"
                   : L"to undo the last update");
        return TRUE;
    case CMD_RP_UNDO_CANCEL: if (rp_elevated(L"undo-cancel", NULL)) refresh_when_back(); return TRUE;
    case CMD_RP_CREATE: if (rp_elevated(L"create", NULL)) refresh_when_back(); return TRUE;
    case CMD_RP_CPL: ShellExecuteW(g_main, NULL, L"control.exe", L"/name Microsoft.Recovery", NULL, SW_SHOWNORMAL); return TRUE;
    }
    if (id == CMD_ADV_RESTART) {
        if (MessageBoxW(g_main, L"Restart now? Save your work first.\n\nThe boot menu will wait at the next start: choose "
                        L"a device, a disc or another system there.", L"Advanced startup", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
            return TRUE;
        if (!boot_menu_next_start() &&
            MessageBoxW(g_main, L"The boot menu could not be asked for; this PC will start as usual. Restart anyway?",
                        L"Advanced startup", MB_OKCANCEL | MB_ICONWARNING) != IDOK)
            return TRUE;
        ExitWindowsEx(EWX_REBOOT, SHTDN_REASON_MAJOR_OPERATINGSYSTEM | SHTDN_REASON_FLAG_PLANNED);
        return TRUE;
    }
    return FALSE;
}
