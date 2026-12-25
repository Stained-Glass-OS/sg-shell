/* SG Store -- the catalogue: reading it, detecting installs, checking for
 * updates and installing.
 *
 * The catalogue is data in HKLM\Software\Stained Glass\Store\Apps\NN (shipped
 * as defaults/85-sg-store.reg, so a mirror or Group Policy can replace it). The
 * download/verify/install engine is "Get a web browser"'s (src/browser/fetch.c),
 * compiled into this program: a winget entry resolves through the winget
 * community repository and enforces its SHA-256; a pinned entry enforces the
 * SHA-256 in the catalogue. Our own suites (SG Office) run their own setup
 * program, which does its own pinned-hash download.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include "store.h"
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <bcrypt.h>
#include "zipcore.h"

const WCHAR *tier_name(int tier)
{
    return tier == TIER_WINDOWS ? L"windows" : tier == TIER_OURS ? L"ours" : L"linux";
}

/* The section an app is listed in: its category, or -- for a native Linux
 * app -- the Linux apps section, which comes after every other, so the
 * Windows build of a program stays the suggested one. */
const WCHAR *app_section(const app_t *a)
{
#ifdef SG_MUTANT_LINUXMIXED
    return a->category;     /* the mutant files Linux apps among the Windows programs */
#else
    return a->tier == TIER_LINUX ? LINUX_SECTION : a->category;
#endif
}

static int parse_tier(const WCHAR *s, int method)
{
    if (!lstrcmpiW(s, L"windows")) return TIER_WINDOWS;
    if (!lstrcmpiW(s, L"ours")) return TIER_OURS;
    if (!lstrcmpiW(s, L"linux")) return TIER_LINUX;
    /* inferred from the method */
    if (method == SRC_OURS_APT) return TIER_OURS;
    if (method == SRC_LINUX_APT) return TIER_LINUX;
    return TIER_WINDOWS;
}

static BOOL hex32(const WCHAR *hex, BYTE out[32])
{
    int i;
    if (lstrlenW(hex) != 64) return FALSE;
    for (i = 0; i < 32; i++) {
        WCHAR b[3] = { hex[2 * i], hex[2 * i + 1], 0 }, *end;
        out[i] = (BYTE)wcstoul(b, &end, 16);
        if (*end) return FALSE;
    }
    return TRUE;
}

/* "pin:<Url>|<Sha256>|<Type>|<Silent>" -- fill the pin_* fields. */
static void parse_pin(app_t *a, const WCHAR *rest)
{
    WCHAR buf[3072], *p = buf, *bar;
    lstrcpynW(buf, rest, ARRAYSIZE(buf));
    if ((bar = wcschr(p, '|'))) *bar = 0;
    lstrcpynW(a->pin_url, p, ARRAYSIZE(a->pin_url));
    if (!bar) return;
    p = bar + 1;
    if ((bar = wcschr(p, '|'))) *bar = 0;
    a->pin_has_sha = hex32(p, a->pin_sha);
    if (!bar) return;
    p = bar + 1;
    if ((bar = wcschr(p, '|'))) *bar = 0;
    lstrcpynW(a->pin_type, p, ARRAYSIZE(a->pin_type));
    if (!bar) return;
    lstrcpynW(a->pin_silent, bar + 1, ARRAYSIZE(a->pin_silent));
}

static void parse_source(app_t *a, const WCHAR *src)
{
    if (!_wcsnicmp(src, L"winget:", 7)) {
        a->method = SRC_WINGET;
        lstrcpynW(a->winget_id, src + 7, ARRAYSIZE(a->winget_id));
    } else if (!_wcsnicmp(src, L"pin:", 4)) {
        a->method = SRC_PIN;
        parse_pin(a, src + 4);
    } else if (!_wcsnicmp(src, L"ours:apt:", 9)) {
        a->method = SRC_OURS_APT;
        lstrcpynW(a->apt_pkg, src + 9, ARRAYSIZE(a->apt_pkg));
    } else if (!_wcsnicmp(src, L"linux:apt:", 10)) {
        a->method = SRC_LINUX_APT;
        lstrcpynW(a->apt_pkg, src + 10, ARRAYSIZE(a->apt_pkg));
    } else {
        a->method = SRC_UNKNOWN;
    }
}

static void reg_str(HKEY k, const WCHAR *name, WCHAR *out, int cch)
{
    DWORD cb = cch * sizeof(WCHAR);
    out[0] = 0;
    RegGetValueW(k, NULL, name, RRF_RT_REG_SZ, NULL, out, &cb);
}

int catalog_load(app_t *apps, int max)
{
    HKEY root, item;
    WCHAR sub[16], tier[24], src[3072];
    DWORD i, n, colour, cb;
    int count = 0;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, STORE_KEY L"\\Apps", 0, KEY_READ, &root)) return 0;
    for (i = 0; n = ARRAYSIZE(sub), count < max && !RegEnumKeyExW(root, i, sub, &n, NULL, NULL, NULL, NULL); i++) {
        app_t *a = &apps[count];
        if (RegOpenKeyExW(root, sub, 0, KEY_READ, &item)) continue;
        memset(a, 0, sizeof(*a));
        lstrcpynW(a->ord, sub, ARRAYSIZE(a->ord));
        reg_str(item, L"Name", a->name, ARRAYSIZE(a->name));
        reg_str(item, L"Publisher", a->publisher, ARRAYSIZE(a->publisher));
        reg_str(item, L"Description", a->desc, ARRAYSIZE(a->desc));
        reg_str(item, L"Category", a->category, ARRAYSIZE(a->category));
        reg_str(item, L"DetectName", a->detect_name, ARRAYSIZE(a->detect_name));
        reg_str(item, L"Depends", a->depends, ARRAYSIZE(a->depends));
        reg_str(item, L"RegisterDir", a->reg_dir, ARRAYSIZE(a->reg_dir));
        reg_str(item, L"RegisterProgram", a->reg_program, ARRAYSIZE(a->reg_program));
        reg_str(item, L"RegisterUninstall", a->reg_uninstall, ARRAYSIZE(a->reg_uninstall));
        reg_str(item, L"UninstallArgs", a->uninstall_args, ARRAYSIZE(a->uninstall_args));
        reg_str(item, L"PackageFamily", a->package_family, ARRAYSIZE(a->package_family));
        reg_str(item, L"InstallArgs", a->install_args, ARRAYSIZE(a->install_args));
        reg_str(item, L"Scope", a->scope, ARRAYSIZE(a->scope));
        reg_str(item, L"ElevationRequirement", a->elevation, ARRAYSIZE(a->elevation));
        reg_str(item, L"Run", a->run, ARRAYSIZE(a->run));
        reg_str(item, L"DebUrl", a->deb_url, ARRAYSIZE(a->deb_url));
        {
            WCHAR also[8] = L"";
            reg_str(item, L"AlsoInCategory", also, ARRAYSIZE(also));
            a->also_in_category = also[0] == L'1';
        }
        if (_wcsnicmp(a->deb_url, L"https://", 8)) a->deb_url[0] = 0;
        reg_str(item, L"PinVersion", a->pin_version, ARRAYSIZE(a->pin_version));
        reg_str(item, L"Icon", a->icon_url, ARRAYSIZE(a->icon_url));
        reg_str(item, L"Linux", a->linux_ord, ARRAYSIZE(a->linux_ord));
        reg_str(item, L"Prefer", tier, ARRAYSIZE(tier));
        a->prefer_windows = !lstrcmpiW(tier, L"windows");
        a->alt = -1;
        colour = 0x00808080; cb = sizeof(colour);
        RegGetValueW(item, NULL, L"Colour", RRF_RT_REG_DWORD, NULL, &colour, &cb);
        a->colour = colour;
        reg_str(item, L"Source", src, ARRAYSIZE(src));
        parse_source(a, src);
        reg_str(item, L"Tier", tier, ARRAYSIZE(tier));
        a->tier = parse_tier(tier, a->method);
        if (!a->category[0]) lstrcpyW(a->category, L"Apps");
        if (!a->detect_name[0] && a->name[0]) lstrcpynW(a->detect_name, a->name, ARRAYSIZE(a->detect_name));
        RegCloseKey(item);
        count++;
    }
    RegCloseKey(root);
    return count;
}

/* ---- detecting an installed program ---------------------------------------------------------------- */

/* Does an Uninstall DisplayName name this app? patterns is "A|B|!C": the
 * name starts with A or B -- as a whole word, so "Git" is not "GitHub
 * Desktop" -- and does not start with C ("XnView|!XnView MP"). Case is
 * ignored; '*' stands for any run of characters ("Mozilla Firefox*ESR").
 * A pattern that ends in punctuation ("Mozilla Firefox (") needs no word
 * end after it. */
static BOOL glob_word(const WCHAR *s, const WCHAR *p, int pn, WCHAR last)
{
    if (!pn) return !*s || !iswalnum(last) || !iswalnum(*s);
    if (*p == '*') {
        for (;;) {
            if (glob_word(s, p + 1, pn - 1, last)) return TRUE;
            if (!*s) return FALSE;
            last = *s++;
        }
    }
    if (!*s || towlower(*s) != towlower(*p)) return FALSE;
    return glob_word(s + 1, p + 1, pn - 1, *p);
}

static BOOL starts_word(const WCHAR *name, const WCHAR *pat, int n)
{
    return n > 0 && glob_word(name, pat, n, 0);
}

/* an entry Apps & features does not list: a part of something else
 * (SystemComponent 1, or a ParentKeyName). Python 3.13's bundle installs a
 * dozen MSIs, each with its own hidden entry -- "Python 3.13.9 Executables
 * (64-bit)", "MsiExec.exe /I{...}" -- and the store, taking the first entry
 * named like the app, removed one part and left Python installed. */
static BOOL hidden_entry(HKEY item)
{
    DWORD v = 0, cb = sizeof(v);
#ifdef SG_MUTANT_SHOWPARTS
    return FALSE;
#endif
    if (!RegQueryValueExW(item, L"SystemComponent", NULL, NULL, (BYTE *)&v, &cb) && v) return TRUE;
    return !RegQueryValueExW(item, L"ParentKeyName", NULL, NULL, NULL, NULL);
}

BOOL name_matches(const WCHAR *display, const WCHAR *patterns)
{
    const WCHAR *p = patterns;
    BOOL hit = FALSE;
    if (!display[0] || !patterns[0]) return FALSE;
#ifdef SG_MUTANT_SUBSTRING
    { WCHAR first[128]; int k = 0;
      while (p[k] && p[k] != '|' && k < 127) { first[k] = p[k]; k++; }
      first[k] = 0;
      return StrStrIW(display, first) != NULL; }   /* the old way: anywhere in the name */
#endif
    while (*p) {
        const WCHAR *end = wcschr(p, '|');
        int n = end ? (int)(end - p) : lstrlenW(p);
        if (*p == '!') { if (starts_word(display, p + 1, n - 1)) return FALSE; }
        else if (starts_word(display, p, n)) hit = TRUE;
        p += n;
        if (*p == '|') p++;
    }
    return hit;
}

/* The Uninstall entries (HKLM, HKLM\WOW6432Node, HKCU and HKCU\Software\WOW6432Node -- where Wine files a
 * 32-bit installer's per-user entry: Kdenlive's, BleachBit's), one after the other: what() is asked
 * about each until it says TRUE. */
typedef struct { WCHAR name[256], version[64], icon[MAX_PATH]; BOOL hidden; } entry_t;

int g_entry_walks;      /* how often they were read from the registry (the dump, for the gate) */

static BOOL each_entry(BOOL (*what)(HKEY item, const WCHAR *name, void *ctx), void *ctx)
{
    static const struct { HKEY root; const WCHAR *path; } roots[] = {
        { HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall" },
        { HKEY_LOCAL_MACHINE, L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall" },
        { HKEY_CURRENT_USER,  L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall" },
#ifndef SG_MUTANT_NOWOWCU
        { HKEY_CURRENT_USER,  L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall" },
#endif
    };
    unsigned r;
    BOOL done = FALSE;
    g_entry_walks++;
    for (r = 0; r < ARRAYSIZE(roots) && !done; r++) {
        HKEY key, item;
        DWORD i, n;
        WCHAR sub[256], name[256];
        if (RegOpenKeyExW(roots[r].root, roots[r].path, 0, KEY_READ, &key)) continue;
        for (i = 0; !done && (n = ARRAYSIZE(sub), !RegEnumKeyExW(key, i, sub, &n, NULL, NULL, NULL, NULL)); i++) {
            if (RegOpenKeyExW(key, sub, 0, KEY_READ, &item)) continue;
            reg_str(item, L"DisplayName", name, ARRAYSIZE(name));
            done = what(item, name, ctx);
            RegCloseKey(item);
        }
        RegCloseKey(key);
    }
    return done;
}

/* Looking at the whole catalogue (detect_begin .. detect_end, on one thread), the entries are read once and kept:
 * read again for each of 500 apps, with 40 programs installed, the store took seconds to open -- half a minute on
 * a busy machine -- and as long each time its window came forward. */
static entry_t *g_entries;
static int g_nentries, g_entries_max;
static volatile LONG g_entries_thread;      /* whose they are, 0: nobody is looking at the catalogue */

static BOOL keep_entry(HKEY item, const WCHAR *name, void *ctx)
{
    entry_t *e;
    if (!name[0]) return FALSE;
    if (g_nentries == g_entries_max) {
        int max = g_entries_max ? g_entries_max * 2 : 128;
        entry_t *more = g_entries ? HeapReAlloc(GetProcessHeap(), 0, g_entries, max * sizeof(*more))
                                  : HeapAlloc(GetProcessHeap(), 0, max * sizeof(*more));
        if (!more) { *(BOOL *)ctx = FALSE; return TRUE; }
        g_entries = more;
        g_entries_max = max;
    }
    e = &g_entries[g_nentries++];
    lstrcpynW(e->name, name, ARRAYSIZE(e->name));
    reg_str(item, L"DisplayVersion", e->version, ARRAYSIZE(e->version));
    reg_str(item, L"DisplayIcon", e->icon, ARRAYSIZE(e->icon));
    e->hidden = hidden_entry(item);
    return FALSE;
}

void detect_begin(void)
{
    BOOL whole = TRUE;
#ifdef SG_MUTANT_NOENTRYLIST
    return;
#endif
    /* another thread's: this one reads them as they are */
    if (InterlockedCompareExchange(&g_entries_thread, GetCurrentThreadId(), 0)) return;
    g_nentries = 0;
    each_entry(keep_entry, &whole);
    if (!whole) g_entries_thread = 0;
}

void detect_end(void)
{
    if (g_entries_thread == (LONG)GetCurrentThreadId()) g_entries_thread = 0;
}

/* an entry was written or taken away while the catalogue is looked at */
static void entries_changed(void)
{
#ifndef SG_MUTANT_STALEENTRIES
    if (g_entries_thread != (LONG)GetCurrentThreadId()) return;
    detect_end();
    detect_begin();
#endif
}

struct wanted { const WCHAR *needle; WCHAR *version, *icon; int cch, icch; };

static BOOL wanted_entry(HKEY item, const WCHAR *name, void *ctx)
{
    struct wanted *w = ctx;
    if (!name_matches(name, w->needle) || hidden_entry(item)) return FALSE;
    reg_str(item, L"DisplayVersion", w->version, w->cch);
    if (w->icon) reg_str(item, L"DisplayIcon", w->icon, w->icch);
    return TRUE;
}

/* Read the DisplayVersion (and, when icon is given, the DisplayIcon) of the
 * first Uninstall entry whose DisplayName is the app's. */
static BOOL find_installed_entry(const WCHAR *needle, WCHAR *version, int cch, WCHAR *icon, int icch)
{
    struct wanted w = { needle, version, icon, cch, icch };
    int i;
    version[0] = 0;
    if (!needle[0]) return FALSE;
    if (g_entries_thread != (LONG)GetCurrentThreadId()) return each_entry(wanted_entry, &w);
    for (i = 0; i < g_nentries; i++) {
        const entry_t *e = &g_entries[i];
        if (e->hidden || !name_matches(e->name, needle)) continue;
        lstrcpynW(version, e->version, cch);
        if (icon) lstrcpynW(icon, e->icon, icch);
        return TRUE;
    }
    return FALSE;
}

static BOOL find_installed(const WCHAR *needle, WCHAR *version, int cch)
{
    return find_installed_entry(needle, version, cch, NULL, 0);
}

/* ---- an installer that writes no Uninstall entry ----------------------------------------------------
 *
 * DOSBox 0.74-3's puts its files and an uninstaller in Program Files and no entry in Apps & features:
 * the store said "done" and never "installed", and offered no Uninstall. Where the catalogue says where
 * such a program goes (RegisterDir, RegisterProgram, RegisterUninstall), the store writes the entry
 * itself, the person's own (HKCU), once the program is there; its uninstaller knows nothing of it, so
 * the store takes it away again once the program is gone. */

static void entry_key(const app_t *a, WCHAR *sub, int cch)
{
    swprintf(sub, cch, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\SgStore-%ls", a->ord);
}

static void set_sz(HKEY key, const WCHAR *name, const WCHAR *value)
{
    RegSetValueExW(key, name, 0, REG_SZ, (const BYTE *)value, (lstrlenW(value) + 1) * sizeof(WCHAR));
}

/* where the catalogue says its program goes; FALSE when it says nothing */
static BOOL reg_program_path(const app_t *a, WCHAR *dir, WCHAR *prog)
{
    if (!a->reg_dir[0] || !a->reg_program[0]) return FALSE;
    ExpandEnvironmentStringsW(a->reg_dir, dir, MAX_PATH);
    swprintf(prog, MAX_PATH, L"%ls\\%ls", dir, a->reg_program);
    return TRUE;
}

/* wait: after an install. Dropbox's offline installer returns while its
 * updater service still puts the client in place, in no process the store
 * started: Dropbox.exe was not there yet, nothing was recorded, and the
 * store offered no Uninstall (qa4, release 616). So wait for the program,
 * two minutes at most (SG_STORE_REGISTER_WAIT, ms: the gate's); and
 * app_detect records it whenever it turns up later. */
static void register_installed_ex(const app_t *a, const WCHAR *version, BOOL wait)
{
    WCHAR dir[MAX_PATH], prog[MAX_PATH], un[256], cmd[MAX_PATH + 300], sub[160], v[64], *args;
    DWORD one = 1, start = GetTickCount(), limit = 120 * 1000;
    HKEY key;
#ifdef SG_MUTANT_NOREGISTER
    return;
#endif
    if (!reg_program_path(a, dir, prog) || find_installed(a->detect_name, v, ARRAYSIZE(v))) return;
#ifndef SG_MUTANT_NOREGISTERWAIT
    if (wait && GetEnvironmentVariableW(L"SG_STORE_REGISTER_WAIT", v, ARRAYSIZE(v))) limit = _wtoi(v);
    while (wait && GetFileAttributesW(prog) == INVALID_FILE_ATTRIBUTES && GetTickCount() - start < limit) Sleep(1000);
#else
    (void)start; (void)limit;
#endif
    if (GetFileAttributesW(prog) == INVALID_FILE_ATTRIBUTES) return;
    entry_key(a, sub, ARRAYSIZE(sub));
    if (RegCreateKeyExW(HKEY_CURRENT_USER, sub, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL)) return;
    set_sz(key, L"DisplayName", a->name);
    if (version && version[0]) set_sz(key, L"DisplayVersion", version);
    set_sz(key, L"Publisher", a->publisher);
    set_sz(key, L"InstallLocation", dir);
    set_sz(key, L"DisplayIcon", prog);
    if (a->reg_uninstall[0]) {
        lstrcpynW(un, a->reg_uninstall, ARRAYSIZE(un));
        if ((args = wcschr(un, L' '))) *args++ = 0;
        swprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\\%ls\"%ls%ls", dir, un, args ? L" " : L"", args ? args : L"");
        set_sz(key, L"UninstallString", cmd);
    }
    RegSetValueExW(key, L"SgStoreEntry", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
    RegCloseKey(key);
    entries_changed();
}

static void register_installed(const app_t *a, const WCHAR *version)
{
    register_installed_ex(a, version, TRUE);
}

static void unregister_gone(const app_t *a)
{
    WCHAR sub[160], prog[MAX_PATH] = L"";
    HKEY key;
    entry_key(a, sub, ARRAYSIZE(sub));
    if (RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0, KEY_READ, &key)) return;
    reg_str(key, L"DisplayIcon", prog, ARRAYSIZE(prog));
    RegCloseKey(key);
    if (prog[0] && GetFileAttributesW(prog) == INVALID_FILE_ATTRIBUTES) RegDeleteKeyW(HKEY_CURRENT_USER, sub);
}

/* Is a Debian package installed (dpkg's status file: a stanza with
 * "Package: <pkg>" and "Status: install ok installed")? Z: is the root
 * file system; SG_DPKG_STATUS names another file for the gate. */
/* dpkg's status file, read again only when it changes (the window looks at
 * every Linux app's state each time it comes forward). The text is held
 * under g_dpkg_lock: dpkg_text() takes it, dpkg_done() gives it back. */
static CRITICAL_SECTION g_dpkg_lock;
static LONG g_dpkg_gen;     /* bumped each time the status file is read again */
static INIT_ONCE g_dpkg_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK dpkg_init(INIT_ONCE *once, void *param, void **ctx)
{
    (void)once; (void)param; (void)ctx;
    InitializeCriticalSection(&g_dpkg_lock);
    return TRUE;
}

static char *dpkg_text(const WCHAR *path)
{
    static char *cached;
    static FILETIME stamp;
    static WCHAR cached_path[MAX_PATH];
    static DWORD size_seen;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    HANDLE h;
    DWORD size, got = 0;
    InitOnceExecuteOnce(&g_dpkg_once, dpkg_init, NULL, NULL);
    EnterCriticalSection(&g_dpkg_lock);
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &fa)) { LeaveCriticalSection(&g_dpkg_lock); return NULL; }
    if (cached && !lstrcmpiW(cached_path, path) && !CompareFileTime(&stamp, &fa.ftLastWriteTime) && size_seen == fa.nFileSizeLow)
        return cached;
    free(cached);
    cached = NULL;
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        size = GetFileSize(h, NULL);
        if (size != INVALID_FILE_SIZE && size <= (256u << 20) && (cached = malloc(size + 2))) {
            ReadFile(h, cached + 1, size, &got, NULL);
            cached[0] = '\n';       /* every stanza line now follows a '\n' */
            cached[got + 1] = 0;
            stamp = fa.ftLastWriteTime;
            g_dpkg_gen++;
            size_seen = fa.nFileSizeLow;
            lstrcpynW(cached_path, path, MAX_PATH);
        }
        CloseHandle(h);
    }
    if (!cached) LeaveCriticalSection(&g_dpkg_lock);
    return cached;
}

static void dpkg_done(void) { LeaveCriticalSection(&g_dpkg_lock); }

BOOL dpkg_installed(const WCHAR *pkg, WCHAR *version, int cch)
{
    WCHAR path[MAX_PATH] = L"Z:\\var\\lib\\dpkg\\status";
    char want[160], *text, *p;
    BOOL found = FALSE;
    version[0] = 0;
    if (!pkg[0]) return FALSE;
    GetEnvironmentVariableW(L"SG_DPKG_STATUS", path, MAX_PATH);
    if (!(text = dpkg_text(path))) return FALSE;
    snprintf(want, sizeof(want), "\nPackage: %ls\n", pkg);
    for (p = text; (p = strstr(p, want)); p++) {
        char *end = strstr(p + 1, "\n\n"), *st, *ver, save = 0;
        if (end) { save = *end; *end = 0; }
        st = strstr(p, "\nStatus: install ok installed\n");
        if (!st && end) st = strstr(p, "\nStatus: install ok installed");   /* the stanza's last line */
        ver = strstr(p, "\nVersion: ");
        if (st) {
            found = TRUE;
            if (ver) {
                char v[128];
                int k = 0;
                ver += 10;
                while (ver[k] && ver[k] != '\n' && k < 127) { v[k] = ver[k]; k++; }
                v[k] = 0;
                MultiByteToWideChar(CP_UTF8, 0, v, -1, version, cch);
            }
        }
        if (end) *end = save;
        if (found) break;
    }
    dpkg_done();
    return found;
}

/* Does an installed part of the system (sg-*, stained-glass*, wine-sg*; not
 * SG Office, which can be removed) need this package -- its sole choice in a
 * Depends or Pre-Depends? apt would take the part away with it, and sg-admind
 * refuses that: the walk 2026-10-21 found the Store offering Uninstall for
 * Thunderbird, which SG Mail depends on. Only direct dependencies are seen.
 * The part's name goes to by. */
static BOOL system_name(const char *n, size_t len)
{
    if (len >= 9 && !strncmp(n, "sg-office", 9) && (len == 9 || n[9] == '-')) return FALSE;
    return (len > 3 && !strncmp(n, "sg-", 3)) || (len >= 13 && !strncmp(n, "stained-glass", 13)) ||
           (len >= 7 && !strncmp(n, "wine-sg", 7));
}

/* is a package installed, by dpkg's whole status text? */
static BOOL status_installed(const char *text, const char *n, size_t len)
{
    const char *p;
    for (p = strstr(text, "\nPackage: "); p; p = strstr(p + 1, "\nPackage: ")) {
        const char *name = p + 10, *end;
        if (strncmp(name, n, len) || name[len] != '\n') continue;
        end = strstr(name, "\n\n");
        p = strstr(name, "\nStatus: install ok installed");
        return p && (!end || p < end);
    }
    return FALSE;
}

/* one Depends line: is pkg its sole choice? An alternative ("firefox-esr |
 * firefox") counts only when none of the others is installed: SG Session
 * needs firefox-esr when firefox is not there, and the Store offered
 * Uninstall for Firefox ESR that sg-admind then refused (qa4 2026-10-25) */
static BOOL field_needs(const char *text, const char *f, const char *end, const char *pkg)
{
    size_t want = strlen(pkg);
    while (f < end) {
        const char *g = f, *ge = memchr(f, ',', end - f);
        BOOL mine = FALSE, other = FALSE;
        if (!ge) ge = end;
        f = ge + 1;
        while (g < ge) {
            const char *n, *ae = memchr(g, '|', ge - g);
            size_t len = 0;
            if (!ae) ae = ge;
            while (g < ae && (*g == ' ' || *g == '\t')) g++;
            for (n = g; n < ae && *n != ' ' && *n != '(' && *n != ':' && *n != '\t'; n++) len++;
            if (len == want && !strncmp(g, pkg, len)) mine = TRUE;
#ifdef SG_MUTANT_ALTSKIP
            else if (len) other = TRUE;
#else
            else if (len && status_installed(text, g, len)) other = TRUE;
#endif
            g = ae + 1;
        }
        if (mine && !other) return TRUE;
    }
    return FALSE;
}

BOOL dpkg_needed_by_system(const WCHAR *pkgw, WCHAR *by, int cch)
{
    WCHAR path[MAX_PATH] = L"Z:\\var\\lib\\dpkg\\status";
    static const char *const fields[] = { "\nDepends: ", "\nPre-Depends: " };
    static struct { char pkg[128]; LONG gen; BOOL found; WCHAR by[128]; } memo[256];   /* under g_dpkg_lock */
    static unsigned memo_next;
    char pkg[128], *text, *p, *next;
    BOOL found = FALSE;
    unsigned i;
    by[0] = 0;
#ifdef SG_MUTANT_NEEDEDBYSYSTEM
    return FALSE;
#endif
    if (!pkgw[0] || !WideCharToMultiByte(CP_UTF8, 0, pkgw, -1, pkg, sizeof(pkg), NULL, NULL)) return FALSE;
    GetEnvironmentVariableW(L"SG_DPKG_STATUS", path, MAX_PATH);
    if (!(text = dpkg_text(path))) return FALSE;
    /* the cards ask on every repaint: the answer is kept until dpkg's file changes */
    for (i = 0; i < ARRAYSIZE(memo) && memo[i].pkg[0]; i++)
        if (memo[i].gen == g_dpkg_gen && !strcmp(memo[i].pkg, pkg)) {
            found = memo[i].found;
            lstrcpynW(by, memo[i].by, cch);
            dpkg_done();
            return found;
        }
    for (p = strstr(text, "\nPackage: "); p && !found; p = next) {
        char *end = strstr(p + 1, "\n\n"), *name = p + 10, save = 0;
        size_t nlen = strcspn(name, "\n");
        unsigned j;
        next = end ? strstr(end, "\nPackage: ") : NULL;
        if (end) { save = end[1]; end[1] = 0; }        /* the stanza, its last line's '\n' kept */
        if (system_name(name, nlen) && strstr(p, "\nStatus: install ok installed\n")) {
            /* the lines, copied: an alternative's check reads the whole text */
            static char lines[ARRAYSIZE(fields)][8192];
            for (j = 0; j < ARRAYSIZE(fields); j++) {
                char *f = strstr(p, fields[j]);
                lines[j][0] = 0;
                if (f) { f += strlen(fields[j]); snprintf(lines[j], sizeof(lines[j]), "%.*s", (int)strcspn(f, "\n"), f); }
            }
            if (end) end[1] = save;
            for (j = 0; j < ARRAYSIZE(fields) && !found; j++)
                found = field_needs(text, lines[j], lines[j] + strlen(lines[j]), pkg);
            if (found) {
                char n[128];
                snprintf(n, sizeof(n), "%.*s", (int)nlen, name);
                MultiByteToWideChar(CP_UTF8, 0, n, -1, by, cch);
            }
            continue;
        }
        if (end) end[1] = save;
    }
    i = memo_next++ % ARRAYSIZE(memo);
    lstrcpynA(memo[i].pkg, pkg, sizeof(memo[i].pkg));
    memo[i].gen = g_dpkg_gen;
    memo[i].found = found;
    lstrcpynW(memo[i].by, by, ARRAYSIZE(memo[i].by));
    dpkg_done();
    return found;
}

static void forget_start_shortcut(const app_t *a);
static void drop_extra_start_shortcut(const app_t *a);

void app_detect(app_t *a)
{
    a->installed_version[0] = 0;
    a->state = AST_NOT_INSTALLED;
    if (a->method == SRC_LINUX_APT || a->method == SRC_OURS_APT) {
        /* a system package: dpkg says, never a Windows program's name -- the
         * Windows GIMP installed made "GIMP (Linux)" look installed */
#ifdef SG_MUTANT_LINUXBYNAME
        if (find_installed(a->detect_name, a->installed_version, 64)) a->state = AST_INSTALLED;
#else
        if (dpkg_installed(a->apt_pkg, a->installed_version, 64)) a->state = AST_INSTALLED;
#endif
        return;
    }
#ifndef SG_MUTANT_NOMSIX
    /* an app package: PackageManager knows it, there is no Uninstall entry */
    if (a->package_family[0]) {
        if (msix_installed(a->package_family, a->installed_version, 64)) a->state = AST_INSTALLED;
        /* or by its installer's own entry (eM Client's MSI is an updater that puts the package
         * in for the machine): there is something to uninstall */
        else if (a->detect_name[0] && find_installed(a->detect_name, a->installed_version, 64)) a->state = AST_INSTALLED;
        return;
    }
#endif
    if (find_installed(a->detect_name, a->installed_version, 64)) {
        a->state = AST_INSTALLED;
        if (a->tier == TIER_WINDOWS) drop_extra_start_shortcut(a);
    } else if (a->tier == TIER_WINDOWS) {
#ifndef SG_MUTANT_NODETECTREGISTER
        /* a program the store records itself, there now though nothing was
         * recorded when its install ended (Dropbox's client comes later) */
        WCHAR dir[MAX_PATH], prog[MAX_PATH];
        if (reg_program_path(a, dir, prog) && GetFileAttributesW(prog) != INVALID_FILE_ATTRIBUTES) {
            register_installed_ex(a, NULL, FALSE);
            if (find_installed(a->detect_name, a->installed_version, 64)) { a->state = AST_INSTALLED; return; }
        }
#endif
        forget_start_shortcut(a);   /* uninstalled elsewhere (Settings): no shortcut left to nothing */
    }
}

/* ---- opening an installed program ------------------------------------------------------------------
 *
 * Open starts the program itself, as its Start menu entry would: the program
 * its Uninstall entry shows as its icon (DisplayIcon, "C:\...\app.exe,0") when
 * that is the program and not its uninstaller or setup; else its shortcut in
 * Start (all users' or the person's Programs, three folders deep), named as the
 * app is. FALSE: neither -- the store shows Apps & features instead. */

/* BASE names an uninstaller, a setup or an updater -- unless the app is one itself and BASE is named as
 * the app: Bulk Crap Uninstaller's program is BCUninstaller.exe (its own unins000.exe still is not) */
static BOOL not_the_program(const app_t *a, const WCHAR *base)
{
    static const WCHAR *const words[] = { L"unins", L"uninst", L"setup", L"install", L"update", L"maintenance" };
    BOOL named = FALSE;
    unsigned i;
#ifndef SG_MUTANT_UNINSTNAMED
    named = a && (name_matches(base, a->detect_name) || name_matches(base, a->name));
#endif
    for (i = 0; i < ARRAYSIZE(words); i++)
        if (StrStrIW(base, words[i]) && !(named && (StrStrIW(a->detect_name, words[i]) || StrStrIW(a->name, words[i]))))
            return TRUE;
    return FALSE;
}

static BOOL icon_program(const app_t *a, const WCHAR *icon, WCHAR *out, int cch)
{
    WCHAR path[MAX_PATH], *comma, *base;
    int n;
    lstrcpynW(path, icon[0] == '"' ? icon + 1 : icon, MAX_PATH);
    if ((comma = wcsrchr(path, ',')) && comma > wcsrchr(path, '\\')) *comma = 0;
    if ((n = lstrlenW(path)) && path[n - 1] == '"') path[--n] = 0;
    if (n < 5 || _wcsicmp(path + n - 4, L".exe")) return FALSE;
    base = wcsrchr(path, '\\') ? wcsrchr(path, '\\') + 1 : path;
    if (not_the_program(a, base) || GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return FALSE;
#ifndef SG_MUTANT_CACHEDSETUP
    /* a cached installer is not the program either, whatever it is called: a WiX bundle's entry
     * shows its copy in Package Cache as its icon (Mumble's mumble_client-1.5.939-x64.exe, whose
     * Open was its Modify/Repair/Uninstall window), an MSI's an icon file in Windows\Installer */
    if (StrStrIW(path, L"\\Package Cache\\") || StrStrIW(path, L"\\Windows\\Installer\\")) return FALSE;
#endif
    lstrcpynW(out, path, cch);
    return TRUE;
}

/* the best-named shortcut under dir (and its folders, depth levels down), not skip */
/* named: dir is a folder named as the app (FreeOffice's "SoftMaker FreeOffice 2024"); its shortcuts are
 * the app's programs whatever they are called (TextMaker, PlanMaker), after any named as the app */
#define SUITE_RANK 1000
static void find_shortcut(const app_t *a, const WCHAR *dir, int depth, const WCHAR *skip, WCHAR *best, int cch, int *best_len,
                          BOOL named)
{
    WCHAR pat[MAX_PATH], base[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    swprintf(pat, MAX_PATH, L"%ls\\*", dir);
    if ((h = FindFirstFileW(pat, &fd)) == INVALID_HANDLE_VALUE) return;
    do {
        int n = lstrlenW(fd.cFileName);
        if (fd.cFileName[0] == '.') continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth > 0 && lstrlenW(dir) + n + 2 < MAX_PATH) {
                BOOL sub_named = FALSE;
#ifndef SG_MUTANT_NOSUITEFOLDER
                sub_named = name_matches(fd.cFileName, a->detect_name) || name_matches(fd.cFileName, a->name);
#endif
                swprintf(base, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
                find_shortcut(a, base, depth - 1, skip, best, cch, best_len, sub_named);
            }
            continue;
        }
        if (n < 5 || _wcsicmp(fd.cFileName + n - 4, L".lnk")) continue;
        lstrcpynW(base, fd.cFileName, n - 3);
        if (not_the_program(a, base)) continue;
        if (name_matches(base, a->detect_name) || name_matches(base, a->name)) ;
        else if (named) n += SUITE_RANK;
        else continue;
        if (*best_len && n >= *best_len) continue;      /* "OpenOffice" before "OpenOffice Calc" */
        if (lstrlenW(dir) + lstrlenW(fd.cFileName) + 2 >= cch) continue;
        swprintf(base, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
        if (skip && !lstrcmpiW(base, skip)) continue;
        lstrcpynW(best, base, cch);
        *best_len = n;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static BOOL folder_program(const app_t *a, WCHAR *out, int cch);
static BOOL store_shortcut(const app_t *a, WCHAR *lnk, int cch);

/* how deep in Start's Programs an app's shortcut is looked for: Start's search
 * finds one in any folder, and GOG GALAXY's is two down (GOG.com\GOG GALAXY\);
 * a folder deep, the store found none, made its own to the wrong program (the
 * notifications renderer, which shut itself down) and Start opened that */
#ifdef SG_MUTANT_SHALLOWSTART
#define START_DEPTH 1
#else
#define START_DEPTH 3
#endif

/* the app's own shortcut in Start (all users' or the person's), not one the
 * store made for it; "" when it has none */
static void start_shortcut(const app_t *a, WCHAR *out, int cch)
{
    static const int folders[] = { CSIDL_COMMON_PROGRAMS, CSIDL_PROGRAMS };
    WCHAR dir[MAX_PATH], mine[MAX_PATH];
    int best_len = 0;
    unsigned i;
    out[0] = 0;
    if (!store_shortcut(a, mine, MAX_PATH)) mine[0] = 0;
    for (i = 0; i < ARRAYSIZE(folders); i++)
        if (SUCCEEDED(SHGetFolderPathW(NULL, folders[i], NULL, 0, dir)))
            find_shortcut(a, dir, START_DEPTH, mine[0] ? mine : NULL, out, cch, &best_len, FALSE);
}

/* PATH is a console program (its PE header's subsystem is the character one) */
static BOOL exe_is_console(const WCHAR *path)
{
    BYTE head[0x400];
    DWORD got = 0, pe;
    BOOL ret = FALSE;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    if (ReadFile(f, head, sizeof(head), &got, NULL) && got >= 0x40 && head[0] == 'M' && head[1] == 'Z') {
        pe = head[0x3c] | head[0x3d] << 8 | head[0x3e] << 16 | (DWORD)head[0x3f] << 24;
        /* "PE\0\0", the file header (20 bytes), then the optional header: Subsystem at 68 in both PE32 and PE32+ */
        if (pe + 24 + 70 <= got && !memcmp(head + pe, "PE\0\0", 4))
            ret = (head[pe + 24 + 68] | head[pe + 24 + 69] << 8) == IMAGE_SUBSYSTEM_WINDOWS_CUI;
    }
    CloseHandle(f);
    return ret;
}

BOOL app_launch_target(const app_t *a, WCHAR *out, int cch)
{
    WCHAR version[64], icon[MAX_PATH];
    out[0] = 0;
    if (a->tier == TIER_OURS || a->tier == TIER_LINUX) return FALSE;
    if (find_installed_entry(a->detect_name, version, ARRAYSIZE(version), icon, ARRAYSIZE(icon))
        && icon[0] && icon_program(a, icon, out, cch)) {
#ifndef SG_MUTANT_CONSOLEICON
        /* the icon is a console program -- Android Studio's entry shows its console launcher
         * studio.exe, whose Open was a terminal window beside the IDE; its Start shortcut starts
         * studio64.exe -- and the app has its own shortcut in Start: that, as Start would */
        WCHAR lnk[MAX_PATH];
        if (exe_is_console(out)) {
            start_shortcut(a, lnk, MAX_PATH);
            if (lnk[0]) lstrcpynW(out, lnk, cch);
        }
#endif
        return TRUE;
    }
    start_shortcut(a, out, cch);
    if (out[0]) return TRUE;
    /* neither: the program in its own folder (AIMP's entry shows no icon, and
     * it makes no shortcut: Open showed Apps & features) */
    return folder_program(a, out, cch);
}

/* ---- the app in Start ------------------------------------------------------------------------------
 *
 * An app installed here can be found in Start: where its installer made no
 * shortcut there (Winamp's and AIMP's quiet installs make none; Trillian's,
 * TeraCopy's), the store makes one in the person's Programs, named as the
 * app, to the program Open starts -- Start's search said "No results" for an
 * installed app. The store's record (HKCU ...\Store\Shortcuts, by ordinal)
 * is how it takes it away again: when the app is uninstalled, or found gone. */
#define SHORTCUTS_KEY STORE_KEY L"\\Shortcuts"

static BOOL link_target(IShellLinkW *link, const WCHAR *lnk, WCHAR *target, int cch);

/* where a shortcut goes (FALSE: it cannot be read) */
static BOOL link_goes_to(const WCHAR *lnk, WCHAR *target, int cch)
{
    IShellLinkW *link;
    HRESULT init = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    BOOL ok = FALSE;
    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&link))) {
        ok = link_target(link, lnk, target, cch);
        link->lpVtbl->Release(link);
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return ok;
}

/* the app's Uninstall entry is the machine's (HKLM): it is installed for everyone */
static BOOL uninstall_command(const WCHAR *needle, const WCHAR *quiet_args, WCHAR *cmd, int cch,
                              HKEY *root, WCHAR *entry, int ecch);
static BOOL installed_for_machine(const app_t *a)
{
    WCHAR cmd[2048], entry[512];
    HKEY root = NULL;
#ifdef SG_MUTANT_STORELINK_PERSON
    return FALSE;   /* the old way: the store's shortcut is always the person's */
#endif
    return uninstall_command(a->detect_name, a->uninstall_args, cmd, ARRAYSIZE(cmd), &root, entry, ARRAYSIZE(entry))
           && root == HKEY_LOCAL_MACHINE;
}

static BOOL make_link(const WCHAR *lnk, const WCHAR *target);

/* the store's shortcut for an app installed for the machine: in the all-users Start menu
 * (%ProgramData%\Microsoft\Windows\Start Menu\Programs), as a machine-wide installer puts its own
 * (i1713: Notepad2, installed for the machine by one person, was in that person's Start only).
 * Only an administrator writes there: the store itself when it is elevated, else the store's
 * elevated helper -- a batch's (its one consent) or one for this alone. name: a file name, no folder. */
BOOL app_common_link(const WCHAR *name, const WCHAR *target)
{
    WCHAR dir[MAX_PATH], lnk[MAX_PATH];
    if (!name[0] || wcspbrk(name, L"\\/:*?\"<>|") || !wcscmp(name, L".") || !wcscmp(name, L"..")) return FALSE;
    if (GetFileAttributesW(target) == INVALID_FILE_ATTRIBUTES) return FALSE;
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_COMMON_PROGRAMS | CSIDL_FLAG_CREATE, NULL, 0, dir))) return FALSE;
    if (lstrlenW(dir) + lstrlenW(name) + 6 >= MAX_PATH) return FALSE;
    swprintf(lnk, MAX_PATH, L"%ls\\%ls.lnk", dir, name);
    return make_link(lnk, target);
}

/* where the store keeps an app's own shortcut in Start: name.lnk in the all-users Programs (machine) or
 * the person's; FALSE: no such folder */
static BOOL start_link_path(BOOL machine, const WCHAR *name, WCHAR *lnk)
{
    WCHAR dir[MAX_PATH];
    if (FAILED(SHGetFolderPathW(NULL, (machine ? CSIDL_COMMON_PROGRAMS : CSIDL_PROGRAMS) | CSIDL_FLAG_CREATE, NULL, 0, dir))) return FALSE;
    if (lstrlenW(dir) + lstrlenW(name) + 6 >= MAX_PATH) return FALSE;
    swprintf(lnk, MAX_PATH, L"%ls\\%ls.lnk", dir, name);
    return TRUE;
}

static void ensure_start_shortcut(const app_t *a)
{
    WCHAR target[MAX_PATH], lnk[MAX_PATH], mine[MAX_PATH], name[128];
    BOOL machine, have;
    HKEY h;
    int i;
#ifdef SG_MUTANT_NOSTARTLINK
    return;
#endif
    if (a->tier == TIER_OURS || a->tier == TIER_LINUX || app_is_runtime(a) || a->package_family[0]) return;   /* a package's own entry is in Start */
    start_shortcut(a, target, MAX_PATH);
    if (target[0]) { forget_start_shortcut(a); return; }   /* it has its own: never two in Start */
    machine = installed_for_machine(a);
    lstrcpynW(name, a->name, ARRAYSIZE(name));
    for (i = 0; name[i]; i++) if (wcschr(L"\\/:*?\"<>|", name[i])) name[i] = L'_';
    if (!start_link_path(machine, name, lnk)) return;
    if ((have = store_shortcut(a, mine, MAX_PATH)) && GetFileAttributesW(mine) != INVALID_FILE_ATTRIBUTES) {
#ifndef SG_MUTANT_STALELINK
        /* ours is there -- to the program still? An update of a portable app named by its version
         * (Rufus's rufus-4.15.exe, then rufus-4.16.exe) took its old program away */
        WCHAR was[MAX_PATH];
        if (link_goes_to(mine, was, MAX_PATH) && GetFileAttributesW(was) == INVALID_FILE_ATTRIBUTES) DeleteFileW(mine);
        /* where it belongs; the person's, for an app that is the machine's (made before i1713), moves */
        else if (!machine || !lstrcmpiW(mine, lnk)) return;
#else
        return;
#endif
    }
    if (!app_launch_target(a, target, MAX_PATH)) return;   /* no program */
    if (machine) {
        /* everyone's (i1713): only an administrator writes there */
        if (!app_common_link(name, target) && !sys_helper_link(name, target)) {
            if (!start_link_path(FALSE, name, lnk)) return;   /* no administrator: the person's, as before */
            if (!make_link(lnk, target)) return;
        }
    } else if (!make_link(lnk, target)) return;
    /* the store's record (the person's), how it takes it away again; the person's old one, moved, goes */
    if (have && lstrcmpiW(mine, lnk)) DeleteFileW(mine);
    if (!RegCreateKeyExW(HKEY_CURRENT_USER, SHORTCUTS_KEY, 0, NULL, 0, KEY_WRITE, NULL, &h, NULL)) {
        RegSetValueExW(h, a->ord, 0, REG_SZ, (const BYTE *)lnk, (lstrlenW(lnk) + 1) * sizeof(WCHAR));
        RegCloseKey(h);
    }
}

/* ---- the app's first settings -----------------------------------------------------------------------
 *
 * Settings an app needs to be useful here, written once after its install
 * where the app has none yet (never over the person's own): the catalogue's
 * SettingsFile (environment variables expanded: %APPDATA%\...) and its
 * SettingsLine1, SettingsLine2, ... as the file's lines. Everything indexes
 * NTFS volumes only, and there are none here: it found nothing until told to
 * index C:\ as folders. An empty file is no settings: it is written over. */
/* 0: no settings file; 1: an empty one (no settings either: TreeSize Free's installer starts it
 * once, and it leaves a 0-byte GlobalOptions.xml); -1: the person's own settings */
static int settings_empty(const WCHAR *path)
{
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &fa)) return 0;
#ifndef SG_MUTANT_SEEDEMPTYKEPT
    if (!(fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !fa.nFileSizeHigh && !fa.nFileSizeLow) return 1;
#endif
    return -1;
}

static void seed_settings(const app_t *a)
{
    WCHAR key[160], spec[MAX_PATH], path[MAX_PATH], line[1024], name[32], *slash;
    char *buf = NULL, *nb;
    size_t len = 0;
    DWORD cb;
    HANDLE f;
    HKEY h;
    int i, n, empty = 0;
#ifdef SG_MUTANT_NOSEED
    return;
#endif
    swprintf(key, ARRAYSIZE(key), STORE_KEY L"\\Apps\\%ls", a->ord);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_READ, &h)) return;
    cb = sizeof(spec);
    if (RegGetValueW(h, NULL, L"SettingsFile", RRF_RT_REG_SZ, NULL, spec, &cb) || !spec[0]
        || !ExpandEnvironmentStringsW(spec, path, MAX_PATH) || wcschr(path, L'%')
        || ((empty = settings_empty(path)) < 0)) { RegCloseKey(h); return; }
    for (i = 1; i <= 64; i++) {
        swprintf(name, ARRAYSIZE(name), L"SettingsLine%d", i);
        cb = sizeof(line);
        if (RegGetValueW(h, NULL, name, RRF_RT_REG_SZ, NULL, line, &cb)) break;
        n = WideCharToMultiByte(CP_UTF8, 0, line, -1, NULL, 0, NULL, NULL);   /* with its NUL: room for \r\n */
        if (n <= 0 || !(nb = realloc(buf, len + n + 2))) break;
        buf = nb;
        WideCharToMultiByte(CP_UTF8, 0, line, -1, buf + len, n, NULL, NULL);
        len += n - 1;
        buf[len++] = '\r'; buf[len++] = '\n';
    }
    RegCloseKey(h);
    if (!len) { free(buf); return; }
    lstrcpynW(line, path, MAX_PATH);
    if ((slash = wcsrchr(line, L'\\'))) { *slash = 0; SHCreateDirectoryExW(NULL, line, NULL); }
    f = CreateFileW(path, GENERIC_WRITE, 0, NULL, empty ? TRUNCATE_EXISTING : CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD done;
        WriteFile(f, buf, (DWORD)len, &done, NULL);
        CloseHandle(f);
    }
    free(buf);
}

/* the shortcut the store made for the app (its record), FALSE: none */
static BOOL store_shortcut(const app_t *a, WCHAR *lnk, int cch)
{
    DWORD cb = cch * sizeof(WCHAR);
    lnk[0] = 0;
    return !RegGetValueW(HKEY_CURRENT_USER, SHORTCUTS_KEY, a->ord, RRF_RT_REG_SZ, NULL, lnk, &cb) && lnk[0];
}

/* an installed app's shortcut the store made, taken away once the app has its
 * own in Start: one made before the store looked deep enough (GOG GALAXY's,
 * to its notifications renderer) */
static void drop_extra_start_shortcut(const app_t *a)
{
    WCHAR mine[MAX_PATH], own[MAX_PATH];
#ifdef SG_MUTANT_KEEPSTORELINK
    return;
#endif
    if (!store_shortcut(a, mine, MAX_PATH)) return;
    start_shortcut(a, own, MAX_PATH);
    if (own[0]) forget_start_shortcut(a);
}

/* the shortcut the store made for the app, taken away */
static void forget_start_shortcut(const app_t *a)
{
    WCHAR lnk[MAX_PATH];
    DWORD cb = sizeof(lnk);
    HKEY h;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, SHORTCUTS_KEY, 0, KEY_READ | KEY_WRITE, &h)) return;
    if (!RegGetValueW(h, NULL, a->ord, RRF_RT_REG_SZ, NULL, lnk, &cb) && lnk[0]) DeleteFileW(lnk);
    RegDeleteValueW(h, a->ord);
    RegCloseKey(h);
}

/* ---- checking for updates -------------------------------------------------------------------------- */

BOOL app_check_update(app_t *a, WCHAR *err, int cch)
{
    a->available_version[0] = 0;
    if (err) err[0] = 0;
    if (a->method == SRC_WINGET) {
        package_t p;
        if (!pkg_resolve(a->winget_id, &p, err, cch)) return FALSE;
        lstrcpynW(a->available_version, p.version, ARRAYSIZE(a->available_version));
    } else if (a->method == SRC_PIN) {
        lstrcpynW(a->available_version, a->pin_version, ARRAYSIZE(a->available_version));
    } else {
        /* apt tiers are update-checked by the OS's own package tools, not
         * the store. */
        return TRUE;
    }
    if (a->state == AST_INSTALLED && a->installed_version[0] && a->available_version[0]) {
        char have[80], want[80];
        WideCharToMultiByte(CP_UTF8, 0, a->installed_version, -1, have, sizeof(have), NULL, NULL);
        WideCharToMultiByte(CP_UTF8, 0, a->available_version, -1, want, sizeof(want), NULL, NULL);
#ifdef SG_MUTANT_NOUPDATE
        (void)have; (void)want;    /* the mutant never notices a newer version */
#else
        if (mf_version_cmp(want, have) > 0) a->state = AST_UPDATE;
#endif
    }
    return TRUE;
}

/* ---- installing (or updating) ---------------------------------------------------------------------- */

/* where an unpacked file is written: zip_extract's sink */
typedef struct { HANDLE h; } portable_sink_t;

static int portable_sink(void *ctx, const BYTE *p, size_t n)
{
    DWORD put;
    return WriteFile(((portable_sink_t *)ctx)->h, p, (DWORD)n, &put, NULL) && put == n ? 0 : ZE_WRITE;
}

/* A zip whose manifest names the installer inside it (NestedInstallerType:
 * Paint.NET's): the zip was checked against its SHA-256 as downloaded. As
 * winget does, all of it is unpacked, beside the download (pkg_cleanup takes
 * the folder away), and the one installer it holds, of that kind, is run as
 * that kind from among its files: MobaXterm's MSI reads the .dat beside it,
 * and taken out alone it stopped with code 67. */
static BOOL unpack_nested(package_t *p, WCHAR *err, int cch)
{
    zarchive z;
    int i, pick = -1, r;
    BOOL msi = !_wcsicmp(p->nested, L"msi") || !_wcsicmp(p->nested, L"wix");
    const WCHAR *ext = msi ? L".msi" : L".exe";
    WCHAR base[MAX_PATH], rel[MAX_PATH], path[MAX_PATH], run[MAX_PATH], *slash;
    if ((r = zip_open(&z, p->file))) { swprintf(err, cch, L"The download is not a readable ZIP file (%ls).", zip_strerror(r)); return FALSE; }
    for (slash = p->nested_file; *slash; slash++) if (*slash == L'/') *slash = L'\\';
    for (i = 0; i < z.n; i++) {
        int n = lstrlenW(z.e[i].name);
        WCHAR name[MAX_PATH], *c;
        if (z.e[i].dir) continue;
        /* the one the manifest names (NestedInstallerFiles), / or \ alike */
        if (p->nested_file[0]) {
            lstrcpynW(name, z.e[i].name, MAX_PATH);
            for (c = name; *c; c++) if (*c == L'/') *c = L'\\';
            if (!_wcsicmp(name, p->nested_file) ||
                (!wcspbrk(p->nested_file, L"\\/") && wcsrchr(name, L'\\') && !_wcsicmp(wcsrchr(name, L'\\') + 1, p->nested_file)))
            { pick = i; break; }
            continue;
        }
        if (n < 5 || _wcsicmp(z.e[i].name + n - 4, ext)) continue;
        if (pick >= 0) { zip_close(&z); swprintf(err, cch, L"%ls holds more than one installer.", p->id); return FALSE; }
        pick = i;
    }
    if (pick < 0) { zip_close(&z); swprintf(err, cch, L"%ls holds no installer.", p->id); return FALSE; }
    lstrcpynW(base, p->file, MAX_PATH);
    if ((slash = wcsrchr(base, L'\\'))) *slash = 0; else base[0] = 0;
    if (lstrlenW(base) + 10 >= MAX_PATH) { zip_close(&z); lstrcpynW(err, L"The installer could not be unpacked.", cch); return FALSE; }
    lstrcatW(base, L"\\unpacked");
    CreateDirectoryW(base, NULL);
    run[0] = 0;
    for (i = 0; i < z.n; i++) {
        portable_sink_t s;
#ifdef SG_MUTANT_ONEFILE
        if (i != pick) continue;   /* the mutant takes the installer out alone */
#endif
        if (!zip_safe_path(z.e[i].name, rel, MAX_PATH) || lstrlenW(base) + lstrlenW(rel) + 2 >= MAX_PATH) continue;
        swprintf(path, MAX_PATH, L"%ls\\%ls", base, rel);
        if ((slash = wcsrchr(path, L'\\'))) { *slash = 0; SHCreateDirectoryExW(NULL, path, NULL); *slash = L'\\'; }
        if (z.e[i].dir) { SHCreateDirectoryExW(NULL, path, NULL); continue; }
        s.h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (s.h == INVALID_HANDLE_VALUE) r = ZE_WRITE;
        else { r = zip_extract(&z, i, portable_sink, &s); CloseHandle(s.h); }
        if (r) {
            zip_close(&z);
            swprintf(err, cch, L"The installer could not be unpacked (%ls).", zip_strerror(r));
            return FALSE;
        }
        if (i == pick) lstrcpynW(run, path, MAX_PATH);
    }
    zip_close(&z);
    if (!run[0]) { lstrcpynW(err, L"The installer could not be unpacked.", cch); return FALSE; }
    DeleteFileW(p->file);
    lstrcpynW(p->file, run, MAX_PATH);
    lstrcpynW(p->type, p->nested, ARRAYSIZE(p->type));
    return TRUE;
}

/* ---- portable apps ----------------------------------------------------------------------------------
 *
 * A winget "portable" package is the program itself, no installer: a bare .exe,
 * or a zip of the program's files (NestedInstallerType portable: Godot). As
 * winget does, it is put in the person's %LOCALAPPDATA%\Microsoft\WinGet\
 * Packages\<id>__SgStore -- or, for the machine (the catalogue's Scope machine),
 * in %ProgramFiles%\WinGet\Packages\<id>__SgStore by an elevated copy of the
 * store -- a zip whole, an .exe under its download's name, and given an
 * Uninstall entry of its own (the program as its icon, so the store's Start
 * shortcut points at it; its version, size and date, as Apps & features shows
 * them), whose uninstaller takes the folder and the entry away. Godot ended
 * with "portable installers can't be run here yet".
 *
 * A pinned download can be one too (pin: Type portable -- the program -- or
 * portable-zip, whose Silent field names the program inside the zip, as
 * winget's NestedInstallerFiles does): ILSpy 5 is a zip on its GitHub page
 * and in no winget manifest that runs here.
 *
 * An update unpacks the new version over the old one, the program closed
 * first, and takes away the files the old version had and the new one does
 * not (the entry's SgStoreFiles lists what the store put there, as winget's
 * portable index does); files the program made there itself stay. */

static void close_running(const WCHAR *dir);

static BOOL portable_package(const package_t *p)
{
    return !_wcsicmp(p->type, L"portable") || (!_wcsicmp(p->type, L"zip") && !_wcsicmp(p->nested, L"portable"));
}

/* the files put in place, as REG_MULTI_SZ text: relative paths, each with its NUL */
typedef struct { WCHAR *s; size_t n, cap; } file_list_t;

static BOOL list_add(file_list_t *l, const WCHAR *rel)
{
    size_t k = lstrlenW(rel) + 1;
    if (l->n + k + 1 > l->cap) {
        size_t cap = (l->cap ? l->cap * 2 : 4096) + k;
        WCHAR *s = realloc(l->s, cap * sizeof(WCHAR));
        if (!s) return FALSE;
        l->s = s; l->cap = cap;
    }
    memcpy(l->s + l->n, rel, k * sizeof(WCHAR));
    l->n += k;
    l->s[l->n] = 0;
    return TRUE;
}

static BOOL list_has(const file_list_t *l, const WCHAR *rel)
{
    const WCHAR *p;
    if (!l->s) return FALSE;
    for (p = l->s; p < l->s + l->n && *p; p += lstrlenW(p) + 1) if (!lstrcmpiW(p, rel)) return TRUE;
    return FALSE;
}

/* the old version's list, from its entry */
static void list_read(HKEY root, const WCHAR *sub, file_list_t *l)
{
    DWORD cb = 0, type;
    HKEY key;
    memset(l, 0, sizeof(*l));
    if (RegOpenKeyExW(root, sub, 0, KEY_READ, &key)) return;
    if (!RegQueryValueExW(key, L"SgStoreFiles", NULL, &type, NULL, &cb) && type == REG_MULTI_SZ && cb >= 2 * sizeof(WCHAR) &&
        (l->s = calloc(cb / sizeof(WCHAR) + 2, sizeof(WCHAR)))) {
        if (RegQueryValueExW(key, L"SgStoreFiles", NULL, NULL, (BYTE *)l->s, &cb)) { free(l->s); l->s = NULL; }
        else { l->n = cb / sizeof(WCHAR); while (l->n && !l->s[l->n - 1]) l->n--; l->n++; l->cap = l->n + 1; }
    }
    RegCloseKey(key);
}

/* where a portable app goes: winget's portable package roots */
static BOOL portable_base(const WCHAR *id, BOOL machine, WCHAR *base)
{
    WCHAR dir[MAX_PATH], safe[128];
    int i;
    lstrcpynW(safe, id, ARRAYSIZE(safe));
    for (i = 0; safe[i]; i++) if (wcschr(L"\\/:*?\"<>|", safe[i])) safe[i] = L'_';
#ifdef SG_MUTANT_PORTABLEUSERONLY
    machine = FALSE;
#endif
    if (machine ? FAILED(SHGetFolderPathW(NULL, CSIDL_PROGRAM_FILES, NULL, 0, dir))
                : !GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH)) return FALSE;
    if (lstrlenW(dir) + lstrlenW(safe) + 48 >= MAX_PATH) return FALSE;
    swprintf(base, MAX_PATH, machine ? L"%ls\\WinGet\\Packages\\%ls__SgStore" : L"%ls\\Microsoft\\WinGet\\Packages\\%ls__SgStore",
             dir, safe);
    return TRUE;
}

/* a shortcut at lnk to target (its folder the working one, its icon) */
static BOOL make_link(const WCHAR *lnk, const WCHAR *target)
{
    WCHAR dir[MAX_PATH], *slash;
    IShellLinkW *link;
    IPersistFile *file;
    HRESULT init = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    BOOL ok = FALSE;
    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&link))) {
        link->lpVtbl->SetPath(link, target);
        lstrcpynW(dir, target, MAX_PATH);
        if ((slash = wcsrchr(dir, L'\\'))) *slash = 0;
        link->lpVtbl->SetWorkingDirectory(link, dir);
        link->lpVtbl->SetIconLocation(link, target, 0);
        if (SUCCEEDED(link->lpVtbl->QueryInterface(link, &IID_IPersistFile, (void **)&file))) {
            ok = SUCCEEDED(file->lpVtbl->Save(file, lnk, TRUE));
            file->lpVtbl->Release(file);
        }
        link->lpVtbl->Release(link);
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return ok;
}

/* A portable app's folder on PATH (the person's, or the machine's for Scope machine), as winget makes a
 * portable package's command reachable (its Links folder, or the package's own folder where it cannot
 * make links): Ninja, put in its folder, was "not found" by CMake and every console -- the program was
 * there and nothing could start it by name. Uninstall takes the folder off PATH again. Programs started
 * afterwards see it (explorer takes the change on WM_SETTINGCHANGE "Environment"). */
static void portable_path(HKEY root, const WCHAR *dir, BOOL add)
{
    const WCHAR *sub = root == HKEY_LOCAL_MACHINE ? L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment" : L"Environment";
    WCHAR *old = NULL, *now = NULL, *tok, *ctx;
    DWORD type = REG_EXPAND_SZ, cb = 0;
    size_t cap;
    BOOL had = FALSE, changed = FALSE;
    HKEY key;
#ifdef SG_MUTANT_NOPORTABLEPATH
    return;
#endif
    if (RegCreateKeyExW(root, sub, 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &key, NULL)) return;
    if (!RegQueryValueExW(key, L"Path", NULL, &type, NULL, &cb) && (type == REG_SZ || type == REG_EXPAND_SZ) &&
        (old = calloc(cb / sizeof(WCHAR) + 2, sizeof(WCHAR))) && RegQueryValueExW(key, L"Path", NULL, NULL, (BYTE *)old, &cb)) {
        free(old); old = NULL;
    }
    if (!old) type = REG_EXPAND_SZ;
    cap = (old ? lstrlenW(old) : 0) + lstrlenW(dir) + 3;
    if (!(now = calloc(cap, sizeof(WCHAR)))) goto done;
    /* every entry but this folder, in order */
    for (tok = old; tok && *tok; tok = ctx) {
        if ((ctx = wcschr(tok, L';'))) *ctx++ = 0;
        else ctx = tok + lstrlenW(tok);
        if (!*tok) continue;
        if (!lstrcmpiW(tok, dir)) { had = TRUE; if (!add) { changed = TRUE; continue; } }
        if (now[0]) lstrcatW(now, L";");
        lstrcatW(now, tok);
    }
    if (add && !had) {
        if (now[0]) lstrcatW(now, L";");
        lstrcatW(now, dir);
        changed = TRUE;
    }
    if (changed) {
        RegSetValueExW(key, L"Path", 0, type, (const BYTE *)now, (DWORD)((lstrlenW(now) + 1) * sizeof(WCHAR)));
        SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"Environment", SMTO_ABORTIFHUNG, 2000, NULL);
    }
done:
    free(old); free(now);
    RegCloseKey(key);
}

static BOOL install_portable(package_t *p, const app_t *a, BOOL machine, WCHAR *err, int cch)
{
    WCHAR base[MAX_PATH], prog[MAX_PATH], rel[MAX_PATH], path[MAX_PATH], sub[300], cmd[2048], sys[MAX_PATH], date[16], *c;
    const WCHAR *name;
    HKEY root = machine ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, key;
    file_list_t old, now;
    ULONGLONG bytes = 0;
    SYSTEMTIME st;
    DWORD kb, one = 1;
    int i, r;
#ifdef SG_MUTANT_PORTABLEUSERONLY
    root = HKEY_CURRENT_USER;
#endif
    if (!portable_base(p->id, machine, base)) {
        lstrcpynW(err, L"There is no folder to put the app in.", cch);
        return FALSE;
    }
    swprintf(sub, ARRAYSIZE(sub), L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\%ls", wcsrchr(base, L'\\') + 1);
    memset(&now, 0, sizeof(now));
    list_read(root, sub, &old);
    /* an update: the old version is not running while its files are replaced */
    if (GetFileAttributesW(base) != INVALID_FILE_ATTRIBUTES) close_running(base);
    SHCreateDirectoryExW(NULL, base, NULL);
    if (!_wcsicmp(p->type, L"zip")) {
        zarchive z;
        for (c = p->nested_file; *c; c++) if (*c == L'/') *c = L'\\';
        if ((r = zip_open(&z, p->file))) { swprintf(err, cch, L"The download is not a readable ZIP file (%ls).", zip_strerror(r)); goto fail; }
        prog[0] = 0;
        for (i = 0; i < z.n; i++) {
            portable_sink_t s;
            if (!zip_safe_path(z.e[i].name, rel, MAX_PATH) || lstrlenW(base) + lstrlenW(rel) + 2 >= MAX_PATH) continue;
            swprintf(path, MAX_PATH, L"%ls\\%ls", base, rel);
            if ((c = wcsrchr(path, L'\\'))) { *c = 0; SHCreateDirectoryExW(NULL, path, NULL); *c = L'\\'; }
            if (z.e[i].dir) { SHCreateDirectoryExW(NULL, path, NULL); continue; }
            s.h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
            if (s.h == INVALID_HANDLE_VALUE) r = ZE_WRITE;
            else { r = zip_extract(&z, i, portable_sink, &s); CloseHandle(s.h); }
            if (r) {
                zip_close(&z);
                swprintf(err, cch, L"%ls could not be unpacked (%ls).", rel, zip_strerror(r));
                goto fail;
            }
            list_add(&now, rel);
            bytes += z.e[i].usize;
            /* the program: the file the manifest names, else the zip's one .exe */
            if (p->nested_file[0] ? (!_wcsicmp(rel, p->nested_file) ||
                                     ((name = wcsrchr(rel, L'\\')) && !wcspbrk(p->nested_file, L"\\") && !_wcsicmp(name + 1, p->nested_file)))
                                  : (lstrlenW(rel) > 4 && !_wcsicmp(rel + lstrlenW(rel) - 4, L".exe") && !prog[0]))
                lstrcpynW(prog, path, MAX_PATH);
        }
        zip_close(&z);
        if (!prog[0]) { swprintf(err, cch, L"%ls holds no program.", p->id); goto fail; }
    } else {
        WIN32_FILE_ATTRIBUTE_DATA fa;
        /* the .exe under its download's name (the address's last part) */
        lstrcpynW(rel, p->url, MAX_PATH);
        if ((c = wcspbrk(rel, L"?#"))) *c = 0;
        name = wcsrchr(rel, L'/') ? wcsrchr(rel, L'/') + 1 : rel;
        if (!name[0] || wcspbrk(name, L"\\:*\"<>|")) name = L"program.exe";
        swprintf(prog, MAX_PATH, L"%ls\\%ls%ls", base, name,
                 lstrlenW(name) > 4 && !_wcsicmp(name + lstrlenW(name) - 4, L".exe") ? L"" : L".exe");
        if (!CopyFileW(p->file, prog, FALSE)) { swprintf(err, cch, L"The program could not be put in place (error %lu).", GetLastError()); goto fail; }
        list_add(&now, wcsrchr(prog, L'\\') + 1);
        if (GetFileAttributesExW(prog, GetFileExInfoStandard, &fa)) bytes = ((ULONGLONG)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    }
#ifndef SG_MUTANT_PORTABLEKEEPOLD
    /* what the old version had and this one has not */
    if (old.s)
        for (name = old.s; name < old.s + old.n && *name; name += lstrlenW(name) + 1) {
            if (list_has(&now, name) || wcsstr(name, L"..") || lstrlenW(base) + lstrlenW(name) + 2 >= MAX_PATH) continue;
            swprintf(path, MAX_PATH, L"%ls\\%ls", base, name);
            DeleteFileW(path);
            /* and its folder, once that left it empty */
            while ((c = wcsrchr(path, L'\\')) && c > path + lstrlenW(base)) { *c = 0; if (!RemoveDirectoryW(path)) break; }
        }
#endif
    if (RegCreateKeyExW(root, sub, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL)) {
        lstrcpynW(err, L"The app's Uninstall entry could not be written.", cch);
        goto fail;
    }
    /* its uninstaller is the store's own, as winget's portable entries name winget: a program still
     * running from the folder (Rufus, elevated) is closed or makes the uninstall fail with its entry
     * kept -- cmd's rmdir left the folder and the entry went, and on a folder it could not empty it
     * never ended */
    GetModuleFileNameW(NULL, sys, MAX_PATH);
    swprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\" --uninstall-portable %ls \"%ls\"", sys,
             root == HKEY_LOCAL_MACHINE ? L"HKLM" : L"HKCU", wcsrchr(base, L'\\') + 1);
    set_sz(key, L"DisplayName", a && a->detect_name[0] && !wcspbrk(a->detect_name, L"|!") ? a->detect_name : a ? a->name : p->id);
    if (p->version[0]) set_sz(key, L"DisplayVersion", p->version);
    if (a) set_sz(key, L"Publisher", a->publisher);
    set_sz(key, L"InstallLocation", base);
    set_sz(key, L"DisplayIcon", prog);
    set_sz(key, L"UninstallString", cmd);
    GetLocalTime(&st);
    swprintf(date, ARRAYSIZE(date), L"%04u%02u%02u", st.wYear, st.wMonth, st.wDay);
    set_sz(key, L"InstallDate", date);
    kb = (DWORD)min(bytes / 1024, 0xffffffffULL);
    RegSetValueExW(key, L"EstimatedSize", 0, REG_DWORD, (const BYTE *)&kb, sizeof(kb));
    RegSetValueExW(key, L"NoModify", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
    RegSetValueExW(key, L"NoRepair", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
    if (now.s) RegSetValueExW(key, L"SgStoreFiles", 0, REG_MULTI_SZ, (const BYTE *)now.s, (DWORD)((now.n + 1) * sizeof(WCHAR)));
    RegCloseKey(key);
    portable_path(root, base, TRUE);
    /* the machine's app is in everyone's Start (the person's own Start shortcut is the store's, later) */
    if (root == HKEY_LOCAL_MACHINE && a && SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_COMMON_PROGRAMS | CSIDL_FLAG_CREATE, NULL, 0, path))) {
        WCHAR nm[128];
        lstrcpynW(nm, a->name, ARRAYSIZE(nm));
        for (i = 0; nm[i]; i++) if (wcschr(L"\\/:*?\"<>|", nm[i])) nm[i] = L'_';
        if (lstrlenW(path) + lstrlenW(nm) + 6 < MAX_PATH) {
            lstrcatW(path, L"\\"); lstrcatW(path, nm); lstrcatW(path, L".lnk");
            make_link(path, prog);
        }
    }
    free(old.s); free(now.s);
    p->exit_code = 0;
    return TRUE;
fail:
    free(old.s); free(now.s);
    return FALSE;
}

/* --uninstall-portable HKCU|HKLM NAME__SgStore: a portable app's uninstaller (its entry's UninstallString),
 * as winget uninstalls one: the program closed, the files the store put there (SgStoreFiles) deleted and
 * the folders that leaves empty; what the program made there stays (winget's default, --preserve) -- an
 * entry from before SgStoreFiles takes its whole folder. The entry goes only when every file of the
 * app's is gone; 0: uninstalled. Only a folder in a WinGet Packages folder is touched. */
static BOOL tree_remove(const WCHAR *dir)
{
    WCHAR pat[MAX_PATH], path[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    BOOL ok = TRUE;
    if (lstrlenW(dir) + 3 >= MAX_PATH) return FALSE;
    swprintf(pat, MAX_PATH, L"%ls\\*", dir);
    if ((h = FindFirstFileW(pat, &fd)) != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            if (lstrlenW(dir) + lstrlenW(fd.cFileName) + 2 >= MAX_PATH) { ok = FALSE; continue; }
            swprintf(path, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok &= tree_remove(path);
            else {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
                ok &= DeleteFileW(path);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return RemoveDirectoryW(dir) && ok && GetFileAttributesW(dir) == INVALID_FILE_ATTRIBUTES;
}

static BOOL in_packages(const WCHAR *dir, BOOL machine)
{
    WCHAR base[MAX_PATH], *leaf = wcsrchr(dir, L'\\');
    int n;
    if (!leaf || !portable_base(leaf + 1, machine, base)) return FALSE;
    /* portable_base made <root>\<leaf>__SgStore: dir must be <root>\<name>__SgStore */
    n = lstrlenW(base) - lstrlenW(leaf + 1) - 9;
    return n > 0 && !_wcsnicmp(base, dir, n) && !wcschr(leaf + 1, L'/') && wcsstr(leaf, L"..") == NULL &&
           lstrlenW(leaf) > 9 && !_wcsicmp(leaf + lstrlenW(leaf) - 9, L"__SgStore");
}

int app_portable_uninstall(const WCHAR *root_name, const WCHAR *leaf)
{
    WCHAR sub[300], dir[MAX_PATH], path[MAX_PATH], *c;
    const WCHAR *name;
    BOOL machine = !lstrcmpiW(root_name, L"HKLM"), left = FALSE;
    HKEY root = machine ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, key;
    DWORD cb = sizeof(dir);
    file_list_t files;
    if (wcschr(leaf, L'\\') || lstrlenW(leaf) + 64 >= ARRAYSIZE(sub)) return SYS_FAILED;
    swprintf(sub, ARRAYSIZE(sub), L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\%ls", leaf);
    if (RegOpenKeyExW(root, sub, 0, KEY_READ, &key)) return SYS_FAILED;
    if (RegGetValueW(key, NULL, L"InstallLocation", RRF_RT_REG_SZ, NULL, dir, &cb)) dir[0] = 0;
    RegCloseKey(key);
    if (!dir[0] || !in_packages(dir, machine)) return SYS_FAILED;
    list_read(root, sub, &files);
    if (GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES) {
        close_running(dir);
        if (!files.s) left = !tree_remove(dir);
        else {
            for (name = files.s; name < files.s + files.n && *name; name += lstrlenW(name) + 1) {
                if (wcsstr(name, L"..") || lstrlenW(dir) + lstrlenW(name) + 2 >= MAX_PATH) continue;
                swprintf(path, MAX_PATH, L"%ls\\%ls", dir, name);
                if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) continue;
                SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
                /* (Wine deletes on close and says nothing when that fails: look again) */
                if (!DeleteFileW(path) || GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) { left = TRUE; continue; }
                while ((c = wcsrchr(path, L'\\')) && c > path + lstrlenW(dir)) { *c = 0; if (!RemoveDirectoryW(path)) break; }
            }
            RemoveDirectoryW(dir);   /* when that left it empty */
        }
    }
    free(files.s);
#ifndef SG_MUTANT_ENTRYFIRST
    if (left) return SYS_FAILED;
#endif
    portable_path(root, dir, FALSE);
    return RegDeleteKeyW(root, sub) ? SYS_FAILED : SYS_OK;
}

/* the catalogue's Scope machine, for a portable app: an elevated copy of the store puts it in Program
 * Files (--elevated-portable ORD FILE), checking the download again itself -- the file is the person's */
static BOOL file_sha256(const WCHAR *path, BYTE out[32])
{
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    BYTE buf[65536];
    DWORD got;
    BOOL ok = FALSE;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    if (!BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) && !BCryptCreateHash(alg, &hash, NULL, 0, NULL, 0, 0)) {
        while (ReadFile(f, buf, sizeof(buf), &got, NULL) && got) BCryptHashData(hash, buf, got, 0);
        ok = !BCryptFinishHash(hash, out, 32, 0);
    }
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(f);
    return ok;
}

static BOOL machine_scope(const app_t *a)
{
#ifdef SG_MUTANT_PORTABLEUSERONLY
    return FALSE;
#endif
    return a && !_wcsicmp(a->scope, L"machine");
}

static void pin_package(const app_t *a, package_t *p);

static BOOL install_portable_machine(package_t *p, app_t *a, WCHAR *err, int cch)
{
    WCHAR args[MAX_PATH + 64];
    int code;
    if (wcschr(p->file, L'"')) { lstrcpynW(err, L"The download's name cannot be handed on.", cch); return FALSE; }
    swprintf(args, ARRAYSIZE(args), L"--elevated-portable %ls \"%ls\"", a->ord, p->file);
    code = sys_elevate_wait(args);
    a->ran_elevated = TRUE;
    p->elevated = TRUE;
    if (code == SYS_DENIED) { swprintf(err, cch, L"%ls was not installed: an administrator's consent was not given.", a->name); return FALSE; }
    if (code) { swprintf(err, cch, L"%ls could not be put in Program Files (code %d).", a->name, code); return FALSE; }
    return TRUE;
}

/* (elevated) --elevated-portable: the download checked again -- a copy of it of our own, against the
 * catalogue's pin or winget's manifest for the machine -- and put in Program Files */
int app_portable_elevated(app_t *a, const WCHAR *file)
{
    package_t p;
    WCHAR tmp[MAX_PATH], copy[MAX_PATH], err[512];
    BYTE got[32];
    BOOL ok;
    memset(&p, 0, sizeof(p));
    if (a->method == SRC_PIN) {
        if (!a->pin_has_sha) return SYS_FAILED;
        pin_package(a, &p);
    } else if (a->method == SRC_WINGET) {
        if (!pkg_resolve_scope(a->winget_id, L"machine", &p, err, ARRAYSIZE(err))) return SYS_FAILED;
    } else return SYS_FAILED;
    if (!portable_package(&p) || !machine_scope(a)) return SYS_FAILED;
    GetTempPathW(MAX_PATH, tmp);
    if (!GetTempFileNameW(tmp, L"sgp", 0, copy)) return SYS_FAILED;
    if (!CopyFileW(file, copy, FALSE) || !file_sha256(copy, got) || memcmp(got, p.sha256, 32)) { DeleteFileW(copy); return SYS_FAILED; }
    lstrcpynW(p.file, copy, MAX_PATH);
    ok = install_portable(&p, a, TRUE, err, ARRAYSIZE(err));
    DeleteFileW(copy);
    return ok ? SYS_OK : SYS_FAILED;
}

/* What the system already provides, so a package's dependency on it is met:
 * nothing, any more. The Visual C++ redistributable (Microsoft.VCRedist.*) was
 * taken as Wine's own runtime, but Wine has no MFC: TortoiseGit, which winget
 * says needs it, could not start (mfc140u.dll not found). Its catalogue entries
 * (376, 377) say whether Microsoft's is installed, as winget looks; installed, it
 * leaves Wine's msvcp140 and vcruntime140 in use (they are loaded first) and adds
 * MFC (apps14, ledger i1211). */
static BOOL dep_provided(const WCHAR *id)
{
#ifdef SG_MUTANT_VCREDIST_PROVIDED
    return !_wcsnicmp(id, L"Microsoft.VCRedist.", 19);
#endif
    return FALSE;
}

#define DEPS_KEY STORE_KEY L"\\Dependencies"

/* Whether a dependency still has to be installed: not if the system
 * provides it; if the catalogue has an app of that id, whether it is
 * detected; otherwise not if SG Store installed it before (recorded). The
 * catalogue's answer comes first: the record outlives an uninstall, and
 * DYMO Connect's setup stopped with code 91 ("you must install .NET") after
 * .NET Desktop Runtime 8, recorded, had been uninstalled. */
/* a dependency on another of the catalogue's apps, by its ordinal
 * ("store:130"): a runtime only a pinned download has (MFC 4.2 for
 * CutePDF's printer setup), which no winget package provides */
static app_t *dep_store_app(const WCHAR *id, app_t *apps, int *n)
{
    int i;
#ifdef SG_MUTANT_NOSTOREDEP
    return NULL;
#endif
    if (_wcsnicmp(id, L"store:", 6)) return NULL;
    *n = catalog_load(apps, MAX_APPS);
    for (i = 0; i < *n; i++) if (!lstrcmpiW(apps[i].ord, id + 6)) return &apps[i];
    return NULL;
}

static BOOL dep_needed(const WCHAR *id)
{
    static app_t apps[MAX_APPS];
    WCHAR key[300];
    HKEY h;
    int n, i;
    app_t *sa;
    if (dep_provided(id)) return FALSE;
    if ((sa = dep_store_app(id, apps, &n))) {
        app_detect(sa);
        return sa->state != AST_INSTALLED && sa->state != AST_UPDATE;
    }
    swprintf(key, ARRAYSIZE(key), L"%ls\\%ls", DEPS_KEY, id);
#ifdef SG_MUTANT_DEPRECORD
    if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_READ, &h) || !RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ, &h)) {
        RegCloseKey(h);
        return FALSE;
    }
#endif
    n = catalog_load(apps, MAX_APPS);
    for (i = 0; i < n; i++)
        if (apps[i].method == SRC_WINGET && !lstrcmpiW(apps[i].winget_id, id)) {
            app_detect(&apps[i]);
            return apps[i].state != AST_INSTALLED && apps[i].state != AST_UPDATE;
        }
    if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_READ, &h) || !RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ, &h)) {
        RegCloseKey(h);
        return FALSE;
    }
    return TRUE;
}

static void dep_record(const WCHAR *id, const WCHAR *version)
{
    WCHAR key[300];
    HKEY h;
    swprintf(key, ARRAYSIZE(key), L"%ls\\%ls", DEPS_KEY, id);
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, key, 0, NULL, 0, KEY_WRITE, NULL, &h, NULL) &&
        RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, NULL, 0, KEY_WRITE, NULL, &h, NULL)) return;
    RegSetValueExW(h, L"Version", 0, REG_SZ, (const BYTE *)version, (lstrlenW(version) + 1) * sizeof(WCHAR));
    RegCloseKey(h);
}

static int install_id(const WCHAR *id, int depth, app_t *a, progress_fn progress, void *ctx, volatile LONG *cancel,
                      WCHAR *err, int cch);

/* A package's dependencies (winget's PackageDependencies) first: TortoiseGit
 * needs Git, and its installer failed without it ("can't find executable"). */
static int install_deps(const package_t *p, int depth, progress_fn progress, void *ctx, volatile LONG *cancel,
                        WCHAR *err, int cch)
{
    WCHAR list[512], *tok, *sp;
#ifdef SG_MUTANT_NODEPINSTALL
    return 0;
#endif
    lstrcpynW(list, p->deps, ARRAYSIZE(list));
    for (tok = list; *tok; tok = sp) {
        WCHAR why[400];
        if (*tok == ' ') { sp = tok + 1; continue; }
        if ((sp = wcschr(tok, ' '))) *sp++ = 0;
        else sp = tok + lstrlenW(tok);
        if (!dep_needed(tok)) continue;
        if (depth >= 2) {   /* deeper chains are not followed */
            swprintf(err, cch, L"%ls needs %ls, which needs still more; install %ls first.", p->id, tok, tok);
            return 1;
        }
        if (!_wcsnicmp(tok, L"store:", 6)) {
            static app_t sapps[MAX_APPS];
            int sn;
            app_t *sa = dep_store_app(tok, sapps, &sn);
            if (!sa) { swprintf(err, cch, L"%ls needs %ls, which the catalogue does not list.", p->id, tok); return 1; }
            if (app_install(sa, progress, ctx, cancel, why, ARRAYSIZE(why))) {
                swprintf(err, cch, L"%ls needs %ls, which did not install: %ls", p->id, sa->name, why);
                return 1;
            }
            continue;
        }
        if (install_id(tok, depth + 1, NULL, progress, ctx, cancel, why, ARRAYSIZE(why))) {
            swprintf(err, cch, L"%ls needs %ls, which did not install: %ls", p->id, tok, why);
            return 1;
        }
    }
    return 0;
}

static BOOL tree_alive(DWORD *tree, int *n, int max, const FILETIME *since);

/* An installer whose work goes on in a process it started: InstallShield's
 * setup.exe starts a copy of itself from %TEMP% and exits at once, and the
 * store said "Installed." two minutes before DYMO Label 8 had its entry or
 * its shortcuts (qa4 2026-10-22) -- and took its download away. Wait while
 * any of them still runs and the app is not yet installed, half an hour at
 * most (SG_STORE_INSTALL_WAIT, ms: the gate's); one it launches when done
 * (its "Run now") does not hold the store, the app being installed by then. */
static void settle_install(app_t *a, package_t *p)
{
    WCHAR ver[64], v[16];
    DWORD start = GetTickCount(), limit = 30 * 60 * 1000;
#ifdef SG_MUTANT_NOINSTALLTREE
    return;
#endif
    pkg_take_tree(p);
    if (GetEnvironmentVariableW(L"SG_STORE_INSTALL_WAIT", v, ARRAYSIZE(v))) limit = _wtoi(v);
    while (GetTickCount() - start < limit && !find_installed(a->detect_name, ver, ARRAYSIZE(ver)) &&
           tree_alive(p->tree, &p->ntree, ARRAYSIZE(p->tree), &p->since))
        Sleep(1000);
}

/* PackageManager's "Provide the framework \"NAME\" ..." (0x80073CF3): NAME */
static BOOL missing_framework(const WCHAR *err, WCHAR *name, int cch)
{
    static const WCHAR lead[] = L"Provide the framework \"";
    const WCHAR *p = StrStrIW(err, lead), *q;
    if (!p) return FALSE;
    p += ARRAYSIZE(lead) - 1;
    if (!(q = wcschr(p, L'"')) || q == p || q - p >= cch) return FALSE;
    lstrcpynW(name, p, (int)(q - p) + 1);
    return TRUE;
}

/* the winget package of a framework, from the catalogue's Frameworks (framework name -> winget id;
 * a name ending in * matches by its beginning, an id ending in * is the framework's own name):
 * the ones Windows comes with, which app packages' manifests leave out (VCLibs UWPDesktop:
 * Keeper, TradingView) */
static BOOL framework_package(const WCHAR *name, WCHAR *id, int cch)
{
    HKEY key;
    WCHAR v[160], d[160];
    DWORD i, vn, dn, type;
    BOOL found = FALSE;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, STORE_KEY L"\\Frameworks", 0, KEY_READ, &key)) return FALSE;
    for (i = 0; !found && (vn = ARRAYSIZE(v), dn = sizeof(d),
                           !RegEnumValueW(key, i, v, &vn, NULL, &type, (BYTE *)d, &dn)); i++) {
        int n = lstrlenW(v);
        if (type != REG_SZ || !n) continue;
        d[ARRAYSIZE(d) - 1] = 0;
        if (v[n - 1] == L'*' ? !_wcsnicmp(name, v, n - 1) : !lstrcmpiW(name, v)) {
            int k = lstrlenW(d);
            lstrcpynW(id, k && d[k - 1] == L'*' ? name : d, cch);
            found = id[0] != 0;
        }
    }
    RegCloseKey(key);
    return found;
}

static int install_id(const WCHAR *id, int depth, app_t *a, progress_fn progress, void *ctx, volatile LONG *cancel,
                      WCHAR *err, int cch)
{
    package_t p;
    WCHAR winget[MAX_PATH];
    BOOL ok;
    if (!pkg_resolve_scope(id, a ? a->scope : NULL, &p, err, cch)) return 1;
#ifndef SG_MUTANT_NOINSTALLARGS
    if (a && a->install_args[0]) lstrcpynW(p.silent, a->install_args, ARRAYSIZE(p.silent));
#endif
#ifndef SG_MUTANT_NOCATALOGELEVATE
    /* the catalogue's ElevationRequirement, for an installer whose manifest (winget's and its own)
     * does not ask but which needs an administrator: as if winget's said elevationRequired --
     * the consent prompt as for any other, nothing else */
    if (a && !_wcsicmp(a->elevation, L"elevationRequired")) p.elevate = TRUE;
#endif
    if (a) lstrcpynW(a->available_version, p.version, ARRAYSIZE(a->available_version));
    if (winget_path(winget, MAX_PATH))   /* winget installs the dependencies itself */
        return winget_install(winget, &p, err, cch) ? 0 : 1;
#ifndef SG_MUTANT_NODEPENDS
    /* and what the catalogue says it needs beside: DYMO Connect's setup skips
     * its .NET 8 prerequisite when silent, and its service then stopped the
     * install waiting on "you must install .NET" (code 91) */
    if (a && a->depends[0] && lstrlenW(p.deps) + 1 + lstrlenW(a->depends) < ARRAYSIZE(p.deps)) {
        if (p.deps[0]) lstrcatW(p.deps, L" ");
        lstrcatW(p.deps, a->depends);
    }
#endif
    if (install_deps(&p, depth, progress, ctx, cancel, err, cch)) return 1;
    if (!pkg_download(&p, progress, ctx, cancel, err, cch)) return 1;
#ifndef SG_MUTANT_NOZIP
    if (!_wcsicmp(p.type, L"zip") && !portable_package(&p) && !unpack_nested(&p, err, cch)) { pkg_cleanup(&p); return 1; }
#endif
#ifndef SG_MUTANT_NOPORTABLE
    if (portable_package(&p)) ok = machine_scope(a) ? install_portable_machine(&p, a, err, cch)
                                                    : install_portable(&p, a, FALSE, err, cch);
    else
#endif
    ok = pkg_install(&p, err, cch);
#ifndef SG_MUTANT_NOFRAMEWORK
    /* an app package whose framework is not here: that framework's package, then it again --
     * Windows has the common ones already, so manifests leave them out */
    if (!ok && depth < 3 && (!_wcsicmp(p.type, L"msix") || !_wcsicmp(p.type, L"appx"))) {
        WCHAR fw[160], fid[160];
        if (missing_framework(err, fw, ARRAYSIZE(fw)) && framework_package(fw, fid, ARRAYSIZE(fid)) &&
            !install_id(fid, depth + 1, NULL, progress, ctx, cancel, err, cch))
            ok = pkg_install(&p, err, cch);
    }
#endif
    if (ok && a) settle_install(a, &p);
    if (a) a->ran_elevated = p.elevated;
    if (ok && a) register_installed(a, p.version);
    if (ok && depth) dep_record(id, p.version);
    pkg_cleanup(&p);
    return ok ? 0 : 1;
}

static int install_winget(app_t *a, progress_fn progress, void *ctx, volatile LONG *cancel, WCHAR *err, int cch)
{
    return install_id(a->winget_id, 0, a, progress, ctx, cancel, err, cch);
}

/* a pinned entry's package: its download, its SHA-256, what kind it is (pin: Type portable -- the
 * program -- and portable-zip, whose Silent names the program in the zip: winget's zip + portable) */
static void pin_package(const app_t *a, package_t *p)
{
    memset(p, 0, sizeof(*p));
    lstrcpynW(p->id, a->name, ARRAYSIZE(p->id));
    lstrcpynW(p->url, a->pin_url, ARRAYSIZE(p->url));
    lstrcpynW(p->type, a->pin_type[0] ? a->pin_type : L"exe", ARRAYSIZE(p->type));
    lstrcpynW(p->silent, a->pin_silent, ARRAYSIZE(p->silent));
    lstrcpynW(p->version, a->pin_version, ARRAYSIZE(p->version));
    memcpy(p->sha256, a->pin_sha, 32);
#ifndef SG_MUTANT_NOPINPORTABLE
    if (!_wcsicmp(p->type, L"portable-zip")) {
        lstrcpyW(p->type, L"zip");
        lstrcpyW(p->nested, L"portable");
        lstrcpynW(p->nested_file, a->pin_silent, ARRAYSIZE(p->nested_file));
        p->silent[0] = 0;
    } else if (!_wcsicmp(p->type, L"portable")) p->silent[0] = 0;
#endif
}

static int install_pin(app_t *a, progress_fn progress, void *ctx, volatile LONG *cancel, WCHAR *err, int cch)
{
    package_t p;
    BOOL ok;
    if (!a->pin_has_sha) { lstrcpynW(err, L"This app has no pinned SHA-256, so it was not installed.", cch); return 1; }
    pin_package(a, &p);
#ifndef SG_MUTANT_NOCATALOGELEVATE
    if (!_wcsicmp(a->elevation, L"elevationRequired")) p.elevate = TRUE;   /* as for a winget entry */
#endif
#ifndef SG_MUTANT_NOPINDEPENDS
    /* what the catalogue says it needs first, as for a winget entry: CCleaner
     * 7's installer only checks for the WebView2 runtime, and ended with
     * 111111 without it */
    lstrcpynW(p.deps, a->depends, ARRAYSIZE(p.deps));
    if (install_deps(&p, 0, progress, ctx, cancel, err, cch)) return 1;
#endif
    if (!pkg_download(&p, progress, ctx, cancel, err, cch)) return 1;
    if (portable_package(&p)) ok = machine_scope(a) ? install_portable_machine(&p, a, err, cch)
                                                    : install_portable(&p, a, FALSE, err, cch);
    else ok = pkg_install(&p, err, cch);
    if (ok && !portable_package(&p)) settle_install(a, &p);
    a->ran_elevated = p.elevated;
    if (ok) register_installed(a, a->pin_version);
    pkg_cleanup(&p);
    return ok ? 0 : 1;
}

/* a Windows install that failed on a nearly full system drive says so: Edge's
 * setup needs over 2 GB for a 170 MB download, crashed when it could not
 * unpack, and the person was told only "The installer stopped with code 91"
 * (qa5 2026-10-22, 1.3 GB free). SG_STORE_FREE_MB: the gate's free space. */
#define NEARLY_FULL_MB 2048
static void disk_hint(WCHAR *err, int cch)
{
    WCHAR dir[MAX_PATH], v[32];
    ULARGE_INTEGER avail;
    ULONGLONG mb;
    int n;
#ifdef SG_MUTANT_NODISKHINT
    return;
#endif
    if (GetEnvironmentVariableW(L"SG_STORE_FREE_MB", v, ARRAYSIZE(v))) mb = _wtoi(v);
    else {
        if (!GetWindowsDirectoryW(dir, ARRAYSIZE(dir)) || lstrlenW(dir) < 3) return;
        dir[3] = 0;                                   /* "C:\" */
        if (!GetDiskFreeSpaceExW(dir, &avail, NULL, NULL)) return;
        mb = avail.QuadPart >> 20;
    }
    if (mb >= NEARLY_FULL_MB) return;
    n = lstrlenW(err);
    swprintf(err + n, cch - n, L"%lsThe system drive is nearly full (%.1f GB free): free some space and try again.",
             n ? L" " : L"", mb / 1024.0);
}

int app_install(app_t *a, progress_fn progress, void *ctx, volatile LONG *cancel, WCHAR *err, int cch)
{
    int rc;
    err[0] = 0;
    switch (a->method) {
    case SRC_WINGET:
    case SRC_PIN:
        rc = a->method == SRC_WINGET ? install_winget(a, progress, ctx, cancel, err, cch)
                                     : install_pin(a, progress, ctx, cancel, err, cch);
        if (rc && !(cancel && *cancel)) disk_hint(err, cch);
        if (!rc) { ensure_start_shortcut(a); seed_settings(a); }
        return rc;
    case SRC_OURS_APT:
    case SRC_LINUX_APT:
        /* a system package: apt, as root, through the administrator's
         * consent and sg-admind (sysinstall.c); our own (SG Office's) are
         * registered in the Windows side as they install */
        if (a->deb_url[0]) return sys_install_deb_url(a, progress, ctx, cancel, err, cch);
        return sys_install_apt(a, err, cch);
    default:
        lstrcpynW(err, L"This app's source is not understood.", cch);
        return 1;
    }
}

/* ---- removing an app ------------------------------------------------------------------------------
 *
 * A Linux app (or one of ours): apt-get remove, through the administrator's
 * consent and sg-admind (sysinstall.c). A Windows program: what its Uninstall
 * entry says removes it, as Apps & features does -- QuietUninstallString if
 * it has one, else UninstallString, an MSI's "MsiExec.exe /I{...}" (repair)
 * turned into /X{...} (remove). It runs as the person, or as an administrator
 * when the uninstaller asks to be (the consent prompt). An NSIS uninstaller
 * copies itself to %TEMP% and returns at once: the entry is watched until it
 * goes, a few minutes at most. */

static void split_command(const WCHAR *cmd, WCHAR *file, WCHAR *args, int cch);

/* adds SW to the uninstall command CMD -- before NSIS's "_?=DIR", which must
 * come last: NSIS reads the rest of the line as the folder. foobar2000's
 * entry is "uninstall.exe _?=C:\Program Files\foobar2000"; with /S after
 * it the uninstaller looked in "...\foobar2000 /S", took the entry off the
 * list and removed no file, and its elevated copy was not silent. */
static void add_switch(WCHAR *cmd, int cch, const WCHAR *sw)
{
    WCHAR *tail = NULL, *w = cmd;
#ifndef SG_MUTANT_NSISTAIL
    for (; (w = wcsstr(w, L" _?=")); w++) tail = w;
#endif
    if (!tail) {
        lstrcatW(cmd, L" ");
        lstrcatW(cmd, sw);
        return;
    }
    WCHAR rest[2048];
    lstrcpynW(rest, tail, sizeof(rest) / sizeof(rest[0]));
    *tail = 0;
    lstrcatW(cmd, L" ");
    lstrcatW(cmd, sw);
    if (lstrlenW(cmd) + lstrlenW(rest) < cch) lstrcatW(cmd, rest);
}

/* whether FILE is an NSIS installer or uninstaller: its data carries NSIS's
 * header, "NullsoftInst" (after the program, a few hundred KB in) */
static BOOL is_nsis(const WCHAR *file)
{
    static const char sig[] = "NullsoftInst";
    HANDLE h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    char *buf;
    DWORD got = 0, i;
    BOOL found = FALSE;
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    if ((buf = HeapAlloc(GetProcessHeap(), 0, 4 << 20))) {
        if (ReadFile(h, buf, 4 << 20, &got, NULL) && got >= sizeof(sig))
            for (i = 0; i + sizeof(sig) - 1 <= got && !found; i++)
                found = buf[i] == 'N' && !memcmp(buf + i, sig, sizeof(sig) - 1);
        HeapFree(GetProcessHeap(), 0, buf);
    }
    CloseHandle(h);
    return found;
}

/* whether FILE carries SIG anywhere in its first 32 MB (read in 1 MB pieces
 * that overlap by the signature's length) */
static BOOL file_has(const WCHAR *file, const char *sig)
{
    size_t len = strlen(sig);
    HANDLE h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    char *buf;
    DWORD got = 0, keep = 0, i, total = 0;
    BOOL found = FALSE;
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    if ((buf = HeapAlloc(GetProcessHeap(), 0, (1 << 20) + len))) {
        while (!found && total < (32u << 20) && ReadFile(h, buf + keep, 1 << 20, &got, NULL) && got) {
            DWORD n = keep + got;
            total += got;
            for (i = 0; i + len <= n && !found; i++)
                found = buf[i] == sig[0] && !memcmp(buf + i, sig, len);
            keep = n < len - 1 ? n : (DWORD)len - 1;
            memmove(buf, buf + n - keep, keep);
        }
        HeapFree(GetProcessHeap(), 0, buf);
    }
    CloseHandle(h);
    return found;
}

/* where (root and key) the entry it found lives, when root is given */
static BOOL uninstall_command(const WCHAR *needle, const WCHAR *quiet_args, WCHAR *cmd, int cch,
                              HKEY *root, WCHAR *entry, int ecch)
{
    BOOL quiet = FALSE;
    static const struct { HKEY root; const WCHAR *path; } roots[] = {
        { HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall" },
        { HKEY_LOCAL_MACHINE, L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall" },
        { HKEY_CURRENT_USER,  L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall" },
        { HKEY_CURRENT_USER,  L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall" },
    };
    unsigned r;
    cmd[0] = 0;
    if (!needle[0]) return FALSE;
    for (r = 0; r < ARRAYSIZE(roots) && !cmd[0]; r++) {
        HKEY key, item;
        DWORD i, n;
        WCHAR sub[256], name[256];
        if (RegOpenKeyExW(roots[r].root, roots[r].path, 0, KEY_READ, &key)) continue;
        for (i = 0; !cmd[0] && (n = ARRAYSIZE(sub), !RegEnumKeyExW(key, i, sub, &n, NULL, NULL, NULL, NULL)); i++) {
            if (RegOpenKeyExW(key, sub, 0, KEY_READ, &item)) continue;
            reg_str(item, L"DisplayName", name, ARRAYSIZE(name));
            if (name_matches(name, needle) && !hidden_entry(item)) {
                if (root) { *root = roots[r].root; swprintf(entry, ecch, L"%ls\\%ls", roots[r].path, sub); }
#ifndef SG_MUTANT_NOQUIET
                reg_str(item, L"QuietUninstallString", cmd, cch);
#endif
                quiet = cmd[0] != 0;
                if (!cmd[0]) reg_str(item, L"UninstallString", cmd, cch);
            }
            RegCloseKey(item);
        }
        RegCloseKey(key);
    }
    if (cmd[0]) {   /* MsiExec /I{GUID} repairs; /X{GUID} removes */
        WCHAR *p = StrStrIW(cmd, L"msiexec");
        if (p && (p = StrStrIW(p, L" /I")) && (p[3] == L'{' || p[3] == L' ')) p[2] = L'X';
        /* and quietly, as winget removes an MSI: DYMO Connect's (an
         * InstallShield-built MSI) ended in 4 s with its full UI and removed
         * nothing; /qn takes it out. A UI level the entry gives is kept. */
#ifndef SG_MUTANT_NOMSIQUIET
        if (!quiet && StrStrIW(cmd, L"msiexec") && StrStrIW(cmd, L" /X") && !StrStrIW(cmd, L" /q") &&
            !StrStrIW(cmd, L" /passive") && lstrlenW(cmd) + 5 < cch) {
            lstrcatW(cmd, L" /qn");
            quiet = TRUE;
        }
#endif
    }
    /* an NSIS uninstaller with no quiet command of its own (Scribus 1.6.6):
     * its window and its "All files ... will be deleted" question waited for
     * a click, and the store said "not removed". /S is NSIS's silent switch,
     * as winget gives it. */
    /* the catalogue's own quiet switch for an uninstaller that has none in
     * its entry and is not NSIS's: Total Commander's tcunin64.exe asked
     * Uninstall/Repair/Cancel and waited; /7 removes it without a word */
    /* "=ARGS": the entry's own program with these arguments in place of its
     * own -- Proton Mail's QuietUninstallString is Squirrel's "Update.exe
     * --uninstall -s", but its Update.exe takes -s with a value, said
     * "Missing required value for option '-s'" and removed nothing */
    if (cmd[0] && quiet_args && quiet_args[0] == L'=') {
#ifndef SG_MUTANT_NOREPLACEARGS
        WCHAR file[MAX_PATH], args[MAX_PATH];
        split_command(cmd, file, args, MAX_PATH);
        if (lstrlenW(file) + lstrlenW(quiet_args) + 4 < cch) {
            swprintf(cmd, cch, L"\"%ls\" %ls", file, quiet_args + 1);
            quiet = TRUE;
        }
#endif
        quiet_args = NULL;
    }
#ifndef SG_MUTANT_NOUNINSTARGS
    if (cmd[0] && !quiet && quiet_args && quiet_args[0] && lstrlenW(cmd) + lstrlenW(quiet_args) + 2 < cch) {
        add_switch(cmd, cch, quiet_args);
        quiet = TRUE;
    }
#endif
    if (cmd[0] && !quiet) {
        WCHAR file[MAX_PATH], args[MAX_PATH];
        split_command(cmd, file, args, MAX_PATH);
        /* a Chromium-family uninstaller ("setup.exe --uninstall": Vivaldi,
         * Brave, Chromium): its "Are you sure you want to uninstall?" waited
         * for a click and the store said "not removed"; its own
         * --force-uninstall removes it without asking */
#ifndef SG_MUTANT_NOCHROMIUMFORCE
        if (StrStrIW(args, L"--uninstall") && !StrStrIW(args, L"--force-uninstall") &&
            lstrlenW(cmd) + 20 < cch) {
            lstrcatW(cmd, L" --force-uninstall");
            quiet = TRUE;
        }
#endif
    }
    if (cmd[0] && !quiet) {
        WCHAR file[MAX_PATH], args[MAX_PATH];
        split_command(cmd, file, args, MAX_PATH);
#ifndef SG_MUTANT_NONSISSILENT
        const WCHAR *w = args;
        BOOL has_s = FALSE;
        for (; (w = wcsstr(w, L"/S")); w += 2)   /* the word /S, NSIS's: case counts */
            if ((w == args || w[-1] == L' ') && (!w[2] || w[2] == L' ')) has_s = TRUE;
        if (!has_s && is_nsis(file) && lstrlenW(cmd) + 4 < cch) { add_switch(cmd, cch, L"/S"); quiet = TRUE; }
#endif
    }
    /* a BitRock InstallBuilder uninstaller with no quiet command (SQLiteStudio
     * 3.4's uninstall.exe): "Do you want to uninstall SQLiteStudio and all of
     * its modules?" waited for a click and the store said "not removed".
     * --mode unattended is its silent mode, the one winget installs it with. */
    if (cmd[0] && !quiet) {
        WCHAR file[MAX_PATH], args[MAX_PATH];
        split_command(cmd, file, args, MAX_PATH);
#ifndef SG_MUTANT_NOBITROCK
        if (!StrStrIW(args, L"--mode") && file_has(file, "BitRock Installer") && lstrlenW(cmd) + 20 < cch)
            add_switch(cmd, cch, L"--mode unattended");
#endif
    }
    /* an Inno Setup uninstaller (unins000.exe): its entry's quiet command is
     * "unins000.exe /SILENT", which still shows the program's own questions
     * -- DOSBox-X's "Do you want to keep the configuration file
     * dosbox-x.conf?" waited for a click on the administrator's display and
     * the store never finished. /VERYSILENT /SUPPRESSMSGBOXES /NORESTART are
     * the switches winget gives Inno; an entry with no switch gets them too. */
    if (cmd[0]) {
        WCHAR file[MAX_PATH], args[MAX_PATH], *w;
        const WCHAR *base;
        split_command(cmd, file, args, MAX_PATH);
        base = (base = wcsrchr(file, L'\\')) ? base + 1 : file;
#ifndef SG_MUTANT_NOINNOVERYSILENT
        if (!StrCmpNIW(base, L"unins", 5) && lstrlenW(base) == 12 && !StrCmpIW(base + 8, L".exe") &&
            iswdigit(base[5]) && iswdigit(base[6]) && iswdigit(base[7]) && !StrStrIW(args, L"/VERYSILENT") &&
            lstrlenW(cmd) + 48 < cch) {
            if ((w = StrStrIW(cmd, L" /SILENT")) && (!w[8] || w[8] == L' ')) {
                memmove(w + 12, w + 8, (lstrlenW(w + 8) + 1) * sizeof(WCHAR));
                memcpy(w, L" /VERYSILENT", 12 * sizeof(WCHAR));
            } else if (!quiet || !args[0])
                add_switch(cmd, cch, L"/VERYSILENT");
            if (StrStrIW(cmd, L"/VERYSILENT")) {
                if (!StrStrIW(cmd, L"/SUPPRESSMSGBOXES")) add_switch(cmd, cch, L"/SUPPRESSMSGBOXES");
                if (!StrStrIW(cmd, L"/NORESTART")) add_switch(cmd, cch, L"/NORESTART");
            }
        }
#endif
    }
    return cmd[0] != 0;
}

/* "C:\Program Files\X\unins000.exe" /S -> the program and its arguments (an
 * unquoted path with spaces runs to its .exe) */
static void split_command(const WCHAR *cmd, WCHAR *file, WCHAR *args, int cch)
{
    const WCHAR *end, *exe;
    while (*cmd == L' ') cmd++;
    if (*cmd == L'"' && (end = wcschr(cmd + 1, L'"'))) {
        lstrcpynW(file, cmd + 1, min(cch, (int)(end - cmd)));
        end++;
    } else if ((exe = StrStrIW(cmd, L".exe")) && (exe[4] == 0 || exe[4] == L' ')) {
        lstrcpynW(file, cmd, min(cch, (int)(exe + 4 - cmd) + 1));
        end = exe + 4;
    } else {
        end = cmd + wcscspn(cmd, L" ");
        lstrcpynW(file, cmd, min(cch, (int)(end - cmd) + 1));
    }
    while (*end == L' ') end++;
    lstrcpynW(args, end, cch);
}

/* a runtime (Source type cab-dll: one DLL into the system folder, the
 * Visual Basic 6 runtime): no program to open, removed as an administrator */
BOOL app_is_runtime(const app_t *a)
{
    return a->method == SRC_PIN && !lstrcmpiW(a->pin_type, L"cab-dll");
}

/* is anything the uninstaller started still running? Opera's (and other
 * launchers') uninstaller exits at once and leaves its window to a child: the
 * store gave up after three minutes and said "was not removed" while the
 * person was still answering it. tree[] holds the process and every
 * descendant seen so far. */
static BOOL tree_alive(DWORD *tree, int *n, int max, const FILETIME *since)
{
    PROCESSENTRY32W pe = { sizeof(pe) };
    BOOL alive = FALSE, grew;
    HANDLE snap;
    int i;
#ifdef SG_MUTANT_NOTREE
    return FALSE;
#endif
    if ((snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)) == INVALID_HANDLE_VALUE) return FALSE;
    do {    /* children first seen now, and theirs */
        grew = FALSE;
        if (Process32FirstW(snap, &pe)) do {
            BOOL known = FALSE, parent = FALSE;
            for (i = 0; i < *n; i++) {
                if (tree[i] == pe.th32ProcessID) known = TRUE;
                if (tree[i] == pe.th32ParentProcessID) parent = TRUE;
            }
            if (!known && !parent && GetEnvironmentVariableW(L"SG_STORE_FAKE_CHILD", NULL, 0)) {
                WCHAR v[16];
                GetEnvironmentVariableW(L"SG_STORE_FAKE_CHILD", v, ARRAYSIZE(v));
                parent = (DWORD)_wtoi(v) == pe.th32ProcessID;
            }
            /* born before the tree started: another program, whose parent's id was reused (pkg_born_since) */
            if (!known && parent && *n < max && pkg_born_since(pe.th32ProcessID, since)) { tree[(*n)++] = pe.th32ProcessID; grew = TRUE; }
        } while (Process32NextW(snap, &pe));
    } while (grew);
    if (Process32FirstW(snap, &pe)) do {
        for (i = 1; i < *n; i++) if (tree[i] == pe.th32ProcessID) alive = TRUE;
    } while (!alive && Process32NextW(snap, &pe));
    CloseHandle(snap);
    return alive;
}

/* the entry's uninstaller is not there at all (Scribus 1.6.6 on qa5: an
 * earlier uninstall stopped half way and took uninst.exe with it): the store
 * said "could not be started (error 2)" and the app stayed installed for
 * good. As Programs and Features does, the person is asked whether to take
 * it off the list (app_forget). */
static BOOL uninstaller_gone(const WCHAR *file)
{
    DWORD e = GetLastError();
#ifdef SG_MUTANT_NOFORGET
    return FALSE;
#endif
    return (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) && wcschr(file, L'\\') &&
           GetFileAttributesW(file) == INVALID_FILE_ATTRIBUTES;
}

/* take an app whose uninstaller is gone off the list: its Uninstall entry
 * goes (the person's own at once; the machine's as an administrator, by
 * reg.exe). Nothing else is touched. */
int app_forget(app_t *a, WCHAR *err, int cch)
{
    WCHAR cmd[2048], file[MAX_PATH], args[2048], entry[512], params[600];
    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    HKEY root = NULL;
    LSTATUS st;
    err[0] = 0;
    if (!uninstall_command(a->detect_name, a->uninstall_args, cmd, ARRAYSIZE(cmd), &root, entry, ARRAYSIZE(entry)) || !root) {
        lstrcpynW(err, L"It is not on the list.", cch);
        return 1;
    }
    split_command(cmd, file, args, MAX_PATH);
    if (GetFileAttributesW(file) != INVALID_FILE_ATTRIBUTES) {   /* its uninstaller is there after all */
        lstrcpynW(err, L"Its uninstaller is on this computer: uninstall it instead.", cch);
        return 1;
    }
    st = RegDeleteTreeW(root, entry);
    if (st == ERROR_SUCCESS) RegDeleteKeyW(root, entry);
    if (st != ERROR_SUCCESS && root == HKEY_LOCAL_MACHINE) {
        DWORD code = 1;
        swprintf(params, ARRAYSIZE(params), L"delete \"HKLM\\%ls\" /f /reg:64", entry);
        sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
        sei.lpVerb = L"runas";
        sei.lpFile = L"reg.exe";
        sei.lpParameters = params;
        sei.nShow = SW_HIDE;
        if (!ShellExecuteExW(&sei) || !sei.hProcess) {
            lstrcpynW(err, GetLastError() == ERROR_CANCELLED ? L"It was not taken off the list: an administrator's consent was not given."
                                                             : L"It could not be taken off the list.", cch);
            return 1;
        }
        WaitForSingleObject(sei.hProcess, 60000);
        GetExitCodeProcess(sei.hProcess, &code);
        CloseHandle(sei.hProcess);
    }
    app_detect(a);
    if (find_installed(a->detect_name, cmd, ARRAYSIZE(cmd))) {
        lstrcpynW(err, L"It could not be taken off the list.", cch);
        return 1;
    }
    return 0;
}

/* ---- the app is still running ------------------------------------------------------------------
 *
 * Dropbox, running in the person's session when its uninstaller (as an
 * administrator) ran: its "/KillEveryone" did not close it, its files were in
 * use, and 510 MB stayed in Program Files (x86)\Dropbox until a restart --
 * the store said "Uninstalled". Before an uninstaller runs, the store closes
 * the person's own programs that run from the app's folder: asked first
 * (WM_CLOSE), ended after five seconds. The folder is the entry's
 * InstallLocation, else its DisplayIcon's or its uninstaller's; never a
 * system or shared folder, nor one holding them. */

/* a folder of the app's own: not the system's, not a shared one (Program
 * Files, Common Files, a profile, AppData) nor one of their parents */
static BOOL own_folder(const WCHAR *dir)
{
    static const KNOWNFOLDERID *const shared[] = {
        &FOLDERID_Windows, &FOLDERID_ProgramFiles, &FOLDERID_ProgramFilesX86, &FOLDERID_ProgramFilesCommon,
        &FOLDERID_ProgramFilesCommonX86, &FOLDERID_ProgramData, &FOLDERID_Profile, &FOLDERID_LocalAppData,
        &FOLDERID_RoamingAppData, &FOLDERID_UserProgramFiles, &FOLDERID_Desktop, &FOLDERID_Documents,
        &FOLDERID_Downloads, &FOLDERID_UserProfiles, &FOLDERID_Public,
    };
    const WCHAR *last;
    unsigned i;
    int n = lstrlenW(dir), depth = 0;
    if (n < 4 || dir[1] != L':' || dir[2] != L'\\') return FALSE;
    for (i = 3; i < (unsigned)n; i++) if (dir[i] == L'\\' && dir[i - 1] != L'\\') depth++;
    if (depth < 1) return FALSE;                     /* C:\X: too wide */
    last = wcsrchr(dir, L'\\') + 1;
    if (!lstrcmpiW(last, L"Microsoft") || !lstrcmpiW(last, L"Common Files")) return FALSE;
    for (i = 0; i < ARRAYSIZE(shared); i++) {
        WCHAR *k = NULL;
        int kn;
        if (FAILED(SHGetKnownFolderPath(shared[i], 0, NULL, &k)) || !k) continue;
        kn = lstrlenW(k);
        /* it is that folder, holds it, or (the system's) lies in it */
        if ((kn >= n && !_wcsnicmp(k, dir, n) && (k[n] == 0 || k[n] == L'\\')) ||
            (shared[i] == &FOLDERID_Windows && !_wcsnicmp(dir, k, kn) && (dir[kn] == 0 || dir[kn] == L'\\'))) {
            CoTaskMemFree(k);
            return FALSE;
        }
        CoTaskMemFree(k);
    }
    return TRUE;
}

static BOOL CALLBACK close_one(HWND w, LPARAM lp)
{
    const DWORD *pids = (const DWORD *)lp;
    DWORD pid = 0;
    int i;
    GetWindowThreadProcessId(w, &pid);
    for (i = 1; i <= (int)pids[0]; i++)
        if (pids[i] == pid && IsWindowVisible(w) && !GetWindow(w, GW_OWNER)) PostMessageW(w, WM_CLOSE, 0, 0);
    return TRUE;
}

/* close what runs from dir (the person's own: what the store may open) */
static void close_running(const WCHAR *dir)
{
    PROCESSENTRY32W pe = { sizeof(pe) };
    HANDLE snap, procs[64];
    DWORD pids[65], self = GetCurrentProcessId(), start;
    int n = 0, i, dn = lstrlenW(dir);
#ifdef SG_MUTANT_NOCLOSEAPP
    return;
#endif
    if (!own_folder(dir)) return;
    if ((snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)) == INVALID_HANDLE_VALUE) return;
    if (Process32FirstW(snap, &pe)) do {
        WCHAR img[MAX_PATH];
        DWORD cch = MAX_PATH;
        HANDLE h;
        if (pe.th32ProcessID == self || n >= (int)ARRAYSIZE(procs)) continue;
        if (!(h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID))) continue;
        if (QueryFullProcessImageNameW(h, 0, img, &cch) && cch > (DWORD)dn && !_wcsnicmp(img, dir, dn) && img[dn] == L'\\') {
            procs[n] = h;
            pids[++n] = pe.th32ProcessID;
        } else CloseHandle(h);
    } while (Process32NextW(snap, &pe));
    CloseHandle(snap);
    if (!n) return;
    pids[0] = n;
    EnumWindows(close_one, (LPARAM)pids);
    for (start = GetTickCount(), i = 0; i < n; i++) {
        DWORD left = GetTickCount() - start < 5000 ? 5000 - (GetTickCount() - start) : 0;
        if (WaitForSingleObject(procs[i], left) == WAIT_TIMEOUT) TerminateProcess(procs[i], 1);
    }
    for (i = 0; i < n; i++) { WaitForSingleObject(procs[i], 3000); CloseHandle(procs[i]); }
}

/* the app's folder, from its entry (root\entry): InstallLocation, else the
 * folder of DisplayIcon, else of its uninstaller (file) */
static void app_folder(HKEY root, const WCHAR *entry, const WCHAR *file, WCHAR *dir, int cch)
{
    WCHAR v[MAX_PATH], *p;
    HKEY key;
    dir[0] = 0;
    if (!RegOpenKeyExW(root, entry, 0, KEY_READ, &key)) {
        DWORD cb = sizeof(v);
        if (!RegGetValueW(key, NULL, L"InstallLocation", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, NULL, v, &cb) && v[0])
            lstrcpynW(dir, v, cch);
        cb = sizeof(v);
        if (!dir[0] && !RegGetValueW(key, NULL, L"DisplayIcon", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, NULL, v, &cb) && v[0]) {
            if ((p = wcsrchr(v, L','))) *p = 0;                    /* "x.exe,0" */
            p = v + (v[0] == L'"');
            if (p[lstrlenW(p) - 1] == L'"') p[lstrlenW(p) - 1] = 0;
            lstrcpynW(dir, p, cch);
            if ((p = wcsrchr(dir, L'\\'))) *p = 0;
        }
        RegCloseKey(key);
    }
    if (!dir[0] && file[0]) {
        lstrcpynW(dir, file, cch);
        if ((p = wcsrchr(dir, L'\\'))) *p = 0; else dir[0] = 0;
    }
    while ((p = dir + lstrlenW(dir) - 1) >= dir + 3 && *p == L'\\') *p = 0;   /* "C:\X\" */
}

/* the program in the app's own folder: one named as the app (AIMP.exe), else
 * the only program there that is not its uninstaller or setup */
static BOOL folder_program(const app_t *a, WCHAR *out, int cch)
{
    WCHAR cmd[2048], entry[512], file[MAX_PATH], args[2048], dir[MAX_PATH], pat[MAX_PATH], base[MAX_PATH], only[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HKEY root = NULL;
    HANDLE h;
    int programs = 0, best_len = 0;
    out[0] = only[0] = 0;
    if (!uninstall_command(a->detect_name, a->uninstall_args, cmd, ARRAYSIZE(cmd), &root, entry, ARRAYSIZE(entry)) || !root)
        return FALSE;
    split_command(cmd, file, args, MAX_PATH);
    app_folder(root, entry, file, dir, ARRAYSIZE(dir));
    if (!dir[0] || !own_folder(dir) || lstrlenW(dir) + 8 >= MAX_PATH) return FALSE;
    swprintf(pat, MAX_PATH, L"%ls\\*.exe", dir);
    if ((h = FindFirstFileW(pat, &fd)) == INVALID_HANDLE_VALUE) return FALSE;
    do {
        int n = lstrlenW(fd.cFileName);
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || n < 5 || lstrlenW(dir) + n + 2 >= MAX_PATH) continue;
        lstrcpynW(base, fd.cFileName, n - 3);
        if (not_the_program(a, base)) continue;
        programs++;
        /* the best-named: "GOG Galaxy.exe" before "GOG Galaxy Notifications Renderer.exe" */
        if ((!best_len || n < best_len) && (name_matches(base, a->detect_name) || name_matches(base, a->name))) {
            swprintf(out, cch, L"%ls\\%ls", dir, fd.cFileName);
            best_len = n;
        }
        if (!only[0]) swprintf(only, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (!out[0] && programs == 1) lstrcpynW(out, only, cch);
    return out[0] != 0;
}

/* still listed, under another part's entry (not the one whose uninstaller
 * ran)? DYMO Connect 1.6: an NSIS wrapper's entry (Uninstall.exe) and its
 * MSI's, both "DYMO Connect"; the wrapper's uninstaller took itself away and
 * left the MSI, and the store said "not removed" after three minutes.
 * The entry, not its command: the command read again differs while the same
 * uninstaller is still at work -- Emacs's NSIS uninstaller deletes itself
 * first, so no /S was added, the store ran it again, found it gone and said
 * "Taken off the list" (qa4, release 648; Kodi's the same). */
static BOOL another_part(const app_t *a, const WCHAR *cmd, const WCHAR *entry)
{
    WCHAR now[2048], other[512];
    HKEY root = NULL;
#ifdef SG_MUTANT_NOPARTS
    return FALSE;
#endif
    if (!uninstall_command(a->detect_name, a->uninstall_args, now, ARRAYSIZE(now), &root, other, ARRAYSIZE(other)))
        return FALSE;
#ifdef SG_MUTANT_PARTBYCMD
    (void)entry;
    return lstrcmpiW(now, cmd) != 0;
#else
    if (!entry[0]) return lstrcmpiW(now, cmd) != 0;
    return lstrcmpiW(other, entry) != 0;
#endif
}

/* ---- shortcuts left to nothing ------------------------------------------------------------------------
 *
 * An uninstalled app's shortcuts that point into its folder, now gone, are
 * taken away: the person's Desktop and Start menu (and the machine's, where
 * the store may). GeoGebra (Squirrel) makes its own "GeoGebra Classic"
 * shortcuts in its install hook and its uninstall hook leaves them; Squirrel
 * takes away only the ones it names itself ("GeoGebra"), so both stayed,
 * pointing at a deleted Update.exe. Only a shortcut whose program was in the
 * app's own folder and is no longer there; a Start-menu folder left empty
 * goes too. The folder's last files can go a moment after the entry
 * (Squirrel's Update.exe): up to ten seconds are given. */
static BOOL link_target(IShellLinkW *link, const WCHAR *lnk, WCHAR *target, int cch)
{
    IPersistFile *file;
    WCHAR raw[MAX_PATH];
    BOOL ok = FALSE;
    target[0] = 0;
    if (FAILED(link->lpVtbl->QueryInterface(link, &IID_IPersistFile, (void **)&file))) return FALSE;
    if (SUCCEEDED(file->lpVtbl->Load(file, lnk, STGM_READ)) &&
        SUCCEEDED(link->lpVtbl->GetPath(link, raw, MAX_PATH, NULL, SLGP_RAWPATH)) && raw[0])
        ok = ExpandEnvironmentStringsW(raw, target, cch) > 0 && target[0];
    file->lpVtbl->Release(file);
    return ok;
}

/* drop dir's dead shortcuts in folder (and its subfolders, depth levels down); *waited: ms spent */
static void drop_dead_in(IShellLinkW *link, const WCHAR *folder, const WCHAR *dir, int depth, DWORD *waited)
{
    WCHAR pat[MAX_PATH], path[MAX_PATH], target[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    int dn = lstrlenW(dir);
    if (lstrlenW(folder) + 3 >= MAX_PATH) return;
    swprintf(pat, MAX_PATH, L"%ls\\*", folder);
    if ((h = FindFirstFileW(pat, &fd)) == INVALID_HANDLE_VALUE) return;
    do {
        int n = lstrlenW(fd.cFileName);
        if (fd.cFileName[0] == L'.' || lstrlenW(folder) + n + 2 >= MAX_PATH) continue;
        swprintf(path, MAX_PATH, L"%ls\\%ls", folder, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth > 0) {
                drop_dead_in(link, path, dir, depth - 1, waited);
                RemoveDirectoryW(path);   /* only when that left it empty */
            }
            continue;
        }
        if (n < 5 || lstrcmpiW(fd.cFileName + n - 4, L".lnk")) continue;
        if (!link_target(link, path, target, MAX_PATH)) continue;
        if (lstrlenW(target) <= dn || _wcsnicmp(target, dir, dn) || target[dn] != L'\\') continue;
        while (GetFileAttributesW(target) != INVALID_FILE_ATTRIBUTES && *waited < 10000) { Sleep(500); *waited += 500; }
        if (GetFileAttributesW(target) != INVALID_FILE_ATTRIBUTES) continue;   /* still there: not dead */
        DeleteFileW(path);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void drop_dead_shortcuts(const WCHAR *dir)
{
    static const struct { int csidl, depth; } places[] = {
        { CSIDL_DESKTOPDIRECTORY, 0 }, { CSIDL_PROGRAMS, 2 },
        { CSIDL_COMMON_DESKTOPDIRECTORY, 0 }, { CSIDL_COMMON_PROGRAMS, 2 },
    };
    WCHAR folder[MAX_PATH];
    IShellLinkW *link;
    HRESULT init;
    DWORD waited = 0;
    unsigned i;
#ifdef SG_MUTANT_KEEPDEADLINKS
    return;
#endif
    if (!dir[0] || !own_folder(dir)) return;
    init = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&link))) {
        for (i = 0; i < ARRAYSIZE(places); i++)
            if (SUCCEEDED(SHGetFolderPathW(NULL, places[i].csidl, NULL, 0, folder)))
                drop_dead_in(link, folder, dir, places[i].depth, &waited);
        link->lpVtbl->Release(link);
    }
    if (SUCCEEDED(init)) CoUninitialize();
}

#define UNINSTALL_NEXT 4   /* uninstall_once: removed one part; another is left */

/* The store's cleanup inside the elevated step (David 2026-11-23, option a): an uninstaller that
 * runs as an administrator is run by an elevated copy of the store,
 *
 *   sg-store64.exe --elevated-uninstall-run "DIR" "UNINSTALLER" ARGS...
 *
 * which runs it, waits for it and what it started, and then drops the dead shortcuts into DIR --
 * the all-users Start menu's too, which the store as the person cannot delete. Claws Mail's
 * uninstaller removes Program Files\Claws Mail and leaves Claws-Mail.lnk in ProgramData's Start
 * menu (as on Windows), and the store's sweep after it was denied. One consent covers both; the
 * prompt names the uninstaller, as its arguments. */
static void drop_dead_shortcuts(const WCHAR *dir);

/* past the next argument of a command line (blanks, then a quoted or plain word, then blanks) */
static const WCHAR *skip_arg(const WCHAR *p)
{
    while (*p == L' ' || *p == L'\t') p++;
    if (*p == L'"') { for (p++; *p && *p != L'"'; p++); if (*p) p++; }
    else while (*p && *p != L' ' && *p != L'\t') p++;
    while (*p == L' ' || *p == L'\t') p++;
    return p;
}

static void unquote(const WCHAR *from, const WCHAR *to, WCHAR *out, int cch)
{
    while (to > from && (to[-1] == L' ' || to[-1] == L'\t')) to--;
    if (*from == L'"') from++;
    if (to > from && to[-1] == L'"') to--;
    lstrcpynW(out, from, min(cch, (int)(to - from) + 1));
}

/* the elevated copy's part: cmdline is its whole command line (the program, the switch, DIR,
 * UNINSTALLER, then the uninstaller's arguments exactly as written). Returns the uninstaller's exit
 * code; SYS_FAILED (with nothing run) on a malformed request. */
int app_uninstall_run_elevated(const WCHAR *cmdline)
{
    const WCHAR *p = skip_arg(skip_arg(cmdline)), *q, *args;
    WCHAR dir[MAX_PATH], file[MAX_PATH], v[16];
    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    DWORD tree[64], code = SYS_FAILED, start, grace = 180000;
    FILETIME since;
    int ntree = 0;

    q = skip_arg(p);
    unquote(p, q, dir, ARRAYSIZE(dir));
    args = skip_arg(q);
    unquote(q, args, file, ARRAYSIZE(file));
    if (!file[0]) return SYS_FAILED;
    pkg_tree_start(&since);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    sei.lpFile = file;
    sei.lpParameters = args[0] ? args : NULL;
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei) || !sei.hProcess) return SYS_FAILED;
    tree[ntree++] = GetProcessId(sei.hProcess);
    while (WaitForSingleObject(sei.hProcess, 500) == WAIT_TIMEOUT) tree_alive(tree, &ntree, ARRAYSIZE(tree), &since);
    GetExitCodeProcess(sei.hProcess, &code);
    CloseHandle(sei.hProcess);
    /* an NSIS uninstaller's copy in %TEMP% (Au_.exe) deletes the shortcuts after its entry */
    if (GetEnvironmentVariableW(L"SG_STORE_UNINSTALL_GRACE", v, ARRAYSIZE(v))) grace = _wtoi(v);
    for (start = GetTickCount(); tree_alive(tree, &ntree, ARRAYSIZE(tree), &since) && GetTickCount() - start < grace;)
        Sleep(500);
#ifndef SG_MUTANT_ELEVATED_NOSWEEP
    if (dir[0]) drop_dead_shortcuts(dir);
#endif
    return (int)code;
}

/* An uninstaller of the machine's (its entry in HKLM) that the person cannot
 * change: run as an administrator from the start. NVDA's (NSIS, asInvoker)
 * never asks; run as the person it copied itself to %TEMP%, could delete
 * nothing in Program Files, ended with 0, and the store said "NVDA was not
 * removed" three minutes later. On Windows an administrator's uninstall from
 * Settings would ask; one the person can change (a per-user folder) runs as
 * them, as before. */
static BOOL uninstaller_needs_admin(HKEY root, const WCHAR *file)
{
    HANDLE h;
#ifdef SG_MUTANT_NOMACHINEELEVATE
    return FALSE;
#endif
    WCHAR full[MAX_PATH];
    if (root != HKEY_LOCAL_MACHINE) return FALSE;
#ifndef SG_MUTANT_NOMSIELEVATE
    /* the machine's Windows Installer product ("MsiExec.exe /X{...}"): only an
     * administrator removes it, and Programs and Features asks first. The
     * test below looked for "MsiExec.exe" in the store's own folder, found
     * nothing and ran it as the person: Blender stayed, "its uninstaller
     * stopped with 1627" (qa4, release 620). */
    if (!lstrcmpiW(PathFindFileNameW(file), L"msiexec.exe") || !lstrcmpiW(PathFindFileNameW(file), L"msiexec")) return TRUE;
#endif
    /* a bare name is the program on the search path */
    if (!wcschr(file, L'\\') && SearchPathW(NULL, file, L".exe", MAX_PATH, full, NULL)) file = full;
    h = CreateFileW(file, FILE_WRITE_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); return FALSE; }
    return GetLastError() == ERROR_ACCESS_DENIED;
}

/* Does starting the machine's uninstaller need an administrator (its manifest asks for one, or it is
 * taken for an installer: wine-sg 0259, 9000)? CreateProcess says so with ERROR_ELEVATION_REQUIRED and
 * starts nothing, as on Windows; ShellExecuteEx would go on to ask for consent by itself, before the
 * store could make the elevated step its own (app_uninstall_run_elevated). Started suspended and
 * stopped again when it needs none: none of its code runs. */
static BOOL uninstaller_asks(HKEY root, const WCHAR *file)
{
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    WCHAR cmd[MAX_PATH + 4], full[MAX_PATH];
    if (root != HKEY_LOCAL_MACHINE) return FALSE;
    if (!wcschr(file, L'\\') && SearchPathW(NULL, file, L".exe", MAX_PATH, full, NULL)) file = full;
    swprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\"", file);
    if (CreateProcessW(file, cmd, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, NULL, &si, &pi)) {
        TerminateProcess(pi.hProcess, 0);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return FALSE;
    }
    return GetLastError() == ERROR_ELEVATION_REQUIRED;
}

/* the store's own entry (register_installed): the person's (HKCU), for a
 * program its installer may have put in a machine folder as an administrator */
static BOOL store_record(HKEY root, const WCHAR *entry)
{
    DWORD v = 0, cb = sizeof(v);
    if (root != HKEY_CURRENT_USER) return FALSE;
    return !RegGetValueW(root, entry, L"SgStoreEntry", RRF_RT_REG_DWORD, NULL, &v, &cb) && v;
}

/* one uninstaller (the first entry named like the app): ran is the
 * command it ran */
static int uninstall_once(app_t *a, WCHAR *err, int cch, WCHAR *ran, int rcch)
{
    DWORD tree[64], grace = 180000;
    FILETIME since;
    int ntree = 0;
    WCHAR cmd[2048], file[MAX_PATH], args[2048], ver[64], entry[512], dir[MAX_PATH] = L"";
    WCHAR self[MAX_PATH], wrapped[2048 + 2 * MAX_PATH + 64];
    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    HKEY root = NULL;
    DWORD code = 0, start, gone_since = 0, gone_wait = 20000, tick;
    BOOL left_up = FALSE;
    int attempt;
    err[0] = 0;
    if (!uninstall_command(a->detect_name, a->uninstall_args, cmd, ARRAYSIZE(cmd), &root, entry, ARRAYSIZE(entry))) {
        swprintf(err, cch, L"%ls has no uninstaller. Remove it in Settings > Apps.", a->name);
        return 1;
    }
    lstrcpynW(ran, cmd, rcch);
    split_command(cmd, file, args, MAX_PATH);
    if (root) {
        app_folder(root, entry, file, dir, ARRAYSIZE(dir));
        if (dir[0]) close_running(dir);
    }
    /* a runtime the store put in the system folder: only an administrator
     * can take it out (its uninstaller is cmd, which never asks) */
    pkg_tree_start(&since);
    /* the store's record of a program in the machine's Program Files
     * (DOSBox 0.74-3, installed as an administrator, wrote no entry): its
     * uninstaller is the machine's, the record only the person's. Run as them
     * it deleted nothing and "DOSBox was not removed" (qa4, release 601) */
#ifndef SG_MUTANT_RECORDASUSER
    if (store_record(root, entry)) root = HKEY_LOCAL_MACHINE;
#endif
#ifndef SG_MUTANT_NOUNINVOKER
    /* the person's own entry (HKCU): its uninstaller runs as them, whatever
     * its manifest asks (wine-sg 5958). Kdenlive's NSIS uninstaller asks for
     * the highest level; elevated it was sgsystem, found nothing of bob's and
     * the store said "Kdenlive was not removed". */
    if (root == HKEY_CURRENT_USER) SetEnvironmentVariableW(L"__COMPAT_LAYER", L"RunAsInvoker");
#endif
    attempt = app_is_runtime(a) || uninstaller_needs_admin(root, file) ? 1 : 0;
#ifndef SG_MUTANT_SWEEP_UNELEVATED
    /* one that will ask anyway: the store's elevated step from the start (its sweep goes with it) */
    if (!attempt && dir[0] && own_folder(dir) && uninstaller_asks(root, file)) attempt = 1;
#endif
    for (; attempt < 2; attempt++) {
        sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
        sei.lpVerb = attempt ? L"runas" : NULL;
        sei.lpFile = file;
        sei.lpParameters = args[0] ? args : NULL;
#ifndef SG_MUTANT_SWEEP_UNELEVATED
        /* elevated: by an elevated copy of the store, which then drops the dead shortcuts as an
         * administrator (app_uninstall_run_elevated) */
        if (attempt && dir[0] && own_folder(dir) && !wcschr(dir, L'"') && !wcschr(file, L'"') &&
            lstrlenW(dir) + lstrlenW(file) + lstrlenW(args) + 64 < ARRAYSIZE(wrapped)) {
            GetModuleFileNameW(NULL, self, MAX_PATH);
            swprintf(wrapped, ARRAYSIZE(wrapped), L"--elevated-uninstall-run \"%ls\" \"%ls\"%ls%ls",
                     dir, file, args[0] ? L" " : L"", args);
            sei.lpFile = self;
            sei.lpParameters = wrapped;
        }
#endif
        sei.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&sei)) break;
        if (GetLastError() != ERROR_ELEVATION_REQUIRED && GetLastError() != ERROR_ACCESS_DENIED) break;
    }
    SetEnvironmentVariableW(L"__COMPAT_LAYER", NULL);
    if (!sei.hProcess) {
        if (GetLastError() == ERROR_CANCELLED)   /* the consent prompt said no, or went unanswered */
            swprintf(err, cch, L"%ls was not removed: an administrator's consent was not given.", a->name);
        else if (uninstaller_gone(file)) {
            swprintf(err, cch, L"%ls's uninstaller is not on this computer: it may have been uninstalled already.", a->name);
            return UNINSTALL_GONE;
        }
        else swprintf(err, cch, L"%ls's uninstaller could not be started (error %lu).", a->name, GetLastError());
        return 1;
    }
    a->ran_elevated = attempt != 0;
    tree[ntree++] = GetProcessId(sei.hProcess);
    /* its entry gone and the uninstaller still up some time later: its last
     * message (CutePDF's "has been removed from your system ... restart"),
     * waiting for OK -- the store said "Uninstalling..." for 20 minutes. The
     * message is the person's to close. SG_STORE_UNINSTALL_GONE_WAIT (ms): the
     * gate's shorter wait. */
    if (GetEnvironmentVariableW(L"SG_STORE_UNINSTALL_GONE_WAIT", ver, ARRAYSIZE(ver))) gone_wait = _wtoi(ver);
    for (tick = 0; WaitForSingleObject(sei.hProcess, 500) == WAIT_TIMEOUT; tick++) {
        tree_alive(tree, &ntree, ARRAYSIZE(tree), &since);
#ifndef SG_MUTANT_WAITLASTMESSAGE
        if (tick % 4) continue;
        if (find_installed(a->detect_name, ver, ARRAYSIZE(ver))) gone_since = 0;
        else if (!gone_since) gone_since = GetTickCount() | 1;
        else if (GetTickCount() - gone_since >= gone_wait) { left_up = TRUE; break; }
#endif
    }
    GetExitCodeProcess(sei.hProcess, &code);
    CloseHandle(sei.hProcess);
    /* its entry goes when it is gone; a self-copying uninstaller, or one whose
     * window is a child's, is still at it. SG_STORE_UNINSTALL_GRACE (ms): the
     * gate's shorter wait after the last of them */
    if (GetEnvironmentVariableW(L"SG_STORE_UNINSTALL_GRACE", ver, ARRAYSIZE(ver))) grace = _wtoi(ver);
    for (start = GetTickCount(); (unregister_gone(a), find_installed(a->detect_name, ver, ARRAYSIZE(ver)));) {
        BOOL alive = tree_alive(tree, &ntree, ARRAYSIZE(tree), &since);
        if (alive) start = GetTickCount();                  /* 3 minutes after the last of them */
        else if (another_part(a, cmd, entry) || GetTickCount() - start >= grace) break;   /* its part is gone */
        Sleep(1000);
    }
#ifndef SG_MUTANT_NOAFTERWAIT
    /* (not for one left up at its last message: that is all that is left) */
    /* its entry is gone, but an NSIS uninstaller deletes that before its
     * Start-menu shortcuts: its copy in %TEMP% (Au_.exe) still works. The
     * store stopped watching and the elevated session's end took Au_ with it:
     * Wireshark.lnk and the IrfanView, Mp3tag, Zoom and DYMO folders stayed
     * in the all-users Start menu (qa4). Wait for the rest of it too. */
    if (!left_up && !find_installed(a->detect_name, ver, ARRAYSIZE(ver)))
        for (start = GetTickCount(); tree_alive(tree, &ntree, ARRAYSIZE(tree), &since) &&
                                     GetTickCount() - start < grace;) Sleep(500);
#endif
    if (find_installed(a->detect_name, ver, ARRAYSIZE(ver))) {
        if (another_part(a, cmd, entry)) return UNINSTALL_NEXT;
        swprintf(err, cch, code ? L"%ls was not removed (its uninstaller stopped with %lu)." : L"%ls was not removed.", a->name, code);
        return 1;
    }
    drop_dead_shortcuts(dir);
    return 0;
}

/* the app's uninstaller -- and, where it leaves another part listed under
 * the app's name (an MSI under its wrapper), that part's, up to three */
static int uninstall_rounds(app_t *a, WCHAR *err, int cch)
{
    WCHAR ran[2048];
    int round, rc = 1;
    for (round = 0; round < 3; round++)
        if ((rc = uninstall_once(a, err, cch, ran, ARRAYSIZE(ran))) != UNINSTALL_NEXT) {
            if (!rc) forget_start_shortcut(a);
            return rc;
        }
    swprintf(err, cch, L"%ls was not removed.", a->name);
    return 1;
}

int app_uninstall(app_t *a, WCHAR *err, int cch)
{
    err[0] = 0;
    if (a->method == SRC_LINUX_APT || a->method == SRC_OURS_APT) return sys_remove_apt(a, err, cch);
#ifndef SG_MUTANT_NOMSIX
    /* a package alone: RemovePackageAsync, for the person. One its own installer put in for the
     * machine (eM Client's "Updater" MSI, run as SYSTEM) has that installer's Uninstall entry,
     * whose uninstaller leaves the package: one elevated copy of the store runs that uninstaller
     * and then takes the package away for everyone -- one consent */
    if (a->package_family[0]) {
        WCHAR v[64], args[64];
        int code;
#ifndef SG_MUTANT_PKGFIRST
        if (!a->detect_name[0] || !find_installed(a->detect_name, v, ARRAYSIZE(v)))
#else
        (void)v;
#endif
            return msix_remove(a->package_family, a->name, err, cch);
        swprintf(args, ARRAYSIZE(args), L"--elevated-uninstall %ls", a->ord);
        if ((code = sys_elevate_wait(args)) == SYS_DENIED) {
            swprintf(err, cch, L"%ls was not removed: an administrator's consent was not given.", a->name);
            return 1;
        }
        if (code) { swprintf(err, cch, L"%ls was not removed.", a->name); return 1; }
        forget_start_shortcut(a);
        return 0;
    }
#endif
    return uninstall_rounds(a, err, cch);
}

/* the elevated copy's part (--elevated-uninstall): the installer's uninstaller, then the package */
int app_uninstall_wrapped(app_t *a, WCHAR *err, int cch)
{
    int rc = uninstall_rounds(a, err, cch);
#ifndef SG_MUTANT_WRAPPEDLEAVE
    if (!rc) rc = msix_remove_machine(a->package_family, a->name, err, cch);
#endif
    return rc;
}
