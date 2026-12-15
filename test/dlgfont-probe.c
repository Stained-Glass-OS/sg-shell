/* dlgfont-probe (test/dlgfont-check.sh): the dialog font names measure like Liberation Sans
 * (Arial's widths, as Microsoft Sans Serif), not like Inter. Prints each width of "Video and Audio"
 * and "Audio / Video synchronisation" at 8 pt (-11) and "RESULT: PASS" when MS Shell Dlg and
 * Microsoft Sans Serif match Liberation Sans exactly and are narrower than Inter. */
#include <windows.h>
#include <stdio.h>

static void measure(HDC dc, const WCHAR *face, LONG w[2])
{
    static const WCHAR *s[2] = { L"Video and Audio", L"Audio / Video synchronisation" };
    HFONT f = CreateFontW(-11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, face);
    HGDIOBJ old = SelectObject(dc, f);
    int i;
    for (i = 0; i < 2; i++) { SIZE sz = {0}; GetTextExtentPoint32W(dc, s[i], lstrlenW(s[i]), &sz); w[i] = sz.cx; }
    SelectObject(dc, old);
    DeleteObject(f);
    printf("%ls: %ld %ld\n", face, w[0], w[1]);
}

int main(void)
{
    HDC dc = CreateCompatibleDC(NULL);
    LONG lib[2], inter[2], dlg[2], mss[2];
    int ok;

    measure(dc, L"Liberation Sans", lib);
    measure(dc, L"Inter", inter);
    measure(dc, L"MS Shell Dlg", dlg);
    measure(dc, L"Microsoft Sans Serif", mss);
    ok = lib[0] < inter[0] && dlg[0] == lib[0] && dlg[1] == lib[1] && mss[0] == lib[0] && mss[1] == lib[1];
    printf("RESULT: %s\n", ok ? "PASS" : "FAIL");
    return 0;
}
