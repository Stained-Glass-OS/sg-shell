/* sg-control -- high contrast (Settings > Ease of Access > High contrast; Left
 * Alt + Left Shift + Print Screen through explorer).
 *
 * As on Windows a high contrast theme is the classic look in the scheme's few
 * colours: visual styles off (the ThemeManager's ThemeActive "0", which every
 * program's uxtheme follows -- wine-sg's), the system colours the scheme's
 * (SetSysColors, and HKCU\Control Panel\Colors for the next sign-in), and
 * SPI_SETHIGHCONTRAST's HCF_HIGHCONTRASTON for the programs that ask, with
 * the scheme's name in HKCU\Control Panel\Accessibility\HighContrast "High
 * Contrast Scheme". What it replaced is kept (HKCU\Software\Stained Glass\
 * HighContrast) and put back when it goes off. Linux programs follow:
 * sg-settingsctl contrast (GTK's HighContrast / HighContrastInverse themes,
 * GNOME's high-contrast setting).
 *
 * "sync" applies what SPI_GETHIGHCONTRAST says -- explorer runs it when a
 * program changed the setting itself (WM_SETTINGCHANGE SPI_SETHIGHCONTRAST),
 * so the flag and the look never disagree; done twice it does nothing.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include "settings.h"

static const WCHAR HCKEY[] = L"Software\\Stained Glass\\HighContrast";
static const WCHAR THEMEMGR[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\ThemeManager";
static const WCHAR ACCHC[] = L"Control Panel\\Accessibility\\HighContrast";

/* Windows 10's four high contrast themes, by their few colours */
struct hc_scheme { const WCHAR *name; COLORREF bg, fg, hl, hlt, gray, link, title, titletext; };
static const struct hc_scheme schemes[] = {
    { L"High Contrast #1",    RGB(0, 0, 0), RGB(255, 255, 0), RGB(0, 128, 255), RGB(255, 255, 255), RGB(0, 255, 0),
      RGB(128, 128, 255), RGB(0, 0, 255), RGB(255, 255, 255) },
    { L"High Contrast #2",    RGB(0, 0, 0), RGB(0, 255, 0), RGB(0, 0, 255), RGB(255, 255, 255), RGB(255, 255, 255),
      RGB(255, 255, 0), RGB(0, 0, 255), RGB(255, 255, 255) },
    { L"High Contrast Black", RGB(0, 0, 0), RGB(255, 255, 255), RGB(0x1a, 0xeb, 0xff), RGB(0, 0, 0), RGB(0x3f, 0xf2, 0x3f),
      RGB(255, 255, 0), RGB(0x1a, 0xeb, 0xff), RGB(0, 0, 0) },
    { L"High Contrast White", RGB(255, 255, 255), RGB(0, 0, 0), RGB(0x37, 0x00, 0x6e), RGB(255, 255, 255),
      RGB(0x60, 0x00, 0x00), RGB(0x00, 0x00, 0x9f), RGB(0x37, 0x00, 0x6e), RGB(255, 255, 255) },
};
#define NSCHEMES ((int)ARRAYSIZE(schemes))
#define NCOLORS 31

static const WCHAR *color_names[NCOLORS] = {
    L"Scrollbar", L"Background", L"ActiveTitle", L"InactiveTitle", L"Menu", L"Window", L"WindowFrame", L"MenuText",
    L"WindowText", L"TitleText", L"ActiveBorder", L"InactiveBorder", L"AppWorkspace", L"Hilight", L"HilightText",
    L"ButtonFace", L"ButtonShadow", L"GrayText", L"ButtonText", L"InactiveTitleText", L"ButtonHilight",
    L"ButtonDkShadow", L"ButtonLight", L"InfoText", L"InfoWindow", L"ButtonAlternateFace", L"HotTrackingColor",
    L"GradientActiveTitle", L"GradientInactiveTitle", L"MenuHilight", L"MenuBar",
};

int contrast_scheme_count(void) { return NSCHEMES; }
const WCHAR *contrast_scheme_name(int i) { return i >= 0 && i < NSCHEMES ? schemes[i].name : NULL; }

int contrast_scheme_index(const WCHAR *name)
{
    int i;
    for (i = 0; name && i < NSCHEMES; i++) if (!lstrcmpiW(name, schemes[i].name)) return i;
    return -1;
}

/* the scheme chosen last (Windows keeps it while high contrast is off too) */
int contrast_current_scheme(void)
{
    WCHAR name[64] = L"";
    int i;
    reg_sz(HKEY_CURRENT_USER, ACCHC, L"High Contrast Scheme", name, ARRAYSIZE(name));
    i = contrast_scheme_index(name);
    return i < 0 ? 2 /* High Contrast Black, Windows' first choice */ : i;
}

BOOL contrast_on(void)
{
    HIGHCONTRASTW hc = { sizeof(hc) };
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
}

static void scheme_colors(const struct hc_scheme *s, COLORREF *c)
{
    c[COLOR_SCROLLBAR] = s->bg; c[COLOR_BACKGROUND] = s->bg; c[COLOR_ACTIVECAPTION] = s->title;
    c[COLOR_INACTIVECAPTION] = s->bg; c[COLOR_MENU] = s->bg; c[COLOR_WINDOW] = s->bg; c[COLOR_WINDOWFRAME] = s->fg;
    c[COLOR_MENUTEXT] = s->fg; c[COLOR_WINDOWTEXT] = s->fg; c[COLOR_CAPTIONTEXT] = s->titletext;
    c[COLOR_ACTIVEBORDER] = s->title; c[COLOR_INACTIVEBORDER] = s->fg; c[COLOR_APPWORKSPACE] = s->bg;
    c[COLOR_HIGHLIGHT] = s->hl; c[COLOR_HIGHLIGHTTEXT] = s->hlt; c[COLOR_BTNFACE] = s->bg; c[COLOR_BTNSHADOW] = s->fg;
    c[COLOR_GRAYTEXT] = s->gray; c[COLOR_BTNTEXT] = s->fg; c[COLOR_INACTIVECAPTIONTEXT] = s->fg;
    c[COLOR_BTNHIGHLIGHT] = s->fg; c[COLOR_3DDKSHADOW] = s->fg; c[COLOR_3DLIGHT] = s->fg; c[COLOR_INFOTEXT] = s->fg;
    c[COLOR_INFOBK] = s->bg; c[25] = s->bg; c[COLOR_HOTLIGHT] = s->link; c[COLOR_GRADIENTACTIVECAPTION] = s->title;
    c[COLOR_GRADIENTINACTIVECAPTION] = s->bg; c[COLOR_MENUHILIGHT] = s->hl; c[COLOR_MENUBAR] = s->bg;
}

/* the colours for every program now, and in the registry for the next sign-in */
static void put_colors(const COLORREF *c)
{
    INT idx[NCOLORS];
    int i;
    for (i = 0; i < NCOLORS; i++)
    {
        WCHAR v[16];
        idx[i] = i;
        swprintf(v, ARRAYSIZE(v), L"%u %u %u", GetRValue(c[i]), GetGValue(c[i]), GetBValue(c[i]));
        reg_set_sz(HKEY_CURRENT_USER, L"Control Panel\\Colors", color_names[i], v);
    }
    SetSysColors(NCOLORS, idx, c);
}

static void copy_sz(const WCHAR *from_key, const WCHAR *from, const WCHAR *to_key, const WCHAR *to)
{
    WCHAR v[MAX_PATH] = L"";
    HKEY k;
    reg_sz(HKEY_CURRENT_USER, from_key, from, v, ARRAYSIZE(v));
    if (v[0]) reg_set_sz(HKEY_CURRENT_USER, to_key, to, v);
    else if (!RegOpenKeyExW(HKEY_CURRENT_USER, to_key, 0, KEY_SET_VALUE, &k)) { RegDeleteValueW(k, to); RegCloseKey(k); }
}

/* Linux programs: sg-settingsctl contrast on black|white / off -- started, not waited for */
static void linux_contrast(BOOL on, const struct hc_scheme *s)
{
    LONG (WINAPI *spawnvp)(char * const argv[], int wait) =
        (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    char tool[MAX_PATH] = "/usr/bin/sg-settingsctl", verb[] = "contrast", a1[8], a2[8];
    char *argv[] = { tool, verb, a1, on ? a2 : NULL, NULL };
    DWORD n = GetEnvironmentVariableA("SG_SETTINGSCTL", tool, sizeof(tool));
    if (!n || n >= sizeof(tool) || tool[0] != '/') strcpy(tool, "/usr/bin/sg-settingsctl");
    strcpy(a1, on ? "on" : "off");
    strcpy(a2, s && GetRValue(s->bg) > 128 ? "white" : "black");
    if (spawnvp) spawnvp(argv, FALSE);
}

static void tell_everyone(void)
{
    DWORD_PTR r;
    SendMessageTimeoutW(HWND_BROADCAST, WM_THEMECHANGED, 0, 0, SMTO_ABORTIFHUNG, 2000, &r);
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet", SMTO_ABORTIFHUNG, 2000, &r);
}

static void set_flag(BOOL on, const WCHAR *scheme)
{
    HIGHCONTRASTW hc = { sizeof(hc) };
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
    hc.dwFlags = on ? hc.dwFlags | HCF_HIGHCONTRASTON : hc.dwFlags & ~HCF_HIGHCONTRASTON;
    hc.lpszDefaultScheme = (WCHAR *)scheme;
    if (scheme) reg_set_sz(HKEY_CURRENT_USER, ACCHC, L"High Contrast Scheme", scheme);
    SystemParametersInfoW(SPI_SETHIGHCONTRAST, sizeof(hc), &hc, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

/* one change at a time: explorer's "sync" (after a program's or our own
 * SPI_SETHIGHCONTRAST) and a shortcut's on/off can run at once; a sync that
 * read the flag before an "off" finished applied high contrast again */
static HANDLE contrast_lock(void)
{
    HANDLE m = CreateMutexW(NULL, FALSE, L"Local\\StainedGlassHighContrast");
#ifndef SG_MUTANT_HC_NO_LOCK
    if (m) WaitForSingleObject(m, 30000);
#endif
    return m;
}

static void contrast_unlock(HANDLE m)
{
    if (!m) return;
    ReleaseMutex(m);
    CloseHandle(m);
}

static const WCHAR *contrast_set_locked(BOOL on, int index);

/* high contrast on in scheme INDEX (-1: the last one chosen), or off */
const WCHAR *contrast_set(BOOL on, int index)
{
    HANDLE m = contrast_lock();
    const WCHAR *r = contrast_set_locked(on, index);
    contrast_unlock(m);
    return r;
}

static const WCHAR *contrast_set_locked(BOOL on, int index)
{
    BOOL applied = reg_dword(HKEY_CURRENT_USER, HCKEY, L"Applied", 0) != 0;
    COLORREF c[NCOLORS];
    HKEY k;
    int i;

    if (on)
    {
        const struct hc_scheme *s = &schemes[index >= 0 && index < NSCHEMES ? index : contrast_current_scheme()];
        if (!applied)
        {
            /* what goes back when high contrast goes off */
            for (i = 0; i < NCOLORS; i++) c[i] = GetSysColor(i);
            if (RegCreateKeyExW(HKEY_CURRENT_USER, HCKEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL))
                return L"the setting could not be saved";
            RegSetValueExW(k, L"SavedColors", 0, REG_BINARY, (const BYTE *)c, sizeof(c));
            RegCloseKey(k);
            copy_sz(THEMEMGR, L"ThemeActive", HCKEY, L"SavedThemeActive");
            copy_sz(THEMEMGR, L"DllName", HCKEY, L"SavedDllName");
            copy_sz(THEMEMGR, L"ColorName", HCKEY, L"SavedColorName");
            copy_sz(THEMEMGR, L"SizeName", HCKEY, L"SavedSizeName");
        }
#ifndef SG_MUTANT_HC_KEEP_STYLE
        reg_set_sz(HKEY_CURRENT_USER, THEMEMGR, L"ThemeActive", L"0");
#endif
        scheme_colors(s, c);
        put_colors(c);
        reg_set_dword(HKEY_CURRENT_USER, HCKEY, L"Applied", 1);
        set_flag(TRUE, s->name);
        tell_everyone();
        linux_contrast(TRUE, s);
        return NULL;
    }
    if (applied)
    {
        DWORD size = sizeof(c), type;
        if (!RegOpenKeyExW(HKEY_CURRENT_USER, HCKEY, 0, KEY_QUERY_VALUE, &k))
        {
            if (!RegQueryValueExW(k, L"SavedColors", NULL, &type, (BYTE *)c, &size) && size == sizeof(c)) put_colors(c);
            RegCloseKey(k);
        }
        copy_sz(HCKEY, L"SavedThemeActive", THEMEMGR, L"ThemeActive");
        copy_sz(HCKEY, L"SavedDllName", THEMEMGR, L"DllName");
        copy_sz(HCKEY, L"SavedColorName", THEMEMGR, L"ColorName");
        copy_sz(HCKEY, L"SavedSizeName", THEMEMGR, L"SizeName");
        reg_set_dword(HKEY_CURRENT_USER, HCKEY, L"Applied", 0);
    }
    set_flag(FALSE, NULL);
    tell_everyone();
    linux_contrast(FALSE, NULL);
    return NULL;
}

/* the look follows the flag a program set (explorer's WM_SETTINGCHANGE) */
const WCHAR *contrast_sync(void)
{
    HANDLE m = contrast_lock();
    BOOL applied = reg_dword(HKEY_CURRENT_USER, HCKEY, L"Applied", 0) != 0, on = contrast_on();
    const WCHAR *r = on == applied ? NULL : contrast_set_locked(on, -1);
    contrast_unlock(m);
    return r;
}
