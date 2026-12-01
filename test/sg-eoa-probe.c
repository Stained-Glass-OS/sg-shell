/* sg-eoa-probe -- what every program reads of Ease of Access's text settings
 * (test/eoa-check.sh): "msg=H caption=H menu=H icon=H caret=W blink=MS", the
 * system fonts' lfHeight (NONCLIENTMETRICS, the icon title font), the text
 * cursor's width (SPI_GETCARETWIDTH) and blink time.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <windows.h>
#include <stdio.h>

int main(void)
{
    NONCLIENTMETRICSW ncm = { sizeof(ncm) };
    LOGFONTW icon;
    DWORD caret = 0;
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    SystemParametersInfoW(SPI_GETICONTITLELOGFONT, sizeof(icon), &icon, 0);
    SystemParametersInfoW(SPI_GETCARETWIDTH, 0, &caret, 0);
    printf("msg=%ld caption=%ld menu=%ld icon=%ld caret=%lu\n", ncm.lfMessageFont.lfHeight, ncm.lfCaptionFont.lfHeight,
           ncm.lfMenuFont.lfHeight, icon.lfHeight, caret);
    return 0;
}
