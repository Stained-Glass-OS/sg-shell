/* A window of standard controls for the Narrator gate (test/narrator-check.sh):
 * a "Save" button, a "Word wrap" check box, a "File name" edit (named by
 * its label, as MSAA names an edit), a "Password" edit (ES_PASSWORD), and a
 * list box of three colours. Tab moves the focus through them (a dialog's
 * keyboard: IsDialogMessage).
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <windows.h>

static HWND g_main;

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    if (msg == WM_COMMAND && LOWORD(wp) == 3 && HIWORD(wp) == BN_CLICKED)
    {
        /* a BS_CHECKBOX the program ticks itself, as many do */
        HWND c = (HWND)lp;
        SendMessageW(c, BM_SETCHECK, SendMessageW(c, BM_GETCHECK, 0, 0) ? BST_UNCHECKED : BST_CHECKED, 0);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmd, int show)
{
    WNDCLASSW wc = { 0 };
    MSG msg;
    HWND lb;
    HFONT font = GetStockObject(DEFAULT_GUI_FONT);
    (void)prev; (void)cmd; (void)show;
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"SgNarratorTarget";
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    RegisterClassW(&wc);
    g_main = CreateWindowExW(0, wc.lpszClassName, L"Narrator Target", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                             60, 60, 420, 330, NULL, NULL, inst, NULL);
#define CTL(cls, text, style, x, y, w, h, id) \
    SendMessageW(CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | (style), x, y, w, h, g_main, (HMENU)(id), inst, NULL), \
                 WM_SETFONT, (WPARAM)font, 0)
    CTL(L"BUTTON", L"Save", WS_TABSTOP | BS_PUSHBUTTON, 20, 20, 100, 28, 2);
    CTL(L"BUTTON", L"Word wrap", WS_TABSTOP | BS_CHECKBOX, 20, 60, 160, 24, 3);
    CTL(L"STATIC", L"File name:", 0, 20, 96, 100, 20, 4);
    CTL(L"EDIT", L"notes.txt", WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, 120, 94, 200, 24, 5);
    CTL(L"STATIC", L"Password:", 0, 20, 130, 100, 20, 6);
    CTL(L"EDIT", L"", WS_TABSTOP | WS_BORDER | ES_PASSWORD | ES_AUTOHSCROLL, 120, 128, 200, 24, 7);
    CTL(L"LISTBOX", NULL, WS_TABSTOP | WS_BORDER | LBS_NOTIFY, 20, 170, 200, 90, 8);
    lb = GetDlgItem(g_main, 8);
    SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)L"Red");
    SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)L"Green");
    SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)L"Blue");
    SetFocus(GetDlgItem(g_main, 2));
    while (GetMessageW(&msg, NULL, 0, 0) > 0)
    {
        if (IsDialogMessageW(g_main, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
