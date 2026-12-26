/*
 * Linux apps in Start. A Linux program installed from its package (the SG
 * Store's Linux apps, a .deb, Flatpak) says how to start it in a .desktop
 * file; Start shows shortcuts. This makes one from the other:
 *
 *   sg-linuxapp64.exe --run FILE.desktop   starts the Linux program (gio launch)
 *   sg-linuxapp64.exe --open FILE.desktop ARG   the same, opening ARG (a file
 *                                          or a URL) -- an app chosen in
 *                                          Settings > Default apps
 *   sg-linuxapp64.exe --launch FILE.desktop ARG...   the same, with any
 *                                          number of files or URLs -- the
 *                                          app by its name (below)
 *   sg-linuxapp64.exe --sync               Start's "Linux apps" folder, once
 *   sg-linuxapp64.exe --watch              the same, then again whenever the
 *                                          applications folders change (Start
 *                                          starts this, one per session)
 *   sg-linuxapp64.exe --action ACTION FILE.desktop   one of the app's own
 *                                          actions ([Desktop Action ACTION]:
 *                                          Firefox's New Private Window) --
 *                                          its jump list's tasks
 *   sg-linuxapp64.exe --uninstall FILE.desktop [/quiet]   Start's Uninstall:
 *                                          the package that installed the app
 *                                          (SG Store's elevated apt remove,
 *                                          sg-admind refusing what the system
 *                                          needs), a Flatpak (flatpak
 *                                          uninstall), an AppImage (below)
 *   sg-linuxapp64.exe --uninstall-appimage FILE.desktop [/quiet]
 *                                          an AppImage's Uninstall entry
 *                                          (sg-appimage installed it)
 *
 * Each app shown by a Linux desktop -- Type=Application, not NoDisplay or
 * Hidden, not for one desktop only (OnlyShowIn), its TryExec present, not
 * on the hidden list (SG_LINUXAPPS_HIDDEN, /usr/share/stained-glass/
 * linux-apps-hidden: the image's own plumbing, xterm and the like), not
 * brought in as a dependency of another (sg-linuxapp-deps) -- gets
 * "Programs\Linux apps\NAME.lnk", which starts this program with --run, and
 * the app's own icon: its PNGs from the icon theme, put into an .ico.
 * An app that opens files or links (MimeType=) is also a program Windows
 * programs and Settings > Default apps know: a ProgID SG.LinuxApp.<id> in
 * the user's classes, offered for the extensions of its types
 * (OpenWithProgids), and a browser or mail program among the clients
 * (Software\Clients). Firefox ESR could not be made the default browser.
 * Each app can also be started by its program's name, as a Windows program
 * by its App Paths name: start firefox, Win+R gimp, Start-Process vlc
 * (David 2026-10-04: Windows programs and the command line could not open
 * Linux Firefox). The user's App Paths (wine-sg 0793 reads them, after the
 * machine's) get NAME.exe -> this program, SgArguments "--launch FILE"; a
 * name a Windows program has -- the machine's App Paths, the Windows
 * folders -- is left to it.
 * Each app is an app to the taskbar as a Windows program is, by its
 * AppUserModelID (David 2026-11-27: Linux programs first class): SG.LinuxApp.
 * <desktop id>, in its shortcut (so the shortcut pinned from Start is the
 * button of the app's running windows), registered under HKCU\Software\
 * Classes\AppUserModelId\<ID> (DisplayName, IconUri -- what a toast names
 * it by --, RelaunchCommand, SgShortcut, SgDesktopFile), and named by its
 * windows' classes (StartupWMClass, its program's name, its desktop id) in
 * HKCU\Software\Stained Glass\Linux apps\Window classes, which explorer
 * (wine-sg 9511) reads for a Linux window's button; its .desktop actions are
 * the tasks of its jump list (ICustomDestinationList), each started with
 * --action.
 * Shortcuts in that folder whose app has gone are removed; the folder is ours.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <propsys.h>
#include <objbase.h>
#include <stdio.h>
#include <wchar.h>
#include <ctype.h>

#define FOLDER_NAME L"Linux apps"
#define MAX_APPS 512

typedef char *(CDECL *unix_name_fn)(const WCHAR *);
typedef WCHAR *(CDECL *dos_name_fn)(const char *);

static unix_name_fn p_unix_name;
static dos_name_fn p_dos_name;

static void init_wine(void)
{
    HMODULE k = GetModuleHandleW(L"kernel32.dll");
    p_unix_name = (unix_name_fn)(void *)GetProcAddress(k, "wine_get_unix_file_name");
    p_dos_name = (dos_name_fn)(void *)GetProcAddress(k, "wine_get_dos_file_name");
}

/* a Unix path as a Windows one (Z:\...) */
static BOOL dos_path(const char *unix_path, WCHAR *out, int len)
{
    WCHAR *d;
    if (p_dos_name && (d = p_dos_name(unix_path))) {
        lstrcpynW(out, d, len);
        HeapFree(GetProcessHeap(), 0, d);
        return TRUE;
    }
    if (MultiByteToWideChar(CP_UTF8, 0, unix_path, -1, out + 2, len - 2) <= 0) return FALSE;
    out[0] = 'Z'; out[1] = ':';
    for (d = out; *d; d++) if (*d == '/') *d = '\\';
    return TRUE;
}

static BOOL exists(const char *unix_path)
{
    WCHAR w[MAX_PATH];
    return dos_path(unix_path, w, MAX_PATH) && GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES;
}

/* a whole (small) file, NUL-terminated; free() it */
static char *read_file(const WCHAR *path, DWORD max, DWORD *size)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, 0, NULL);
    DWORD n = 0, got = 0;
    char *buf = NULL;
    if (h == INVALID_HANDLE_VALUE) return NULL;
    n = GetFileSize(h, NULL);
    if (n != INVALID_FILE_SIZE && n <= max && (buf = malloc(n + 1))) {
        if (!ReadFile(h, buf, n, &got, NULL) || got != n) { free(buf); buf = NULL; }
        else { buf[n] = 0; if (size) *size = n; }
    }
    CloseHandle(h);
    return buf;
}

static BOOL env_a(const char *name, char *out, int len)
{
    DWORD n = 0;
#ifndef SG_MUTANT_HOST_ENV_PLAIN
    /* Wine 12 gives the session's XDG_ variables as WINE_HOST_XDG_... (sg-hostenv.h, i1856) */
    char host[64] = "WINE_HOST_";
    if (!strncmp(name, "XDG_", 4) && strlen(name) < 50) n = GetEnvironmentVariableA(strcat(host, name), out, len);
#endif
    if (!n) n = GetEnvironmentVariableA(name, out, len);
    return n > 0 && (int)n < len;
}

/* a variable of the Unix environment this program was started with: the
 * session's search paths for Linux programs' data (XDG_DATA_DIRS) are kept
 * out of the Windows environment (wine-sg 9650: a Windows GTK took them as
 * its own and Xournal++ crashed), but they are still in the Unix side of
 * every Wine process -- /proc/self/environ. Without it the data folders the
 * session names (a gate's, Snap's, Nix's) were missed. */
static BOOL unix_env_a(const char *name, char *out, int len)
{
    WCHAR path[MAX_PATH];
    HANDLE h;
    char *buf = NULL, *p, *end;
    DWORD got, size = 0, cap = 0;
    size_t nl = strlen(name);
    BOOL ret = FALSE;

#ifdef SG_MUTANT_NO_UNIX_ENV
    return FALSE;
#endif
    if (!dos_path("/proc/self/environ", path, MAX_PATH)) return FALSE;
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    for (;;) {   /* a /proc file says it is empty: read it to its end */
        char *nb;
        if (size + 4096 > cap) {
            if (cap >= 1 << 20 || !(nb = realloc(buf, cap + 65536))) break;
            buf = nb; cap += 65536;
        }
        if (!ReadFile(h, buf + size, 4096, &got, NULL) || !got) break;
        size += got;
    }
    CloseHandle(h);
    for (p = buf, end = buf + size; p && p < end; p += strnlen(p, end - p) + 1) {
        if ((size_t)(end - p) > nl && !strncmp(p, name, nl) && p[nl] == '=') {
            size_t vl = strnlen(p + nl + 1, end - p - nl - 1);
            if ((int)vl < len) { memcpy(out, p + nl + 1, vl); out[vl] = 0; ret = TRUE; }
            break;
        }
    }
    free(buf);
    return ret;
}

/* the user's Unix home: Wine gives its programs no HOME, but WINEHOMEDIR
 * (\??\Z:\home\user) -- without it ~/.local/share and ~/.config were missed */
static BOOL home_unix(char *out, int len)
{
    WCHAR w[MAX_PATH];
    DWORD n;
    char *u;
    if (env_a("HOME", out, len) && out[0]) return TRUE;
#ifdef SG_MUTANT_HOME_ENV_ONLY
    return FALSE;
#endif
    n = GetEnvironmentVariableW(L"WINEHOMEDIR", w, MAX_PATH);
    if (!n || n >= MAX_PATH || !p_unix_name) return FALSE;
    if (!(u = p_unix_name(!wcsncmp(w, L"\\??\\", 4) ? w + 4 : w))) return FALSE;
    lstrcpynA(out, u, len);
    HeapFree(GetProcessHeap(), 0, u);
    return out[0] != 0;
}

/* ---- the .desktop files ------------------------------------------------ */

struct app {
    char id[128];               /* file name without .desktop */
    char file[MAX_PATH];        /* Unix path */
    WCHAR name[128];
    WCHAR comment[256];
    char icon[256];
    char wmclass[128];          /* StartupWMClass: its windows' class */
    char exe[128];              /* Exec's program name: often its windows' class too */
    char mime[4096];            /* MimeType=: what it opens, ';'-separated */
    BOOL name_only;             /* one of ours not shown (NoDisplay): its name only, no Start entry */
    char appimage[MAX_PATH];    /* X-SG-AppImage: an AppImage installed for this user (sg-appimage) */
    char aiid[96];              /* X-SG-AppImage-Id: its own desktop id */
    WCHAR version[64];          /* X-AppImage-Version */
    char actions[512];          /* Actions=: its own actions, ';'-separated */
};

static struct app *g_apps;
static int g_napps;

/* the value of KEY in the group [GROUP], or NULL */
static const char *group_value(const char *text, const char *group, const char *key, char *out, int len)
{
    const char *p = text;
    size_t klen = strlen(key), glen = strlen(group);
    BOOL in_group = FALSE;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t n = eol ? (size_t)(eol - p) : strlen(p);
        if (n && p[n - 1] == '\r') n--;
        if (p[0] == '[') in_group = n == glen + 2 && !strncmp(p + 1, group, glen) && p[n - 1] == ']';
        else if (in_group && n > klen && !strncmp(p, key, klen)) {
            const char *v = p + klen;
            while (v < p + n && *v == ' ') v++;
            if (v < p + n && *v == '=') {
                v++;
                while (v < p + n && *v == ' ') v++;
                n -= (size_t)(v - p);
                if ((int)n >= len) n = len - 1;
                memcpy(out, v, n);
                out[n] = 0;
                return out;
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    return NULL;
}

/* the value of KEY in the [Desktop Entry] group, or NULL */
static const char *entry_value(const char *text, const char *key, char *out, int len)
{
    return group_value(text, "Desktop Entry", key, out, len);
}

static BOOL is_true(const char *text, const char *key)
{
    char v[16];
    return entry_value(text, key, v, sizeof(v)) && !strcmp(v, "true");
}

/* the hidden list: one desktop id a line, "prefix*" for a family, # comments */
static char *g_hidden;

static void load_hidden(void)
{
    char path[MAX_PATH];
    WCHAR w[MAX_PATH];
    if (!env_a("SG_LINUXAPPS_HIDDEN", path, sizeof(path))) strcpy(path, "/usr/share/stained-glass/linux-apps-hidden");
    if (dos_path(path, w, MAX_PATH)) g_hidden = read_file(w, 1 << 16, NULL);
}

/* What came with something else: the desktop ids sg-linuxapp-deps lists
 * (a package apt installed as a dependency, not one a program the person
 * installed is just a wrapper for -- KDE's System Settings with KDE Connect).
 * Asked once a sync; without the helper nothing more is left out. */
static char *g_dep_hidden;

static void load_dep_hidden(void)
{
    LONG (WINAPI *spawnvp)(char * const argv[], int wait);
    char helper[MAX_PATH], *uout = NULL, *argv[3];
    WCHAR tmp[MAX_PATH], out[MAX_PATH];

    free(g_dep_hidden);
    g_dep_hidden = NULL;
    if (!env_a("SG_LINUXAPP_DEPS", helper, sizeof(helper))) strcpy(helper, "/usr/libexec/stained-glass/sg-linuxapp-deps");
    spawnvp = (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    if (!spawnvp || !p_unix_name || !exists(helper) || !GetTempPathW(MAX_PATH, tmp) ||
        !GetTempFileNameW(tmp, L"sgd", 0, out) || !(uout = p_unix_name(out))) return;
    argv[0] = helper; argv[1] = uout; argv[2] = NULL;
    if (!spawnvp(argv, TRUE)) g_dep_hidden = read_file(out, 1 << 16, NULL);
    DeleteFileW(out);
    HeapFree(GetProcessHeap(), 0, uout);
}

static BOOL in_list(const char *list, const char *id)
{
    const char *p = list;
    while (p && *p) {
        const char *eol = strchr(p, '\n');
        size_t n = eol ? (size_t)(eol - p) : strlen(p);
        while (n && (p[n - 1] == '\r' || p[n - 1] == ' ')) n--;
        if (n && p[0] != '#') {
            if (p[n - 1] == '*' ? !strncmp(id, p, n - 1) : (strlen(id) == n && !strncmp(id, p, n))) return TRUE;
        }
        if (!eol) break;
        p = eol + 1;
    }
    return FALSE;
}

static BOOL hidden_id(const char *id)
{
#ifndef SG_MUTANT_NODEPS
    if (in_list(g_dep_hidden, id)) return TRUE;
#endif
    return in_list(g_hidden, id);
}

/* TryExec: a program name found on the usual path, or an absolute path */
static BOOL try_exec_ok(const char *prog)
{
    static const char *dirs[] = { "/usr/local/bin", "/usr/bin", "/bin", "/usr/games", "/usr/local/games", "/usr/sbin", NULL };
    char path[MAX_PATH];
    int i;
    if (prog[0] == '/') return exists(prog);
    for (i = 0; dirs[i]; i++) {
        if (_snprintf(path, sizeof(path), "%s/%s", dirs[i], prog) < 0) continue;
        path[sizeof(path) - 1] = 0;
        if (exists(path)) return TRUE;
    }
    return FALSE;
}

/* the user's own applications folder (XDG_DATA_HOME's), where sg-appimage puts its entries */
static char g_user_apps[MAX_PATH];

static void add_desktop_file(const char *unix_file, const char *id)
{
    WCHAR w[MAX_PATH];
    char *text, v[512];
    struct app *a;
    BOOL name_only = FALSE;
    int i;

    for (i = 0; i < g_napps; i++) if (!strcmp(g_apps[i].id, id)) return;   /* an earlier folder's wins */
    if (g_napps >= MAX_APPS || hidden_id(id) || !dos_path(unix_file, w, MAX_PATH)) return;
    if (!(text = read_file(w, 1 << 20, NULL))) return;
    if (!entry_value(text, "Type", v, sizeof(v)) || strcmp(v, "Application")) goto out;
    if (is_true(text, "Hidden")) goto out;
    if (is_true(text, "NoDisplay")) {
#ifndef SG_MUTANT_NODISPLAY_NO_NAME
        /* one of our own programs that Start shows another way (SG Office's
         * sg-office.desktop: its Documents, Spreadsheets... entries are
         * Start's) still answers to its name -- Win+R sg-office said "File
         * not found" (regression walk 2026-10-06) -- with no entry of its own */
        if (strncmp(id, "sg-", 3)) goto out;
        name_only = TRUE;
#else
        goto out;
#endif
    }
    if (entry_value(text, "OnlyShowIn", v, sizeof(v)) && v[0]) goto out;
    if (!entry_value(text, "Exec", v, sizeof(v)) || !v[0]) goto out;
#ifndef SG_MUTANT_EXEC_MISSING_OK
    {
        /* its program must be there, as GLib requires (gio launch refuses
         * the entry otherwise, and Start could not start it): an entry left
         * behind -- Steam's own copy in ~/.local saying /usr/games/steam, the
         * old package's path -- gives way to the next folder's (/usr/share's
         * /usr/bin/steam) */
        char prog[512], *p = v, *e;
        if (*p == '"') { p++; e = strchr(p, '"'); } else e = p + strcspn(p, " \t");
        lstrcpynA(prog, p, (int)min(sizeof(prog), (size_t)((e ? e : p + strlen(p)) - p) + 1));
        /* an absolute path only: a bare name may be on a PATH we do not know */
        if (prog[0] == '/' && !exists(prog)) goto out;
    }
#endif
    if (entry_value(text, "TryExec", v, sizeof(v)) && v[0] && !try_exec_ok(v)) goto out;
    if (!entry_value(text, "Name", v, sizeof(v)) || !v[0]) goto out;
    a = &g_apps[g_napps];
    memset(a, 0, sizeof(*a));
    lstrcpynA(a->id, id, sizeof(a->id));
    a->name_only = name_only;
    lstrcpynA(a->file, unix_file, sizeof(a->file));
    MultiByteToWideChar(CP_UTF8, 0, v, -1, a->name, ARRAYSIZE(a->name));
    a->name[ARRAYSIZE(a->name) - 1] = 0;
    if (entry_value(text, "Comment", v, sizeof(v))) {
        MultiByteToWideChar(CP_UTF8, 0, v, -1, a->comment, ARRAYSIZE(a->comment));
        a->comment[ARRAYSIZE(a->comment) - 1] = 0;
    }
    if (entry_value(text, "Icon", v, sizeof(v))) lstrcpynA(a->icon, v, sizeof(a->icon));
    if (entry_value(text, "StartupWMClass", v, sizeof(v))) lstrcpynA(a->wmclass, v, sizeof(a->wmclass));
    entry_value(text, "MimeType", a->mime, sizeof(a->mime));
    entry_value(text, "Actions", a->actions, sizeof(a->actions));
    if (entry_value(text, "Exec", v, sizeof(v))) {
        char *end = v + strcspn(v, " \t"), *base;
        *end = 0;
        base = strrchr(v, '/') ? strrchr(v, '/') + 1 : v;
        if (strcmp(base, "env") && strcmp(base, "flatpak") && strcmp(base, "sh") && strcmp(base, "sg-appimage"))
            lstrcpynA(a->exe, base, sizeof(a->exe));
    }
    /* an AppImage sg-appimage installed: only the user's own entries say so
     * (a package's entry claiming one would get an Uninstall entry that
     * deletes files) */
    if (g_user_apps[0] && !strncmp(unix_file, g_user_apps, strlen(g_user_apps)) && unix_file[strlen(g_user_apps)] == '/'
        && !strncmp(id, "appimage-", 9) && entry_value(text, "X-SG-AppImage", v, sizeof(v)) && v[0] == '/') {
        lstrcpynA(a->appimage, v, sizeof(a->appimage));
        if (entry_value(text, "X-SG-AppImage-Id", v, sizeof(v))) lstrcpynA(a->aiid, v, sizeof(a->aiid));
        if (entry_value(text, "X-AppImage-Version", v, sizeof(v))) {
            MultiByteToWideChar(CP_UTF8, 0, v, -1, a->version, ARRAYSIZE(a->version));
            a->version[ARRAYSIZE(a->version) - 1] = 0;
        }
    }
    g_napps++;
out:
    free(text);
}

/* the data folders, most particular first (XDG base directories, Flatpak's) */
static int data_dirs(char dirs[][MAX_PATH], int max)
{
    char home[MAX_PATH] = "", buf[4096], *p, *next;
    int n = 0;

    home_unix(home, sizeof(home));
    if (env_a("XDG_DATA_HOME", dirs[n], MAX_PATH)) n++;
    else if (home[0] && _snprintf(dirs[n], MAX_PATH, "%s/.local/share", home) > 0) n++;
    if (home[0] && n < max && _snprintf(dirs[n], MAX_PATH, "%s/.local/share/flatpak/exports/share", home) > 0) n++;
    if ((!env_a("XDG_DATA_DIRS", buf, sizeof(buf)) || !buf[0]) && (!unix_env_a("XDG_DATA_DIRS", buf, sizeof(buf)) || !buf[0]))
        strcpy(buf, "/usr/local/share:/usr/share:/var/lib/flatpak/exports/share");
    for (p = buf; p && *p && n < max; p = next) {
        if ((next = strchr(p, ':'))) *next++ = 0;
        if (p[0] == '/') lstrcpynA(dirs[n++], p, MAX_PATH);
    }
    return n;
}

static void scan_apps(void)
{
    char dirs[16][MAX_PATH];
    int nd = data_dirs(dirs, 16), i;

    g_napps = 0;
    {
        char home[MAX_PATH] = "", data[MAX_PATH] = "";
        g_user_apps[0] = 0;
        if (!env_a("XDG_DATA_HOME", data, sizeof(data)) && home_unix(home, sizeof(home)) && home[0])
            _snprintf(data, sizeof(data), "%s/.local/share", home);
        data[sizeof(data) - 1] = 0;
        if (data[0] == '/' && _snprintf(g_user_apps, sizeof(g_user_apps), "%s/applications", data) < 0) g_user_apps[0] = 0;
        g_user_apps[sizeof(g_user_apps) - 1] = 0;
    }
    for (i = 0; i < nd; i++) {
        char dir[MAX_PATH];
        WCHAR pattern[MAX_PATH];
        WIN32_FIND_DATAW fd;
        HANDLE h;
        if (_snprintf(dir, sizeof(dir), "%s/applications", dirs[i]) < 0 || !dos_path(dir, pattern, MAX_PATH - 16)) continue;
        lstrcatW(pattern, L"\\*.desktop");
        if ((h = FindFirstFileW(pattern, &fd)) == INVALID_HANDLE_VALUE) continue;
        do {
            char name[MAX_PATH], file[MAX_PATH], *ext;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (!WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, sizeof(name), NULL, NULL)) continue;
            if (!(ext = strrchr(name, '.')) || strcmp(ext, ".desktop")) continue;
            if (_snprintf(file, sizeof(file), "%s/%s", dir, name) < 0) continue;
            file[sizeof(file) - 1] = 0;
            *ext = 0;
            add_desktop_file(file, name);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}

/* ---- icons: the theme's PNGs, put into an .ico ------------------------- */

static BOOL png_size(const unsigned char *b, DWORD n, DWORD *w, DWORD *h)
{
    static const unsigned char sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    if (n < 24 || memcmp(b, sig, 8) || memcmp(b + 12, "IHDR", 4)) return FALSE;
    *w = (DWORD)b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19];
    *h = (DWORD)b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23];
    return *w && *h && *w <= 256 && *h <= 256;
}

/* Icon= names a theme icon, or is a path; the PNGs found, largest first, up
 * to max: every size the theme has, so the .ico has a frame for 100-250% */
static int find_pngs(const char *icon, char found[][MAX_PATH], int max)
{
#ifndef SG_MUTANT_LINUX_ICON_FEW
    static const char *sizes[] = { "256x256", "128x128", "96x96", "64x64", "48x48", "32x32", "24x24", "22x22", "16x16", NULL };
#else
    static const char *sizes[] = { "256x256", "128x128", "64x64", "48x48", "32x32", NULL };
#endif
    char dirs[16][MAX_PATH], name[256], *ext;
    int nd, i, s, n = 0;

    if (!icon[0]) return 0;
    if (icon[0] == '/') {
        if ((ext = strrchr(icon, '.')) && !_stricmp(ext, ".png") && exists(icon)) { lstrcpynA(found[0], icon, MAX_PATH); return 1; }
        return 0;
    }
    lstrcpynA(name, icon, sizeof(name));
    if ((ext = strrchr(name, '.')) && (!_stricmp(ext, ".png") || !_stricmp(ext, ".svg") || !_stricmp(ext, ".xpm"))) *ext = 0;
    if (strchr(name, '/') || strstr(name, "..")) return 0;
    nd = data_dirs(dirs, 16);
    for (s = 0; sizes[s] && n < max; s++)
        for (i = 0; i < nd; i++) {
            char p[MAX_PATH];
            if (_snprintf(p, sizeof(p), "%s/icons/hicolor/%s/apps/%s.png", dirs[i], sizes[s], name) < 0) continue;
            p[sizeof(p) - 1] = 0;
            if (exists(p)) { lstrcpynA(found[n++], p, MAX_PATH); break; }
        }
    if (!n) {
        char p[MAX_PATH];
        if (_snprintf(p, sizeof(p), "/usr/share/pixmaps/%s.png", name) > 0 && exists(p)) lstrcpynA(found[n++], p, MAX_PATH);
    }
    return n;
}

/* Icon= as a scalable (SVG) theme icon or path: GNOME's apps ship only those */
static BOOL find_svg(const char *icon, char *out)
{
    char dirs[16][MAX_PATH], name[256], *ext;
    int nd, i;

    if (!icon[0]) return FALSE;
    if (icon[0] == '/') {
        if ((ext = strrchr(icon, '.')) && !_stricmp(ext, ".svg") && exists(icon)) { lstrcpynA(out, icon, MAX_PATH); return TRUE; }
        return FALSE;
    }
    lstrcpynA(name, icon, sizeof(name));
    if ((ext = strrchr(name, '.')) && !_stricmp(ext, ".svg")) *ext = 0;
    if (strchr(name, '/') || strstr(name, "..")) return FALSE;
    nd = data_dirs(dirs, 16);
    for (i = 0; i < nd; i++) {
        if (_snprintf(out, MAX_PATH, "%s/icons/hicolor/scalable/apps/%s.svg", dirs[i], name) < 0) continue;
        out[MAX_PATH - 1] = 0;
        if (exists(out)) return TRUE;
    }
    if (_snprintf(out, MAX_PATH, "/usr/share/pixmaps/%s.svg", name) > 0 && exists(out)) return TRUE;
    return FALSE;
}

/* the SVG drawn by rsvg-convert at every size a display scale asks for
 * (each drawn for its size, not reduced from one), as PNGs in DIR (kept:
 * made once) */
static int svg_pngs(const char *icon, const WCHAR *dir, const char *id, char found[][MAX_PATH], int max)
{
#ifndef SG_MUTANT_LINUX_ICON_FEW
    static const int px[] = { 256, 96, 64, 48, 40, 32, 24, 20, 16 };
#else
    static const int px[] = { 256, 48 };
#endif
    LONG (WINAPI *spawnvp)(char * const argv[], int wait);
    char svg[MAX_PATH], *udir;
    int i, n = 0;

    if (!find_svg(icon, svg) || !p_unix_name) return 0;
    spawnvp = (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    if (!(udir = p_unix_name(dir))) return 0;
    for (i = 0; i < (int)ARRAYSIZE(px) && n < max; i++) {
        char out[MAX_PATH], size[8], tool[] = "/usr/bin/rsvg-convert", w[] = "-w", h[] = "-h", o[] = "-o";
        char *argv[9];
        if (_snprintf(out, sizeof(out), "%s/%s-%d.png", udir, id, px[i]) < 0) continue;
        out[sizeof(out) - 1] = 0;
        if (!exists(out) && spawnvp && exists(tool)) {
            _snprintf(size, sizeof(size), "%d", px[i]);
            argv[0] = tool; argv[1] = w; argv[2] = size; argv[3] = h; argv[4] = size;
            argv[5] = o; argv[6] = out; argv[7] = svg; argv[8] = NULL;
            spawnvp(argv, TRUE);
        }
        if (exists(out)) lstrcpynA(found[n++], out, MAX_PATH);
    }
    HeapFree(GetProcessHeap(), 0, udir);
    return n;
}

/* the .ico for an app, written into DIR; FALSE if it has no PNG or SVG icon */
static BOOL make_icon(const struct app *a, const WCHAR *dir, WCHAR *ico, int len)
{
    char pngs[10][MAX_PATH];
    unsigned char *data[10];
    DWORD size[10], w[10], h[10], off, i, count = 0;
    int n = find_pngs(a->icon, pngs, 10);
#ifndef SG_MUTANT_NOSVG
    if (!n) n = svg_pngs(a->icon, dir, a->id, pngs, 10);
#endif
    HANDLE f;
    BOOL ok = FALSE;

    for (i = 0; i < (DWORD)n; i++) {
        WCHAR wp[MAX_PATH];
        if (!dos_path(pngs[i], wp, MAX_PATH)) continue;
        if (!(data[count] = (unsigned char *)read_file(wp, 4 << 20, &size[count]))) continue;
        if (!png_size(data[count], size[count], &w[count], &h[count])) { free(data[count]); continue; }
        count++;
    }
    if (!count) return FALSE;
    _snwprintf(ico, len, L"%ls\\%hs.ico", dir, a->id);
    ico[len - 1] = 0;
    f = CreateFileW(ico, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        WORD head[3] = { 0, 1, (WORD)count };
        DWORD put;
        ok = WriteFile(f, head, sizeof(head), &put, NULL);
        off = 6 + 16 * count;
        for (i = 0; i < count && ok; i++) {
            BYTE e[16] = { 0 };
            e[0] = w[i] >= 256 ? 0 : (BYTE)w[i];
            e[1] = h[i] >= 256 ? 0 : (BYTE)h[i];
            e[4] = 1; e[6] = 32;
            memcpy(e + 8, &size[i], 4);
            memcpy(e + 12, &off, 4);
            off += size[i];
            ok = WriteFile(f, e, 16, &put, NULL);
        }
        for (i = 0; i < count && ok; i++) ok = WriteFile(f, data[i], size[i], &put, NULL);
        CloseHandle(f);
        if (!ok) DeleteFileW(ico);
    }
    for (i = 0; i < count; i++) free(data[i]);
    return ok;
}

/* copies of an app's .ico named after its windows' class (StartupWMClass,
 * and Exec's program name: GTK's default class), for the taskbar: it shows a
 * Linux window with the icon named after the window's class */
/* Never another app's own icon, and never a program several apps start
 * (Steam's games each run "steam steam://rungameid/N": every game copied its
 * icon over steam.ico, and Steam showed the last game's) */
static BOOL alias_taken(const struct app *a, const char *name, BOOL is_exe)
{
    int i, users = 0;
    for (i = 0; i < g_napps; i++) {
        if (&g_apps[i] == a) continue;
        if (!_stricmp(g_apps[i].id, name)) return TRUE;
        if (is_exe && !_stricmp(g_apps[i].exe, name)) users++;
    }
    return users > 0;
}

static void icon_aliases(const struct app *a, const WCHAR *dir, const WCHAR *ico)
{
    const char *names[2] = { a->wmclass, a->exe };
    int i;
    for (i = 0; i < 2; i++) {
        WCHAR alias[MAX_PATH];
        if (!names[i][0] || !_stricmp(names[i], a->id) || strpbrk(names[i], "\\/:*?\"<>|")) continue;
        if (i == 1 && !_stricmp(names[1], a->wmclass)) continue;
#ifndef SG_MUTANT_ALIAS_ANY
        if (alias_taken(a, names[i], i == 1)) continue;
#endif
        _snwprintf(alias, MAX_PATH, L"%ls\\%hs.ico", dir, names[i]);
        alias[MAX_PATH - 1] = 0;
        CopyFileW(ico, alias, FALSE);
    }
}

/* ---- the shortcuts ----------------------------------------------------- */

static void safe_name(const WCHAR *in, WCHAR *out, int len)
{
    int i, j = 0;
    for (i = 0; in[i] && j < len - 1; i++)
        out[j++] = wcschr(L"\\/:*?\"<>|", in[i]) || in[i] < 32 ? L' ' : in[i];
    while (j && (out[j - 1] == L' ' || out[j - 1] == L'.')) j--;
    out[j] = 0;
}

/* writes the shortcut unless one saying the same is there (keeps its date:
 * Start's "Recently added" goes by it) */
/* the properties of a shortcut and of a jump list's task (their own copies:
 * no propkey.h symbols are needed from libuuid) */
static const PROPERTYKEY KEY_AUMID = {{0x9f4c2855, 0x9f79, 0x4b39, {0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3}}, 5};
static const PROPERTYKEY KEY_TITLE = {{0xf29f85e0, 0x4ff9, 0x1068, {0xab, 0x91, 0x08, 0x00, 0x2b, 0x27, 0xb3, 0xd9}}, 2};
static const IID IID_STORE = {0x886d8eeb, 0x8cf2, 0x4446, {0x8d, 0x02, 0xcd, 0xba, 0x1d, 0xbd, 0xcf, 0x99}};

/* a string property of a shell link's (its AppUserModelID); empty for none */
static void link_prop(IShellLinkW *link, const PROPERTYKEY *key, WCHAR *out, int len)
{
    IPropertyStore *store;
    PROPVARIANT v;
    out[0] = 0;
    if (FAILED(IShellLinkW_QueryInterface(link, &IID_STORE, (void **)&store))) return;
    PropVariantInit(&v);
    if (SUCCEEDED(IPropertyStore_GetValue(store, key, &v)) && v.vt == VT_LPWSTR && v.pwszVal) lstrcpynW(out, v.pwszVal, len);
    PropVariantClear(&v);
    IPropertyStore_Release(store);
}

static void set_link_prop(IShellLinkW *link, const PROPERTYKEY *key, const WCHAR *value)
{
    IPropertyStore *store;
    PROPVARIANT v;
    if (FAILED(IShellLinkW_QueryInterface(link, &IID_STORE, (void **)&store))) return;
    PropVariantInit(&v);
    v.vt = VT_LPWSTR;
    v.pwszVal = (WCHAR *)value;
    if (SUCCEEDED(IPropertyStore_SetValue(store, key, &v))) IPropertyStore_Commit(store);
    IPropertyStore_Release(store);
}

static void write_link(const WCHAR *lnk, const WCHAR *target, const WCHAR *args, const WCHAR *icon, const WCHAR *desc,
                       const WCHAR *aumid)
{
    IShellLinkW *link;
    IPersistFile *file;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&link))) return;
    if (SUCCEEDED(IShellLinkW_QueryInterface(link, &IID_IPersistFile, (void **)&file))) {
        BOOL same = FALSE;
        if (GetFileAttributesW(lnk) != INVALID_FILE_ATTRIBUTES && SUCCEEDED(IPersistFile_Load(file, lnk, STGM_READ))) {
            WCHAR a[1024] = L"", ic[MAX_PATH] = L"", d[256] = L"", id[130];
            int idx = 0;
            IShellLinkW_GetArguments(link, a, ARRAYSIZE(a));
            IShellLinkW_GetIconLocation(link, ic, ARRAYSIZE(ic), &idx);
            IShellLinkW_GetDescription(link, d, ARRAYSIZE(d));
            link_prop(link, &KEY_AUMID, id, ARRAYSIZE(id));
            same = !lstrcmpW(a, args) && !lstrcmpiW(ic, icon ? icon : L"") && !lstrcmpW(d, desc) && !lstrcmpW(id, aumid);
        }
        if (!same) {
            /* an existing shortcut keeps its dates: Start's "Recently added" goes by them */
            FILETIME made = {0}, written = {0};
            HANDLE h = CreateFileW(lnk, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                                   OPEN_EXISTING, 0, NULL);
            if (h != INVALID_HANDLE_VALUE) { GetFileTime(h, &made, NULL, &written); CloseHandle(h); }
            IShellLinkW_SetPath(link, target);
            IShellLinkW_SetArguments(link, args);
            IShellLinkW_SetDescription(link, desc);
            IShellLinkW_SetIconLocation(link, icon ? icon : L"", 0);
#ifndef SG_MUTANT_NO_AUMID
            set_link_prop(link, &KEY_AUMID, aumid);
#endif
            IPersistFile_Save(file, lnk, TRUE);
            if ((made.dwLowDateTime || made.dwHighDateTime) &&
                (h = CreateFileW(lnk, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                                 OPEN_EXISTING, 0, NULL)) != INVALID_HANDLE_VALUE) {
                SetFileTime(h, &made, NULL, &written);
                CloseHandle(h);
            }
        }
        IPersistFile_Release(file);
    }
    IShellLinkW_Release(link);
}

/* a shortcut NAME.lnk somewhere under DIR but our folder (a Windows program
 * of the same name: Steam for Windows beside Steam for Linux) */
static BOOL name_taken(const WCHAR *dir, const WCHAR *name, int depth)
{
    WCHAR pattern[MAX_PATH], sub[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    BOOL found = FALSE;

    if (depth > 3 || _snwprintf(pattern, MAX_PATH, L"%ls\\*", dir) < 0) return FALSE;
    if ((h = FindFirstFileW(pattern, &fd)) == INVALID_HANDLE_VALUE) return FALSE;
    do {
        if (fd.cFileName[0] == '.') continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!depth && !lstrcmpiW(fd.cFileName, FOLDER_NAME)) continue;
            if (_snwprintf(sub, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName) >= 0) found = name_taken(sub, name, depth + 1);
        } else {
            WCHAR *ext = wcsrchr(fd.cFileName, '.');
            found = ext && !lstrcmpiW(ext, L".lnk") && (size_t)(ext - fd.cFileName) == wcslen(name)
                    && !wcsnicmp(fd.cFileName, name, ext - fd.cFileName);
        }
    } while (!found && FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

/* ---- what the apps open: ProgIDs for Default apps and Windows programs -- */

/* the types Settings > Default apps chooses for, and their extensions */
static const struct { const char *mime; const WCHAR *exts[4]; } MIME_EXTS[] = {
    { "image/jpeg", { L".jpg", L".jpeg" } }, { "image/png", { L".png" } }, { "image/gif", { L".gif" } },
    { "image/bmp", { L".bmp" } }, { "image/tiff", { L".tif", L".tiff" } },
    { "audio/mpeg", { L".mp3" } }, { "audio/x-wav", { L".wav" } }, { "audio/wav", { L".wav" } },
    { "audio/ogg", { L".ogg" } }, { "audio/x-vorbis+ogg", { L".ogg" } }, { "audio/flac", { L".flac" } },
    { "audio/x-flac", { L".flac" } }, { "audio/x-ms-wma", { L".wma" } }, { "audio/mp4", { L".m4a" } },
    { "audio/x-m4a", { L".m4a" } },
    { "video/mp4", { L".mp4" } }, { "video/x-matroska", { L".mkv" } }, { "video/x-msvideo", { L".avi" } },
    { "video/webm", { L".webm" } }, { "video/x-ms-wmv", { L".wmv" } }, { "video/quicktime", { L".mov" } },
    { "text/plain", { L".txt", L".log", L".ini" } }, { "application/pdf", { L".pdf" } },
    { "application/vnd.openxmlformats-officedocument.wordprocessingml.document", { L".docx" } },
    { "application/msword", { L".doc" } }, { "application/vnd.ms-word.document.macroEnabled.12", { L".docm" } },
    { "application/vnd.oasis.opendocument.text", { L".odt" } },
    { "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet", { L".xlsx" } },
    { "application/vnd.ms-excel", { L".xls" } }, { "application/vnd.ms-excel.sheet.macroEnabled.12", { L".xlsm" } },
    { "application/vnd.oasis.opendocument.spreadsheet", { L".ods" } }, { "text/csv", { L".csv" } },
    { "application/vnd.openxmlformats-officedocument.presentationml.presentation", { L".pptx" } },
    { "application/vnd.ms-powerpoint", { L".ppt" } },
    { "application/vnd.ms-powerpoint.presentation.macroEnabled.12", { L".pptm" } },
    { "application/vnd.oasis.opendocument.presentation", { L".odp" } },
    { "text/html", { L".htm", L".html" } },
};
#define PROGID_PREFIX L"SG.LinuxApp."
#define CLIENT_PREFIX L"SG Linux "

static BOOL has_mime(const struct app *a, const char *mime)
{
    size_t n = strlen(mime);
    const char *p = a->mime;
    while (*p) {
        if (!strncmp(p, mime, n) && (p[n] == ';' || !p[n])) return TRUE;
        if (!(p = strchr(p, ';'))) break;
        p++;
    }
    return FALSE;
}

/* ---- every type an app opens: the shared MIME database's extensions ------
 * Open with lists the Linux apps for every file they open, as Windows lists
 * a program for every extension it registered (OpenWithProgids): Inkscape
 * for .svg, GIMP for .xcf and .psd, Krita for .kra, VLC for .mkv, a text
 * editor for .md or .py -- not only for the types Settings > Default apps
 * chooses for (MIME_EXTS). The extensions are the shared MIME database's
 * plain globs (mime/globs2: "weight:type:*.ext"), aliases followed
 * (mime/aliases), in the data folders, the most particular first. */
struct glob { char mime[96]; WCHAR ext[24]; };
static struct glob *g_globs;
static int g_nglobs;
struct alias { char from[96], to[96]; };
static struct alias *g_aliases;
static int g_naliases;

static void load_mime_db(void)
{
    char dirs[16][MAX_PATH];
    int nd, i;
    static BOOL loaded;

    if (loaded) return;
    loaded = TRUE;
    nd = data_dirs(dirs, 16);
    for (i = 0; i < nd; i++) {
        char path[MAX_PATH], *text, *line, *next;
        WCHAR w[MAX_PATH];
        if (_snprintf(path, sizeof(path), "%s/mime/globs2", dirs[i]) < 0 || !dos_path(path, w, MAX_PATH)) continue;
        if ((text = read_file(w, 4 << 20, NULL))) {
            for (line = text; line && *line; line = next) {
                char *c1, *c2, *ext;
                struct glob *grown;
                int k;
                if ((next = strchr(line, '\n'))) *next++ = 0;
                if (line[0] == '#' || !(c1 = strchr(line, ':')) || !(c2 = strchr(c1 + 1, ':'))) continue;
                ext = c2 + 1;
                if (strncmp(ext, "*.", 2) || strpbrk(ext + 2, "*?[]:") || strlen(ext + 1) >= 23 || c2 - c1 - 1 >= 96) continue;
                if (g_nglobs % 256 == 0) {
                    if (!(grown = realloc(g_globs, (g_nglobs + 256) * sizeof(*grown)))) break;
                    g_globs = grown;
                }
                memcpy(g_globs[g_nglobs].mime, c1 + 1, c2 - c1 - 1);
                g_globs[g_nglobs].mime[c2 - c1 - 1] = 0;
                MultiByteToWideChar(CP_UTF8, 0, ext + 1, -1, g_globs[g_nglobs].ext, 24);
                for (k = 0; g_globs[g_nglobs].ext[k]; k++) g_globs[g_nglobs].ext[k] = towlower(g_globs[g_nglobs].ext[k]);
                g_nglobs++;
            }
            free(text);
        }
        if (_snprintf(path, sizeof(path), "%s/mime/aliases", dirs[i]) < 0 || !dos_path(path, w, MAX_PATH)) continue;
        if ((text = read_file(w, 1 << 20, NULL))) {
            for (line = text; line && *line; line = next) {
                char *sp;
                struct alias *grown;
                if ((next = strchr(line, '\n'))) *next++ = 0;
                if (!(sp = strchr(line, ' ')) || sp - line >= 96 || strlen(sp + 1) >= 96) continue;
                if (g_naliases % 128 == 0) {
                    if (!(grown = realloc(g_aliases, (g_naliases + 128) * sizeof(*grown)))) break;
                    g_aliases = grown;
                }
                memcpy(g_aliases[g_naliases].from, line, sp - line);
                g_aliases[g_naliases].from[sp - line] = 0;
                strcpy(g_aliases[g_naliases].to, sp + 1);
                g_naliases++;
            }
            free(text);
        }
    }
}

/* the extensions of the types an app opens (MimeType=), at most MAX */
static int app_extensions(const struct app *a, WCHAR (*exts)[24], int max)
{
    char list[4096], *p, *next;
    int n = 0, i, k;

    load_mime_db();
    lstrcpynA(list, a->mime, sizeof(list));
    for (p = list; p && *p && n < max; p = next) {
        const char *mime = p;
        if ((next = strchr(p, ';'))) *next++ = 0;
        if (!*p) continue;
        for (i = 0; i < g_naliases; i++) if (!strcmp(g_aliases[i].from, p)) { mime = g_aliases[i].to; break; }
        for (i = 0; i < g_nglobs && n < max; i++) {
            BOOL have = FALSE;
            if (strcmp(g_globs[i].mime, mime)) continue;
            for (k = 0; k < n && !have; k++) have = !lstrcmpW(exts[k], g_globs[i].ext);
            if (!have) lstrcpyW(exts[n++], g_globs[i].ext);
        }
    }
    return n;
}

/* what was registered this sync: "PROGID|.ext" */
static WCHAR (*g_openwith)[160];
static int g_nopenwith;

static void note_openwith(const WCHAR *progid, const WCHAR *ext)
{
    if (g_nopenwith % 1024 == 0) {
        WCHAR (*grown)[160] = realloc(g_openwith, (g_nopenwith + 1024) * sizeof(*grown));
        if (!grown) return;
        g_openwith = grown;
    }
    _snwprintf(g_openwith[g_nopenwith], 160, L"%ls|%ls", progid, ext);
    g_openwith[g_nopenwith][159] = 0;
    g_nopenwith++;
}

static int cmp_openwith(const void *a, const void *b) { return lstrcmpiW((const WCHAR *)a, (const WCHAR *)b); }

/* each .ext's OpenWithProgids: a Linux app's ProgID that no longer opens it
 * (the app gone, or no longer naming the type) goes */
static void prune_openwith(void)
{
    WCHAR name[260], sub[300];
    DWORD i, n;
    HKEY k;
    WCHAR (*exts)[260] = NULL;
    int next = 0, e;

    qsort(g_openwith, g_nopenwith, sizeof(*g_openwith), cmp_openwith);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes", 0, KEY_READ, &k)) return;
    for (i = 0; n = ARRAYSIZE(name), !RegEnumKeyExW(k, i, name, &n, NULL, NULL, NULL, NULL); i++) {
        WCHAR (*grown)[260];
        if (name[0] != '.') continue;
        if (next % 256 == 0) {
            if (!(grown = realloc(exts, (next + 256) * sizeof(*grown)))) break;
            exts = grown;
        }
        lstrcpyW(exts[next++], name);
    }
    RegCloseKey(k);
    for (e = 0; e < next; e++) {
        HKEY ow;
        WCHAR doomed[64][128];
        int nd = 0, d;
        _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls\\OpenWithProgids", exts[e]);
        if (RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0, KEY_READ | KEY_SET_VALUE, &ow)) continue;
        for (i = 0; n = ARRAYSIZE(name), !RegEnumValueW(ow, i, name, &n, NULL, NULL, NULL, NULL); i++) {
            WCHAR key[160];
            if (_wcsnicmp(name, PROGID_PREFIX, lstrlenW(PROGID_PREFIX)) || lstrlenW(name) >= 128) continue;
            _snwprintf(key, ARRAYSIZE(key), L"%ls|%ls", name, exts[e]);
            key[159] = 0;
            if (!bsearch(key, g_openwith, g_nopenwith, sizeof(*g_openwith), cmp_openwith) && nd < 64) lstrcpyW(doomed[nd++], name);
        }
        for (d = 0; d < nd; d++) RegDeleteValueW(ow, doomed[d]);
        RegCloseKey(ow);
    }
    free(exts);
}

static void set_sz(HKEY root, const WCHAR *sub, const WCHAR *name, const WCHAR *value)
{
    HKEY k;
    if (RegCreateKeyExW(root, sub, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL)) return;
    RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)value, (lstrlenW(value) + 1) * sizeof(WCHAR));
    RegCloseKey(k);
}

static void set_none(HKEY root, const WCHAR *sub, const WCHAR *name)
{
    HKEY k;
    if (RegCreateKeyExW(root, sub, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL)) return;
    RegSetValueExW(k, name, 0, REG_NONE, NULL, 0);
    RegCloseKey(k);
}

/* a ProgID for an app that opens files or links; FALSE: it opens none of
 * the types Default apps chooses for */
static BOOL register_app(const struct app *a, const WCHAR *self, const WCHAR *desktop, const WCHAR *ico, WCHAR *progid, int len)
{
    WCHAR sub[300], cmd[MAX_PATH * 3], id[128];
    BOOL any = FALSE, web = has_mime(a, "x-scheme-handler/http") || has_mime(a, "x-scheme-handler/https"),
         mail = has_mime(a, "x-scheme-handler/mailto");
    int i, e;

    WCHAR (*exts)[24] = calloc(400, sizeof(*exts));
    int nexts = exts ? app_extensions(a, exts, 400) : 0;

    for (i = 0; i < (int)ARRAYSIZE(MIME_EXTS) && !any; i++) any = has_mime(a, MIME_EXTS[i].mime);
#ifndef SG_MUTANT_OPENWITH_DEFAULTS_ONLY
    if (nexts) any = TRUE;
#endif
    if (!any && !web && !mail) { free(exts); return FALSE; }
    MultiByteToWideChar(CP_UTF8, 0, a->id, -1, id, ARRAYSIZE(id));
    _snwprintf(progid, len, PROGID_PREFIX L"%ls", id);
    progid[len - 1] = 0;
    _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls", progid);
    set_sz(HKEY_CURRENT_USER, sub, NULL, a->name);
    set_sz(HKEY_CURRENT_USER, sub, L"FriendlyTypeName", a->name);
    {
        WCHAR desk[140];
        _snwprintf(desk, ARRAYSIZE(desk), L"%ls.desktop", id);
        set_sz(HKEY_CURRENT_USER, sub, L"LinuxDesktopId", desk);   /* Settings tells the Linux side too */
    }
    if (ico) {
        WCHAR di[MAX_PATH + 8];
        _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls\\DefaultIcon", progid);
        _snwprintf(di, ARRAYSIZE(di), L"%ls,0", ico);
        set_sz(HKEY_CURRENT_USER, sub, NULL, di);
    }
#ifndef SG_MUTANT_NO_APPLICATION_KEY
    {
        /* which app the class is, as a packaged app's class says (its Application
         * key): every Linux app's class starts this launcher, and Open with and
         * "How do you want to open this file?" (wine-sg 9517) named them all after
         * it, as one entry */
        WCHAR di[MAX_PATH + 8];
        _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls\\Application", progid);
        set_sz(HKEY_CURRENT_USER, sub, L"ApplicationName", a->name);
        set_sz(HKEY_CURRENT_USER, sub, L"AppUserModelID", progid);
        if (ico) {
            _snwprintf(di, ARRAYSIZE(di), L"%ls,0", ico);
            set_sz(HKEY_CURRENT_USER, sub, L"ApplicationIcon", di);
        }
    }
#endif
    _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls\\shell\\open\\command", progid);
    _snwprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\" --open \"%ls\" \"%%1\"", self, desktop);
    set_sz(HKEY_CURRENT_USER, sub, NULL, cmd);
    for (i = 0; i < (int)ARRAYSIZE(MIME_EXTS); i++) {
        if (!has_mime(a, MIME_EXTS[i].mime)) continue;
        for (e = 0; e < 4 && MIME_EXTS[i].exts[e]; e++) {
            _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls\\OpenWithProgids", MIME_EXTS[i].exts[e]);
            set_none(HKEY_CURRENT_USER, sub, progid);
            note_openwith(progid, MIME_EXTS[i].exts[e]);
        }
    }
#ifndef SG_MUTANT_OPENWITH_DEFAULTS_ONLY
    for (i = 0; i < nexts; i++) {
        _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls\\OpenWithProgids", exts[i]);
        set_none(HKEY_CURRENT_USER, sub, progid);
        note_openwith(progid, exts[i]);
    }
#endif
    free(exts);
    if (web || mail) {
        WCHAR base[200];
        _snwprintf(base, ARRAYSIZE(base), L"Software\\Clients\\%ls\\" CLIENT_PREFIX L"%ls",
                   web ? L"StartMenuInternet" : L"Mail", id);
        set_sz(HKEY_CURRENT_USER, base, NULL, a->name);
        _snwprintf(sub, ARRAYSIZE(sub), L"%ls\\Capabilities", base);
        set_sz(HKEY_CURRENT_USER, sub, L"ApplicationName", a->name);
        _snwprintf(sub, ARRAYSIZE(sub), L"%ls\\Capabilities\\URLAssociations", base);
        if (web) { set_sz(HKEY_CURRENT_USER, sub, L"http", progid); set_sz(HKEY_CURRENT_USER, sub, L"https", progid); }
        if (mail) set_sz(HKEY_CURRENT_USER, sub, L"mailto", progid);
    }
    return TRUE;
}

static BOOL made_progid(WCHAR (*made)[128], int n, const WCHAR *progid)
{
    int i;
    for (i = 0; i < n; i++) if (!lstrcmpiW(made[i], progid)) return TRUE;
    return FALSE;
}

/* the ProgIDs and clients of apps that are gone */
static void unregister_gone(WCHAR (*made)[128], int nmade)
{
    static const WCHAR *clients[] = { L"Software\\Clients\\StartMenuInternet", L"Software\\Clients\\Mail" };
    WCHAR name[260], sub[400];
    DWORD n, i;
    HKEY k;
    int c, m, e;

    if (!RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes", 0, KEY_READ, &k)) {
        WCHAR (*gone)[128] = calloc(MAX_APPS, sizeof(*gone));
        int ngone = 0;
        for (i = 0; gone && (n = ARRAYSIZE(name), !RegEnumKeyExW(k, i, name, &n, NULL, NULL, NULL, NULL)); i++)
            if (!_wcsnicmp(name, PROGID_PREFIX, lstrlenW(PROGID_PREFIX)) && !made_progid(made, nmade, name) && ngone < MAX_APPS)
                lstrcpynW(gone[ngone++], name, 128);
        RegCloseKey(k);
        for (c = 0; c < ngone; c++) {
            _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls", gone[c]);
            RegDeleteTreeW(HKEY_CURRENT_USER, sub);
            RegDeleteKeyW(HKEY_CURRENT_USER, sub);
            for (m = 0; m < (int)ARRAYSIZE(MIME_EXTS); m++)
                for (e = 0; e < 4 && MIME_EXTS[m].exts[e]; e++) {
                    HKEY ow;
                    _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls\\OpenWithProgids", MIME_EXTS[m].exts[e]);
                    if (!RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0, KEY_SET_VALUE, &ow)) { RegDeleteValueW(ow, gone[c]); RegCloseKey(ow); }
                }
        }
        free(gone);
    }
    for (c = 0; c < 2; c++) {
        WCHAR gone[32][260];
        int ng = 0;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, clients[c], 0, KEY_READ, &k)) continue;
        for (i = 0; n = ARRAYSIZE(name), !RegEnumKeyExW(k, i, name, &n, NULL, NULL, NULL, NULL); i++) {
            WCHAR progid[200];
            if (_wcsnicmp(name, CLIENT_PREFIX, lstrlenW(CLIENT_PREFIX))) continue;
            _snwprintf(progid, ARRAYSIZE(progid), PROGID_PREFIX L"%ls", name + lstrlenW(CLIENT_PREFIX));
            if (!made_progid(made, nmade, progid) && ng < 32) lstrcpynW(gone[ng++], name, 260);
        }
        RegCloseKey(k);
        for (m = 0; m < ng; m++) {
            _snwprintf(sub, ARRAYSIZE(sub), L"%ls\\%ls", clients[c], gone[m]);
            RegDeleteTreeW(HKEY_CURRENT_USER, sub);
            RegDeleteKeyW(HKEY_CURRENT_USER, sub);
        }
    }
}

/* ---- a Linux app by its name ------------------------------------------- */

#define APPPATHS_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths"
#define MAX_APP_NAMES 4

/* a name a Windows program answers to already */
static BOOL name_is_windows(const WCHAR *exe)
{
    WCHAR sub[300], path[MAX_PATH], dir[MAX_PATH];
    HKEY k;
    _snwprintf(sub, ARRAYSIZE(sub), APPPATHS_KEY L"\\%ls", exe);
    sub[ARRAYSIZE(sub) - 1] = 0;
    if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, sub, 0, KEY_READ, &k)) { RegCloseKey(k); return TRUE; }
    if (GetSystemDirectoryW(dir, MAX_PATH)) {
        _snwprintf(path, MAX_PATH, L"%ls\\%ls", dir, exe);
        path[MAX_PATH - 1] = 0;
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) return TRUE;
    }
    if (GetWindowsDirectoryW(dir, MAX_PATH)) {
        _snwprintf(path, MAX_PATH, L"%ls\\%ls", dir, exe);
        path[MAX_PATH - 1] = 0;
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) return TRUE;
    }
    return FALSE;
}

static void add_name(WCHAR names[][64], int *n, const char *base, size_t len)
{
    WCHAR w[64];
    size_t i;
    int j;
    if (!len || len > 50 || *n >= MAX_APP_NAMES) return;
    for (i = 0; i < len; i++) {
        char c = base[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '+')) {
            if (c >= 'A' && c <= 'Z') continue;
            return;   /* not a plain program name */
        }
    }
    for (i = 0; i < len; i++) w[i] = (WCHAR)(unsigned char)base[i];
    w[len] = 0;
    CharLowerW(w);
    lstrcatW(w, L".exe");
    for (j = 0; j < *n; j++) if (!lstrcmpiW(names[j], w)) return;
    lstrcpyW(names[(*n)++], w);
}

/* the names it answers to: its program's (firefox-esr), its own (the
 * .desktop file's), each without an -esr */
static int app_names(const struct app *a, WCHAR names[][64])
{
    const char *bases[2] = { a->exe, a->aiid[0] ? a->aiid : a->id };
    int n = 0, i;
    for (i = 0; i < 2; i++) {
        const char *b = bases[i];
        size_t len = strlen(b);
        if (i == 1 && strchr(b, '.')) continue;   /* org.gnome.Foo: not a name anyone types */
        add_name(names, &n, b, len);
        if (len > 4 && !strcmp(b + len - 4, "-esr")) add_name(names, &n, b, len - 4);
    }
    return n;
}

static void register_app_paths(const struct app *a, const WCHAR *self, const WCHAR *desktop, WCHAR (*made)[64], int *nmade, int cap)
{
#ifndef SG_MUTANT_NO_APP_PATHS
    WCHAR names[MAX_APP_NAMES][64], sub[300], args[MAX_PATH + 16];
    int n = app_names(a, names), i, j;
    for (i = 0; i < n; i++) {
        BOOL taken = FALSE;
        for (j = 0; j < *nmade; j++) if (!lstrcmpiW(made[j], names[i])) taken = TRUE;   /* the first app keeps it */
        if (taken || name_is_windows(names[i]) || *nmade >= cap) continue;
        _snwprintf(sub, ARRAYSIZE(sub), APPPATHS_KEY L"\\%ls", names[i]);
        sub[ARRAYSIZE(sub) - 1] = 0;
        _snwprintf(args, ARRAYSIZE(args), L"--launch \"%ls\"", desktop);
        args[ARRAYSIZE(args) - 1] = 0;
        set_sz(HKEY_CURRENT_USER, sub, NULL, self);
        set_sz(HKEY_CURRENT_USER, sub, L"SgArguments", args);
        set_sz(HKEY_CURRENT_USER, sub, L"SgLinuxApp", desktop);   /* ours: kept up to date, removed when gone */
        lstrcpyW(made[(*nmade)++], names[i]);
    }
#else
    (void)a; (void)self; (void)desktop; (void)made; (void)nmade; (void)cap;
#endif
}

/* ours whose app has gone, or whose name a Windows program has taken since */
static void unregister_gone_app_paths(WCHAR (*made)[64], int nmade)
{
    WCHAR name[260], gone[64][64], sub[300];
    DWORD n, i;
    int ng = 0, j;
    HKEY k, e;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, APPPATHS_KEY, 0, KEY_READ, &k)) return;
    for (i = 0; n = ARRAYSIZE(name), !RegEnumKeyExW(k, i, name, &n, NULL, NULL, NULL, NULL); i++) {
        BOOL ours, keep = FALSE;
        _snwprintf(sub, ARRAYSIZE(sub), APPPATHS_KEY L"\\%ls", name);
        sub[ARRAYSIZE(sub) - 1] = 0;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0, KEY_READ, &e)) continue;
        ours = !RegQueryValueExW(e, L"SgLinuxApp", NULL, NULL, NULL, NULL);
        RegCloseKey(e);
        if (!ours) continue;
        for (j = 0; j < nmade && !keep; j++) keep = !lstrcmpiW(made[j], name);
        if (!keep && ng < 64 && lstrlenW(name) < 64) lstrcpyW(gone[ng++], name);
    }
    RegCloseKey(k);
    for (j = 0; j < ng; j++) {
        _snwprintf(sub, ARRAYSIZE(sub), APPPATHS_KEY L"\\%ls", gone[j]);
        sub[ARRAYSIZE(sub) - 1] = 0;
        RegDeleteTreeW(HKEY_CURRENT_USER, sub);
        RegDeleteKeyW(HKEY_CURRENT_USER, sub);
    }
}

/* ---- AppImages: their Uninstall entries --------------------------------- */

/* An AppImage sg-appimage installed (~/Applications, its entry
 * appimage-<id>.desktop with X-SG-AppImage) is listed in Settings > Apps and
 * Programs and Features as any program the user installed: an Uninstall key
 * of the user's, whose UninstallString is --uninstall-appimage (Start's
 * Uninstall goes there too). Removed when the AppImage has gone. */
#define UNINSTALL_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall"
#define APPIMAGE_PREFIX L"SG.AppImage."

static void set_dword(HKEY root, const WCHAR *sub, const WCHAR *name, DWORD value)
{
    HKEY k;
    if (RegCreateKeyExW(root, sub, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL)) return;
    RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
    RegCloseKey(k);
}

static BOOL register_appimage(const struct app *a, const WCHAR *self, const WCHAR *desktop, const WCHAR *ico, WCHAR *key, int len)
{
    WCHAR sub[300], cmd[MAX_PATH * 3], id[128], file[MAX_PATH], loc[MAX_PATH], *slash;
    WIN32_FILE_ATTRIBUTE_DATA fa;

#ifdef SG_MUTANT_NO_APPIMAGE_UNINSTALL
    return FALSE;
#endif
    if (!a->appimage[0] || !dos_path(a->appimage, file, MAX_PATH)) return FALSE;
    MultiByteToWideChar(CP_UTF8, 0, a->aiid[0] ? a->aiid : a->id, -1, id, ARRAYSIZE(id));
    id[ARRAYSIZE(id) - 1] = 0;
    _snwprintf(key, len, APPIMAGE_PREFIX L"%ls", id);
    key[len - 1] = 0;
    _snwprintf(sub, ARRAYSIZE(sub), UNINSTALL_KEY L"\\%ls", key);
    sub[ARRAYSIZE(sub) - 1] = 0;
    set_sz(HKEY_CURRENT_USER, sub, L"DisplayName", a->name);
    if (a->version[0]) set_sz(HKEY_CURRENT_USER, sub, L"DisplayVersion", a->version);
    set_sz(HKEY_CURRENT_USER, sub, L"Publisher", L"AppImage");
    if (ico) set_sz(HKEY_CURRENT_USER, sub, L"DisplayIcon", ico);
    _snwprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\" --uninstall-appimage \"%ls\"", self, desktop);
    cmd[ARRAYSIZE(cmd) - 1] = 0;
    set_sz(HKEY_CURRENT_USER, sub, L"UninstallString", cmd);
    _snwprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\" --uninstall-appimage \"%ls\" /quiet", self, desktop);
    cmd[ARRAYSIZE(cmd) - 1] = 0;
    set_sz(HKEY_CURRENT_USER, sub, L"QuietUninstallString", cmd);
    lstrcpynW(loc, file, MAX_PATH);
    if ((slash = wcsrchr(loc, '\\'))) *slash = 0;
    set_sz(HKEY_CURRENT_USER, sub, L"InstallLocation", loc);
    set_dword(HKEY_CURRENT_USER, sub, L"NoModify", 1);
    set_dword(HKEY_CURRENT_USER, sub, L"NoRepair", 1);
    if (GetFileAttributesExW(file, GetFileExInfoStandard, &fa)) {
        ULONGLONG size = ((ULONGLONG)fa.nFileSizeHigh << 32 | fa.nFileSizeLow) / 1024;
        SYSTEMTIME st;
        WCHAR date[16];
        set_dword(HKEY_CURRENT_USER, sub, L"EstimatedSize", size > 0xffffffff ? 0xffffffff : (DWORD)size);
        if (FileTimeToSystemTime(&fa.ftLastWriteTime, &st)) {
            _snwprintf(date, ARRAYSIZE(date), L"%04u%02u%02u", st.wYear, st.wMonth, st.wDay);
            set_sz(HKEY_CURRENT_USER, sub, L"InstallDate", date);
        }
    }
    return TRUE;
}

/* the Uninstall keys of AppImages that are gone */
static void unregister_gone_appimages(WCHAR (*made)[128], int nmade)
{
    WCHAR name[260], sub[400], (*gone)[128];
    DWORD n, i;
    int ng = 0, j;
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, UNINSTALL_KEY, 0, KEY_READ, &k)) return;
    if (!(gone = calloc(MAX_APPS, sizeof(*gone)))) { RegCloseKey(k); return; }
    for (i = 0; n = ARRAYSIZE(name), !RegEnumKeyExW(k, i, name, &n, NULL, NULL, NULL, NULL); i++)
        if (!_wcsnicmp(name, APPIMAGE_PREFIX, lstrlenW(APPIMAGE_PREFIX)) && !made_progid(made, nmade, name) && ng < MAX_APPS)
            lstrcpynW(gone[ng++], name, 128);
    RegCloseKey(k);
    for (j = 0; j < ng; j++) {
        _snwprintf(sub, ARRAYSIZE(sub), UNINSTALL_KEY L"\\%ls", gone[j]);
        RegDeleteTreeW(HKEY_CURRENT_USER, sub);
        RegDeleteKeyW(HKEY_CURRENT_USER, sub);
    }
    free(gone);
}

/* ---- the app's identity: its AppUserModelID, window classes, jump list -- */

#define AUMID_KEY L"Software\\Classes\\AppUserModelId"
#define WINCLASS_KEY L"Software\\Stained Glass\\Linux apps\\Window classes"

static void app_aumid(const struct app *a, WCHAR *out, int len)
{
    _snwprintf(out, len, PROGID_PREFIX L"%hs", a->id);
    out[len - 1] = 0;
}

/* HKCU\Software\Classes\AppUserModelId\<ID>: what the shell knows the app by */
static void register_aumid(const struct app *a, const WCHAR *aumid, const WCHAR *self, const WCHAR *desktop,
                           const WCHAR *ico, const WCHAR *lnk)
{
    WCHAR sub[300], cmd[MAX_PATH * 3];
    _snwprintf(sub, ARRAYSIZE(sub), AUMID_KEY L"\\%ls", aumid);
    sub[ARRAYSIZE(sub) - 1] = 0;
    set_sz(HKEY_CURRENT_USER, sub, L"DisplayName", a->name);
    if (ico) set_sz(HKEY_CURRENT_USER, sub, L"IconUri", ico);
    _snwprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\" --run \"%ls\"", self, desktop);
    cmd[ARRAYSIZE(cmd) - 1] = 0;
    set_sz(HKEY_CURRENT_USER, sub, L"RelaunchCommand", cmd);
    set_sz(HKEY_CURRENT_USER, sub, L"SgShortcut", lnk);
    set_sz(HKEY_CURRENT_USER, sub, L"SgDesktopFile", desktop);
}

/* the window classes that name an app: its desktop id first (a GTK 4 or
 * GApplication app's class), then for the apps whose class is another name,
 * StartupWMClass and Exec's program -- never a name another app goes by,
 * nor a program several apps start (Steam's games), as the icons' aliases */
static void sync_window_classes(void)
{
    WCHAR (*names)[130], (*ids)[130];
    int n = 0, i, k, pass;
    HKEY key;
    DWORD idx;

    if (!(names = calloc(g_napps * 3 + 1, sizeof(*names)))) return;
    if (!(ids = calloc(g_napps * 3 + 1, sizeof(*ids)))) { free(names); return; }
    for (pass = 0; pass < 3; pass++) {
        for (i = 0; i < g_napps; i++) {
            const struct app *a = &g_apps[i];
            const char *name = pass == 0 ? a->id : pass == 1 ? a->wmclass : a->exe;
            WCHAR w[130];
            BOOL taken = FALSE;
            if (a->name_only || !name[0]) continue;
            if (pass && (!_stricmp(name, a->id) || alias_taken(a, name, pass == 2))) continue;
            MultiByteToWideChar(CP_UTF8, 0, name, -1, w, ARRAYSIZE(w));
            w[ARRAYSIZE(w) - 1] = 0;
            for (k = 0; k < n && !taken; k++) taken = !lstrcmpiW(names[k], w);
            if (taken) continue;
            lstrcpyW(names[n], w);
            app_aumid(a, ids[n], ARRAYSIZE(ids[n]));
            n++;
        }
    }
    if (!RegCreateKeyExW(HKEY_CURRENT_USER, WINCLASS_KEY, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &key, NULL)) {
        for (i = 0; i < n; i++) {
            WCHAR old[130];
            DWORD size = sizeof(old) - sizeof(WCHAR), type;
            memset(old, 0, sizeof(old));
            if (!RegQueryValueExW(key, names[i], NULL, &type, (BYTE *)old, &size) && type == REG_SZ && !lstrcmpW(old, ids[i]))
                continue;
            RegSetValueExW(key, names[i], 0, REG_SZ, (const BYTE *)ids[i], (lstrlenW(ids[i]) + 1) * sizeof(WCHAR));
        }
        /* the names no app goes by now */
        for (idx = 0;;) {
            WCHAR value[130];
            DWORD len = ARRAYSIZE(value);
            BOOL keep = FALSE;
            if (RegEnumValueW(key, idx, value, &len, NULL, NULL, NULL, NULL)) break;
            for (k = 0; k < n && !keep; k++) keep = !lstrcmpiW(names[k], value);
            if (keep) idx++;
            else RegDeleteValueW(key, value);
        }
        RegCloseKey(key);
    }
    free(names);
    free(ids);
}

/* the app's .desktop actions as its jump list's tasks, as a Windows
 * program's AddUserTasks: each one starts this program with --action.
 * Kept as it is when the actions are the same as last time (SgActions). */
static void sync_jump_list(const struct app *a, const WCHAR *aumid, const WCHAR *self, const WCHAR *desktop, const WCHAR *ico)
{
    WCHAR sub[300], sig[2048] = L"", old[2048] = L"";
    WCHAR names[16][128];
    char ids[16][64], *text = NULL, list[512], *p, *next;
    int n = 0, i;
    DWORD size = sizeof(old) - sizeof(WCHAR);
    ICustomDestinationList *dest;

    if (a->actions[0] && dos_path(a->file, sub, MAX_PATH)) text = read_file(sub, 1 << 20, NULL);
    lstrcpynA(list, a->actions, sizeof(list));
    for (p = list; text && p && *p && n < 16; p = next) {
        char group[96], v[256];
        if ((next = strchr(p, ';'))) *next++ = 0;
        if (!*p || strlen(p) >= sizeof(ids[0])) continue;
        _snprintf(group, sizeof(group), "Desktop Action %s", p);
        group[sizeof(group) - 1] = 0;
        if (!group_value(text, group, "Name", v, sizeof(v)) || !v[0]) continue;
        if (!group_value(text, group, "Exec", v + 128, 128) && !is_true(text, "DBusActivatable")) continue;
        group_value(text, group, "Name", v, sizeof(v));
        lstrcpyA(ids[n], p);
        MultiByteToWideChar(CP_UTF8, 0, v, -1, names[n], ARRAYSIZE(names[n]));
        names[n][ARRAYSIZE(names[n]) - 1] = 0;
        if (lstrlenW(sig) + lstrlenW(names[n]) + strlen(p) + 4 < ARRAYSIZE(sig))
            _snwprintf(sig + lstrlenW(sig), ARRAYSIZE(sig) - lstrlenW(sig), L"%hs=%ls;", p, names[n]);
        n++;
    }
    if (n) lstrcatW(sig, L"+recent");   /* the list as it is now made: with its Recent category */
    free(text);
    _snwprintf(sub, ARRAYSIZE(sub), AUMID_KEY L"\\%ls", aumid);
    sub[ARRAYSIZE(sub) - 1] = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, sub, L"SgActions", RRF_RT_REG_SZ, NULL, old, &size)) old[0] = 0;
    if (!lstrcmpW(old, sig)) return;
    if (FAILED(CoCreateInstance(&CLSID_DestinationList, NULL, CLSCTX_INPROC_SERVER, &IID_ICustomDestinationList, (void **)&dest)))
        return;
    if (!n) ICustomDestinationList_DeleteList(dest, aumid);
    else {
        UINT slots = 0;
        IObjectArray *removed = NULL, *array = NULL;
        IObjectCollection *tasks = NULL;
        ICustomDestinationList_SetAppID(dest, aumid);
        if (SUCCEEDED(ICustomDestinationList_BeginList(dest, &slots, &IID_IObjectArray, (void **)&removed)) &&
            SUCCEEDED(CoCreateInstance(&CLSID_EnumerableObjectCollection, NULL, CLSCTX_INPROC_SERVER, &IID_IObjectCollection,
                                       (void **)&tasks))) {
            /* its recent files above its tasks, as a Windows program's list asks (sync_recent fills it) */
            ICustomDestinationList_AppendKnownCategory(dest, KDC_RECENT);
            for (i = 0; i < n; i++) {
                IShellLinkW *link;
                WCHAR args[MAX_PATH + 200];
                if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&link))) continue;
                _snwprintf(args, ARRAYSIZE(args), L"--action %hs \"%ls\"", ids[i], desktop);
                args[ARRAYSIZE(args) - 1] = 0;
                IShellLinkW_SetPath(link, self);
                IShellLinkW_SetArguments(link, args);
                IShellLinkW_SetDescription(link, names[i]);
                if (ico) IShellLinkW_SetIconLocation(link, ico, 0);
                set_link_prop(link, &KEY_TITLE, names[i]);
                IObjectCollection_AddObject(tasks, (IUnknown *)link);
                IShellLinkW_Release(link);
            }
            if (SUCCEEDED(IObjectCollection_QueryInterface(tasks, &IID_IObjectArray, (void **)&array))) {
                ICustomDestinationList_AddUserTasks(dest, array);
                IObjectArray_Release(array);
            }
            if (FAILED(ICustomDestinationList_CommitList(dest))) sig[0] = 0;
        }
        else ICustomDestinationList_AbortList(dest);
        if (tasks) IObjectCollection_Release(tasks);
        if (removed) IObjectArray_Release(removed);
    }
    ICustomDestinationList_Release(dest);
    set_sz(HKEY_CURRENT_USER, sub, L"SgActions", sig);
}

/* the AppUserModelIDs of apps that are gone, and their jump lists */
static void unregister_gone_aumids(WCHAR (*made)[130], int nmade)
{
    WCHAR (*gone)[130];
    int ngone = 0, i, j;
    HKEY key;
    DWORD idx = 0;

    if (RegOpenKeyExW(HKEY_CURRENT_USER, AUMID_KEY, 0, KEY_READ, &key)) return;
    if (!(gone = calloc(MAX_APPS, sizeof(*gone)))) { RegCloseKey(key); return; }
    for (;;) {
        WCHAR name[130];
        DWORD len = ARRAYSIZE(name);
        BOOL keep = FALSE;
        if (RegEnumKeyExW(key, idx++, name, &len, NULL, NULL, NULL, NULL)) break;
        if (_wcsnicmp(name, PROGID_PREFIX, lstrlenW(PROGID_PREFIX))) continue;
        for (j = 0; j < nmade && !keep; j++) keep = !lstrcmpiW(made[j], name);
        if (!keep && ngone < MAX_APPS) lstrcpyW(gone[ngone++], name);
    }
    RegCloseKey(key);
    for (i = 0; i < ngone; i++) {
        WCHAR sub[300];
        ICustomDestinationList *dest;
        if (SUCCEEDED(CoCreateInstance(&CLSID_DestinationList, NULL, CLSCTX_INPROC_SERVER, &IID_ICustomDestinationList,
                                       (void **)&dest))) {
            ICustomDestinationList_DeleteList(dest, gone[i]);
            ICustomDestinationList_Release(dest);
        }
        {
            /* and its recent files */
            IApplicationDestinations *dests;
            if (SUCCEEDED(CoCreateInstance(&CLSID_ApplicationDestinations, NULL, CLSCTX_INPROC_SERVER,
                                           &IID_IApplicationDestinations, (void **)&dests))) {
                if (SUCCEEDED(IApplicationDestinations_SetAppID(dests, gone[i]))) IApplicationDestinations_RemoveAllDestinations(dests);
                IApplicationDestinations_Release(dests);
            }
        }
        _snwprintf(sub, ARRAYSIZE(sub), AUMID_KEY L"\\%ls", gone[i]);
        sub[ARRAYSIZE(sub) - 1] = 0;
        RegDeleteTreeW(HKEY_CURRENT_USER, sub);
    }
    free(gone);
}

static void sync_default_browser(void);
static void sync_recent(void);

static int sync_apps(void)
{
    WCHAR programs[MAX_PATH], common[MAX_PATH], folder[MAX_PATH], icons[MAX_PATH], self[MAX_PATH], pattern[MAX_PATH];
    WCHAR (*made)[MAX_PATH], (*progids)[128], (*named)[64], (*appimages)[128], (*aumids)[130];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    int i, j, nmade = 0, nprogids = 0, nnamed = 0, nappimages = 0, naumids = 0;

    if (!SHGetSpecialFolderPathW(NULL, programs, CSIDL_PROGRAMS, TRUE)) return 1;
    if (!SHGetSpecialFolderPathW(NULL, icons, CSIDL_LOCAL_APPDATA, TRUE)) return 1;
    if (!SHGetSpecialFolderPathW(NULL, common, CSIDL_COMMON_PROGRAMS, FALSE)) common[0] = 0;
    _snwprintf(folder, MAX_PATH, L"%ls\\" FOLDER_NAME, programs);
    lstrcatW(icons, L"\\Stained Glass");
    CreateDirectoryW(icons, NULL);
    lstrcatW(icons, L"\\Linux app icons");
    CreateDirectoryW(icons, NULL);
    GetModuleFileNameW(NULL, self, MAX_PATH);

    load_dep_hidden();
    scan_apps();
    if (!(made = calloc(g_napps + 1, sizeof(*made)))) return 1;
    if (!(progids = calloc(g_napps + 1, sizeof(*progids)))) { free(made); return 1; }
    if (!(named = calloc(g_napps * MAX_APP_NAMES + 1, sizeof(*named)))) { free(made); free(progids); return 1; }
    if (!(appimages = calloc(g_napps + 1, sizeof(*appimages)))) { free(made); free(progids); free(named); return 1; }
    if (!(aumids = calloc(g_napps + 1, sizeof(*aumids)))) { free(made); free(progids); free(named); free(appimages); return 1; }
    if (g_napps) CreateDirectoryW(folder, NULL);
    for (i = 0; i < g_napps; i++) {
        WCHAR name[140], lnk[MAX_PATH], args[1024], file[MAX_PATH], ico[MAX_PATH];
        BOOL dup = FALSE, has_icon;
        if (g_apps[i].name_only) {
            if (dos_path(g_apps[i].file, file, MAX_PATH))
                register_app_paths(&g_apps[i], self, file, named, &nnamed, g_napps * MAX_APP_NAMES);
            continue;
        }
        safe_name(g_apps[i].name, name, ARRAYSIZE(name));
        if (!name[0]) continue;
        for (j = 0; j < i; j++) if (!lstrcmpiW(g_apps[j].name, g_apps[i].name)) dup = TRUE;
        if (name_taken(programs, name, 0) || (common[0] && name_taken(common, name, 0))) lstrcatW(name, L" (Linux)");
        if (dup) _snwprintf(lnk, MAX_PATH, L"%ls\\%ls (%hs).lnk", folder, name, g_apps[i].id);
        else _snwprintf(lnk, MAX_PATH, L"%ls\\%ls.lnk", folder, name);
        lnk[MAX_PATH - 1] = 0;
        if (!dos_path(g_apps[i].file, file, MAX_PATH)) continue;
        _snwprintf(args, ARRAYSIZE(args), L"--run \"%ls\"", file);
        args[ARRAYSIZE(args) - 1] = 0;
        has_icon = make_icon(&g_apps[i], icons, ico, MAX_PATH);
        if (has_icon) icon_aliases(&g_apps[i], icons, ico);
        app_aumid(&g_apps[i], aumids[naumids], ARRAYSIZE(aumids[naumids]));
        write_link(lnk, self, args, has_icon ? ico : NULL, g_apps[i].comment, aumids[naumids]);
        lstrcpynW(made[nmade++], lnk, MAX_PATH);
        register_aumid(&g_apps[i], aumids[naumids], self, file, has_icon ? ico : NULL, lnk);
        sync_jump_list(&g_apps[i], aumids[naumids], self, file, has_icon ? ico : NULL);
        naumids++;
#ifndef SG_MUTANT_NO_PROGIDS
        if (register_app(&g_apps[i], self, file, has_icon ? ico : NULL, progids[nprogids], 128)) nprogids++;
#endif
        register_app_paths(&g_apps[i], self, file, named, &nnamed, g_napps * MAX_APP_NAMES);
        if (register_appimage(&g_apps[i], self, file, has_icon ? ico : NULL, appimages[nappimages], 128)) nappimages++;
    }
    unregister_gone_appimages(appimages, nappimages);
    free(appimages);
    unregister_gone_aumids(aumids, naumids);
    free(aumids);
#ifndef SG_MUTANT_NO_WINDOW_CLASSES
    sync_window_classes();
#endif
    unregister_gone_app_paths(named, nnamed);
    free(named);
    unregister_gone(progids, nprogids);
    free(progids);
    prune_openwith();
    g_nopenwith = 0;
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    /* what is no longer there */
    _snwprintf(pattern, MAX_PATH, L"%ls\\*.lnk", folder);
    if ((h = FindFirstFileW(pattern, &fd)) != INVALID_HANDLE_VALUE) {
        do {
            WCHAR lnk[MAX_PATH];
            BOOL keep = FALSE;
            _snwprintf(lnk, MAX_PATH, L"%ls\\%ls", folder, fd.cFileName);
            for (j = 0; j < nmade && !keep; j++) keep = !lstrcmpiW(made[j], lnk);
            if (!keep) DeleteFileW(lnk);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (!nmade) RemoveDirectoryW(folder);
    free(made);
    SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, folder, NULL);
    sync_default_browser();
    sync_recent();
    return 0;
}

/* ---- the default browser, both sides ------------------------------------ */

/* David 2026-10-03: Linux Firefox chosen at installation was not the default
 * browser in Settings > Default apps, and Firefox's own "make default"
 * (xdg-settings, the user's mimeapps.list) did not reach it either. At each
 * sync, and whenever the user's mimeapps.list changes:
 *  - a default browser newly chosen on the Linux side that is one of these
 *    Linux apps becomes the Windows side's too;
 *  - with no default chosen and one browser installed (Windows or Linux),
 *    that browser is the default, on both sides.
 * The Linux side's last seen choice is kept (HKCU\Software\Stained Glass\
 * Default browser, LinuxSeen); the first time it is only noted, so an
 * earlier choice made in Settings is not undone. */
#define DEFBROWSER_KEY L"Software\\Stained Glass\\Default browser"

static BOOL progid_opens(const WCHAR *progid)
{
    WCHAR sub[300];
    HKEY k;
    _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls\\shell\\open\\command", progid);
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0, KEY_READ, &k)) { RegCloseKey(k); return TRUE; }
    _snwprintf(sub, ARRAYSIZE(sub), L"%ls\\shell\\open\\command", progid);
    if (!RegOpenKeyExW(HKEY_CLASSES_ROOT, sub, 0, KEY_READ, &k)) { RegCloseKey(k); return TRUE; }
    return FALSE;
}

/* the installed browsers' ProgIDs (Software\Clients\StartMenuInternet, HKCU and HKLM) */
static int installed_browsers(WCHAR (*out)[128], int max)
{
    HKEY roots[2] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE }, key;
    WCHAR name[200], assoc[300], progid[128];
    DWORD i, n, cb;
    int r, c = 0, j;
    for (r = 0; r < 2; r++) {
        if (RegOpenKeyExW(roots[r], L"Software\\Clients\\StartMenuInternet", 0, KEY_READ, &key)) continue;
        for (i = 0; n = ARRAYSIZE(name), !RegEnumKeyExW(key, i, name, &n, NULL, NULL, NULL, NULL); i++) {
            BOOL dup = FALSE;
            if (!_wcsicmp(name, L"IEXPLORE.EXE")) continue;     /* Wine's own, as sg-browser counts them */
            cb = sizeof(progid);
            _snwprintf(assoc, ARRAYSIZE(assoc), L"%ls\\Capabilities\\URLAssociations", name);
            if (RegGetValueW(key, assoc, L"http", RRF_RT_REG_SZ, NULL, progid, &cb) || !progid[0] || !progid_opens(progid)) continue;
            for (j = 0; j < c; j++) dup |= !lstrcmpiW(out[j], progid);
            if (!dup && c < max) lstrcpynW(out[c++], progid, 128);
        }
        RegCloseKey(key);
    }
    return c;
}

/* the user's default browser on the Linux side: mimeapps.list's x-scheme-handler/http */
static BOOL linux_default_browser(WCHAR *desk, int cch)
{
    char cfg[MAX_PATH] = "", path[MAX_PATH], *buf, *l, *e;
    WCHAR w[MAX_PATH];
    BOOL in_defaults = FALSE, found = FALSE;
    desk[0] = 0;
    if (!env_a("XDG_CONFIG_HOME", cfg, sizeof(cfg)) || !cfg[0]) {
        char home[MAX_PATH] = "";
        if (!home_unix(home, sizeof(home)) || !home[0]) return FALSE;
        _snprintf(cfg, sizeof(cfg), "%s/.config", home);
    }
    if (_snprintf(path, sizeof(path), "%s/mimeapps.list", cfg) < 0 || !dos_path(path, w, MAX_PATH)) return FALSE;
    if (!(buf = read_file(w, 1 << 20, NULL))) return FALSE;
    for (l = buf; l && *l && !found; l = e ? e + 1 : NULL) {
        if ((e = strchr(l, '\n'))) *e = 0;
        if (l[0] == '[') { in_defaults = !strncmp(l, "[Default Applications]", 22); continue; }
        if (in_defaults && !strncmp(l, "x-scheme-handler/http=", 22)) {
            char *v = l + 22, *semi = strchr(v, ';');
            if (semi) *semi = 0;
            while (*v == ' ') v++;
            if (*v) { MultiByteToWideChar(CP_UTF8, 0, v, -1, desk, cch); desk[cch - 1] = 0; found = TRUE; }
        }
    }
    free(buf);
    return found;
}

static void copy_tree(HKEY from, HKEY to)
{
    DWORD i, n, cb, type;
    WCHAR name[256];
    BYTE data[4096];
    for (i = 0; n = ARRAYSIZE(name), cb = sizeof(data), !RegEnumValueW(from, i, name, &n, NULL, &type, data, &cb); i++)
        RegSetValueExW(to, name, 0, type, data, cb);
    for (i = 0; n = ARRAYSIZE(name), !RegEnumKeyExW(from, i, name, &n, NULL, NULL, NULL, NULL); i++) {
        HKEY a, b;
        if (RegOpenKeyExW(from, name, 0, KEY_READ, &a)) continue;
        if (!RegCreateKeyExW(to, name, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &b, NULL)) { copy_tree(a, b); RegCloseKey(b); }
        RegCloseKey(a);
    }
}

/* the browser for the Windows side, as Settings > Default apps makes it
 * (set_apps.c's set_default): .htm/.html, http and https, UserChoice */
static void set_windows_browser(const WCHAR *progid)
{
    static const WCHAR *const exts[] = { L".htm", L".html" }, *const protos[] = { L"http", L"https" };
    WCHAR sub[300];
    HKEY from, to;
    int i;
    for (i = 0; i < 2; i++) {
        _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls", exts[i]);
        set_sz(HKEY_CURRENT_USER, sub, NULL, progid);
    }
    for (i = 0; i < 2; i++) {
        _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls", protos[i]);
        RegDeleteTreeW(HKEY_CURRENT_USER, sub);
        _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls", progid);
        if (RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0, KEY_READ, &from) && RegOpenKeyExW(HKEY_CLASSES_ROOT, progid, 0, KEY_READ, &from))
            continue;
        _snwprintf(sub, ARRAYSIZE(sub), L"Software\\Classes\\%ls", protos[i]);
        if (!RegCreateKeyExW(HKEY_CURRENT_USER, sub, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &to, NULL)) {
            copy_tree(from, to);
            RegSetValueExW(to, L"URL Protocol", 0, REG_SZ, (const BYTE *)L"", sizeof(WCHAR));
            RegCloseKey(to);
        }
        RegCloseKey(from);
    }
    set_sz(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\http\\UserChoice", L"ProgId", progid);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
}

/* the Linux side's, for a Linux app (xdg-mime, as Settings does) */
static void set_linux_browser(const WCHAR *desk)
{
    LONG (WINAPI *spawnvp)(char * const argv[], int wait) =
        (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    char d[160], tool[] = "/usr/bin/xdg-mime", verb[] = "default", m1[] = "x-scheme-handler/http",
         m2[] = "x-scheme-handler/https", m3[] = "text/html", *argv[] = { tool, verb, d, m1, m2, m3, NULL };
    char cfg[MAX_PATH] = "", home[MAX_PATH] = "";
    WCHAR wcfg[MAX_PATH];
    if (!spawnvp) return;
    /* xdg-mime loses the first type when the folder is not there yet */
    if ((env_a("XDG_CONFIG_HOME", cfg, sizeof(cfg)) && cfg[0]) ||
        (home_unix(home, sizeof(home)) && home[0] && _snprintf(cfg, sizeof(cfg), "%s/.config", home) > 0))
        if (dos_path(cfg, wcfg, MAX_PATH)) CreateDirectoryW(wcfg, NULL);
    WideCharToMultiByte(CP_UTF8, 0, desk, -1, d, sizeof(d), NULL, NULL);
    spawnvp(argv, TRUE);
}

static void sync_default_browser(void)
{
    WCHAR win[128] = L"", desk[160], seen[160] = L"", lprogid[200] = L"", browsers[16][128];
    DWORD cb = sizeof(win);
    BOOL have_seen, have_linux, linux_app = FALSE;
    int n;

#ifdef SG_MUTANT_NO_DEFAULT_BROWSER_SYNC
    return;
#endif
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\http\\UserChoice",
                     L"ProgId", RRF_RT_REG_SZ, NULL, win, &cb) || !progid_opens(win)
        || !lstrcmpiW(win, L"http"))    /* Wine's default: the protocol itself, no browser chosen */
        win[0] = 0;
    cb = sizeof(seen);
    have_seen = !RegGetValueW(HKEY_CURRENT_USER, DEFBROWSER_KEY, L"LinuxSeen", RRF_RT_REG_SZ, NULL, seen, &cb);
    have_linux = linux_default_browser(desk, ARRAYSIZE(desk));
    if (have_linux) {
        WCHAR id[160], *dot;
        lstrcpynW(id, desk, ARRAYSIZE(id));
        if ((dot = wcsstr(id, L".desktop")) && !dot[8]) *dot = 0;
        _snwprintf(lprogid, ARRAYSIZE(lprogid), PROGID_PREFIX L"%ls", id);
        linux_app = progid_opens(lprogid);
    }
    if (have_linux && linux_app && lstrcmpiW(win, lprogid) && ((have_seen && lstrcmpiW(desk, seen)) || !win[0])) {
        /* chosen on the Linux side (Firefox's "make default", xdg-settings) */
        set_windows_browser(lprogid);
    } else if (!win[0] && (n = installed_browsers(browsers, 16)) == 1) {
        /* one browser: the default, both sides */
        set_windows_browser(browsers[0]);
        if (!_wcsnicmp(browsers[0], PROGID_PREFIX, lstrlenW(PROGID_PREFIX))) {
            WCHAR d[160];
            _snwprintf(d, ARRAYSIZE(d), L"%ls.desktop", browsers[0] + lstrlenW(PROGID_PREFIX));
            set_linux_browser(d);
        }
        linux_default_browser(desk, ARRAYSIZE(desk));
        have_linux = desk[0] != 0;
    }
    set_sz(HKEY_CURRENT_USER, DEFBROWSER_KEY, L"LinuxSeen", have_linux ? desk : L"");
}

/* ---- starting an app --------------------------------------------------- */

/* The Linux app's window comes in the shell's frame, which the shell brings
 * to the front -- but the shell may not take the foreground from the window
 * in front (wine-sg 9930's foreground lock: File Explorer in front, GIMP
 * started from Start came behind it with its button flashing, its window
 * taking seconds to come). This program was started by the person's Start or
 * taskbar and may take the foreground; as a Windows program starting another
 * does, it hands that right on, to the shell (AllowSetForegroundWindow), until
 * the person's next input elsewhere. */
static void grant_shell_foreground(void)
{
    HWND tray = FindWindowW(L"Shell_TrayWnd", NULL);
    DWORD pid = 0;
#ifdef SG_MUTANT_NO_SHELL_GRANT
    return;
#endif
    if (tray && GetWindowThreadProcessId(tray, &pid) && pid) AllowSetForegroundWindow(pid);
}

static int run_app(const WCHAR *file)
{
    LONG (WINAPI *spawnvp)(char * const argv[], int wait);
    char *unix_file = NULL, gio[] = "/usr/bin/gio", launch[] = "launch";
    char *argv[4];
    LONG r = 1;

    grant_shell_foreground();
    spawnvp = (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    if (p_unix_name) unix_file = p_unix_name(file);
    if (spawnvp && unix_file) {
        argv[0] = gio; argv[1] = launch; argv[2] = unix_file; argv[3] = NULL;
        r = spawnvp(argv, FALSE);
    }
    if (unix_file) HeapFree(GetProcessHeap(), 0, unix_file);
    if (r) {
        WCHAR msg[MAX_PATH + 64];
        _snwprintf(msg, ARRAYSIZE(msg), L"The Linux app could not be started:\n%ls", file);
        msg[ARRAYSIZE(msg) - 1] = 0;
        MessageBoxW(NULL, msg, L"Linux apps", MB_OK | MB_ICONERROR);
    }
    return r ? 1 : 0;
}

/* --action ACTION FILE.desktop: one of the app's own actions (its jump list's
 * task), started as a Linux desktop starts it -- GLib's
 * g_desktop_app_info_launch_action, which also asks a D-Bus activatable app
 * (org.freedesktop.Application.ActivateAction) */
static int run_action(const WCHAR *action, const WCHAR *file)
{
    static char script[] =
        "import sys, gi\n"
        "gi.require_version('Gio', '2.0')\n"
        "from gi.repository import Gio\n"
        "app = Gio.DesktopAppInfo.new_from_filename(sys.argv[1])\n"
        "if app is None or sys.argv[2] not in app.list_actions(): sys.exit(3)\n"
        "app.launch_action(sys.argv[2], None)\n"
        "try:\n"
        "    Gio.bus_get_sync(Gio.BusType.SESSION, None).flush_sync(None)\n"
        "except Exception:\n"
        "    pass\n";
    LONG (WINAPI *spawnvp)(char * const argv[], int wait);
    char *unix_file = NULL, py[] = "/usr/bin/python3", dash_c[] = "-c", act[128];
    char *argv[6];
    LONG r = 1;

    grant_shell_foreground();
    spawnvp = (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    if (p_unix_name) unix_file = p_unix_name(file);
    if (WideCharToMultiByte(CP_UTF8, 0, action, -1, act, sizeof(act), NULL, NULL) && spawnvp && unix_file) {
        argv[0] = py; argv[1] = dash_c; argv[2] = script; argv[3] = unix_file; argv[4] = act; argv[5] = NULL;
        r = spawnvp(argv, FALSE);
    }
    if (unix_file) HeapFree(GetProcessHeap(), 0, unix_file);
    if (r) {
        WCHAR msg[MAX_PATH + 64];
        _snwprintf(msg, ARRAYSIZE(msg), L"The Linux app could not be started:\n%ls", file);
        msg[ARRAYSIZE(msg) - 1] = 0;
        MessageBoxW(NULL, msg, L"Linux apps", MB_OK | MB_ICONERROR);
    }
    return r ? 1 : 0;
}

/* an app chosen in Default apps, opening a file (a Windows path: given as
 * the Unix one) or a URL */
static int open_with_app(const WCHAR *desktop, const WCHAR *arg)
{
    LONG (WINAPI *spawnvp)(char * const argv[], int wait);
    char *unix_desktop = NULL, *unix_arg = NULL, gio[] = "/usr/bin/gio", launch[] = "launch", url[4096];
    char *argv[5];
    LONG r = 1;
    BOOL is_path = arg[0] && (arg[1] == L':' || (arg[0] == L'\\' && arg[1] == L'\\'));

    grant_shell_foreground();
    spawnvp = (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    if (p_unix_name) unix_desktop = p_unix_name(desktop);
    if (is_path && p_unix_name) unix_arg = p_unix_name(arg);
    else WideCharToMultiByte(CP_UTF8, 0, arg, -1, url, sizeof(url), NULL, NULL);
    if (spawnvp && unix_desktop) {
        argv[0] = gio; argv[1] = launch; argv[2] = unix_desktop;
        argv[3] = arg[0] ? (unix_arg ? unix_arg : url) : NULL;
        argv[4] = NULL;
        r = spawnvp(argv, FALSE);
    }
    if (unix_desktop) HeapFree(GetProcessHeap(), 0, unix_desktop);
    if (unix_arg) HeapFree(GetProcessHeap(), 0, unix_arg);
    if (r) {
        WCHAR msg[MAX_PATH * 2 + 64];
        _snwprintf(msg, ARRAYSIZE(msg), L"The Linux app could not open:\n%ls", arg);
        msg[ARRAYSIZE(msg) - 1] = 0;
        MessageBoxW(NULL, msg, L"Linux apps", MB_OK | MB_ICONERROR);
    }
    return r ? 1 : 0;
}

/* the app by its name: FILE.desktop with the files (Windows paths: given as
 * the Unix ones) and URLs the command line gave */
static int launch_app(const WCHAR *desktop, WCHAR **args, int nargs)
{
    LONG (WINAPI *spawnvp)(char * const argv[], int wait);
    char **argv, gio[] = "/usr/bin/gio", launch[] = "launch";
    LONG r = 1;
    int i, n = 0;

    grant_shell_foreground();
    spawnvp = (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    if (!(argv = calloc(nargs + 4, sizeof(*argv)))) return 1;
    argv[n++] = gio; argv[n++] = launch;
    if (p_unix_name) argv[n++] = p_unix_name(desktop);
    for (i = 0; i < nargs && argv[2]; i++) {
        const WCHAR *a = args[i];
        BOOL is_path = a[0] && (a[1] == L':' || (a[0] == L'\\' && a[1] == L'\\'));
        char *u = NULL;
        if (is_path && p_unix_name) u = p_unix_name(a);
        if (!u) {
            int len = WideCharToMultiByte(CP_UTF8, 0, a, -1, NULL, 0, NULL, NULL);
            if ((u = HeapAlloc(GetProcessHeap(), 0, max(len, 1)))) WideCharToMultiByte(CP_UTF8, 0, a, -1, u, len, NULL, NULL);
        }
        if (u) argv[n++] = u;
    }
    argv[n] = NULL;
    if (spawnvp && argv[2]) r = spawnvp(argv, FALSE);
    for (i = 2; i < n; i++) HeapFree(GetProcessHeap(), 0, argv[i]);
    free(argv);
    if (r) {
        WCHAR msg[MAX_PATH + 64];
        _snwprintf(msg, ARRAYSIZE(msg), L"The Linux app could not be started:\n%ls", desktop);
        msg[ARRAYSIZE(msg) - 1] = 0;
        MessageBoxW(NULL, msg, L"Linux apps", MB_OK | MB_ICONERROR);
    }
    return r ? 1 : 0;
}

/* ---- uninstalling an AppImage ------------------------------------------- */

/* --uninstall-appimage FILE.desktop [/quiet]: its Uninstall entry's command.
 * Asks first (unless /quiet), then sg-appimage removes the AppImage from
 * ~/Applications, its entry and its icons, and Start and the Uninstall
 * entries are brought up to date at once. */
static int uninstall_appimage(const WCHAR *desktop, BOOL quiet)
{
    LONG (WINAPI *spawnvp)(char * const argv[], int wait);
    char helper[MAX_PATH], verb[] = "uninstall", outflag[] = "--out", *udesk = NULL, *uout = NULL, *argv[6], v[256];
    WCHAR tmp[MAX_PATH], out[MAX_PATH], name[128] = L"", msg[600];
    char *text = NULL;
    int rc = 1;

    if (!env_a("SG_APPIMAGE_HELPER", helper, sizeof(helper))) strcpy(helper, "/usr/libexec/stained-glass/sg-appimage");
    spawnvp = (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    if ((text = read_file(desktop, 1 << 20, NULL)) && entry_value(text, "Name", v, sizeof(v)))
        MultiByteToWideChar(CP_UTF8, 0, v, -1, name, ARRAYSIZE(name));
    name[ARRAYSIZE(name) - 1] = 0;
    free(text);
    text = NULL;
    if (!quiet) {
        _snwprintf(msg, ARRAYSIZE(msg), L"Uninstall %ls?\n\nThe AppImage is removed from your Applications folder and from Start. "
                   L"Its settings in your home folder are kept.", name[0] ? name : L"this app");
        msg[ARRAYSIZE(msg) - 1] = 0;
        if (MessageBoxW(NULL, msg, L"Uninstall", MB_YESNO | MB_ICONQUESTION) != IDYES) return 1;
    }
    if (spawnvp && p_unix_name && GetTempPathW(MAX_PATH, tmp) && GetTempFileNameW(tmp, L"sga", 0, out)
        && (udesk = p_unix_name(desktop)) && (uout = p_unix_name(out))) {
        argv[0] = helper; argv[1] = verb; argv[2] = udesk; argv[3] = outflag; argv[4] = uout; argv[5] = NULL;
        spawnvp(argv, TRUE);
        text = read_file(out, 1 << 16, NULL);
        DeleteFileW(out);
    }
    if (text && (!strncmp(text, "OK", 2) || strstr(text, "\nOK"))) rc = 0;
    if (udesk) HeapFree(GetProcessHeap(), 0, udesk);
    if (uout) HeapFree(GetProcessHeap(), 0, uout);
    sync_apps();
    if (rc && !quiet) {
        const char *e = text ? strstr(text, "ERROR ") : NULL;
        WCHAR why[400] = L"";
        if (e) {
            char line[400];
            size_t n = strcspn(e + 6, "\n");
            if (n >= sizeof(line)) n = sizeof(line) - 1;
            memcpy(line, e + 6, n); line[n] = 0;
            MultiByteToWideChar(CP_UTF8, 0, line, -1, why, ARRAYSIZE(why));
        }
        _snwprintf(msg, ARRAYSIZE(msg), L"%ls could not be uninstalled.\n\n%ls", name[0] ? name : L"The app", why);
        msg[ARRAYSIZE(msg) - 1] = 0;
        MessageBoxW(NULL, msg, L"Uninstall", MB_OK | MB_ICONERROR);
    }
    free(text);
    return rc;
}

/* ---- Start's Uninstall -------------------------------------------------- */

/* the package that installed a file (dpkg's file lists), or FALSE */
static BOOL owning_package(const char *unix_path, WCHAR *pkg, int cch)
{
    WCHAR pattern[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    size_t n = strlen(unix_path);
    BOOL found = FALSE;
    char *dir = getenv("SG_DPKG_INFO") ? getenv("SG_DPKG_INFO") : "/var/lib/dpkg/info";

    if (!dos_path(dir, pattern, MAX_PATH - 8)) return FALSE;
    lstrcatW(pattern, L"\\*.list");
    if ((h = FindFirstFileW(pattern, &fd)) == INVALID_HANDLE_VALUE) return FALSE;
    do {
        WCHAR file[MAX_PATH];
        char *text, *p;
        if (!dos_path(dir, file, MAX_PATH - 2 - lstrlenW(fd.cFileName))) continue;
        lstrcatW(file, L"\\");
        lstrcatW(file, fd.cFileName);
        if (!(text = read_file(file, 64 << 20, NULL))) continue;
        for (p = text; (p = strstr(p, unix_path)); p += n)
            if ((p == text || p[-1] == '\n') && (p[n] == '\n' || !p[n])) { found = TRUE; break; }
        free(text);
        if (found) {
            WCHAR *dot;
            lstrcpynW(pkg, fd.cFileName, cch);
            if ((dot = wcsrchr(pkg, '.'))) *dot = 0;   /* NAME.list, NAME:ARCH.list */
        }
    } while (!found && FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

/* --uninstall FILE.desktop [/quiet]: Start's Uninstall on a Linux app, as
 * Windows' Start uninstalls a Store app -- asked first ("will be
 * uninstalled"), then done: an AppImage by sg-appimage, a Flatpak by
 * flatpak uninstall (its own consent for the machine's), anything else by
 * removing the package that installed its .desktop file through SG Store's
 * elevated apt remove (the administrator's consent; sg-admind refuses a
 * removal that would take what the system needs). Before, Start opened
 * Programs and Features, which lists no Linux app. Start is brought up to
 * date after. */
static int uninstall_app(const WCHAR *desktop, BOOL quiet)
{
    LONG (WINAPI *spawnvp)(char * const argv[], int wait);
    char *udesk = NULL, *text = NULL, v[512];
    WCHAR name[128] = L"", msg[700], pkg[160] = L"";
    const char *slash;
    int rc = 1;

    if (!p_unix_name || !(udesk = p_unix_name(desktop))) return 1;
    if ((text = read_file(desktop, 1 << 20, NULL)) && entry_value(text, "Name", v, sizeof(v)))
        MultiByteToWideChar(CP_UTF8, 0, v, -1, name, ARRAYSIZE(name));
    name[ARRAYSIZE(name) - 1] = 0;
    if (text && entry_value(text, "X-SG-AppImage", v, sizeof(v)) && v[0] == '/') {
        free(text);
        HeapFree(GetProcessHeap(), 0, udesk);
        return uninstall_appimage(desktop, quiet);
    }
    free(text);
    spawnvp = (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "__wine_unix_spawnvp");
    if (strstr(udesk, "/flatpak/exports/share/applications/")) {
        /* a Flatpak: its desktop id is its application id */
        char id[256], flatpak[] = "flatpak", un[] = "uninstall", y[] = "-y", ni[] = "--noninteractive",
             user[] = "--user", system[] = "--system", *argv[7];
        /* the person's own installation (~/.local/share/flatpak), or the machine's */
        BOOL mine = strstr(udesk, "/.local/share/flatpak/exports/") != NULL;
        slash = strrchr(udesk, '/');
        lstrcpynA(id, slash + 1, sizeof(id));
        if (strlen(id) > 8 && !strcmp(id + strlen(id) - 8, ".desktop")) id[strlen(id) - 8] = 0;
        if (!quiet) {
            _snwprintf(msg, ARRAYSIZE(msg), L"%ls will be uninstalled.\n\nThis app and its related info will be removed "
                       L"from this computer.", name[0] ? name : L"This app");
            msg[ARRAYSIZE(msg) - 1] = 0;
            if (MessageBoxW(NULL, msg, L"Uninstall", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) goto done;
        }
        argv[0] = flatpak; argv[1] = un; argv[2] = mine ? user : system; argv[3] = y; argv[4] = ni; argv[5] = id; argv[6] = NULL;
        rc = spawnvp ? (spawnvp(argv, TRUE) ? 1 : 0) : 1;
    } else if (owning_package(udesk, pkg, ARRAYSIZE(pkg))) {
        WCHAR store[MAX_PATH], other[MAX_PATH], args[600], *p;
        SHELLEXECUTEINFOW sei;
        DWORD code = 1;
        memset(&sei, 0, sizeof(sei));
        sei.cbSize = sizeof(sei);
        if (!quiet) {
            _snwprintf(msg, ARRAYSIZE(msg), L"%ls will be uninstalled.\n\nThis app and its related info will be removed "
                       L"from this computer (the package %ls). An administrator may be asked to allow it.",
                       name[0] ? name : L"This app", pkg);
            msg[ARRAYSIZE(msg) - 1] = 0;
            if (MessageBoxW(NULL, msg, L"Uninstall", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) goto done;
        }
        GetModuleFileNameW(NULL, store, MAX_PATH);
        if ((p = wcsrchr(store, '\\'))) lstrcpyW(p + 1, L"sg-store64.exe");
        /* the gate's stand-in for the store */
        if (GetEnvironmentVariableW(L"SG_LINUXAPP_STORE", other, MAX_PATH) && other[0]) lstrcpynW(store, other, MAX_PATH);
        for (p = name; *p; p++) if (*p == '"') *p = '\'';
        _snwprintf(args, ARRAYSIZE(args), L"--elevated-apt-remove \"%ls\" \"%ls\"", pkg, name[0] ? name : pkg);
        args[ARRAYSIZE(args) - 1] = 0;
        sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI | SEE_MASK_NOCLOSEPROCESS;
        /* the gate's stand-in runs as it is (SG_STORE_DIRECT, as the store's own gates) */
        sei.lpVerb = GetEnvironmentVariableW(L"SG_STORE_DIRECT", other, MAX_PATH) && other[0] == '1' ? NULL : L"runas";
        sei.lpFile = store;
        sei.lpParameters = args;
        sei.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&sei)) {
            if (sei.hProcess) {
                WaitForSingleObject(sei.hProcess, INFINITE);
                GetExitCodeProcess(sei.hProcess, &code);
                CloseHandle(sei.hProcess);
            } else code = 0;
        }
        rc = code ? 1 : 0;   /* the store's window said why it could not */
    } else {
        /* an entry no package owns (one the person made, or left behind) */
        if (!quiet) {
            _snwprintf(msg, ARRAYSIZE(msg), L"%ls was not installed by a package Stained Glass OS knows, so it cannot be "
                       L"uninstalled from here.", name[0] ? name : L"This app");
            msg[ARRAYSIZE(msg) - 1] = 0;
            MessageBoxW(NULL, msg, L"Uninstall", MB_OK | MB_ICONINFORMATION);
        }
    }
    sync_apps();
done:
    HeapFree(GetProcessHeap(), 0, udesk);
    return rc;
}

/* ---- recent files: a Linux app's on its jump list ----------------------
 * A Linux program records the files it opened in recently-used.xbel (GTK's
 * GtkRecentManager, the freedesktop desktop bookmarks: the file, and the
 * program by its command). Each new one goes to that app's recent documents
 * (SHAddToRecentDocs with its AppUserModelID), so the app's jump list shows
 * them, as a Windows program's do. What was taken already is remembered by
 * its time (Software\Stained Glass\Linux apps RecentSeen); the first time,
 * the last thirty days. */
#define LINUXAPPS_KEY L"Software\\Stained Glass\\Linux apps"

static char *xml_attr(const char *tag, const char *end, const char *name, char *out, int len)
{
    char key[40];
    const char *p, *q;
    int n = 0;
    _snprintf(key, sizeof(key), " %s=\"", name);
    key[sizeof(key) - 1] = 0;
    if (!(p = strstr(tag, key)) || p >= end) return NULL;
    p += strlen(key);
    if (!(q = strchr(p, '"')) || q > end) return NULL;
    while (p < q && n < len - 1) {
        if (*p == '&') {
            static const struct { const char *e; char c; } ents[] = { {"&apos;", '\''}, {"&quot;", '"'}, {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'} };
            size_t k;
            for (k = 0; k < ARRAYSIZE(ents); k++)
                if (!strncmp(p, ents[k].e, strlen(ents[k].e))) { out[n++] = ents[k].c; p += strlen(ents[k].e); break; }
            if (k < ARRAYSIZE(ents)) continue;
        }
        out[n++] = *p++;
    }
    out[n] = 0;
    return out;
}

/* the app a recorded command is (its program's name), else by the recorder's name */
static const struct app *recent_app(const char *exec, const char *name)
{
    char prog[256], *p = prog, *e;
    int i;
    lstrcpynA(prog, exec, sizeof(prog));
    while (*p == '\'' || *p == '"' || *p == ' ') p++;
    if ((e = strpbrk(p, " '\""))) *e = 0;
    if (strrchr(p, '/')) p = strrchr(p, '/') + 1;
    for (i = 0; i < g_napps; i++)
        if (!g_apps[i].name_only && (!_stricmp(g_apps[i].exe, p) || !_stricmp(g_apps[i].id, p))) return &g_apps[i];
    for (i = 0; i < g_napps; i++) {
        char nm[128];
        if (g_apps[i].name_only) continue;
        WideCharToMultiByte(CP_UTF8, 0, g_apps[i].name, -1, nm, sizeof(nm), NULL, NULL);
        if (!_stricmp(nm, name) || !_stricmp(g_apps[i].id, name) || !_stricmp(g_apps[i].wmclass, name)) return &g_apps[i];
    }
    return NULL;
}

static void url_to_path(const char *url, char *out, int len)
{
    int n = 0;
    const char *p = url + 7;   /* file:// */
    while (*p && n < len - 1) {
        if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
            char h[3] = { p[1], p[2], 0 };
            out[n++] = (char)strtol(h, NULL, 16);
            p += 3;
        } else out[n++] = *p++;
    }
    out[n] = 0;
}

static void sync_recent(void)
{
    char data[MAX_PATH] = "", home[MAX_PATH] = "", path[MAX_PATH], seen[40] = "", newest[40] = "", *text, *b;
    WCHAR w[MAX_PATH], wseen[40] = L"";
    DWORD size = sizeof(wseen) - sizeof(WCHAR);
    int added = 0;

    if (!env_a("XDG_DATA_HOME", data, sizeof(data)) || !data[0]) {
        if (!home_unix(home, sizeof(home)) || !home[0]) return;
        _snprintf(data, sizeof(data), "%s/.local/share", home);
    }
    if (_snprintf(path, sizeof(path), "%s/recently-used.xbel", data) < 0 || !dos_path(path, w, MAX_PATH)) return;
    if (!(text = read_file(w, 16 << 20, NULL))) return;
    if (!RegGetValueW(HKEY_CURRENT_USER, LINUXAPPS_KEY, L"RecentSeen", RRF_RT_REG_SZ, NULL, wseen, &size))
        WideCharToMultiByte(CP_UTF8, 0, wseen, -1, seen, sizeof(seen), NULL, NULL);
    if (!seen[0]) {
        /* the first time: the last thirty days */
        SYSTEMTIME st;
        FILETIME ft;
        ULARGE_INTEGER u;
        GetSystemTimeAsFileTime(&ft);
        u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
        u.QuadPart -= 30ULL * 24 * 3600 * 10000000;
        ft.dwLowDateTime = u.LowPart; ft.dwHighDateTime = u.HighPart;
        FileTimeToSystemTime(&ft, &st);
        _snprintf(seen, sizeof(seen), "%04u-%02u-%02uT%02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    }
    lstrcpynA(newest, seen, sizeof(newest));
    for (b = strstr(text, "<bookmark "); b; b = strstr(b + 1, "<bookmark ")) {
        char *bend = strstr(b, "</bookmark>"), *tagend = strchr(b, '>'), href[2048], *a;
        if (!bend || !tagend || !xml_attr(b, tagend, "href", href, sizeof(href)) || strncmp(href, "file://", 7)) continue;
        for (a = strstr(b, "<bookmark:application "); a && a < bend; a = strstr(a + 1, "<bookmark:application ")) {
            char *aend = strchr(a, '>'), name[256] = "", exec[512] = "", mod[40] = "", file[2048];
            const struct app *app;
            if (!aend) break;
            xml_attr(a, aend, "name", name, sizeof(name));
            xml_attr(a, aend, "exec", exec, sizeof(exec));
            if (!xml_attr(a, aend, "modified", mod, sizeof(mod)) || strcmp(mod, seen) <= 0) continue;
            if (strcmp(mod, newest) > 0) lstrcpynA(newest, mod, sizeof(newest));
            if (!(app = recent_app(exec, name))) continue;
            url_to_path(href, file, sizeof(file));
            if (dos_path(file, w, MAX_PATH) && GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES) {
                IShellItem *item;
                if (SUCCEEDED(SHCreateItemFromParsingName(w, NULL, &IID_IShellItem, (void **)&item))) {
                    WCHAR aumid[130];
                    SHARDAPPIDINFO info;
                    app_aumid(app, aumid, ARRAYSIZE(aumid));
                    info.psi = item;
                    info.pszAppID = aumid;
#ifndef SG_MUTANT_NO_RECENT
                    SHAddToRecentDocs(SHARD_APPIDINFO, &info);
#endif
                    IShellItem_Release(item);
                    added++;
                }
            }
        }
    }
    free(text);
    if (strcmp(newest, seen)) {
        MultiByteToWideChar(CP_UTF8, 0, newest, -1, wseen, ARRAYSIZE(wseen));
        set_sz(HKEY_CURRENT_USER, LINUXAPPS_KEY, L"RecentSeen", wseen);
    }
}

/* ---- keeping Start up to date ------------------------------------------ */

static int watch_apps(void)
{
    HANDLE mutex = CreateMutexW(NULL, TRUE, L"Local\\SG.LinuxApps.Watch");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) return 0;   /* one per session */
    for (;;) {
        char dirs[16][MAX_PATH];
        HANDLE ev[16];
        int nd = data_dirs(dirs, 16), nev = 0, i;
        DWORD r;

        int cfg_ev = -1, rec_ev = -1;
        char cfg[MAX_PATH] = "", home[MAX_PATH] = "", data[MAX_PATH] = "";
        WCHAR wcfg[MAX_PATH], wdata[MAX_PATH];

        sync_apps();
        for (i = 0; i < nd; i++) {
            char dir[MAX_PATH];
            WCHAR w[MAX_PATH];
            HANDLE e;
            if (_snprintf(dir, sizeof(dir), "%s/applications", dirs[i]) < 0 || !dos_path(dir, w, MAX_PATH)) continue;
            e = FindFirstChangeNotificationW(w, FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE);
            if (e != INVALID_HANDLE_VALUE) ev[nev++] = e;
        }
        /* the user's config folder, where mimeapps.list is: the default browser only */
        if ((env_a("XDG_CONFIG_HOME", cfg, sizeof(cfg)) && cfg[0]) ||
            (home_unix(home, sizeof(home)) && home[0] && _snprintf(cfg, sizeof(cfg), "%s/.config", home) > 0)) {
            HANDLE e;
            if (nev < 16 && dos_path(cfg, wcfg, MAX_PATH) &&
                (e = FindFirstChangeNotificationW(wcfg, FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE)) != INVALID_HANDLE_VALUE)
                { cfg_ev = nev; ev[nev++] = e; }
        }
        /* the user's data folder, where recently-used.xbel is: the recent files only */
        if ((env_a("XDG_DATA_HOME", data, sizeof(data)) && data[0]) ||
            (home_unix(home, sizeof(home)) && home[0] && _snprintf(data, sizeof(data), "%s/.local/share", home) > 0)) {
            HANDLE e;
            if (nev < 16 && dos_path(data, wdata, MAX_PATH) &&
                (e = FindFirstChangeNotificationW(wdata, FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE)) != INVALID_HANDLE_VALUE)
                { rec_ev = nev; ev[nev++] = e; }
        }
        /* a change, or every ten minutes (a folder made since: Flatpak's first app) */
        for (;;) {
            r = nev ? WaitForMultipleObjects(nev, ev, FALSE, 600000) : (Sleep(600000), WAIT_TIMEOUT);
            if (cfg_ev >= 0 && r == WAIT_OBJECT_0 + (DWORD)cfg_ev) {
                Sleep(500);
                sync_default_browser();
                FindNextChangeNotification(ev[cfg_ev]);
                continue;
            }
            if (rec_ev >= 0 && r == WAIT_OBJECT_0 + (DWORD)rec_ev) {
                Sleep(500);
                sync_recent();
                FindNextChangeNotification(ev[rec_ev]);
                continue;
            }
            break;
        }
        for (i = 0; i < nev; i++) FindCloseChangeNotification(ev[i]);
        if (r != WAIT_TIMEOUT) Sleep(2000);   /* a package puts in several files: once, after */
    }
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmdline, int show)
{
    int argc = 0, ret = 2;
    WCHAR **argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    (void)inst; (void)prev; (void)cmdline; (void)show;
    init_wine();
    load_hidden();
    if (!(g_apps = calloc(MAX_APPS, sizeof(*g_apps)))) return 1;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (argv && argc >= 3 && !lstrcmpiW(argv[1], L"--run")) ret = run_app(argv[2]);
    else if (argv && argc >= 3 && !lstrcmpiW(argv[1], L"--open")) ret = open_with_app(argv[2], argc >= 4 ? argv[3] : L"");
    else if (argv && argc >= 3 && !lstrcmpiW(argv[1], L"--launch")) ret = launch_app(argv[2], argv + 3, argc - 3);
    else if (argv && argc >= 4 && !lstrcmpiW(argv[1], L"--action")) ret = run_action(argv[2], argv[3]);
    else if (argv && argc >= 2 && !lstrcmpiW(argv[1], L"--sync")) ret = sync_apps();
    else if (argv && argc >= 2 && !lstrcmpiW(argv[1], L"--watch")) ret = watch_apps();
    else if (argv && argc >= 3 && !lstrcmpiW(argv[1], L"--uninstall"))
        ret = uninstall_app(argv[2], argc >= 4 && (!lstrcmpiW(argv[3], L"/quiet") || !lstrcmpiW(argv[3], L"--quiet")));
    else if (argv && argc >= 3 && !lstrcmpiW(argv[1], L"--uninstall-appimage"))
        ret = uninstall_appimage(argv[2], argc >= 4 && (!lstrcmpiW(argv[3], L"/quiet") || !lstrcmpiW(argv[3], L"--quiet")));
    CoUninitialize();
    return ret;
}
