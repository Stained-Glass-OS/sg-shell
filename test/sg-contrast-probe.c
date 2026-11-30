/* Probe for the high contrast gate (test/contrast-check.sh).
 *
 *   probe state      HC <flags> ON <0|1> THEME <IsThemeActive> WINDOW <rrggbb> TEXT <rrggbb> HILIGHT <rrggbb>
 *   probe set on|off SPI_SETHIGHCONTRAST from a program, broadcast (WM_SETTINGCHANGE)
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <windows.h>
#include <uxtheme.h>
#include <stdio.h>
#include <string.h>

static void hex(const char *name, COLORREF c) { printf(" %s %02x%02x%02x", name, GetRValue(c), GetGValue(c), GetBValue(c)); }

int main(int argc, char **argv)
{
    HIGHCONTRASTW hc = { sizeof(hc) };
    if (argc > 1 && !strcmp(argv[1], "state"))
    {
        SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
        printf("HC %lu ON %d THEME %d", hc.dwFlags, (hc.dwFlags & HCF_HIGHCONTRASTON) != 0, IsThemeActive() ? 1 : 0);
        hex("WINDOW", GetSysColor(COLOR_WINDOW));
        hex("TEXT", GetSysColor(COLOR_WINDOWTEXT));
        hex("HILIGHT", GetSysColor(COLOR_HIGHLIGHT));
        printf("\n");
        return 0;
    }
    if (argc > 2 && !strcmp(argv[1], "set"))
    {
        SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
        hc.dwFlags = !strcmp(argv[2], "on") ? hc.dwFlags | HCF_HIGHCONTRASTON : hc.dwFlags & ~HCF_HIGHCONTRASTON;
        hc.lpszDefaultScheme = NULL;
        return !SystemParametersInfoW(SPI_SETHIGHCONTRAST, sizeof(hc), &hc, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    }
    return 2;
}
