/* sg-control -- Indexing Options (control srchadmin.dll,
 * Microsoft.IndexingOptions), as Windows shows it.
 *
 * Stained Glass has no search indexer: File Explorer's search and the file
 * dialogs look through the folders as they search (wine-sg's explorer), and
 * Windows Search (the WSearch service) is not there. So the dialog says what
 * Windows says when indexing is not running -- no items indexed, the
 * service's state as the Service Control Manager reports it -- lists no
 * indexed locations, and its Modify, Advanced and Pause buttons are off.
 * The search options that do work are File Explorer Options' Search tab.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include "control.h"
#include "classic.h"

enum { IX_STATUS = 100, IX_LIST, IX_MODIFY, IX_ADVANCED, IX_PAUSE, IX_SEARCHOPTS, IX_SERVICE };

#pragma pack(push, 4)
static struct {
    DLGTEMPLATE t;
    WORD menu, cls;
    WCHAR title[17];
    WORD pt;
    WCHAR font[14];
} g_ix_template = {
    { WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_SETFONT | DS_CENTER, 0, 0, 0, 0, 300, 230 },
    0, 0, L"Indexing Options", 8, L"MS Shell Dlg"
};
#pragma pack(pop)

/* the search service's state, as Windows' dialog reports it */
static void service_state(WCHAR *out, int cch, BOOL *running)
{
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT), svc;
    SERVICE_STATUS st;
    *running = FALSE;
    lstrcpynW(out, L"The search indexing service (WSearch) is not installed.", cch);
    if (!scm) return;
    if ((svc = OpenServiceW(scm, L"WSearch", SERVICE_QUERY_STATUS))) {
        if (QueryServiceStatus(svc, &st)) {
            *running = st.dwCurrentState == SERVICE_RUNNING;
            lstrcpynW(out, *running ? L"The search indexing service (WSearch) is running."
                                    : L"The search indexing service (WSearch) is not running.", cch);
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
}

static INT_PTR CALLBACK ix_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)lp;
    switch (msg) {
    case WM_INITDIALOG: {
        WCHAR svc[160];
        BOOL running;
        HWND lv;
        LVCOLUMNW col = { LVCF_TEXT | LVCF_WIDTH };
        RECT r = { 0, 0, 130, 0 };
        service_state(svc, ARRAYSIZE(svc), &running);
        cl_ctl(dlg, L"STATIC", L"0 items indexed", SS_LEFT, 10, 10, 280, 10, -1);
        cl_ctl(dlg, L"STATIC", running ? L"Indexing is paused." : L"Indexing is not running.", SS_LEFT, 10, 24, 280, 10, IX_STATUS);
        cl_ctl(dlg, L"STATIC", svc, SS_LEFT, 10, 36, 280, 10, IX_SERVICE);
        cl_ctl(dlg, L"STATIC", L"Searches look through the folders' files as you search: File Explorer, the Start menu "
                               L"and programs' file dialogs find files without an index.", SS_LEFT, 10, 50, 280, 20, -1);
        cl_ctl(dlg, L"STATIC", L"Index these locations:", SS_LEFT, 10, 76, 200, 10, -1);
        lv = cl_ctl(dlg, WC_LISTVIEWW, NULL, WS_TABSTOP | LVS_REPORT | LVS_NOSORTHEADER, 10, 88, 280, 96, IX_LIST);
        MapDialogRect(dlg, &r);
        col.cx = r.right; col.pszText = (WCHAR *)L"Included Locations";
        SendMessageW(lv, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
        col.pszText = (WCHAR *)L"Exclude";
        SendMessageW(lv, LVM_INSERTCOLUMNW, 1, (LPARAM)&col);
        cl_ctl(dlg, L"BUTTON", L"&Modify", WS_TABSTOP | WS_DISABLED, 10, 190, 55, 14, IX_MODIFY);
        cl_ctl(dlg, L"BUTTON", L"A&dvanced", WS_TABSTOP | WS_DISABLED, 70, 190, 55, 14, IX_ADVANCED);
        cl_ctl(dlg, L"BUTTON", L"&Pause", WS_TABSTOP | WS_DISABLED, 130, 190, 55, 14, IX_PAUSE);
        cl_ctl(dlg, L"BUTTON", L"&Search options...", WS_TABSTOP, 10, 210, 80, 14, IX_SEARCHOPTS);
        cl_ctl(dlg, L"BUTTON", L"Close", WS_TABSTOP | BS_DEFPUSHBUTTON, 235, 210, 55, 14, IDCANCEL);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDCANCEL || LOWORD(wp) == IDOK) { EndDialog(dlg, 0); return TRUE; }
        if (LOWORD(wp) == IX_SEARCHOPTS) { EndDialog(dlg, 2); return TRUE; }
        break;
    }
    return FALSE;
}

int indexing_main(void)
{
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
#ifdef SG_MUTANT_INDEXING_NOTHING
    return 0;
#endif
    if (DialogBoxIndirectParamW(g_inst, &g_ix_template.t, NULL, ix_proc, 0) == 2) folderopts_main(2);
    return 0;
}
