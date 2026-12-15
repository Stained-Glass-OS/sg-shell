/* SG Store's gate stand-ins, one program by name and switches:
 *
 *   winget.exe install --id X ...   a stand-in winget: logs its arguments to
 *                                   C:\gate\winget.log and runs %SG_FAKE_SETUP% /S
 *   <any> ARGS                      an installer: logs its arguments to
 *                                   C:\gate\setup.log, copies itself into
 *                                   C:\Program Files\%SG_FAKE_DIR% and writes an
 *                                   Uninstall entry (%SG_FAKE_KEY%: DisplayName
 *                                   %SG_FAKE_DISPLAY%, DisplayVersion
 *                                   %SG_FAKE_VERSION%) so SG Store detects it,
 *                                   whose DisplayIcon is app.exe -- or, with
 *                                   %SG_FAKE_LINK%, an uninstaller, and
 *                                   shortcuts in all users' Start menu: the
 *                                   program's and "Uninstall <name>"
 *   app.exe ARGS                    the installed program: logs its arguments
 *                                   to C:\gate\launch.log (Open started it)
 *   uninst.exe /key=K ARGS          its uninstaller (the entry's UninstallString
 *                                   /ui, QuietUninstallString /quiet): logs its
 *                                   arguments to C:\gate\uninstall.log and
 *                                   deletes the Uninstall entry K
 *   msiexec.exe /X{GUID} ARGS       a Windows Installer: logs its arguments to
 *                                   C:\gate\uninstall.log; with /qn deletes the
 *                                   Uninstall entry {GUID}
 *   <any> /Q /T:"DIR" /C              an IExpress package, unpacking: copies
 *                                   the files of %SG_FAKE_MSIS% into DIR
 * %SG_FAKE_SLEEP% (ms): the installer takes that long (the store's queue).
 * %SG_FAKE_BESIDE%: the installer stops with code 67 unless that file is in its folder (MobaXterm).
 * %SG_FAKE_HANDOFF% (ms): uninst.exe hands off to a child that removes the app that much later.
 * C:\gate\hold: app.exe stays running while it exists (a minute at most).
 * %SG_FAKE_SELFGONE% (ms): uninst.exe's file goes at once, its entry that much later, from Unix (Emacs).
 * %SG_FAKE_NOKEY%: it writes no Uninstall entry (DOSBox 0.74-3); uninst.exe /rmfiles deletes app.exe.
 * %SG_FAKE_LATE%: with %SG_FAKE_NOKEY%, no app.exe either (the gate puts it there later: Dropbox).
 * %SG_FAKE_LINKDIR%: with %SG_FAKE_LINK%, the program's shortcut is in that folder of all
 *                                   users' Programs (GOG GALAXY's: GOG.com\GOG GALAXY)
 * %SG_FAKE_LINKNAME%: with %SG_FAKE_LINK%, the program's shortcut is named that, not as the
 *                                   app (FreeOffice's TextMaker in "SoftMaker FreeOffice 2024")
 * %SG_FAKE_DESKLINK%: the installer also puts on the Desktop "<that>.lnk" (to app.exe), "<that>
 *                                   Tool.lnk" (to uninst.exe, which stays) and "<that> Other.lnk" (to
 *                                   notepad.exe); uninst.exe deletes app.exe and leaves the shortcuts
 *                                   (GeoGebra's, made by its own install hook)
 * %SG_FAKE_DECOY%: a second program named as the app, "<name> Renderer.exe" (GOG GALAXY's
 *                                   notifications renderer, which shuts down without its client)
 * <any> /stay                       a program left running (60 s; its process id
 *                                   to %SG_FAKE_PIDFILE%): the store
 *                                   closes the app's own before its uninstaller;
 *                                   uninst.exe logs "app-running" when an
 *                                   app.exe still runs
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <windows.h>
#include <shlobj.h>
#include <objbase.h>
#include <stdio.h>
#include <wchar.h>
#include <tlhelp32.h>

static void logline(const WCHAR *file, const WCHAR *text)
{
    char u[8192];
    FILE *f;
    CreateDirectoryW(L"C:\\gate", NULL);
    if (!(f = _wfopen(file, L"ab"))) return;
    WideCharToMultiByte(CP_UTF8, 0, text, -1, u, sizeof(u), NULL, NULL);
    fprintf(f, "%s\n", u);
    fclose(f);
}

static void sz(HKEY root, const WCHAR *sub, const WCHAR *name, const WCHAR *val)
{
    HKEY k;
    if (RegCreateKeyExW(root, sub, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL)) return;
    RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)val, (DWORD)(wcslen(val) + 1) * sizeof(WCHAR));
    RegCloseKey(k);
}

static void shortcut(const WCHAR *lnk, const WCHAR *target, const WCHAR *args)
{
    IShellLinkW *sl;
    IPersistFile *pf;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) return;
    sl->lpVtbl->SetPath(sl, target);
    sl->lpVtbl->SetArguments(sl, args);
    if (SUCCEEDED(sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void **)&pf))) {
        pf->lpVtbl->Save(pf, lnk, TRUE);
        pf->lpVtbl->Release(pf);
    }
    sl->lpVtbl->Release(sl);
}

static void env(const WCHAR *name, const WCHAR *def, WCHAR *out, int cch)
{
    if (!GetEnvironmentVariableW(name, out, cch) || !out[0]) lstrcpynW(out, def, cch);
}

int wmain(int argc, WCHAR **argv)
{
    WCHAR self[MAX_PATH], *base, *args = GetCommandLineW();
    WCHAR key[128], display[128], version[64], dir[128];
    WCHAR sub[512], pf[MAX_PATH], dest[MAX_PATH], exe[MAX_PATH];
    (void)argc; (void)argv;
    GetModuleFileNameW(NULL, self, MAX_PATH);
    base = wcsrchr(self, '\\') ? wcsrchr(self, '\\') + 1 : self;

    if (wcsstr(args, L" /stay")) {   /* a running program (Dropbox in the person's session) */
        WCHAR pidfile[MAX_PATH], id[16];
        if (GetEnvironmentVariableW(L"SG_FAKE_PIDFILE", pidfile, MAX_PATH)) {   /* its process id, for the gate */
            swprintf(id, ARRAYSIZE(id), L"%lu", GetCurrentProcessId());
            logline(pidfile, id);
        }
        Sleep(60000);
        return 0;
    }

    if (!_wcsicmp(base, L"winget.exe")) {
        WCHAR setup[MAX_PATH], cmd[MAX_PATH + 16];
        STARTUPINFOW si = { sizeof(si) };
        PROCESS_INFORMATION pi;
        DWORD code = 1;
        logline(L"C:\\gate\\winget.log", args);
        if (!GetEnvironmentVariableW(L"SG_FAKE_SETUP", setup, MAX_PATH)) return 2;
        swprintf(cmd, MAX_PATH + 16, L"\"%ls\" /S", setup);
        if (!CreateProcessW(setup, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 3;
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &code);
        return (int)code;
    }

    /* GateUninstaller.exe: an app that is an uninstaller itself (Bulk Crap Uninstaller) */
    if (!_wcsicmp(base, L"app.exe") || !_wcsicmp(base, L"GateUninstaller.exe")) {
        logline(L"C:\\gate\\launch.log", args);
        {   /* C:\gate\hold there: it keeps running while it is (a minute at most) -- an app
             * package's program running under an update */
            int i;
            for (i = 0; i < 600 && GetFileAttributesW(L"C:\\gate\\hold") != INVALID_FILE_ATTRIBUTES; i++) Sleep(100);
        }
        return 0;
    }

    {   /* %SG_FAKE_BESIDE%: an installer that reads a file beside it (MobaXterm's MSI, its .dat) */
        WCHAR beside[MAX_PATH], nextto[MAX_PATH];
        if (GetEnvironmentVariableW(L"SG_FAKE_BESIDE", beside, MAX_PATH)) {
            lstrcpynW(nextto, self, MAX_PATH);
            if (wcsrchr(nextto, '\\')) wcsrchr(nextto, '\\')[1] = 0;
            if (lstrlenW(nextto) + lstrlenW(beside) < MAX_PATH) lstrcatW(nextto, beside);
            if (GetFileAttributesW(nextto) == INVALID_FILE_ATTRIBUTES) return 67;
        }
    }

    /* msiexec.exe /X{GUID} ...: a stand-in Windows Installer (found in the store's own folder before
     * the system's): logs its arguments to C:\gate\uninstall.log and deletes the Uninstall entry
     * {GUID}, as a removal would -- only when told /qn (DYMO Connect's MSI removed nothing with its
     * full UI) */
    if (!_wcsicmp(base, L"msiexec.exe")) {
        const WCHAR *x = wcsstr(args, L"/X{");
        logline(L"C:\\gate\\uninstall.log", args);
        if (x && wcsstr(args, L" /qn")) {
            WCHAR sub[256], guid[64];
            int n = 0;
            for (x += 2; *x && *x != L' ' && n < 63; x++) guid[n++] = *x;
            guid[n] = 0;
            swprintf(sub, ARRAYSIZE(sub), L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\%ls", guid);
            RegDeleteKeyW(HKEY_LOCAL_MACHINE, sub);
        }
        return 0;
    }

    /* (also under Inno Setup's name, unins000.exe: the Inno uninstall case) */
    if (!_wcsicmp(base, L"uninst.exe") || (!_wcsnicmp(base, L"unins", 5) && lstrlenW(base) == 12 &&
                                           !_wcsicmp(base + 8, L".exe"))) {
        const WCHAR *k = wcsstr(args, L"/key=");
        WCHAR ms[16];
        /* %SG_FAKE_HANDOFF% (ms): like Opera's, it hands off to a child and exits
         * at once; the child removes the app that much later */
        if (!wcsstr(args, L"/child") && GetEnvironmentVariableW(L"SG_FAKE_HANDOFF", ms, ARRAYSIZE(ms))) {
            WCHAR cl[2048];
            STARTUPINFOW si = { sizeof(si) };
            PROCESS_INFORMATION pi;
            swprintf(cl, ARRAYSIZE(cl), L"\"%ls\" %ls /child", self, args);
            if (CreateProcessW(self, cl, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
            return 0;
        }
        if (wcsstr(args, L"/child") && GetEnvironmentVariableW(L"SG_FAKE_HANDOFF", ms, ARRAYSIZE(ms))) Sleep(_wtoi(ms));
        logline(L"C:\\gate\\uninstall.log", args);
        {   /* the compatibility layers it was started with (a person's own entry: RunAsInvoker) */
            WCHAR layer[256], line[300];
            if (GetEnvironmentVariableW(L"__COMPAT_LAYER", layer, ARRAYSIZE(layer))) {
                swprintf(line, ARRAYSIZE(line), L"layer=%ls", layer);
                logline(L"C:\\gate\\uninstall.log", line);
            }
        }
        {   /* is the app still running (its files in use)? */
            PROCESSENTRY32W pe = { sizeof(pe) };
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (snap != INVALID_HANDLE_VALUE && Process32FirstW(snap, &pe)) do
                if (!_wcsicmp(pe.szExeFile, L"app.exe")) { logline(L"C:\\gate\\uninstall.log", L"app-running"); break; }
            while (Process32NextW(snap, &pe));
            if (snap != INVALID_HANDLE_VALUE) CloseHandle(snap);
        }
        if (wcsstr(args, L"/rmfiles") || GetEnvironmentVariableW(L"SG_FAKE_DESKLINK", NULL, 0)) {    /* DOSBox's: it removes its files, and has no entry to remove */
            WCHAR app[MAX_PATH], *slash;
            lstrcpynW(app, self, MAX_PATH);
            if ((slash = wcsrchr(app, L'\\'))) lstrcpyW(slash + 1, L"app.exe");
            DeleteFileW(app);
        }
        if (k) {
            WCHAR name[128], ms2[16], wine[MAX_PATH];
            int n = 0;
            for (k += 5; *k && *k != L' ' && n < 127; k++) name[n++] = *k;
            name[n] = 0;
            swprintf(sub, ARRAYSIZE(sub), L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\%ls", name);
            /* %SG_FAKE_SELFGONE% (ms): like Emacs's NSIS uninstaller, run elevated
             * (its copy in no process the store sees): the uninstaller file goes
             * first, the entry that much later, from Unix (%SG_FAKE_WINE%) */
            if (GetEnvironmentVariableW(L"SG_FAKE_SELFGONE", ms2, ARRAYSIZE(ms2)) &&
                GetEnvironmentVariableW(L"SG_FAKE_WINE", wine, MAX_PATH)) {
                char *(__cdecl *unix_name)(const WCHAR *) = (void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "wine_get_unix_file_name");
                char *u = unix_name ? unix_name(self) : NULL;
                WCHAR cl[2048];
                STARTUPINFOW si = { sizeof(si) };
                PROCESS_INFORMATION pi;
                if (!u) return 7;
                swprintf(cl, ARRAYSIZE(cl), L"sh -c \"( sleep 1; rm -f '%hs'; sleep %d; '%ls' reg delete 'HKLM\\%ls' /f ) >/dev/null 2>&1 &\"",
                         u, _wtoi(ms2) / 1000, wine, sub);
                if (!CreateProcessW(L"\\\\?\\unix\\bin\\sh", cl, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 8;
                WaitForSingleObject(pi.hProcess, 10000);
                CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
                return 0;
            }
            RegDeleteKeyW(HKEY_LOCAL_MACHINE, sub);
            RegDeleteKeyW(HKEY_CURRENT_USER, sub);
        }
        /* %SG_FAKE_AFTER% (ms): like an NSIS uninstaller, the entry goes first
         * and its Start-menu shortcuts that much later (Wireshark, Mp3tag) */
        if (GetEnvironmentVariableW(L"SG_FAKE_AFTER", ms, ARRAYSIZE(ms))) {
            Sleep(_wtoi(ms));
            logline(L"C:\\gate\\after.log", L"shortcuts removed");
        }
        return 0;
    }

    logline(L"C:\\gate\\setup.log", args);
    {   /* the compatibility layers it was started with: SG Store's RunAsInvoker for one person's install */
        WCHAR layer[256];
        if (GetEnvironmentVariableW(L"__COMPAT_LAYER", layer, ARRAYSIZE(layer))) logline(L"C:\\gate\\layer.log", layer);
    }
    {
        const WCHAR *t = wcsstr(args, L"/T:");
        WCHAR from[MAX_PATH], to[MAX_PATH], pat[MAX_PATH], a[MAX_PATH], b[MAX_PATH];
        WIN32_FIND_DATAW fd;
        HANDLE find;
        int n = 0;
        if (t && wcsstr(args, L" /C") && GetEnvironmentVariableW(L"SG_FAKE_MSIS", from, MAX_PATH)) {
            for (t += 3; *t == L'"'; t++);
            while (*t && *t != L'"' && n < MAX_PATH - 1) to[n++] = *t++;
            to[n] = 0;
            swprintf(pat, MAX_PATH, L"%ls\\*", from);
            if ((find = FindFirstFileW(pat, &fd)) == INVALID_HANDLE_VALUE) return 4;
            do {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                swprintf(a, MAX_PATH, L"%ls\\%ls", from, fd.cFileName);
                swprintf(b, MAX_PATH, L"%ls\\%ls", to, fd.cFileName);
                CopyFileW(a, b, FALSE);
            } while (FindNextFileW(find, &fd));
            FindClose(find);
            return 0;
        }
    }
    {
        WCHAR ms[16];
        if (GetEnvironmentVariableW(L"SG_FAKE_SLEEP", ms, ARRAYSIZE(ms))) Sleep(_wtoi(ms));
        /* %SG_FAKE_RELAUNCH% (ms): like InstallShield's setup.exe (DYMO Label 8), it
         * starts a copy of itself from %TEMP% and exits at once; the copy installs
         * that much later */
        if (GetEnvironmentVariableW(L"SG_FAKE_RELAUNCH", ms, ARRAYSIZE(ms))) {
            WCHAR wine[MAX_PATH];
            /* %SG_FAKE_ORPHAN%: the copy is started from Unix (%SG_FAKE_WINE%), so it
             * has no parent -- as the elevation broker's children have none */
            if (!wcsstr(args, L" /relaunched") && GetEnvironmentVariableW(L"SG_FAKE_ORPHAN", wine, MAX_PATH) &&
                GetEnvironmentVariableW(L"SG_FAKE_WINE", wine, MAX_PATH)) {
                WCHAR tmp[MAX_PATH], copy[MAX_PATH], cl[2048];
                STARTUPINFOW si = { sizeof(si) };
                PROCESS_INFORMATION pi;
                GetTempPathW(MAX_PATH, tmp);
                swprintf(copy, MAX_PATH, L"%lsfake-orphan-setup.exe", tmp);
                CopyFileW(self, copy, FALSE);
                swprintf(cl, ARRAYSIZE(cl), L"sh -c \"'%ls' '%ls' /relaunched >/dev/null 2>&1 &\"", wine, copy);
                if (!CreateProcessW(L"\\\\?\\unix\\bin\\sh", cl, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 6;
                WaitForSingleObject(pi.hProcess, 10000);
                CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
                Sleep(1500);   /* the copy is up before this one ends */
                return 0;
            }
            if (!wcsstr(args, L" /relaunched")) {
                WCHAR tmp[MAX_PATH], copy[MAX_PATH], cl[2048];
                STARTUPINFOW si = { sizeof(si) };
                PROCESS_INFORMATION pi;
                GetTempPathW(MAX_PATH, tmp);
                swprintf(copy, MAX_PATH, L"%lsfake-relaunch-setup.exe", tmp);
                CopyFileW(self, copy, FALSE);
                swprintf(cl, ARRAYSIZE(cl), L"\"%ls\" /relaunched", copy);
                if (!CreateProcessW(copy, cl, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 5;
                CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
                return 0;
            }
            Sleep(_wtoi(ms));
        }
    }
    {   /* %SG_FAKE_EXIT%: an installer that fails with that code, installing nothing */
        WCHAR code[16];
        if (GetEnvironmentVariableW(L"SG_FAKE_EXIT", code, ARRAYSIZE(code))) return _wtoi(code);
    }
    env(L"SG_FAKE_KEY", L"FakeApp", key, ARRAYSIZE(key));
    env(L"SG_FAKE_DISPLAY", L"Fake App", display, ARRAYSIZE(display));
    env(L"SG_FAKE_VERSION", L"1.10.0", version, ARRAYSIZE(version));
    env(L"SG_FAKE_DIR", L"Fake App", dir, ARRAYSIZE(dir));

    ExpandEnvironmentStringsW(L"%ProgramFiles%", pf, MAX_PATH);
    swprintf(dest, MAX_PATH, L"%ls\\%ls", pf, dir);
    CreateDirectoryW(dest, NULL);
    swprintf(exe, MAX_PATH, L"%ls\\app.exe", dest);
    CopyFileW(self, exe, FALSE);
    if (GetEnvironmentVariableW(L"SG_FAKE_DECOY", NULL, 0)) {
        WCHAR decoy[MAX_PATH];
        swprintf(decoy, MAX_PATH, L"%ls\\%ls Renderer.exe", dest, display);
        CopyFileW(self, decoy, FALSE);
    }

    if (GetEnvironmentVariableW(L"SG_FAKE_NOKEY", NULL, 0)) {   /* DOSBox 0.74-3's: files and an uninstaller, no entry */
        WCHAR un[MAX_PATH];
        swprintf(un, MAX_PATH, L"%ls\\uninst.exe", dest);
        CopyFileW(self, un, FALSE);
        /* %SG_FAKE_LATE%: and no app.exe yet -- Dropbox's offline installer
         * returns while its updater service still puts the client in place */
        if (GetEnvironmentVariableW(L"SG_FAKE_LATE", NULL, 0)) DeleteFileW(exe);
        return 0;
    }
    swprintf(sub, ARRAYSIZE(sub), L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\%ls", key);
    sz(HKEY_LOCAL_MACHINE, sub, L"DisplayName", display);
    sz(HKEY_LOCAL_MACHINE, sub, L"DisplayVersion", version);
    sz(HKEY_LOCAL_MACHINE, sub, L"Publisher", L"The gate");
    {
        WCHAR un[MAX_PATH], cmd[MAX_PATH + 160];
        swprintf(un, MAX_PATH, L"%ls\\uninst.exe", dest);
        CopyFileW(self, un, FALSE);
        swprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\" /key=%ls /ui", un, key);
        sz(HKEY_LOCAL_MACHINE, sub, L"UninstallString", cmd);
        swprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\" /key=%ls /quiet", un, key);
        sz(HKEY_LOCAL_MACHINE, sub, L"QuietUninstallString", cmd);
    }
    if (GetEnvironmentVariableW(L"SG_FAKE_LINK", NULL, 0)) {
        WCHAR programs[MAX_PATH], lnk[MAX_PATH], icon[MAX_PATH];
        swprintf(icon, MAX_PATH, L"%ls\\uninst.exe,0", dest);
        sz(HKEY_LOCAL_MACHINE, sub, L"DisplayIcon", icon);
        CoInitialize(NULL);
        SHGetFolderPathW(NULL, CSIDL_COMMON_PROGRAMS, NULL, 0, programs);
        swprintf(lnk, MAX_PATH, L"%ls\\Uninstall %ls.lnk", programs, display);
        shortcut(lnk, exe, L"/uninstall");
        {
            WCHAR linkdir[MAX_PATH], folder[MAX_PATH], linkname[128];
            if (GetEnvironmentVariableW(L"SG_FAKE_LINKDIR", linkdir, MAX_PATH)) {
                swprintf(folder, MAX_PATH, L"%ls\\%ls", programs, linkdir);
                SHCreateDirectoryExW(NULL, folder, NULL);
            } else lstrcpyW(folder, programs);
            if (!GetEnvironmentVariableW(L"SG_FAKE_LINKNAME", linkname, ARRAYSIZE(linkname))) lstrcpynW(linkname, display, ARRAYSIZE(linkname));
            swprintf(lnk, MAX_PATH, L"%ls\\%ls.lnk", folder, linkname);
        }
        shortcut(lnk, exe, L"/from-shortcut");
        CoUninitialize();
    } else if (!GetEnvironmentVariableW(L"SG_FAKE_NOICON", NULL, 0)) {   /* AIMP's: no icon, no shortcut */
        WCHAR icon[MAX_PATH];
        swprintf(icon, MAX_PATH, L"%ls,0", exe);
        sz(HKEY_LOCAL_MACHINE, sub, L"DisplayIcon", icon);
    }
    {   /* %SG_FAKE_DESKLINK%: shortcuts of its own on the Desktop (GeoGebra's install hook) */
        WCHAR name[96], desk[MAX_PATH], lnk[MAX_PATH], un[MAX_PATH], np[MAX_PATH];
        if (GetEnvironmentVariableW(L"SG_FAKE_DESKLINK", name, ARRAYSIZE(name))) {
            CoInitialize(NULL);
            SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY | CSIDL_FLAG_CREATE, NULL, 0, desk);
            swprintf(lnk, MAX_PATH, L"%ls\\%ls.lnk", desk, name);
            shortcut(lnk, exe, L"/from-desktop");
            swprintf(un, MAX_PATH, L"%ls\\uninst.exe", dest);
            swprintf(lnk, MAX_PATH, L"%ls\\%ls Tool.lnk", desk, name);
            shortcut(lnk, un, L"");
            ExpandEnvironmentStringsW(L"%SystemRoot%\\notepad.exe", np, MAX_PATH);
            swprintf(lnk, MAX_PATH, L"%ls\\%ls Other.lnk", desk, name);
            shortcut(lnk, np, L"");
            CoUninitialize();
        }
    }
    {   /* %SG_FAKE_EXIT%: installed, but ends with this code (WebView2's
         * 0x80040828, which its manifest lists as success) */
        WCHAR rc[24];
        if (GetEnvironmentVariableW(L"SG_FAKE_EXIT", rc, ARRAYSIZE(rc))) return (int)wcstol(rc, NULL, 10);
    }
    return 0;
}
