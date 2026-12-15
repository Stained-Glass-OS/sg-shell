/* sg-taskmgr -- what the machine is doing: processes, CPU, memory, network.
 *
 * One sample a refresh. The process list is NtQuerySystemInformation's
 * (under Wine, every Windows process on this machine's wineserver -- the
 * Linux processes beneath them are not Windows processes and are not
 * listed); CPU and memory for the whole machine are GetSystemTimes' and
 * GlobalMemoryStatusEx's, which Wine answers from /proc, so the Performance
 * page is the real machine's. What does not change while a process lives
 * (its path, description, user, architecture, icon) is looked up once.
 *
 * The machine's Linux processes are listed too (David 2026-10-03: the CPU
 * total said 14% and no process came near it), read from /proc through Z:
 * at each refresh: every process that is not a Windows one (whose command
 * line is a Windows path), and the kernel's own threads as one row.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <winsock2.h>
#include <ws2ipdef.h>
#include "taskmgr.h"
#include <netioapi.h>
#include <iphlpapi.h>

/* SYSTEM_PROCESS_INFORMATION as Windows lays it out (winternl.h's is partial) */
typedef struct
{
    ULONG NextEntryOffset;
    ULONG NumberOfThreads;
    LARGE_INTEGER WorkingSetPrivateSize;
    ULONG HardFaultCount;
    ULONG NumberOfThreadsHighWatermark;
    ULONGLONG CycleTime;
    LARGE_INTEGER CreateTime, UserTime, KernelTime;
    UNICODE_STRING ImageName;
    LONG BasePriority;
    HANDLE UniqueProcessId, InheritedFromUniqueProcessId;
    ULONG HandleCount, SessionId;
    ULONG_PTR UniqueProcessKey;
    SIZE_T PeakVirtualSize, VirtualSize;
    ULONG PageFaultCount;
    SIZE_T PeakWorkingSetSize, WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage, QuotaPagedPoolUsage, QuotaPeakNonPagedPoolUsage, QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage, PeakPagefileUsage, PrivatePageCount;
    LARGE_INTEGER ReadOperationCount, WriteOperationCount, OtherOperationCount;
    LARGE_INTEGER ReadTransferCount, WriteTransferCount, OtherTransferCount;
} SG_SPI;

proc_t *g_procs;
int g_nprocs;
static int g_cap;
perf_t g_perf;

static ULONGLONG g_last_tick, g_last_idle, g_last_total;

/* The shell's own processes: Windows 10 lists these as "Windows processes". */
static const WCHAR *const windows_procs[] = {
    L"services.exe", L"winedevice.exe", L"svchost.exe", L"plugplay.exe", L"rpcss.exe", L"explorer.exe",
    L"wineboot.exe", L"winemenubuilder.exe", L"conhost.exe", L"csrss.exe", L"lsass.exe", L"smss.exe",
    L"wininit.exe", L"winlogon.exe", L"spoolsv.exe", L"sg-start64.exe", L"sg-netflyout64.exe",
    L"sg-dictate64.exe", L"sg-start32.exe", L"dllhost.exe", L"rundll32.exe",
};

/* Names the shell's own programs go by (they carry no version resource) */
static const struct { const WCHAR *exe, *name; } friendly[] = {
    { L"sg-start64.exe", L"Start" },
    { L"sg-netflyout64.exe", L"Network" },
    { L"sg-dictate64.exe", L"Voice typing" },
    { L"sg-control64.exe", L"Control Panel" },
    { L"sg-ncpa64.exe", L"Network Connections" },
    { L"sg-mstsc64.exe", L"Remote Desktop Connection" },
    { L"sg-taskmgr64.exe", L"Task Manager" },
    { L"explorer.exe", L"File Explorer" },
    { L"services.exe", L"Services and Controller app" },
    { L"svchost.exe", L"Service Host" },
    { L"winedevice.exe", L"Device driver host" },
    { L"plugplay.exe", L"Plug and Play" },
    { L"rpcss.exe", L"Remote Procedure Call" },
    { L"conhost.exe", L"Console Window Host" },
};

void fmt_mem(ULONGLONG b, WCHAR *out, int cch)
{
    double mb = b / 1048576.0;
    if (mb >= 1024.0 * 10) _snwprintf(out, cch, L"%.1f GB", mb / 1024.0);
    else _snwprintf(out, cch, L"%.1f MB", mb);
    out[cch - 1] = 0;
}

proc_t *find_proc(DWORD pid)
{
    int i;
    for (i = 0; i < g_nprocs; i++) if (g_procs[i].pid == pid) return &g_procs[i];
    return NULL;
}

static void version_string(const BYTE *ver, const WCHAR *what, WCHAR *out, int cch)
{
    struct { WORD lang, cp; } *tr;
    UINT n;
    WCHAR q[96];
    WCHAR *s;
    static const DWORD fallbacks[] = { 0x040904B0, 0x040904E4, 0x04090000 };
    int i;

    if (VerQueryValueW(ver, L"\\VarFileInfo\\Translation", (void **)&tr, &n) && n >= sizeof(*tr))
    {
        _snwprintf(q, 96, L"\\StringFileInfo\\%04x%04x\\%s", tr->lang, tr->cp, what);
        if (VerQueryValueW(ver, q, (void **)&s, &n) && n > 1 && *s) { lstrcpynW(out, s, cch); return; }
    }
    for (i = 0; i < 3; i++)
    {
        _snwprintf(q, 96, L"\\StringFileInfo\\%08lx\\%s", fallbacks[i], what);
        if (VerQueryValueW(ver, q, (void **)&s, &n) && n > 1 && *s) { lstrcpynW(out, s, cch); return; }
    }
}

static void describe(proc_t *p)
{
    DWORD size, dummy;
    BYTE *ver;
    int i;

    for (i = 0; i < (int)ARRAYSIZE(friendly); i++)
        if (!lstrcmpiW(p->name, friendly[i].exe)) { lstrcpynW(p->desc, friendly[i].name, 128); break; }
    if (!p->path[0] || !(size = GetFileVersionInfoSizeW(p->path, &dummy))) goto done;
    if (!(ver = malloc(size))) goto done;
    if (GetFileVersionInfoW(p->path, 0, size, ver))
    {
        if (!p->desc[0]) version_string(ver, L"FileDescription", p->desc, 128);
        version_string(ver, L"CompanyName", p->company, 96);
    }
    free(ver);
done:
    if (!p->desc[0]) lstrcpynW(p->desc, p->name, 128);
}

static void who(proc_t *p, HANDLE h)
{
    HANDLE tok;
    BYTE buf[256];
    DWORD len, nn = 64, dn = 64;
    WCHAR dom[64];
    SID_NAME_USE use;
    if (!OpenProcessToken(h, TOKEN_QUERY, &tok)) return;
    if (GetTokenInformation(tok, TokenUser, buf, sizeof(buf), &len))
        if (!LookupAccountSidW(NULL, ((TOKEN_USER *)buf)->User.Sid, p->user, &nn, dom, &dn, &use)) p->user[0] = 0;
    CloseHandle(tok);
}

HICON load_small_icon(const WCHAR *path)
{
    HICON small = NULL;
    if (path && path[0] && ExtractIconExW(path, 0, NULL, &small, 1) >= 1 && small) return small;
    return generic_icon();
}

/* Details that do not change while a process lives: its path, user,
 * architecture, Linux PID, description, publisher and icon. Looked up on a
 * thread of their own, never on the window's (GitHub #47): reading a
 * program's file for its version and icon can wait -- on SG Defender's scan
 * of the image while ClamAV loads its definitions again, on a slow disk --
 * and Task Manager stood there undrawn, an outline dragging the screen
 * behind it, for as long as that took. Windows' Task Manager draws and
 * answers while it finds those out; until then a row has the process's name
 * and the generic icon. */
struct lookup
{
    DWORD pid;
    LONGLONG created;
    WCHAR name[64];
    proc_t info;                /* what was found: path, user, arch, upid, desc, company, icon */
    struct lookup *next;
};
static CRITICAL_SECTION lookup_cs;
static CONDITION_VARIABLE lookup_cv;
static struct lookup *lookup_queue;
static HWND lookup_notify;

static void look_up(proc_t *p)
{
    const char *slow = getenv("SG_TASKMGR_SLOW_LOOKUP");   /* the gate: each lookup takes this long (ms) */
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p->pid);
    BOOL wow = FALSE;
    if (slow) Sleep(atoi(slow));
    lstrcpyW(p->arch, L"x64");
    if (h)
    {
        DWORD n = MAX_PATH;
        if (!QueryFullProcessImageNameW(h, 0, p->path, &n)) p->path[0] = 0;
        who(p, h);
        if (IsWow64Process(h, &wow) && wow) lstrcpyW(p->arch, L"x86");
        CloseHandle(h);
    }
    /* the Linux process it runs as (wine-sg 8882's ProcessWineUnixPid; the "Linux PID" column) */
    if ((h = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, p->pid)))
    {
        int upid = 0;
        if (!NtQueryInformationProcess(h, (PROCESSINFOCLASS)SG_PROCESS_WINE_UNIX_PID, &upid, sizeof(upid), NULL) && upid > 0)
            p->upid = upid;
        CloseHandle(h);
    }
    describe(p);
    p->icon = load_small_icon(p->path);
}

static DWORD WINAPI lookup_thread(void *arg)
{
    (void)arg;
    for (;;)
    {
        struct lookup *l;
        EnterCriticalSection(&lookup_cs);
        while (!lookup_queue) SleepConditionVariableCS(&lookup_cv, &lookup_cs, INFINITE);
        l = lookup_queue;
        lookup_queue = l->next;
        LeaveCriticalSection(&lookup_cs);
        l->info.pid = l->pid;
        lstrcpynW(l->info.name, l->name, ARRAYSIZE(l->info.name));
        look_up(&l->info);
        if (!PostMessageW(lookup_notify, WM_APP_LOOKED, 0, (LPARAM)l))
        {
            if (l->info.icon && l->info.icon != generic_icon()) DestroyIcon(l->info.icon);
            free(l);
        }
    }
    return 0;
}

void lookups_start(HWND notify)
{
    HANDLE t;
    InitializeCriticalSection(&lookup_cs);
    InitializeConditionVariable(&lookup_cv);
    lookup_notify = notify;
    if ((t = CreateThread(NULL, 0, lookup_thread, NULL, 0, NULL))) CloseHandle(t);
    else lookup_notify = NULL;
}

/* a new process: its name and the generic icon now, the rest once found */
static void look_up_later(proc_t *p)
{
    struct lookup *l, **tail;
#ifdef SG_MUTANT_LOOKUP_ON_UI_THREAD
    look_up(p);
    p->looked_up = TRUE;
    return;
#endif
    if (!lookup_notify || !(l = calloc(1, sizeof(*l))))
    {
        look_up(p);
        p->looked_up = TRUE;
        return;
    }
    lstrcpynW(p->desc, p->name, ARRAYSIZE(p->desc));
    lstrcpyW(p->arch, L"x64");
    p->icon = generic_icon();
    l->pid = p->pid;
    l->created = p->created;
    lstrcpynW(l->name, p->name, ARRAYSIZE(l->name));
    EnterCriticalSection(&lookup_cs);
    for (tail = &lookup_queue; *tail; tail = &(*tail)->next) ;
    *tail = l;
    LeaveCriticalSection(&lookup_cs);
    WakeConditionVariable(&lookup_cv);
}

/* WM_APP_LOOKED: what was found goes to the process, if it is still the same one */
void lookup_done(LPARAM lp)
{
    struct lookup *l = (struct lookup *)lp;
    proc_t *p = find_proc(l->pid);
    if (p && p->created == l->created && !p->lproc && !p->linux)
    {
        lstrcpyW(p->path, l->info.path);
        lstrcpyW(p->user, l->info.user);
        lstrcpyW(p->arch, l->info.arch);
        lstrcpyW(p->desc, l->info.desc);
        lstrcpyW(p->company, l->info.company);
        p->upid = l->info.upid;
        if (p->icon && p->icon != generic_icon()) DestroyIcon(p->icon);
        p->icon = l->info.icon;
        p->looked_up = TRUE;
    }
    else if (l->info.icon && l->info.icon != generic_icon()) DestroyIcon(l->info.icon);
    free(l);
}

/* each process's main window: the first visible, unowned, captioned one */
static BOOL CALLBACK find_windows(HWND w, LPARAM lp)
{
    DWORD pid;
    proc_t *p;
    WCHAR cls[64], title[128];
    (void)lp;
    if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER)) return TRUE;
    if (GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    if (!GetWindowTextW(w, title, 128)) return TRUE;
    GetClassNameW(w, cls, 64);
    if (!lstrcmpW(cls, L"Progman") || !lstrcmpW(cls, L"Shell_TrayWnd") || !lstrcmpW(cls, L"WorkerW")) return TRUE;
    GetWindowThreadProcessId(w, &pid);
    if (!(p = find_proc(pid)) || p->win) return TRUE;
    p->win = w;
    lstrcpynW(p->title, title, 128);
    return TRUE;
}

static void sample_network(double secs)
{
    static ULONGLONG last_in, last_out;
    static NET_LUID last_luid;
    MIB_IF_TABLE2 *t = NULL;
    ULONG i;
    BOOL found = FALSE;

    if (GetIfTable2(&t) != NO_ERROR || !t) { g_perf.net = FALSE; return; }
    for (i = 0; i < t->NumEntries; i++)
    {
        MIB_IF_ROW2 *r = &t->Table[i];
        if (r->Type == IF_TYPE_SOFTWARE_LOOPBACK || r->OperStatus != IfOperStatusUp) continue;
        if (!r->InterfaceAndOperStatusFlags.HardwareInterface && r->Type != IF_TYPE_ETHERNET_CSMACD
            && r->Type != IF_TYPE_IEEE80211) continue;
        found = TRUE;
        lstrcpynW(g_perf.net_kind, r->Type == IF_TYPE_IEEE80211 ? L"Wi-Fi" : L"Ethernet", 16);
        lstrcpynW(g_perf.net_name, r->Alias[0] ? r->Alias : r->Description, 64);
        if (last_luid.Value == r->InterfaceLuid.Value && secs > 0)
        {
            g_perf.recv_kbps = (r->InOctets - last_in) * 8.0 / 1000.0 / secs;
            g_perf.send_kbps = (r->OutOctets - last_out) * 8.0 / 1000.0 / secs;
        }
        last_in = r->InOctets; last_out = r->OutOctets; last_luid = r->InterfaceLuid;
        break;
    }
    FreeMibTable(t);
    g_perf.net = found;
}

/* ---- Linux processes ---------------------------------------------------- */

/* what is known of a Linux process from one refresh to the next */
struct lproc_hist { DWORD upid; ULONGLONG start, ticks; BOOL wine; WCHAR name[64], desc[128], user[64], cmd[MAX_PATH]; };
static struct lproc_hist *g_lh, *g_lh_new;
static int g_nlh, g_lh_cap;
static ULONGLONG g_kernel_ticks, g_linux_tick;
BOOL g_want_linux = TRUE;

/* a small /proc file, read whole (they have no size to ask for) */
static int read_small(const WCHAR *path, char *buf, int cap)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    DWORD n, total = 0;
    if (h == INVALID_HANDLE_VALUE) return -1;
    while (total < (DWORD)cap - 1 && ReadFile(h, buf + total, cap - 1 - total, &n, NULL) && n) total += n;
    CloseHandle(h);
    buf[total] = 0;
    return (int)total;
}

/* a user id's name, from /etc/passwd (read once) */
static void uid_name(unsigned long uid, WCHAR *out, int cch)
{
    static char *pw;
    char line[64], *l;
    if (!pw && (pw = malloc(65536)) && read_small(L"Z:\\etc\\passwd", pw, 65536) < 0) pw[0] = 0;
    _snprintf(line, sizeof(line), ":x:%lu:", uid);
    for (l = pw; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL)
    {
        char *c = strchr(l, ':'), *e = strchr(l, '\n');
        if (c && (!e || c < e) && !strncmp(c, line, strlen(line)))
        {
            int n = (int)(c - l);
            MultiByteToWideChar(CP_UTF8, 0, l, n, out, cch - 1);
            out[min(n, cch - 1)] = 0;
            return;
        }
    }
    _snwprintf(out, cch, L"%lu", uid);
}

/* The rest of a new process: Windows or not (its command line), what to call
 * it (an interpreter goes by its script), whose it is. */
static void lproc_identify(struct lproc_hist *h, const char *comm)
{
    char buf[2048], *a0, *a1 = NULL, *base;
    WCHAR path[64];
    int n, i;
    _snwprintf(path, ARRAYSIZE(path), L"Z:\\proc\\%lu\\cmdline", h->upid);
    n = read_small(path, buf, sizeof(buf));
    MultiByteToWideChar(CP_UTF8, 0, comm, -1, h->name, ARRAYSIZE(h->name));
    lstrcpynW(h->desc, h->name, ARRAYSIZE(h->desc));
    if (n > 0)
    {
        a0 = buf;
        if ((int)strlen(a0) + 1 < n) a1 = a0 + strlen(a0) + 1;
        /* a Windows process (Task Manager lists it already): its first argument is a Windows path */
        if ((a0[0] && a0[1] == ':' && a0[2] == '\\') || (strlen(a0) > 4 && !_stricmp(a0 + strlen(a0) - 4, ".exe")))
            h->wine = TRUE;
        for (i = 0; i < n - 1; i++) if (!buf[i]) buf[i] = ' ';
        MultiByteToWideChar(CP_UTF8, 0, buf, -1, h->cmd, ARRAYSIZE(h->cmd));
        h->cmd[ARRAYSIZE(h->cmd) - 1] = 0;
        /* python3 /usr/bin/x, sh -c ..., perl x: the script's name */
        if (a1 && a1[0] != '-' && (!strncmp(comm, "python", 6) || !strcmp(comm, "sh") || !strcmp(comm, "bash")
                                   || !strcmp(comm, "perl") || !strcmp(comm, "dash") || !strcmp(comm, "node")))
        {
            char *sp = strchr(a1, ' ');
            if (sp) *sp = 0;
            base = strrchr(a1, '/') ? strrchr(a1, '/') + 1 : a1;
            if (*base) MultiByteToWideChar(CP_UTF8, 0, base, -1, h->desc, ARRAYSIZE(h->desc));
        }
    }
    _snwprintf(path, ARRAYSIZE(path), L"Z:\\proc\\%lu\\status", h->upid);
    if (read_small(path, buf, sizeof(buf)) > 0 && (a0 = strstr(buf, "\nUid:")))
        uid_name(strtoul(a0 + 5, NULL, 10), h->user, ARRAYSIZE(h->user));
}

static proc_t *add_row(void)
{
    proc_t *p;
    if (g_nprocs == g_cap)
    {
        proc_t *n = realloc(g_procs, (g_cap ? g_cap * 2 : 64) * sizeof(proc_t));
        if (!n) return NULL;
        g_procs = n; g_cap = g_cap ? g_cap * 2 : 64;
    }
    p = &g_procs[g_nprocs++];
    memset(p, 0, sizeof(*p));
    return p;
}

/* Linux's clock ticks are 1/100 s (USER_HZ on every Linux this runs on) */
#define LINUX_HZ 100.0

/* Reading every process's /proc file costs a few percent of a CPU a refresh:
 * only while the Processes tab is in view (g_want_linux); the CPU shares are
 * over the time since the last time they were read. */
static void sample_linux(void)
{
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(L"Z:\\proc\\*", &fd);
    ULONGLONG now = GetTickCount64();
    double secs = g_linux_tick ? (now - g_linux_tick) / 1000.0 : 0;
    int nnew = 0, j;
    ULONGLONG kticks = 0;
    double busy;
    proc_t *k;

    if (f == INVALID_HANDLE_VALUE) return;
    do
    {
        WCHAR path[64], *end;
        char buf[1024], *rp, *tok[24];
        DWORD upid = wcstoul(fd.cFileName, &end, 10);
        struct lproc_hist *h = NULL;
        unsigned long flags;
        ULONGLONG ticks, start;
        int nt = 0;
        proc_t *p;

        if (!upid || *end || !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        _snwprintf(path, ARRAYSIZE(path), L"Z:\\proc\\%lu\\stat", upid);
        if (read_small(path, buf, sizeof(buf)) <= 0 || !(rp = strrchr(buf, ')'))) continue;
        /* the fields after "pid (comm)": state ppid pgrp session tty tpgid flags ... */
        for (rp += 2; nt < 24 && *rp; )
        {
            tok[nt++] = rp;
            while (*rp && *rp != ' ') rp++;
            if (*rp) *rp++ = 0;
        }
        if (nt < 22) continue;
        flags = strtoul(tok[6], NULL, 10);
        ticks = _strtoui64(tok[11], NULL, 10) + _strtoui64(tok[12], NULL, 10);
        start = _strtoui64(tok[19], NULL, 10);
        if (flags & 0x00200000 /* PF_KTHREAD */) { kticks += ticks; continue; }
        if (nnew == g_lh_cap)
        {
            struct lproc_hist *n1 = realloc(g_lh, (g_lh_cap ? g_lh_cap * 2 : 256) * sizeof(*n1));
            struct lproc_hist *n2 = n1 ? realloc(g_lh_new, (g_lh_cap ? g_lh_cap * 2 : 256) * sizeof(*n2)) : NULL;
            if (n1) g_lh = n1;
            if (!n2) break;
            g_lh_new = n2; g_lh_cap = g_lh_cap ? g_lh_cap * 2 : 256;
        }
        for (j = 0; j < g_nlh; j++) if (g_lh[j].upid == upid && g_lh[j].start == start) { h = &g_lh[j]; break; }
        if (h) g_lh_new[nnew] = *h;
        else
        {
            char comm[64], *c0 = strchr(buf, '('), *c1 = strrchr(buf, ')');
            int cn = c0 && c1 > c0 ? (int)min(c1 - c0 - 1, 63) : 0;
            memset(&g_lh_new[nnew], 0, sizeof(g_lh_new[nnew]));
            g_lh_new[nnew].upid = upid; g_lh_new[nnew].start = start; g_lh_new[nnew].ticks = ticks;
            memcpy(comm, c0 ? c0 + 1 : "", cn); comm[cn] = 0;
            lproc_identify(&g_lh_new[nnew], comm);
        }
        h = &g_lh_new[nnew++];
        busy = (secs > 0 && ticks >= h->ticks) ? (ticks - h->ticks) / LINUX_HZ / (secs * g_perf.ncpu) * 100.0 : 0;
        h->ticks = ticks;
        if (h->wine || !(p = add_row())) continue;
        p->lproc = TRUE;
        p->upid = upid;
        p->pid = 0xE0000000 | upid;
        p->ppid = 0xE0000000 | (DWORD)strtoul(tok[1], NULL, 10);
        p->group = GRP_LINUX;
        p->cpu = min(busy, 100.0);
        p->ws = (SIZE_T)_strtoui64(tok[21], NULL, 10) * 4096;
        lstrcpynW(p->name, h->name, ARRAYSIZE(p->name));
        lstrcpynW(p->desc, h->desc, ARRAYSIZE(p->desc));
        lstrcpynW(p->user, h->user, ARRAYSIZE(p->user));
        lstrcpynW(p->path, h->cmd, ARRAYSIZE(p->path));
        lstrcpyW(p->arch, L"Linux");
        p->icon = generic_icon();
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    { struct lproc_hist *t = g_lh; g_lh = g_lh_new; g_lh_new = t; g_nlh = nnew; }
    /* the kernel's own threads (drivers, file systems, interrupts): one row */
    if ((k = add_row()))
    {
        k->lproc = TRUE;
        k->pid = 0xE0000000;
        k->group = GRP_LINUX;
        k->cpu = (secs > 0 && g_kernel_ticks && kticks >= g_kernel_ticks)
                 ? min((kticks - g_kernel_ticks) / LINUX_HZ / (secs * g_perf.ncpu) * 100.0, 100.0) : 0;
        lstrcpyW(k->name, L"kernel");
        lstrcpyW(k->desc, L"Linux kernel");
        lstrcpyW(k->user, L"root");
        lstrcpyW(k->arch, L"Linux");
        k->icon = generic_icon();
    }
    g_kernel_ticks = kticks;
    g_linux_tick = now;
}

static void push(double *hist, double v)
{
    memmove(hist, hist + 1, 59 * sizeof(double));
    hist[59] = v;
}

void sample(void)
{
    static BYTE *buf;
    static ULONG bufsize = 1 << 18;
    static BOOL once;
    ULONG len = 0;
    NTSTATUS st;
    SG_SPI *s;
    ULONGLONG now = GetTickCount64(), idle, total;
    double secs = g_last_tick ? (now - g_last_tick) / 1000.0 : 0;
    FILETIME fi, fk, fu;
    MEMORYSTATUSEX ms = { sizeof(ms) };
    int i;

    if (!once)
    {
        SYSTEM_INFO si;
        HKEY k;
        DWORD sz;
        once = TRUE;
        GetNativeSystemInfo(&si);
        g_perf.ncpu = si.dwNumberOfProcessors ? si.dwNumberOfProcessors : 1;
        if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &k))
        {
            sz = sizeof(g_perf.mhz);
            RegQueryValueExW(k, L"~MHz", NULL, NULL, (BYTE *)&g_perf.mhz, &sz);
            sz = sizeof(g_perf.cpu_name) - sizeof(WCHAR);
            RegQueryValueExW(k, L"ProcessorNameString", NULL, NULL, (BYTE *)g_perf.cpu_name, &sz);
            RegCloseKey(k);
        }
        if (!g_perf.cpu_name[0]) lstrcpyW(g_perf.cpu_name, L"Processor");
        /* trim the padding some CPUs put in front of their name */
        { WCHAR *c = g_perf.cpu_name; while (*c == ' ') c++; memmove(g_perf.cpu_name, c, (lstrlenW(c) + 1) * sizeof(WCHAR)); }
    }

    for (;;)
    {
        if (!buf && !(buf = malloc(bufsize))) return;
        st = NtQuerySystemInformation(SystemProcessInformation, buf, bufsize, &len);
        if (st != (NTSTATUS)0xC0000004L /* STATUS_INFO_LENGTH_MISMATCH */) break;
        free(buf); buf = NULL; bufsize *= 2;
    }
    if (st) return;

    for (i = 0; i < g_nprocs; i++) g_procs[i].seen = FALSE;
    g_perf.procs = g_perf.threads = g_perf.handles = 0;
    for (s = (SG_SPI *)buf;; s = (SG_SPI *)((BYTE *)s + s->NextEntryOffset))
    {
        DWORD pid = (DWORD)(ULONG_PTR)s->UniqueProcessId;
        proc_t *p = find_proc(pid);
        ULONGLONG cpu = s->UserTime.QuadPart + s->KernelTime.QuadPart;
        ULONGLONG io = s->ReadTransferCount.QuadPart + s->WriteTransferCount.QuadPart;

        if (pid == 0 && !s->ImageName.Length) goto next;   /* the idle process, if Wine ever lists one */
        if (p && p->created != s->CreateTime.QuadPart) { if (p->icon && p->icon != generic_icon()) DestroyIcon(p->icon); memset(p, 0, sizeof(*p)); p->pid = pid; p = NULL; }
        if (!p)
        {
            if (g_nprocs == g_cap)
            {
                proc_t *n = realloc(g_procs, (g_cap ? g_cap * 2 : 64) * sizeof(proc_t));
                if (!n) goto next;
                g_procs = n; g_cap = g_cap ? g_cap * 2 : 64;
            }
            p = &g_procs[g_nprocs++];
            memset(p, 0, sizeof(*p));
            p->pid = pid;
            p->created = s->CreateTime.QuadPart;
            lstrcpynW(p->name, s->ImageName.Buffer ? s->ImageName.Buffer : L"System",
                      min((int)s->ImageName.Length / 2 + 1, 64));
            if (!s->ImageName.Length) lstrcpyW(p->name, L"System");
            p->cpu_time = cpu;
            p->io = io;
            look_up_later(p);
        }
        else
        {
            /* a process's CPU time over the interval, as a share of every CPU */
            p->cpu = secs > 0 ? (double)(cpu - p->cpu_time) / (secs * 1e7 * g_perf.ncpu) * 100.0 : 0;
            if (p->cpu < 0) p->cpu = 0;
            if (p->cpu > 100) p->cpu = 100;
            p->disk = secs > 0 ? (io - p->io) / 1048576.0 / secs : 0;
            p->cpu_time = cpu;
            p->io = io;
        }
        p->seen = TRUE;
        p->ppid = (DWORD)(ULONG_PTR)s->InheritedFromUniqueProcessId;
        p->threads = s->NumberOfThreads;
        p->handles = s->HandleCount;
        p->session = s->SessionId;
        p->ws = s->WorkingSetPrivateSize.QuadPart ? (SIZE_T)s->WorkingSetPrivateSize.QuadPart : s->WorkingSetSize;
        p->win = NULL;
        p->title[0] = 0;
        g_perf.procs++;
        g_perf.threads += s->NumberOfThreads;
        g_perf.handles += s->HandleCount;
next:
        if (!s->NextEntryOffset) break;
    }
    /* drop what has gone */
    for (i = 0; i < g_nprocs;)
    {
        if (g_procs[i].seen) { i++; continue; }
        if (g_procs[i].icon && g_procs[i].icon != generic_icon()) DestroyIcon(g_procs[i].icon);
        g_procs[i] = g_procs[--g_nprocs];
    }

    EnumWindows(find_windows, 0);
    for (i = 0; i < g_nprocs; i++)
    {
        proc_t *p = &g_procs[i];
        int j;
        p->group = p->win ? GRP_APPS : GRP_BACKGROUND;
        /* an app with no description goes by its window's title, as Windows names it */
        if (p->win && !lstrcmpiW(p->desc, p->name) && p->title[0]) lstrcpynW(p->desc, p->title, 128);
        if (p->group == GRP_BACKGROUND)
            for (j = 0; j < (int)ARRAYSIZE(windows_procs); j++)
                if (!lstrcmpiW(p->name, windows_procs[j])) { p->group = GRP_WINDOWS; break; }
    }

    /* Stained Glass OS: the session's Linux programs' windows are apps too.
     * The taskbar keeps a hidden stand-in for each (class SgLinuxWindow,
     * its title), which closes the Linux window when asked to (WM_CLOSE:
     * End task). Not processes of this system: not on the Details or Users
     * tabs. Re-listed at each refresh (never "seen" by the process list). */
#ifndef SG_MUTANT_NO_LINUX_APPS
    {
        HWND s = NULL;
        WCHAR t[128];
        while ((s = FindWindowExW(NULL, s, L"SgLinuxWindow", NULL)))
        {
            proc_t *p;
            if (!GetWindowTextW(s, t, ARRAYSIZE(t))) continue;
            if (g_nprocs == g_cap)
            {
                proc_t *n = realloc(g_procs, (g_cap ? g_cap * 2 : 64) * sizeof(proc_t));
                if (!n) break;
                g_procs = n; g_cap = g_cap ? g_cap * 2 : 64;
            }
            p = &g_procs[g_nprocs++];
            memset(p, 0, sizeof(*p));
            p->pid = 0xF0000000 | (DWORD)((ULONG_PTR)s & 0x0FFFFFFF);
            p->linux = TRUE;
            p->win = s;
            p->group = GRP_APPS;
            lstrcpynW(p->name, t, ARRAYSIZE(p->name));
            lstrcpynW(p->desc, t, ARRAYSIZE(p->desc));
            lstrcpynW(p->title, t, ARRAYSIZE(p->title));
            lstrcpyW(p->arch, L"Linux");
            p->icon = generic_icon();
        }
    }
#endif

#ifndef SG_MUTANT_NO_LINUX_PROCS
    if (g_want_linux) sample_linux();
    else g_linux_tick = 0;      /* shares start afresh when the tab is back in view */
#endif

    /* the machine */
    if (GetSystemTimes(&fi, &fk, &fu))
    {
        idle = ((ULONGLONG)fi.dwHighDateTime << 32) | fi.dwLowDateTime;
        total = (((ULONGLONG)fk.dwHighDateTime << 32) | fk.dwLowDateTime) +
                (((ULONGLONG)fu.dwHighDateTime << 32) | fu.dwLowDateTime);   /* kernel time includes idle */
        if (g_last_total && total > g_last_total)
            g_perf.cpu = 100.0 * (1.0 - (double)(idle - g_last_idle) / (double)(total - g_last_total));
        if (g_perf.cpu < 0) g_perf.cpu = 0;
        if (g_perf.cpu > 100) g_perf.cpu = 100;
        g_last_idle = idle; g_last_total = total;
    }
    if (GlobalMemoryStatusEx(&ms))
    {
        g_perf.mem_total = ms.ullTotalPhys;
        g_perf.mem_avail = ms.ullAvailPhys;
        g_perf.commit_limit = ms.ullTotalPageFile;
        g_perf.commit = ms.ullTotalPageFile - ms.ullAvailPageFile;
    }
    g_perf.uptime_ms = now;
    sample_network(secs);
    if (g_last_tick)
    {
        double net = g_perf.send_kbps + g_perf.recv_kbps;
        push(g_perf.cpu_hist, g_perf.cpu);
        push(g_perf.mem_hist, g_perf.mem_total ? 100.0 * (g_perf.mem_total - g_perf.mem_avail) / g_perf.mem_total : 0);
        push(g_perf.net_hist, net);
        g_perf.net_max = 100;
        for (i = 0; i < 60; i++) if (g_perf.net_hist[i] > g_perf.net_max) g_perf.net_max = g_perf.net_hist[i];
    }
    g_last_tick = now;
}

/* ---- ending processes --------------------------------------------------- */

static BOOL CALLBACK close_windows(HWND w, LPARAM pid)
{
    DWORD owner;
    GetWindowThreadProcessId(w, &owner);
    if (owner == (DWORD)pid && IsWindowVisible(w) && !GetWindow(w, GW_OWNER)) PostMessageW(w, WM_CLOSE, 0, 0);
    return TRUE;
}

typedef struct { DWORD pid; } ender_t;

static DWORD WINAPI ender(void *arg)
{
    DWORD pid = ((ender_t *)arg)->pid;
    HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid);
    free(arg);
    if (!h) return 0;
    /* as Windows' End task: ask the app to close, and end it if it does not */
    EnumWindows(close_windows, pid);
    if (WaitForSingleObject(h, 3000) == WAIT_TIMEOUT) TerminateProcess(h, 1);
    CloseHandle(h);
    return 0;
}

/* a Linux program asked to close that is still there 3 s later (hung: CPU-X,
 * David 2026-10-02) is ended -- its frame or stand-in kills it (wine-sg 0772) */
static DWORD WINAPI linux_ender(void *arg)
{
    HWND w = arg;
    int i;
    for (i = 0; i < 30 && IsWindow(w); i++) Sleep(100);
#ifndef SG_MUTANT_LINUX_END_POLITE
    if (IsWindow(w)) SendMessageTimeoutW(w, RegisterWindowMessageW(L"SgLinuxWindowEnd"), 0, 0, SMTO_ABORTIFHUNG, 5000, NULL);
#endif
    return 0;
}

/* a Linux process: SIGTERM, and SIGKILL when it is still there 3 s later
 * (kill(1), which Wine starts as a Unix program; the user's own processes) */
static BOOL linux_kill(DWORD upid, const WCHAR *sig)
{
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    WCHAR cmd[64];
    _snwprintf(cmd, ARRAYSIZE(cmd), L"kill -%s %lu", sig, upid);
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    if (!CreateProcessW(L"Z:\\bin\\kill", cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) return FALSE;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return TRUE;
}

static DWORD WINAPI linux_proc_ender(void *arg)
{
    DWORD upid = (DWORD)(ULONG_PTR)arg;
    WCHAR path[48];
    int i;
    _snwprintf(path, ARRAYSIZE(path), L"Z:\\proc\\%lu", upid);
    for (i = 0; i < 30 && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES; i++) Sleep(100);
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) linux_kill(upid, L"KILL");
    return 0;
}

BOOL end_process(DWORD pid, BOOL gracefully)
{
    proc_t *p = find_proc(pid);
    HANDLE h;
    BOOL ok;
    if (p && p->lproc)
    {
        HANDLE t;
        if (!p->upid || !linux_kill(p->upid, L"TERM")) return FALSE;
        if ((t = CreateThread(NULL, 0, linux_proc_ender, (void *)(ULONG_PTR)p->upid, 0, NULL))) CloseHandle(t);
        return TRUE;
    }
    /* a Linux program's window: its stand-in asks it to close, and ends it
     * when it does not */
    if (p && p->linux)
    {
        HANDLE t;
        if (!PostMessageW(p->win, WM_CLOSE, 0, 0)) return FALSE;
        if ((t = CreateThread(NULL, 0, linux_ender, p->win, 0, NULL))) CloseHandle(t);
        return TRUE;
    }
    if (gracefully && p && p->win)
    {
        ender_t *e = malloc(sizeof(*e));
        HANDLE t;
        if (!e) return FALSE;
        e->pid = pid;
        if ((t = CreateThread(NULL, 0, ender, e, 0, NULL))) { CloseHandle(t); return TRUE; }
        free(e);
    }
    if (!(h = OpenProcess(PROCESS_TERMINATE, FALSE, pid))) return FALSE;
    ok = TerminateProcess(h, 1);
    CloseHandle(h);
    return ok;
}

BOOL end_tree(DWORD pid)
{
    int i;
    BOOL ok = TRUE;
    for (i = 0; i < g_nprocs; i++)
        if (g_procs[i].ppid == pid && g_procs[i].pid != pid && g_procs[i].pid != GetCurrentProcessId())
            ok &= end_tree(g_procs[i].pid);
    return end_process(pid, FALSE) && ok;
}

void open_location(const WCHAR *path)
{
    WCHAR args[MAX_PATH + 16];
    if (!path || !path[0]) return;
    _snwprintf(args, ARRAYSIZE(args), L"/select,\"%s\"", path);
    args[ARRAYSIZE(args) - 1] = 0;
    ShellExecuteW(NULL, NULL, L"explorer.exe", args, NULL, SW_SHOWNORMAL);
}

/* a process's command line (Details' and Processes' "Command line" column):
 * ProcessCommandLineInformation, else read from its parameters block */
BOOL proc_cmdline(DWORD pid, WCHAR *out, int cch)
{
    HANDLE h;
    BYTE buf[8192];
    ULONG len = 0;
    UNICODE_STRING *us = (UNICODE_STRING *)buf;
    BOOL ok = FALSE;
    out[0] = 0;
    if (!(h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pid)) &&
        !(h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)))
        return FALSE;
    if (!NtQueryInformationProcess(h, (PROCESSINFOCLASS)60 /* ProcessCommandLineInformation */, buf, sizeof(buf) - 2, &len)
        && us->Buffer)
    {
        int n = min((int)(us->Length / sizeof(WCHAR)), cch - 1);
        memcpy(out, us->Buffer, n * sizeof(WCHAR));
        out[n] = 0;
        ok = TRUE;
    }
    else
    {
        PROCESS_BASIC_INFORMATION pbi;
        PEB peb;
        RTL_USER_PROCESS_PARAMETERS params;
        SIZE_T got;
        if (!NtQueryInformationProcess(h, ProcessBasicInformation, &pbi, sizeof(pbi), NULL) && pbi.PebBaseAddress &&
            ReadProcessMemory(h, pbi.PebBaseAddress, &peb, sizeof(peb), &got) &&
            ReadProcessMemory(h, peb.ProcessParameters, &params, sizeof(params), &got))
        {
            int n = min((int)(params.CommandLine.Length / sizeof(WCHAR)), cch - 1);
            if (ReadProcessMemory(h, params.CommandLine.Buffer, out, n * sizeof(WCHAR), &got)) { out[n] = 0; ok = TRUE; }
        }
    }
    CloseHandle(h);
    return ok;
}
