/* sg-control -- Sound (control mmsys.cpl): Playback, Recording, Sounds and
 * Communications, as Windows 10's classic dialog.
 *
 * Playback and Recording list the sound server's outputs and inputs
 * (sg-settingsctl sound, as Settings > Sound), set the default one and, in a
 * device's Properties, its level. Nothing here opens an input: the Recording
 * tab shows and sets levels and the default device, it never starts capture.
 *
 * Sounds is the sound scheme Windows programs' system sounds use: for each
 * program event, the file in HKCU\AppEvents\Schemes\Apps\<app>\<event>\.Current
 * (what PlaySound(alias) and MessageBeep play), the scheme's name in
 * HKCU\AppEvents\Schemes. The machine's own scheme ("Stained Glass Default":
 * our own sounds, sg-session's) is HKLM\Software\Stained Glass\AppEvents, and an
 * event the user never set plays the machine's (wine-sg 8652).
 *
 * Communications is Windows' ducking choice (UserDuckingPreference).
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include "control.h"
#include "classic.h"
#include "settings.h"
#include <mmsystem.h>
#include <commdlg.h>
#include <shlwapi.h>

#define APPEVENTS     L"AppEvents\\Schemes"
#define APPS          APPEVENTS L"\\Apps"
#define MACHINE_APPS  L"Software\\Stained Glass\\AppEvents\\Schemes\\Apps"
#define DUCKING       L"Software\\Microsoft\\Multimedia\\Audio"
#define SCHEME_FILES  "/usr/share/sounds/stained-glass/scheme"

enum {
    SD_LIST = 100, SD_SETDEFAULT, SD_PROPS, SD_CONFIGURE,
    SD_SCHEME = 200, SD_EVENTS, SD_FILE, SD_TEST, SD_BROWSE, SD_STARTUP,
    SD_DUCK0 = 300, SD_DUCK1, SD_DUCK2, SD_DUCK3,
    SD_LEVEL = 400, SD_LEVELNUM, SD_MUTE,
};

/* ---- the devices -------------------------------------------------------------------- */
struct sdev { WCHAR name[200], desc[200]; int vol; BOOL def, muted; };
static struct sdev g_dev[2][24];
static int g_ndev[2];

static void sd_load(void)
{
    BOOL ok;
    WCHAR err[64];
    char *ans = ctl_run(L"sound", &ok, err, ARRAYSIZE(err), 8000), buf[1024];
    int k;
    g_ndev[0] = g_ndev[1] = 0;
    if (!ans) return;
    for (k = 0; k < 2; k++) {
        const char *pos = NULL;
        while (ctl_line(ans, k ? "SOURCE" : "SINK", &pos, buf, sizeof(buf)) && g_ndev[k] < 24) {
            struct sdev *d = &g_dev[k][g_ndev[k]++];
            WCHAR f[16];
            ctl_field(buf, 0, d->name, ARRAYSIZE(d->name));
            ctl_field(buf, 1, f, ARRAYSIZE(f)); d->def = !lstrcmpW(f, L"yes");
            ctl_field(buf, 2, f, ARRAYSIZE(f)); d->vol = _wtoi(f);
            ctl_field(buf, 3, f, ARRAYSIZE(f)); d->muted = !lstrcmpW(f, L"yes");
            ctl_field(buf, 4, d->desc, ARRAYSIZE(d->desc));
        }
    }
    free(ans);
}

static BOOL sd_ctl(const WCHAR *verb, int kind, const WCHAR *name, const WCHAR *value)
{
    WCHAR args[600];
    BOOL ok;
    char *ans;
    _snwprintf(args, ARRAYSIZE(args), L"sound %ls %ls \"%ls\"%ls%ls", verb, kind ? L"source" : L"sink", name,
               value ? L" " : L"", value ? value : L"");
    args[ARRAYSIZE(args) - 1] = 0;
    ans = ctl_run(args, &ok, NULL, 0, 5000);
    free(ans);
    return ok;
}

static void sd_fill(HWND dlg, int kind)
{
    HWND lv = GetDlgItem(dlg, SD_LIST);
    int i, sel = (int)SendMessageW(lv, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
    SendMessageW(lv, LVM_DELETEALLITEMS, 0, 0);
    for (i = 0; i < g_ndev[kind]; i++) {
        LVITEMW it = { LVIF_TEXT | LVIF_PARAM };
        it.iItem = i;
        it.pszText = g_dev[kind][i].desc;
        it.lParam = i;
        SendMessageW(lv, LVM_INSERTITEMW, 0, (LPARAM)&it);
        it.mask = LVIF_TEXT;
        it.iSubItem = 1;
        it.pszText = g_dev[kind][i].def ? (WCHAR *)L"Default Device" : (WCHAR *)L"Ready";
        SendMessageW(lv, LVM_SETITEMTEXTW, i, (LPARAM)&it);
    }
    if (!g_ndev[kind]) {
        LVITEMW it = { LVIF_TEXT };
        it.pszText = kind ? (WCHAR *)L"No recording devices are installed." : (WCHAR *)L"No audio devices are installed.";
        SendMessageW(lv, LVM_INSERTITEMW, 0, (LPARAM)&it);
    }
    if (sel < 0) for (i = 0; i < g_ndev[kind]; i++) if (g_dev[kind][i].def) sel = i;
    if (sel >= 0 && sel < g_ndev[kind]) {
        LVITEMW st = { 0 };
        st.stateMask = st.state = LVIS_SELECTED | LVIS_FOCUSED;
        SendMessageW(lv, LVM_SETITEMSTATE, sel, (LPARAM)&st);
    }
}

static int sd_selected(HWND dlg, int kind)
{
    int i = (int)SendDlgItemMessageW(dlg, SD_LIST, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
    return i >= 0 && i < g_ndev[kind] ? i : -1;
}

static void sd_buttons(HWND dlg, int kind)
{
    int i = sd_selected(dlg, kind);
    EnableWindow(GetDlgItem(dlg, SD_SETDEFAULT), i >= 0 && !g_dev[kind][i].def);
    EnableWindow(GetDlgItem(dlg, SD_PROPS), i >= 0);
}

/* a device's Properties: General (its name) and Levels */
static struct { int kind, index, vol; BOOL muted; } g_prop;

static INT_PTR CALLBACK sd_general_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)wp; (void)lp;
    if (msg == WM_INITDIALOG) {
        struct sdev *d = &g_dev[g_prop.kind][g_prop.index];
        cl_ctl(dlg, L"EDIT", d->desc, ES_READONLY | ES_AUTOHSCROLL, 46, 12, 199, 12, -1);
        cl_ctl(dlg, L"STATIC", L"Device:", SS_LEFT, 7, 36, 40, 9, -1);
        cl_ctl(dlg, L"STATIC", d->name, SS_LEFT | SS_NOPREFIX | SS_PATHELLIPSIS, 46, 36, 199, 9, -1);
        cl_ctl(dlg, L"STATIC", L"Device usage:", SS_LEFT, 7, 52, 50, 9, -1);
        cl_ctl(dlg, L"STATIC", L"Use this device (enable)", SS_LEFT, 60, 52, 180, 9, -1);
        return TRUE;
    }
    return FALSE;
}

static void sd_level_text(HWND dlg)
{
    WCHAR n[8];
    _snwprintf(n, 8, L"%d", (int)SendDlgItemMessageW(dlg, SD_LEVEL, TBM_GETPOS, 0, 0));
    SetDlgItemTextW(dlg, SD_LEVELNUM, n);
}

static INT_PTR CALLBACK sd_levels_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG: {
        HWND tb;
        cl_ctl(dlg, L"STATIC", g_prop.kind ? L"Microphone" : L"Speakers", SS_LEFT, 7, 10, 200, 9, -1);
        tb = cl_ctl(dlg, TRACKBAR_CLASSW, NULL, WS_TABSTOP | TBS_HORZ | TBS_NOTICKS, 7, 22, 160, 15, SD_LEVEL);
        SendMessageW(tb, TBM_SETRANGE, FALSE, MAKELPARAM(0, 100));
        SendMessageW(tb, TBM_SETPAGESIZE, 0, 10);
        SendMessageW(tb, TBM_SETPOS, TRUE, min(g_prop.vol, 100));
        cl_ctl(dlg, L"EDIT", L"", ES_READONLY | ES_CENTER, 172, 24, 24, 12, SD_LEVELNUM);
        sd_level_text(dlg);
        if (!g_prop.kind) cl_check(dlg, L"&Mute", 204, 25, 44, SD_MUTE, g_prop.muted);
        return TRUE;
    }
    case WM_HSCROLL:
        sd_level_text(dlg);
        cl_changed(dlg);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == SD_MUTE) cl_changed(dlg);
        return TRUE;
    case WM_NOTIFY:
        if (((NMHDR *)lp)->code == PSN_APPLY) {
            struct sdev *d = &g_dev[g_prop.kind][g_prop.index];
            WCHAR v[8];
            int pos = (int)SendDlgItemMessageW(dlg, SD_LEVEL, TBM_GETPOS, 0, 0);
            if (pos != d->vol) {
                _snwprintf(v, 8, L"%d", pos);
                if (sd_ctl(L"volume", g_prop.kind, d->name, v)) d->vol = pos;
            }
            if (!g_prop.kind && cl_checked(dlg, SD_MUTE) != d->muted &&
                sd_ctl(L"mute", 0, d->name, cl_checked(dlg, SD_MUTE) ? L"yes" : L"no"))
                d->muted = !d->muted;
            SetWindowLongPtrW(dlg, DWLP_MSGRESULT, PSNRET_NOERROR);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

static void sd_properties(HWND dlg, int kind, int i)
{
    PROPSHEETPAGEW p[2];
    PROPSHEETHEADERW h = { sizeof(h) };
    WCHAR caption[260];
    if (i < 0) return;
    g_prop.kind = kind; g_prop.index = i;
    g_prop.vol = g_dev[kind][i].vol; g_prop.muted = g_dev[kind][i].muted;
    cl_page(&p[0], L"General", sd_general_proc);
    cl_page(&p[1], L"Levels", sd_levels_proc);
    _snwprintf(caption, ARRAYSIZE(caption), L"%ls Properties", g_dev[kind][i].desc);
    caption[ARRAYSIZE(caption) - 1] = 0;
    h.dwFlags = PSH_PROPSHEETPAGE | PSH_NOCONTEXTHELP | PSH_PROPTITLE * 0;
    h.hwndParent = GetParent(dlg);
    h.pszCaption = caption;
    h.nPages = 2;
    h.nStartPage = 1;
    h.ppsp = p;
    PropertySheetW(&h);
}

static INT_PTR sd_devices_proc(int kind, HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG: {
        HWND lv;
        LVCOLUMNW col = { LVCF_TEXT | LVCF_WIDTH };
        RECT r = { 0, 0, 150, 0 };
        cl_ctl(dlg, L"STATIC", kind ? L"Select a recording device below to modify its settings:"
                                    : L"Select a playback device below to modify its settings:", SS_LEFT, 7, 7, 238, 9, -1);
        lv = cl_ctl(dlg, WC_LISTVIEWW, NULL, WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS |
                    LVS_NOSORTHEADER, 7, 19, 238, 174, SD_LIST);
        SendMessageW(lv, LVM_SETEXTENDEDLISTVIEWSTYLE, LVS_EX_FULLROWSELECT, LVS_EX_FULLROWSELECT);
        MapDialogRect(dlg, &r);
        col.cx = r.right; col.pszText = (WCHAR *)L"Device";
        SendMessageW(lv, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
        r.right = 80; MapDialogRect(dlg, &r);
        col.cx = r.right; col.pszText = (WCHAR *)L"Status";
        SendMessageW(lv, LVM_INSERTCOLUMNW, 1, (LPARAM)&col);
        cl_ctl(dlg, L"BUTTON", L"&Configure", WS_TABSTOP | WS_DISABLED, 7, 199, 60, 14, SD_CONFIGURE);
        cl_ctl(dlg, L"BUTTON", L"&Set Default", WS_TABSTOP, 122, 199, 60, 14, SD_SETDEFAULT);
        cl_ctl(dlg, L"BUTTON", L"&Properties", WS_TABSTOP, 185, 199, 60, 14, SD_PROPS);
        sd_fill(dlg, kind);
        sd_buttons(dlg, kind);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == SD_SETDEFAULT) {
            int i = sd_selected(dlg, kind), j;
            if (i >= 0 && sd_ctl(L"default", kind, g_dev[kind][i].name, NULL)) {
                for (j = 0; j < g_ndev[kind]; j++) g_dev[kind][j].def = j == i;
                sd_fill(dlg, kind);
                sd_buttons(dlg, kind);
            }
            return TRUE;
        }
        if (LOWORD(wp) == SD_PROPS) { sd_properties(dlg, kind, sd_selected(dlg, kind)); return TRUE; }
        break;
    case WM_NOTIFY: {
        NMHDR *nm = (NMHDR *)lp;
        if (nm->idFrom == SD_LIST && nm->code == LVN_ITEMCHANGED) sd_buttons(dlg, kind);
        if (nm->idFrom == SD_LIST && nm->code == NM_DBLCLK) sd_properties(dlg, kind, sd_selected(dlg, kind));
        if (nm->code == PSN_SETACTIVE) {
            /* devices come and go: the list is the server's now */
            sd_load();
            sd_fill(dlg, kind);
            sd_buttons(dlg, kind);
        }
        break;
    }
    }
    return FALSE;
}

static INT_PTR CALLBACK sd_playback_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) { return sd_devices_proc(0, dlg, msg, wp, lp); }
static INT_PTR CALLBACK sd_recording_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) { return sd_devices_proc(1, dlg, msg, wp, lp); }

/* ---- Sounds: the scheme ------------------------------------------------------------- */
struct sevent { const WCHAR *app, *key, *label; };
static const struct sevent EVENTS[] = {
    { L".Default", NULL, L"System" },
    { L".Default", L"SystemAsterisk", L"Asterisk" },
    { L".Default", L"Close", L"Close Program" },
    { L".Default", L"CriticalBatteryAlarm", L"Critical Battery Alarm" },
    { L".Default", L"SystemHand", L"Critical Stop" },
    { L".Default", L".Default", L"Default Beep" },
    { L".Default", L"MailBeep", L"Desktop Mail Notification" },
    { L".Default", L"DeviceConnect", L"Device Connect" },
    { L".Default", L"DeviceDisconnect", L"Device Disconnect" },
    { L".Default", L"DeviceFail", L"Device Failed to Connect" },
    { L".Default", L"SystemExclamation", L"Exclamation" },
    { L".Default", L"LowBatteryAlarm", L"Low Battery Alarm" },
    { L".Default", L"Maximize", L"Maximize" },
    { L".Default", L"MenuCommand", L"Menu Command" },
    { L".Default", L"MenuPopup", L"Menu Pop-up" },
    { L".Default", L"Minimize", L"Minimize" },
    { L".Default", L"Notification.Default", L"Notification" },
    { L".Default", L"PrintComplete", L"Print Complete" },
    { L".Default", L"AppGPFault", L"Program Error" },
    { L".Default", L"SystemQuestion", L"Question" },
    { L".Default", L"RestoreDown", L"Restore Down" },
    { L".Default", L"RestoreUp", L"Restore Up" },
    { L".Default", L"SystemNotification", L"System Notification" },
    { L".Default", L"WindowsLogoff", L"Sign out" },
    { L".Default", L"WindowsLogon", L"Sign in" },
    { L".Default", L"WindowsUAC", L"Administrator permission prompt" },
    { L"Explorer", NULL, L"File Explorer" },
    { L"Explorer", L"BlockedPopup", L"Blocked Pop-up Window" },
    { L"Explorer", L"EmptyRecycleBin", L"Empty Recycle Bin" },
    { L"Explorer", L"Navigating", L"Start Navigation" },
    { L"Explorer", L"SecurityBand", L"Notification bar" },
};
#define NEV ARRAYSIZE(EVENTS)
static WCHAR g_file[NEV][MAX_PATH];     /* what the dialog has for each event ("" none) */
static WCHAR g_scheme[64];
static BOOL g_sounds_changed;

static BOOL sev_key(const struct sevent *e, const WCHAR *root, WCHAR *out, int cch)
{
    if (!e->key) return FALSE;
    _snwprintf(out, cch, L"%ls\\%ls\\%ls", root, e->app, e->key);
    out[cch - 1] = 0;
    return TRUE;
}

/* the machine's scheme (our own sounds) for an event, or "" */
static void machine_file(const struct sevent *e, WCHAR *out, int cch)
{
    WCHAR k[MAX_PATH], raw[MAX_PATH] = L"";
    out[0] = 0;
    if (!sev_key(e, MACHINE_APPS, k, MAX_PATH)) return;
    reg_sz(HKEY_LOCAL_MACHINE, k, NULL, raw, MAX_PATH);
    ExpandEnvironmentStringsW(raw, out, cch);
}

/* what the user's .Current says, or the machine's when the user never chose */
static void current_file(const struct sevent *e, WCHAR *out, int cch)
{
    WCHAR k[MAX_PATH], raw[MAX_PATH] = L"";
    HKEY h;
    out[0] = 0;
    if (!sev_key(e, APPS, k, MAX_PATH)) return;
    lstrcatW(k, L"\\.Current");
    if (RegOpenKeyExW(HKEY_CURRENT_USER, k, 0, KEY_READ, &h) == ERROR_SUCCESS) {
        DWORD cb = sizeof(raw), type;
        if (RegQueryValueExW(h, NULL, NULL, &type, (BYTE *)raw, &cb) != ERROR_SUCCESS) raw[0] = 0;
        raw[MAX_PATH - 1] = 0;
        RegCloseKey(h);
        ExpandEnvironmentStringsW(raw, out, cch);
        return;
    }
    machine_file(e, out, cch);
}

static void scheme_files(BOOL none)
{
    size_t i;
    for (i = 0; i < NEV; i++) {
        if (none) g_file[i][0] = 0;
        else machine_file(&EVENTS[i], g_file[i], MAX_PATH);
    }
}

static const WCHAR *short_name(const WCHAR *path)
{
    const WCHAR *b = wcsrchr(path, L'\\');
    return b ? b + 1 : path;
}

/* the Sounds list: (None), the scheme's folder's sounds, Windows' Media folder's */
static void files_fill(HWND combo, const WCHAR *select)
{
    WCHAR dir[2][MAX_PATH], pattern[MAX_PATH], path[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    int d, at = 0, n;
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)L"(None)");
    SendMessageW(combo, CB_SETITEMDATA, 0, 0);
    unix_to_dos(SCHEME_FILES, dir[0], MAX_PATH);
    GetWindowsDirectoryW(dir[1], MAX_PATH);
    lstrcatW(dir[1], L"\\Media");
    for (d = 0; d < 2; d++) {
        _snwprintf(pattern, MAX_PATH, L"%ls\\*.wav", dir[d]);
        pattern[MAX_PATH - 1] = 0;
        if ((h = FindFirstFileW(pattern, &fd)) == INVALID_HANDLE_VALUE) continue;
        do {
            WCHAR *copy;
            _snwprintf(path, MAX_PATH, L"%ls\\%ls", dir[d], fd.cFileName);
            path[MAX_PATH - 1] = 0;
            n = (int)SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)fd.cFileName);
            copy = _wcsdup(path);
            SendMessageW(combo, CB_SETITEMDATA, n, (LPARAM)copy);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (select && select[0]) {
        int i, count = (int)SendMessageW(combo, CB_GETCOUNT, 0, 0);
        at = -1;
        for (i = 1; i < count; i++) {
            const WCHAR *p = (const WCHAR *)SendMessageW(combo, CB_GETITEMDATA, i, 0);
            if (p && !_wcsicmp(p, select)) { at = i; break; }
        }
        if (at < 0) {   /* a file of the user's own, elsewhere */
            at = (int)SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)short_name(select));
            SendMessageW(combo, CB_SETITEMDATA, at, (LPARAM)_wcsdup(select));
        }
    }
    SendMessageW(combo, CB_SETCURSEL, at, 0);
}

static void files_free(HWND combo)
{
    int i, count = (int)SendMessageW(combo, CB_GETCOUNT, 0, 0);
    for (i = 1; i < count; i++) free((void *)SendMessageW(combo, CB_GETITEMDATA, i, 0));
}

static int ev_selected(HWND dlg)
{
    HWND lv = GetDlgItem(dlg, SD_EVENTS);
    int i = (int)SendMessageW(lv, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
    LVITEMW it = { LVIF_PARAM };
    if (i < 0) return -1;
    it.iItem = i;
    SendMessageW(lv, LVM_GETITEMW, 0, (LPARAM)&it);
    return EVENTS[it.lParam].key ? (int)it.lParam : -1;
}

static void ev_fill(HWND dlg)
{
    HWND lv = GetDlgItem(dlg, SD_EVENTS);
    int sel = ev_selected(dlg);
    size_t i;
    SendMessageW(lv, LVM_DELETEALLITEMS, 0, 0);
    for (i = 0; i < NEV; i++) {
        LVITEMW it = { LVIF_TEXT | LVIF_PARAM };
        WCHAR label[128];
        _snwprintf(label, 128, L"%ls%ls%ls", EVENTS[i].key ? L"    " : L"", EVENTS[i].label,
                   EVENTS[i].key && g_file[i][0] ? L"  \x266A" : L"");
        label[127] = 0;
        it.iItem = (int)i;
        it.pszText = label;
        it.lParam = (LPARAM)i;
        SendMessageW(lv, LVM_INSERTITEMW, 0, (LPARAM)&it);
    }
    if (sel >= 0) {
        LVITEMW st = { 0 };
        st.stateMask = st.state = LVIS_SELECTED | LVIS_FOCUSED;
        SendMessageW(lv, LVM_SETITEMSTATE, sel, (LPARAM)&st);
    }
}

static void ev_show(HWND dlg)
{
    int e = ev_selected(dlg);
    HWND combo = GetDlgItem(dlg, SD_FILE);
    files_free(combo);
    files_fill(combo, e >= 0 ? g_file[e] : NULL);
    EnableWindow(combo, e >= 0);
    EnableWindow(GetDlgItem(dlg, SD_BROWSE), e >= 0);
    EnableWindow(GetDlgItem(dlg, SD_TEST), e >= 0 && g_file[e][0]);
}

static void sounds_save(void)
{
    size_t i;
    WCHAR k[MAX_PATH];
    for (i = 0; i < NEV; i++) {
        if (!sev_key(&EVENTS[i], APPS, k, MAX_PATH)) continue;
        lstrcatW(k, L"\\.Current");
#ifndef SG_MUTANT_SOUNDS_NOOP
        reg_set_sz(HKEY_CURRENT_USER, k, NULL, g_file[i]);
#endif
    }
    reg_set_sz(HKEY_CURRENT_USER, APPEVENTS, NULL, g_scheme);
    reg_set_sz(HKEY_CURRENT_USER, APPEVENTS L"\\Names\\.Default", NULL, L"Stained Glass Default");
    reg_set_sz(HKEY_CURRENT_USER, APPEVENTS L"\\Names\\.None", NULL, L"No Sounds");
}

static INT_PTR CALLBACK sd_sounds_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG: {
        HWND c, lv;
        LVCOLUMNW col = { LVCF_WIDTH };
        RECT r = { 0, 0, 220, 0 };
        size_t i;
        cl_ctl(dlg, L"STATIC", L"A sound theme is a set of sounds applied to events in programs and in the "
                               L"desktop. You can select an existing scheme or save one you have modified.",
               SS_LEFT, 7, 7, 238, 26, -1);
        cl_ctl(dlg, L"STATIC", L"Sound Sc&heme:", SS_LEFT, 7, 36, 100, 9, -1);
        c = cl_ctl(dlg, L"COMBOBOX", NULL, WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 7, 47, 170, 60, SD_SCHEME);
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"Stained Glass Default");
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"No Sounds");
        g_scheme[0] = 0;
        reg_sz(HKEY_CURRENT_USER, APPEVENTS, NULL, g_scheme, ARRAYSIZE(g_scheme));
        if (!g_scheme[0]) lstrcpyW(g_scheme, L".Default");
        SendMessageW(c, CB_SETCURSEL, !lstrcmpiW(g_scheme, L".None") ? 1 : 0, 0);
        cl_ctl(dlg, L"STATIC", L"To change sounds, click a program event in the following list and then select a "
                               L"sound to apply. You can save the changes as a new sound scheme.",
               SS_LEFT, 7, 66, 238, 18, -1);
        cl_ctl(dlg, L"STATIC", L"Program &Events:", SS_LEFT, 7, 86, 100, 9, -1);
        lv = cl_ctl(dlg, WC_LISTVIEWW, NULL, WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS |
                    LVS_NOCOLUMNHEADER, 7, 97, 238, 72, SD_EVENTS);
        SendMessageW(lv, LVM_SETEXTENDEDLISTVIEWSTYLE, LVS_EX_FULLROWSELECT, LVS_EX_FULLROWSELECT);
        MapDialogRect(dlg, &r);
        col.cx = r.right;
        SendMessageW(lv, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
        cl_ctl(dlg, L"STATIC", L"&Sounds:", SS_LEFT, 7, 175, 60, 9, -1);
        cl_ctl(dlg, L"COMBOBOX", NULL, WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 7, 186, 130, 100, SD_FILE);
        cl_ctl(dlg, L"BUTTON", L"&Test", WS_TABSTOP, 142, 185, 50, 14, SD_TEST);
        cl_ctl(dlg, L"BUTTON", L"&Browse...", WS_TABSTOP, 195, 185, 50, 14, SD_BROWSE);
        for (i = 0; i < NEV; i++) current_file(&EVENTS[i], g_file[i], MAX_PATH);
        g_sounds_changed = FALSE;
        ev_fill(dlg);
        ev_show(dlg);
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case SD_SCHEME:
            if (HIWORD(wp) == CBN_SELCHANGE) {
                BOOL none = SendDlgItemMessageW(dlg, SD_SCHEME, CB_GETCURSEL, 0, 0) == 1;
                lstrcpyW(g_scheme, none ? L".None" : L".Default");
                scheme_files(none);
                g_sounds_changed = TRUE;
                ev_fill(dlg);
                ev_show(dlg);
                cl_changed(dlg);
            }
            return TRUE;
        case SD_FILE:
            if (HIWORD(wp) == CBN_SELCHANGE) {
                int e = ev_selected(dlg), i = (int)SendDlgItemMessageW(dlg, SD_FILE, CB_GETCURSEL, 0, 0);
                const WCHAR *p = i > 0 ? (const WCHAR *)SendDlgItemMessageW(dlg, SD_FILE, CB_GETITEMDATA, i, 0) : NULL;
                if (e >= 0) {
                    lstrcpynW(g_file[e], p ? p : L"", MAX_PATH);
                    g_sounds_changed = TRUE;
                    ev_fill(dlg);
                    EnableWindow(GetDlgItem(dlg, SD_TEST), g_file[e][0]);
                    cl_changed(dlg);
                }
            }
            return TRUE;
        case SD_TEST: {
            int e = ev_selected(dlg);
            if (e >= 0 && g_file[e][0]) PlaySoundW(g_file[e], NULL, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
            return TRUE;
        }
        case SD_BROWSE: {
            int e = ev_selected(dlg);
            WCHAR file[MAX_PATH] = L"";
            OPENFILENAMEW ofn = { sizeof(ofn) };
            if (e < 0) return TRUE;
            ofn.hwndOwner = dlg;
            ofn.lpstrFilter = L"Wave Files (*.wav)\0*.wav\0";
            ofn.lpstrFile = file;
            ofn.nMaxFile = MAX_PATH;
            ofn.lpstrTitle = L"Browse for new";
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
            if (GetOpenFileNameW(&ofn)) {
                lstrcpynW(g_file[e], file, MAX_PATH);
                g_sounds_changed = TRUE;
                ev_fill(dlg);
                ev_show(dlg);
                cl_changed(dlg);
            }
            return TRUE;
        }
        }
        break;
    case WM_NOTIFY: {
        NMHDR *nm = (NMHDR *)lp;
        if (nm->idFrom == SD_EVENTS && nm->code == LVN_ITEMCHANGED && (((NMLISTVIEW *)lp)->uNewState & LVIS_SELECTED))
            ev_show(dlg);
        if (nm->code == PSN_APPLY) {
            if (g_sounds_changed) sounds_save();
            g_sounds_changed = FALSE;
            SetWindowLongPtrW(dlg, DWLP_MSGRESULT, PSNRET_NOERROR);
            return TRUE;
        }
        break;
    }
    case WM_DESTROY:
        files_free(GetDlgItem(dlg, SD_FILE));
        break;
    }
    return FALSE;
}

/* ---- Communications: ducking ------------------------------------------------------ */
static INT_PTR CALLBACK sd_comms_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG: {
        DWORD v = reg_dword(HKEY_CURRENT_USER, DUCKING, L"UserDuckingPreference", 1);
        cl_ctl(dlg, L"STATIC", L"The volume of other sounds can be adjusted automatically when you are using "
                               L"your PC to place or receive calls.", SS_LEFT, 46, 12, 199, 26, -1);
        cl_ctl(dlg, L"STATIC", L"When communications activity is detected:", SS_LEFT, 46, 44, 199, 9, -1);
        cl_radio(dlg, L"&Mute all other sounds", 56, 58, 185, SD_DUCK0, TRUE, v == 0);
        cl_radio(dlg, L"&Reduce the volume of other sounds by 80%", 56, 72, 185, SD_DUCK1, FALSE, v == 1 || v > 3);
        cl_radio(dlg, L"R&educe the volume of other sounds by 50%", 56, 86, 185, SD_DUCK2, FALSE, v == 2);
        cl_radio(dlg, L"&Do nothing", 56, 100, 185, SD_DUCK3, FALSE, v == 3);
        return TRUE;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == BN_CLICKED) cl_changed(dlg);
        return TRUE;
    case WM_NOTIFY:
        if (((NMHDR *)lp)->code == PSN_APPLY) {
            int i;
            for (i = 0; i < 4; i++)
                if (cl_checked(dlg, SD_DUCK0 + i)) reg_set_dword(HKEY_CURRENT_USER, DUCKING, L"UserDuckingPreference", i);
            SetWindowLongPtrW(dlg, DWLP_MSGRESULT, PSNRET_NOERROR);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

int sound_main(int tab)
{
    PROPSHEETPAGEW p[4];
    sd_load();
    cl_page(&p[0], L"Playback", sd_playback_proc);
    cl_page(&p[1], L"Recording", sd_recording_proc);
    cl_page(&p[2], L"Sounds", sd_sounds_proc);
    cl_page(&p[3], L"Communications", sd_comms_proc);
    cl_sheet(L"Sound", p, 4, tab);
    return 0;
}
