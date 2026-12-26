/* Probe for the keyboard accessibility gate (test/access-check.sh).
 *
 *   probe state             STICKY <flags> FILTER <flags> TOGGLE <flags> MOUSE <flags>
 *   probe set sticky on|off SPI_SETSTICKYKEYS from a program, broadcast
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    STICKYKEYS sk = { sizeof(sk) };
    FILTERKEYS fk = { sizeof(fk) };
    TOGGLEKEYS tk = { sizeof(tk) };
    MOUSEKEYS mk = { sizeof(mk) };
    SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof(sk), &sk, 0);
    SystemParametersInfoW(SPI_GETFILTERKEYS, sizeof(fk), &fk, 0);
    SystemParametersInfoW(SPI_GETTOGGLEKEYS, sizeof(tk), &tk, 0);
    SystemParametersInfoW(SPI_GETMOUSEKEYS, sizeof(mk), &mk, 0);
    if (argc > 1 && !strcmp(argv[1], "state"))
    {
        printf("STICKY %lu FILTER %lu TOGGLE %lu MOUSE %lu\n", sk.dwFlags, fk.dwFlags, tk.dwFlags, mk.dwFlags);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "indicator"))   /* what the Sticky Keys icon in the notification area says */
    {
        char text[256] = "none";
        HWND hwnd = FindWindowA("SgStickyIndicator", NULL);
        if (hwnd) GetWindowTextA(hwnd, text, sizeof(text));
        puts(text);
        return 0;
    }
    if (argc > 3 && !strcmp(argv[1], "set") && !strcmp(argv[2], "sticky"))
    {
        /* a program with a window, on the shell's desktop: the broadcast reaches its windows */
        CreateWindowExW(0, L"STATIC", L"probe", WS_POPUP, 0, 0, 1, 1, NULL, NULL, NULL, NULL);
        sk.dwFlags = !strcmp(argv[3], "on") ? sk.dwFlags | SKF_STICKYKEYSON : sk.dwFlags & ~SKF_STICKYKEYSON;
        return !SystemParametersInfoW(SPI_SETSTICKYKEYS, sizeof(sk), &sk, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    }
    return 2;
}
