/* clipboard-probe -- for test/clipboard-check.sh.
 *   clipboard-probe target          a window with an edit box that has the focus, in front, for five
 *                                   minutes; every 300 ms its text and caret go to C:\target.txt
 *   clipboard-probe text STRING     copies STRING (CF_UNICODETEXT)
 *   clipboard-probe html STRING     copies STRING with an "HTML Format" of it
 *   clipboard-probe image           copies a 40x30 picture (CF_DIB)
 *   clipboard-probe exclude STRING  copies STRING marked ExcludeClipboardContentFromMonitorProcessing
 *   clipboard-probe noinclude STRING  copies STRING with CanIncludeInClipboardHistory = 0
 *   clipboard-probe get             prints the clipboard's text ("<none>" when it has none)
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later */
#include <windows.h>
#include <stdio.h>

static HGLOBAL global_of(const void *p, SIZE_T n)
{
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n);
    memcpy(GlobalLock(h), p, n);
    GlobalUnlock(h);
    return h;
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }

static int target(HINSTANCE inst)
{
    WNDCLASSW wc = { 0 };
    HWND hwnd, edit;
    MSG msg;
    DWORD end = GetTickCount() + 300000, next = 0;
    wc.lpfnWndProc = proc; wc.hInstance = inst; wc.lpszClassName = L"ClipTarget";
    RegisterClassW(&wc);
    hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"Clipboard target", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                           100, 100, 600, 300, 0, 0, inst, 0);
    edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 20, 20, 400, 28, hwnd, 0, inst, 0);
    SetForegroundWindow(hwnd);
    SetFocus(edit);
    while (GetTickCount() < end)
    {
        while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        if (GetTickCount() >= next)
        {
            WCHAR text[256] = L"";
            char utf8[1024];
            POINT caret = { 0, 0 };
            FILE *f;
            GetWindowTextW(edit, text, 256);
            GetCaretPos(&caret);
            ClientToScreen(edit, &caret);
            WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, sizeof(utf8), NULL, NULL);
            if ((f = _wfopen(L"C:\\target.tmp", L"wb")))
            {
                fprintf(f, "caret %ld,%ld\ntext %s\nfront %d\n", caret.x, caret.y, utf8, GetForegroundWindow() == hwnd);
                fclose(f);
                MoveFileExW(L"C:\\target.tmp", L"C:\\target.txt", MOVEFILE_REPLACE_EXISTING);
            }
            next = GetTickCount() + 300;
        }
        Sleep(30);
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmd, int show)
{
    int argc, i;
    WCHAR **argv = CommandLineToArgvW(cmd, &argc);
    const WCHAR *what = argc > 0 ? argv[0] : L"", *s = argc > 1 ? argv[1] : L"";
    (void)prev; (void)show;
    if (!lstrcmpW(what, L"target")) return target(inst);
    for (i = 0; i < 20 && !OpenClipboard(NULL); i++) Sleep(50);
    if (!lstrcmpW(what, L"get"))
    {
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        char utf8[1024] = "<none>";
        if (h) WideCharToMultiByte(CP_UTF8, 0, GlobalLock(h), -1, utf8, sizeof(utf8), NULL, NULL);
        CloseClipboard();
        printf("%s\n", utf8);
        return 0;
    }
    EmptyClipboard();
    if (!lstrcmpW(what, L"image"))
    {
        BITMAPINFOHEADER bi = { sizeof(bi), 40, 30, 1, 32, BI_RGB };
        BYTE *buf = calloc(1, sizeof(bi) + 40 * 30 * 4);
        DWORD *px = (DWORD *)(buf + sizeof(bi));
        int k;
        memcpy(buf, &bi, sizeof(bi));
        for (k = 0; k < 40 * 30; k++) px[k] = (k % 40 < 20) ? 0x00c03030 : 0x003030c0;
        SetClipboardData(CF_DIB, global_of(buf, sizeof(bi) + 40 * 30 * 4));
    }
    else
    {
        SetClipboardData(CF_UNICODETEXT, global_of(s, (lstrlenW(s) + 1) * sizeof(WCHAR)));
        if (!lstrcmpW(what, L"html"))
        {
            char body[512], doc[1024];
            WideCharToMultiByte(CP_UTF8, 0, s, -1, body, sizeof(body), NULL, NULL);
            snprintf(doc, sizeof(doc), "Version:0.9\r\nStartHTML:-1\r\nEndHTML:-1\r\nStartFragment:0\r\nEndFragment:0\r\n<b>%s</b>", body);
            SetClipboardData(RegisterClipboardFormatW(L"HTML Format"), global_of(doc, strlen(doc) + 1));
        }
        if (!lstrcmpW(what, L"exclude"))
            SetClipboardData(RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"), global_of("", 1));
        if (!lstrcmpW(what, L"noinclude"))
        {
            DWORD zero = 0;
            SetClipboardData(RegisterClipboardFormatW(L"CanIncludeInClipboardHistory"), global_of(&zero, sizeof(zero)));
        }
    }
    CloseClipboard();
    return 0;
}
