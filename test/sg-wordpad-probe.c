/* sg-wordpad-probe -- helpers for test/wordpad-check.sh.
 *
 *   emf2bmp IN.emf OUT.bmp      play a printed page into a 24-bit BMP (96 dpi)
 *   activate TITLE              bring a window to the front
 *   fg                          print the foreground window's title
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <windows.h>
#include <stdio.h>

static int emf2bmp(const WCHAR *in, const WCHAR *out)
{
    HENHMETAFILE emf = GetEnhMetaFileW(in);
    ENHMETAHEADER eh;
    int w, h;
    BITMAPINFO bi;
    void *bits;
    HDC dc;
    HBITMAP bmp;
    RECT r;
    BITMAPFILEHEADER fh;
    FILE *f;
    if (!emf) { puts("NOEMF"); return 1; }
    GetEnhMetaFileHeader(emf, sizeof(eh), &eh);
    /* the frame is in .01 mm */
    w = MulDiv(eh.rclFrame.right - eh.rclFrame.left, 96, 2540);
    h = MulDiv(eh.rclFrame.bottom - eh.rclFrame.top, 96, 2540);
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 24;
    dc = CreateCompatibleDC(NULL);
    bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(dc, bmp);
    SetRect(&r, 0, 0, w, h);
    FillRect(dc, &r, GetStockObject(WHITE_BRUSH));
    PlayEnhMetaFile(dc, emf, &r);
    GdiFlush();
    memset(&fh, 0, sizeof(fh));
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(fh) + sizeof(bi.bmiHeader);
    fh.bfSize = fh.bfOffBits + ((w * 3 + 3) & ~3) * h;
    if (!(f = _wfopen(out, L"wb"))) return 1;
    fwrite(&fh, sizeof(fh), 1, f);
    fwrite(&bi.bmiHeader, sizeof(bi.bmiHeader), 1, f);
    fwrite(bits, ((w * 3 + 3) & ~3) * h, 1, f);
    fclose(f);
    printf("OK %d %d\n", w, h);
    return 0;
}

int wmain(int argc, WCHAR **argv)
{
    if (argc >= 4 && !wcscmp(argv[1], L"emf2bmp")) return emf2bmp(argv[2], argv[3]);
    if (argc >= 3 && !wcscmp(argv[1], L"setdib"))      /* a .bmp file's picture to the clipboard, kept for 90 s */
    {
        static BYTE data[4000000];
        FILE *f = _wfopen(argv[2], L"rb");
        size_t n = f ? fread(data, 1, sizeof(data), f) : 0;
        HWND w = CreateWindowW(L"STATIC", NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
        HGLOBAL g;
        MSG m;
        DWORD end = GetTickCount() + 90000;
        int i;
        if (n <= 14) return 1;
        for (i = 0; i < 50 && !OpenClipboard(w); i++) Sleep(100);
        g = GlobalAlloc(GMEM_MOVEABLE, n - 14);
        memcpy(GlobalLock(g), data + 14, n - 14);
        GlobalUnlock(g);
        EmptyClipboard();
        SetClipboardData(CF_DIB, g);
        CloseClipboard();
        while (GetTickCount() < end) { while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(20); }
        return 0;
    }
    if (argc >= 3 && !wcscmp(argv[1], L"activate"))
    {
        HWND w = FindWindowW(NULL, argv[2]);
        if (!w) { puts("NOWINDOW"); return 1; }
        SetForegroundWindow(w);
        puts("OK");
        return 0;
    }
    if (argc >= 2 && !wcscmp(argv[1], L"fg"))
    {
        WCHAR t[256] = L"";
        GetWindowTextW(GetForegroundWindow(), t, 256);
        printf("%ls\n", t);
        return 0;
    }
    return 2;
}
