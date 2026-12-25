/* SG Store -- an application store for Stained Glass OS.
 *
 * A catalogue of applications the OS can install on demand. For any app the
 * Windows (wine-sg) build is the ideal path and the default suggestion; our
 * own builds (SG Office, our browser builds) sit beside them; native Linux
 * desktop apps are a hidden last resort, shown only behind an "Advanced"
 * disclosure. The store checks for and installs per-app updates.
 *
 * We never ship or redistribute a third-party or Microsoft binary: the store
 * downloads the maker's installer at the user's request and runs it only if it
 * is exactly the file the maker published (a pinned SHA-256, or the winget
 * community repository's -- the same engine as "Get a web browser",
 * src/browser/fetch.c). Our own builds come from our apt repo / freesoft.page.
 *
 * OS updates are NOT handled here: they keep their own path (Settings >
 * Update & Security). The store never touches the system upgrade.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef SG_STORE_H
#define SG_STORE_H

#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <shlwapi.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>
#include "browser.h"      /* package_t, pkg_resolve/download/install, winget_* */

#define STORE_KEY L"Software\\Stained Glass\\Store"

/* Tiers, in the order the UI prefers them. */
enum { TIER_WINDOWS, TIER_OURS, TIER_LINUX };

/* How an entry is installed and update-checked. */
enum { SRC_WINGET, SRC_PIN, SRC_OURS_APT, SRC_LINUX_APT, SRC_UNKNOWN };

/* Per-app state. */
enum { AST_NOT_INSTALLED, AST_INSTALLED, AST_UPDATE, AST_INSTALLING, AST_DONE, AST_FAILED, AST_REMOVING };

typedef struct {
    WCHAR ord[8];                 /* the catalogue ordinal ("01") */
    WCHAR name[128], publisher[128], desc[256], category[64];
    DWORD colour;                 /* 0x00RRGGBB, letter badge -- no logos */
    int   tier;                   /* TIER_* */
    int   method;                 /* SRC_* */
    WCHAR winget_id[128];         /* SRC_WINGET */
    WCHAR apt_pkg[128];           /* SRC_OURS_APT / SRC_LINUX_APT: the system package */
    /* SRC_PIN: a vendor download pinned in the catalogue */
    WCHAR pin_url[2048], pin_type[32], pin_silent[512], pin_version[64];
    BYTE  pin_sha[32];
    BOOL  pin_has_sha;
    /* how to tell it is installed and read its version: a Windows program
     * by the Uninstall entries' DisplayName (detect_name), a Linux one by
     * dpkg's state of apt_pkg -- never the other way round */
    WCHAR detect_name[128];       /* "Name|Other|!Not this" -- see name_matches() */
    WCHAR depends[256];           /* Depends: winget ids it needs first that its manifest does not say (DYMO Connect: .NET 8) */
    /* an installer that writes no Uninstall entry (DOSBox 0.74-3's): where it puts the program, and its
     * uninstaller's command there; the store writes the entry itself (catalog.c register_installed) */
    WCHAR reg_dir[MAX_PATH];      /* RegisterDir: "%ProgramFiles(x86)%\DOSBox-0.74-3" */
    WCHAR reg_program[128];       /* RegisterProgram: "DOSBox.exe" */
    WCHAR reg_uninstall[256];     /* RegisterUninstall: "uninstall.exe /S" */
    WCHAR package_family[128];    /* PackageFamily: an app package's family name (MSIX: msix.c);
                                   * found, opened and removed by it, not by an Uninstall entry */
    WCHAR uninstall_args[64];     /* UninstallArgs: what makes its uninstaller quiet when its
                                   * entry has no quiet command (Total Commander's "/7") */
    WCHAR install_args[128];      /* InstallArgs: the installer's quiet switches in place of its
                                   * manifest's (Dropbox: "--silent"; its "/s" still waits at
                                   * "Installation complete") */
    WCHAR scope[16];              /* Scope: "machine" takes the machine's installer where the
                                   * package offers both (Total Commander's user entry still
                                   * writes Program Files); else winget's default, the person's */
    WCHAR elevation[24];          /* ElevationRequirement: "elevationRequired" starts its installer
                                   * as an administrator when winget's manifest does not say so
                                   * (Bitvise's unattended setup exits 131 as the user; its own
                                   * manifest is asInvoker). Winget's field, winget's value. */
    BOOL  also_in_category;       /* a Linux app also listed under its Category (Steam in Games) */
    WCHAR deb_url[512];           /* SRC_LINUX_APT: the maker's own .deb (DebUrl), installed
                                   * when its package is in no apt source (Valve's steam.deb) */
    WCHAR run[260];               /* what Open starts: SRC_LINUX_APT, a Unix program;
                                   * SRC_OURS_APT, a Windows program (App Paths name) */
    WCHAR icon_url[512];          /* Icon: its picture (https: or a file) -- icons.c */
    /* one app, two builds: a Windows program's Linux = the ordinal of the
     * same app's Linux build. The pair is one card, with a choice of build;
     * Prefer = linux (the default) or windows names the one it suggests. */
    WCHAR linux_ord[8];
    BOOL  prefer_windows;
    int   alt;                    /* the pair's other entry (index), or -1 */
    BOOL  is_alt;                 /* the Linux half of a pair: not a card of its own */
    BOOL  use_alt;                /* the card's choice: the Linux build */
    /* runtime */
    int   state;                  /* AST_* */
    WCHAR installed_version[64];
    WCHAR available_version[64];
    WCHAR msg[256];
    BOOL  msg_error;              /* msg says what went wrong (an uninstall that failed) */
    BOOL  ran_elevated;           /* its installer was started as an administrator */
    BOOL  queued;                 /* waiting for the install before it */
    BOOL  checked;                /* the card is checked: Install selected installs it */
} app_t;

#define MAX_APPS 512   /* the catalogue: 200-odd apps, Linux ones among them */
#define WM_DETAILS (WM_APP + 7)   /* an app's details are in (details.c): wParam, the app */

/* The categories, in the order the store shows them; Linux apps come last,
 * in a section of their own. */
#define LINUX_SECTION L"Linux apps"

/* catalog.c */
BOOL name_matches(const WCHAR *display, const WCHAR *patterns);
BOOL dpkg_installed(const WCHAR *pkg, WCHAR *version, int cch);
BOOL dpkg_needed_by_system(const WCHAR *pkg, WCHAR *by, int cch);
int  catalog_load(app_t *apps, int max);         /* reads HKLM Store\Apps\NN; returns count */
void detect_begin(void);                         /* the whole catalogue is looked at: Uninstall entries read once */
void detect_end(void);
extern int g_entry_walks;
void app_detect(app_t *a);                        /* installed? + installed_version; sets state */
BOOL app_launch_target(const app_t *a, WCHAR *out, int cch); /* the program (or its Start shortcut) Open starts */
BOOL app_check_update(app_t *a, WCHAR *err, int cch); /* fills available_version; AST_UPDATE if newer */
const WCHAR *app_section(const app_t *a);         /* its category, or LINUX_SECTION */
int  app_install(app_t *a, progress_fn progress, void *ctx, volatile LONG *cancel, WCHAR *err, int cch);
int  app_portable_elevated(app_t *a, const WCHAR *file);
int  app_portable_uninstall(const WCHAR *root, const WCHAR *name);  /* --uninstall-portable HKCU|HKLM NAME__SgStore */  /* (elevated) --elevated-portable: a portable app for the machine */
/* msix.c: app packages (winget's msix/appx) */
BOOL msix_installed(const WCHAR *family, WCHAR *version, int cch);
int  msix_remove(const WCHAR *family, const WCHAR *name, WCHAR *err, int cch);   /* 0: gone */
BOOL msix_aumid(const WCHAR *family, WCHAR *out, int cch);
int  msix_remove_machine(const WCHAR *family, const WCHAR *name, WCHAR *err, int cch);   /* every user's; 0: none left */
int  app_uninstall_run_elevated(const WCHAR *cmdline);  /* (elevated copy) an uninstaller, then the dead shortcuts */
int  app_uninstall_wrapped(app_t *a, WCHAR *err, int cch);  /* (elevated copy) its installer's uninstaller, then its package */
BOOL msix_open(const WCHAR *family);
int  app_uninstall(app_t *a, WCHAR *err, int cch);  /* 0: removed (as its uninstaller or apt says) */
#define UNINSTALL_GONE 3                              /* app_uninstall: its uninstaller is not there */
int  app_forget(app_t *a, WCHAR *err, int cch);     /* 0: its entry is off the list */
BOOL app_is_runtime(const app_t *a);                  /* a cab-dll runtime: nothing to open, removed as an administrator */
const WCHAR *tier_name(int tier);

/* icons.c: the cards' pictures, fetched on a few threads; msg is posted to
 * notify as each is ready (wParam 1: all done) */
void    icons_fetch(const app_t *apps, int n, int px, HWND notify, UINT msg);
HBITMAP icon_for(const app_t *a);
int     icons_ready(void);
void    icons_rescale(int px);

/* sysinstall.c: system packages (Linux apps, .deb files) through the
 * administrator's consent and sg-admind */
enum { SYS_OK = 0, SYS_DENIED = 1, SYS_FAILED = 10, SYS_CANCELLED = 11 };
int  sys_install_deb_url(const app_t *a, progress_fn progress, void *ctx, volatile LONG *cancel, WCHAR *err, int cch);
int  sys_install_apt(const app_t *a, WCHAR *err, int cch);     /* from the store: elevate, wait */
int  sys_remove_apt(const app_t *a, WCHAR *err, int cch);      /* Uninstall: elevate, wait */
int  sys_elevate_wait(const WCHAR *args);                    /* this program again, elevated: its SYS_* code */
int  sys_elevated_main(int argc, WCHAR **argv, int i);          /* --elevated-apt / -apt-remove / -deb */
void sys_batch_begin(void);                                     /* several apps, one consent */
void sys_batch_end(void);
BOOL sys_helper_link(const WCHAR *name, const WCHAR *target);  /* the helper makes app_common_link */
BOOL app_common_link(const WCHAR *name, const WCHAR *target);  /* name.lnk in the all-users Start menu */
int  sys_helper_main(const WCHAR *file);                        /* --elevated-helper FILE */
int  sys_deb_window(HINSTANCE inst, const WCHAR *file);         /* --deb FILE */
int  sys_appimage_window(HINSTANCE inst, const WCHAR *file);    /* --appimage FILE */
int  sys_package_window(HINSTANCE inst, const WCHAR *file);     /* --package FILE (.msix, .appx, bundles) */
BOOL sys_unix_path(const WCHAR *dos, char *out, int cch);
void sys_run_linux(const WCHAR *unix_path);
char *sys_appinfo(const WCHAR *pkg);
/* the details page (details.c): what an app is, where it comes from */
typedef struct {
    volatile LONG state;          /* 0 not asked, 1 fetching, 2 ready */
    WCHAR summary[512], homepage[512], license[256], version[64], installed[64], size[64];
    WCHAR origin[512], maintainer[256], section[64], error[256];
    WCHAR desc[12000];            /* the long description, paragraphs separated by blank lines */
} details_t;
details_t *details_get(int i);    /* the app's details, fetching them the first time (on a thread) */
void details_source(const app_t *a, const details_t *d, WCHAR *out, int cch);

#endif
