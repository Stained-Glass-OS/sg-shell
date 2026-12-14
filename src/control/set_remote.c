/* sg-control -- Settings > System > Remote Desktop (ms-settings:remotedesktop), ledger i1428.
 *
 * David 2026-12-13: "Remote desktop should have a toggle. Potentially a registry setting to be
 * toggled as well as a settings GUI." The switch is the registry's, where Windows keeps it:
 * HKLM\SYSTEM\CurrentControlSet\Control\Terminal Server\fDenyTSConnections (1 off, the default;
 * 0 on), or Group Policy's HKLM\SOFTWARE\Policies\Microsoft\Windows NT\Terminal Services value,
 * which wins and greys the switch. sg-session's sg-remote-desktop turns sg-rdpd and the firewall's
 * Remote Desktop group on or off when the registry says so -- whoever set it (regedit, reg.exe,
 * PowerShell, a policy). Turning it on or off is an administrator's, as on Windows: the elevated
 * copy of this program (SYSTEM) writes the value and asks sg-admind for "remote-desktop on|off",
 * which applies it at once instead of when Wine next writes the registry to disk.
 *
 * No Network Level Authentication box: sg-rdpd checks the password through PAM after a TLS
 * connection (it keeps no NT hashes, ADR 0010), so there is nothing for NLA to require.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include "settings.h"

#define RD_KEY L"System\\CurrentControlSet\\Control\\Terminal Server"
#define RD_POLICY_KEY L"Software\\Policies\\Microsoft\\Windows NT\\Terminal Services"
#define RD_VALUE L"fDenyTSConnections"
#define RD_UNSET 0xffffffffu

enum { CMD_RD_TOGGLE = SHIELD_ID(CMD_PAGE_FIRST + 1), CMD_RD_COPY = CMD_PAGE_FIRST + 2, CMD_RD_FIREWALL };

/* Group Policy's value: RD_UNSET when no policy sets it */
static DWORD rd_policy(void)
{
#ifdef SG_MUTANT_RD_IGNORE_POLICY
    return RD_UNSET;
#endif
    return reg_dword(HKEY_LOCAL_MACHINE, RD_POLICY_KEY, RD_VALUE, RD_UNSET);
}

/* Remote Desktop is on: fDenyTSConnections 0 -- the policy's when it has one */
static BOOL rd_enabled(void)
{
    DWORD p = rd_policy();
    if (p != RD_UNSET) return p == 0;
    return reg_dword(HKEY_LOCAL_MACHINE, RD_KEY, RD_VALUE, 1) == 0;
}

static void pc_name(WCHAR *out, DWORD cch)
{
    if (!GetComputerNameExW(ComputerNameDnsHostname, out, &cch) || !out[0]) {
        cch = MAX_COMPUTERNAME_LENGTH + 1;
        if (!GetComputerNameW(out, &cch)) lstrcpyW(out, L"this PC");
    }
}

void set_build_remote(void)
{
    WCHAR name[256], line[512];
    BOOL managed = rd_policy() != RD_UNSET, on = rd_enabled();
    HWND t;
    int y = st_title(L"Remote Desktop");
    pc_name(name, ARRAYSIZE(name));
    y = st_para(y, L"Remote Desktop lets you connect to and control this PC from another device by using a Remote "
                   L"Desktop client, such as Remote Desktop Connection (mstsc). You sign in with an account on this PC "
                   L"and its password; you get your own desktop, as if you were sitting at the PC.");
    t = st_toggle(&y, L"Enable Remote Desktop", on, CMD_RD_TOGGLE);
    if (managed) {
        EnableWindow(t, FALSE);
        y = st_para(y, L"Some of these settings are managed by your organization.");
    }
    if (!is_elevated())
        y = st_para(y, L"Turning Remote Desktop on or off needs an administrator's permission.");
    y = st_para(y, on ? L"Other devices can connect to this PC. Stained Glass Firewall lets Remote Desktop connections in "
                        L"on every network (its Remote Desktop group)."
                      : L"Nobody can connect to this PC remotely. Turning it on also lets Remote Desktop connections in "
                        L"through Stained Glass Firewall.");

    y = st_head(y, L"How to connect to this PC");
    _snwprintf(line, ARRAYSIZE(line), L"Use this PC name to connect from your remote device: %ls", name);
    y = st_text(y, line);
    y = st_row(y, L"PC name", name);
    y = st_row(y, L"Port", L"3389");
    st_button(&y, L"Copy", CMD_RD_COPY);
    y = st_para(y, L"Don't have a Remote Desktop client on your remote device? Use Remote Desktop Connection on "
                   L"another Stained Glass PC, or any RDP client on other devices.");

    y = st_head(y, L"User accounts");
    y = st_para(y, L"Accounts on this PC can connect with their own password. A person already signed in at the PC "
                   L"keeps their apps: connecting as them moves their session to the remote device, and the PC's "
                   L"screen locks.");

    y = st_head(y, L"Security");
    y = st_para(y, L"Connections are encrypted (TLS), and the password is checked before anything on this PC is "
                   L"shown. Network Level Authentication (NLA) is not used: this PC keeps no password hashes for it to "
                   L"check against.");
    st_link(&y, L"Firewall & network protection", CMD_RD_FIREWALL);
}

BOOL set_cmd_remote(int id, int code, HWND ctl)
{
    WCHAR name[256];
    (void)code;
    switch (id) {
    case CMD_RD_TOGGLE: {
        BOOL want = st_checked(ctl);
        if (rd_policy() != RD_UNSET || want == rd_enabled()) { refresh_page(); return TRUE; }
        if (want && MessageBoxW(g_main, L"Enable Remote Desktop?\n\nYou and other accounts on this PC will be able to "
                                L"connect to this PC from other devices with their passwords. Stained Glass Firewall "
                                L"will let Remote Desktop connections in.", L"Remote Desktop Settings",
                                MB_OKCANCEL | MB_ICONQUESTION) != IDOK) {
            refresh_page();
            return TRUE;
        }
        if (run_elevated(want ? L"/admin remote-desktop on" : L"/admin remote-desktop off")) refresh_when_back();
        else refresh_page();
        return TRUE;
    }
    case CMD_RD_COPY:
        pc_name(name, ARRAYSIZE(name));
        if (OpenClipboard(g_main)) {
            HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (lstrlenW(name) + 1) * sizeof(WCHAR));
            EmptyClipboard();
            if (h) {
                lstrcpyW(GlobalLock(h), name);
                GlobalUnlock(h);
                if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
            }
            CloseClipboard();
            st_status(L"Copied");
        }
        return TRUE;
    case CMD_RD_FIREWALL:
        navigate(PG_S_FIREWALL);
        return TRUE;
    }
    return FALSE;
}

/* ---- the elevated half: /admin remote-desktop on|off ----------------------------------- */
int remote_desktop_admin(int argc, WCHAR **argv)
{
    WCHAR msg[512];
    DWORD before;
    BOOL on;
    if (argc < 2 || (lstrcmpW(argv[1], L"on") && lstrcmpW(argv[1], L"off"))) return 2;
    on = !lstrcmpW(argv[1], L"on");
    if (rd_policy() != RD_UNSET) {
        message(NULL, L"Remote Desktop", L"Some settings are managed by your organization: Remote Desktop is set by Group Policy.", TRUE);
        return 1;
    }
    before = reg_dword(HKEY_LOCAL_MACHINE, RD_KEY, RD_VALUE, RD_UNSET);
#ifdef SG_MUTANT_RD_NO_REGISTRY
    if (0) {
#else
    if (!reg_set_dword(HKEY_LOCAL_MACHINE, RD_KEY, RD_VALUE, on ? 0 : 1)) {
#endif
        message(NULL, L"Remote Desktop", L"Remote Desktop could not be changed: the registry refused the change.", TRUE);
        return 1;
    }
    {
        const WCHAR *req[] = { L"remote-desktop", on ? L"on" : L"off" };
        if (admin_request(req, 2, msg, ARRAYSIZE(msg), 120000)) return 0;
    }
    /* not applied: the registry says what is true */
    if (before == RD_UNSET) {
        HKEY k;
        if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, RD_KEY, 0, KEY_SET_VALUE, &k)) { RegDeleteValueW(k, RD_VALUE); RegCloseKey(k); }
    } else reg_set_dword(HKEY_LOCAL_MACHINE, RD_KEY, RD_VALUE, before);
    message(NULL, L"Remote Desktop", msg[0] ? msg : L"Remote Desktop could not be changed.", TRUE);
    return 1;
}
