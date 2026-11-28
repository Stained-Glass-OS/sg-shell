/* sg-control -- Settings > Time & Language: Date & time, Region (Speech is
 * the Control Panel's Speech Recognition page, shown in this frame).
 *
 * The clock and the zone are the machine's: changing them is root's, through
 * the elevated copy of this program and sg-admind (timezone, ntp, time).
 * The region and formats are the user's, where Windows keeps them.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include "settings.h"

enum {
    CMD_AUTO = CMD_PAGE_FIRST + 1, CMD_ZONE, CMD_TZAUTO = CMD_PAGE_FIRST + 6, CMD_CHANGE = SHIELD_ID(CMD_PAGE_FIRST + 3), CMD_DATE_CPL = CMD_PAGE_FIRST + 4,
    CMD_REGION_CPL = CMD_PAGE_FIRST + 5,
};
static WCHAR **g_zones;
static BOOL g_tz_auto;
static int g_nzones;

static void clock_text(WCHAR *out, int cch)
{
    SYSTEMTIME t;
    WCHAR d[64], h[32];
    GetLocalTime(&t);
    GetTimeFormatW(LOCALE_USER_DEFAULT, 0, &t, NULL, h, ARRAYSIZE(h));
    GetDateFormatW(LOCALE_USER_DEFAULT, DATE_LONGDATE, &t, NULL, d, ARRAYSIZE(d));
    _snwprintf(out, cch, L"%ls   %ls", h, d);
}

/* "Set time zone automatically" (sg-timezone-auto, as root): its setting,
 * or, never set, on while the zone is still UTC (a new PC) */
static BOOL tz_auto(const WCHAR *iana)
{
    char buf[8] = "";
    DWORD got = 0;
    HANDLE f = CreateFileW(L"Z:\\etc\\stained-glass\\timezone-auto", GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return !iana[0] || !lstrcmpW(iana, L"UTC") || !lstrcmpW(iana, L"Etc/UTC") || !lstrcmpW(iana, L"Etc/Universal");
    ReadFile(f, buf, sizeof(buf) - 1, &got, NULL);
    CloseHandle(f);
    return !strncmp(buf, "on", 2);
}

void set_build_datetime(void)
{
    struct zone_facts z;
    WCHAR now[128], line[300];
    const WCHAR **items;
    int y = st_title(L"Date & time"), i, sel = -1;
    BOOL ntp;
    HWND c;
    zone_get(&z);
    ntp = z.ntp;
    y = st_head(y, L"Current date and time");
    clock_text(now, ARRAYSIZE(now));
    pg_control(L"STATIC", now, SS_NOPREFIX, st_x(), y, st_w(), S(26), CMD_PAGE_FIRST + 90);
    y += S(40);
    st_toggle(&y, L"Set time automatically", ntp, CMD_AUTO);
    y = st_text(y, L"Set the date and time manually");
    c = st_button(&y, L"Change", CMD_CHANGE);
    EnableWindow(c, !ntp);
    y = st_head(y, L"Time zone");
    {
        BOOL autotz = tz_auto(z.iana);
        st_toggle(&y, L"Set time zone automatically", autotz, CMD_TZAUTO);
        g_tz_auto = autotz;
    }
    if (!g_zones) g_nzones = load_zones(&g_zones);
    items = malloc((g_nzones + 1) * sizeof(*items));
    if (items) {
        int n = g_nzones;
        for (i = 0; i < g_nzones; i++) { items[i] = g_zones[i]; if (!lstrcmpW(g_zones[i], z.iana)) sel = i; }
        /* a zone the list does not have is still the one set: show it */
        if (sel < 0 && z.iana[0]) { items[n] = z.iana; sel = n++; }
        c = st_combo(&y, NULL, items, n, sel, CMD_ZONE);
        EnableWindow(c, !g_tz_auto);   /* chosen by place while that is on */
        free(items);
    }
    /* the zones' display names already start with their offset, "(UTC+01:00) ..." */
    if (!wcsncmp(z.display, L"(UTC", 4)) lstrcpynW(line, z.display, ARRAYSIZE(line));
    else _snwprintf(line, ARRAYSIZE(line), L"(%ls) %ls", z.offset, z.display);
    y = st_para(y - S(6), line);
    if (z.dst[0]) y = st_para(y, z.dst);
    y = st_head(y, L"Related settings");
    st_link(&y, L"Date, time, and regional formatting", CMD_REGION_CPL);
    st_link(&y, L"Add clocks for different time zones", CMD_DATE_CPL);
    pg_timer(1000);
}

void set_timer_datetime(void)
{
    WCHAR now[128];
    HWND c = GetDlgItem(g_page, CMD_PAGE_FIRST + 90);
    clock_text(now, ARRAYSIZE(now));
    if (c) SetWindowTextW(c, now);
}

BOOL set_cmd_datetime(int id, int code, HWND ctl)
{
    WCHAR args[200];
    switch (id) {
    case CMD_AUTO:
        _snwprintf(args, ARRAYSIZE(args), L"/admin ntp %ls", st_checked(ctl) ? L"on" : L"off");
        if (run_elevated(args)) refresh_when_back(); else refresh_page();
        return TRUE;
    case CMD_CHANGE: if (run_elevated(L"/admin set-time")) refresh_when_back(); return TRUE;
    case CMD_TZAUTO:
        _snwprintf(args, ARRAYSIZE(args), L"/admin timezone-auto %ls", st_checked(ctl) ? L"on" : L"off");
        if (run_elevated(args)) refresh_when_back(); else refresh_page();
        return TRUE;
    case CMD_ZONE:
        if (code == CBN_SELCHANGE) {
            int i = (int)SendMessageW(ctl, CB_GETCURSEL, 0, 0);
            if (i >= 0 && i < g_nzones) {
                _snwprintf(args, ARRAYSIZE(args), L"/admin set-zone \"%ls\"", g_zones[i]);
                if (run_elevated(args)) refresh_when_back(); else refresh_page();
            }
        }
        return TRUE;
    case CMD_REGION_CPL: navigate(PG_S_REGION); return TRUE;
    case CMD_DATE_CPL: ShellExecuteW(NULL, NULL, L"ms-clock:", NULL, NULL, SW_SHOWNORMAL); return TRUE;
    }
    return FALSE;
}

/* ---- Region -------------------------------------------------------------------------------------- */
static const WCHAR INTL[] = L"Control Panel\\International";
static WCHAR g_locales[800][LOCALE_NAME_MAX_LENGTH], g_locale_names[800][96];
static int g_nlocales;
static GEOID g_geos[300];
static WCHAR g_geo_names[300][64];
static int g_ngeos;
enum { CMD_COUNTRY = CMD_PAGE_FIRST + 1, CMD_FORMAT, CMD_DATAFORMATS };

/* The values Windows keeps for the user's format in Control Panel\International,
 * all rewritten when another regional format is chosen (as intl.cpl and
 * Settings do: what was customised for the old format does not carry over).
 * Programs already running read them again (wine-sg 8500). */
static const struct { const WCHAR *value; LCTYPE type; } INTL_VALUES[] = {
    { L"iCalendarType", LOCALE_ICALENDARTYPE }, { L"iCountry", LOCALE_ICOUNTRY },
    { L"iCurrDigits", LOCALE_ICURRDIGITS }, { L"iCurrency", LOCALE_ICURRENCY },
    { L"iDigits", LOCALE_IDIGITS }, { L"NumShape", LOCALE_IDIGITSUBSTITUTION },
    { L"iFirstDayOfWeek", LOCALE_IFIRSTDAYOFWEEK }, { L"iFirstWeekOfYear", LOCALE_IFIRSTWEEKOFYEAR },
    { L"iLZero", LOCALE_ILZERO }, { L"iMeasure", LOCALE_IMEASURE }, { L"iNegCurr", LOCALE_INEGCURR },
    { L"iNegNumber", LOCALE_INEGNUMBER }, { L"iPaperSize", LOCALE_IPAPERSIZE },
    { L"s1159", LOCALE_S1159 }, { L"s2359", LOCALE_S2359 }, { L"sCurrency", LOCALE_SCURRENCY },
    { L"sDecimal", LOCALE_SDECIMAL }, { L"sGrouping", LOCALE_SGROUPING }, { L"sList", LOCALE_SLIST },
    { L"sLongDate", LOCALE_SLONGDATE }, { L"sMonDecimalSep", LOCALE_SMONDECIMALSEP },
    { L"sMonGrouping", LOCALE_SMONGROUPING }, { L"sMonThousandSep", LOCALE_SMONTHOUSANDSEP },
    { L"sNativeDigits", LOCALE_SNATIVEDIGITS }, { L"sNegativeSign", LOCALE_SNEGATIVESIGN },
    { L"sPositiveSign", LOCALE_SPOSITIVESIGN }, { L"sShortDate", LOCALE_SSHORTDATE },
    { L"sShortTime", LOCALE_SSHORTTIME }, { L"sThousand", LOCALE_STHOUSAND },
    { L"sTimeFormat", LOCALE_STIMEFORMAT }, { L"sYearMonth", LOCALE_SYEARMONTH },
    { L"iDate", LOCALE_IDATE }, { L"iTime", LOCALE_ITIME }, { L"iTimePrefix", LOCALE_ITIMEMARKPOSN },
    { L"iTLZero", LOCALE_ITLZERO }, { L"sDate", LOCALE_SDATE }, { L"sTime", LOCALE_STIME },
    { L"sLanguage", LOCALE_SABBREVLANGNAME }, { L"sCountry", LOCALE_SCOUNTRY },
};

static void announce_intl(void)
{
    DWORD_PTR r;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"intl", SMTO_ABORTIFHUNG, 2000, &r);
}

/* the user's format: its name, as chosen (LocaleName), else this program's */
static void user_format(WCHAR *cur, int cch)
{
    cur[0] = 0;
    GetUserDefaultLocaleName(cur, cch);
    reg_sz(HKEY_CURRENT_USER, INTL, L"LocaleName", cur, cch);
}

/* one value as the user has it now: Control Panel\International (read there, as
 * the choice may be newer than this program's own copy), else the format's */
static void intl_value(const WCHAR *cur, const WCHAR *value, LCTYPE type, WCHAR *out, int cch)
{
    out[0] = 0;
    reg_sz(HKEY_CURRENT_USER, INTL, value, out, cch);
    if (!out[0]) GetLocaleInfoEx(cur, type | LOCALE_NOUSEROVERRIDE, out, cch);
}

static BOOL CALLBACK add_locale(LPWSTR name, DWORD flags, LPARAM lp)
{
    WCHAR geo[16];
    GEOID id;
    int i;
    (void)flags; (void)lp;
    if (g_nlocales >= (int)ARRAYSIZE(g_locales) || !wcschr(name, L'-') || wcschr(name, L'_')) return TRUE;
    lstrcpynW(g_locales[g_nlocales], name, LOCALE_NAME_MAX_LENGTH);
    if (!GetLocaleInfoEx(name, LOCALE_SLOCALIZEDDISPLAYNAME, g_locale_names[g_nlocales], 96))
        lstrcpynW(g_locale_names[g_nlocales], name, 96);
    g_nlocales++;
    /* the countries are the locales' (Wine's GetGeoInfo has no names) */
    if (GetLocaleInfoEx(name, LOCALE_IGEOID, geo, ARRAYSIZE(geo)) && (id = _wtoi(geo)) > 0 && g_ngeos < (int)ARRAYSIZE(g_geos)) {
        for (i = 0; i < g_ngeos; i++) if (g_geos[i] == id) return TRUE;
        if (!GetLocaleInfoEx(name, LOCALE_SLOCALIZEDCOUNTRYNAME, g_geo_names[g_ngeos], 64) || !g_geo_names[g_ngeos][0]) return TRUE;
        g_geos[g_ngeos++] = id;
    }
    return TRUE;
}

static int cmp_names(const void *a, const void *b) { return lstrcmpiW(*(const WCHAR *const *)a, *(const WCHAR *const *)b); }

void set_build_region(void)
{
    static const WCHAR *litems[800], *gitems[300];
    WCHAR cur[LOCALE_NAME_MAX_LENGTH] = L"", sample[160], buf[64];
    SYSTEMTIME now;
    GEOID geo = GetUserGeoID(GEOCLASS_NATION);
    int y = st_title(L"Region"), i, lsel = -1, gsel = -1;
    if (!g_nlocales) {
        EnumSystemLocalesEx(add_locale, LOCALE_SPECIFICDATA, 0, NULL);
        /* by name, keeping the pair arrays together */
        for (i = 1; i < g_nlocales; i++) {
            int j = i;
            while (j > 0 && lstrcmpiW(g_locale_names[j - 1], g_locale_names[j]) > 0) {
                WCHAR t[96], u[LOCALE_NAME_MAX_LENGTH];
                lstrcpyW(t, g_locale_names[j]); lstrcpyW(g_locale_names[j], g_locale_names[j - 1]); lstrcpyW(g_locale_names[j - 1], t);
                lstrcpyW(u, g_locales[j]); lstrcpyW(g_locales[j], g_locales[j - 1]); lstrcpyW(g_locales[j - 1], u);
                j--;
            }
        }
    }
    if (g_ngeos) {
        for (i = 1; i < g_ngeos; i++) {
            int j = i;
            while (j > 0 && lstrcmpiW(g_geo_names[j - 1], g_geo_names[j]) > 0) {
                WCHAR t[64]; GEOID g;
                lstrcpyW(t, g_geo_names[j]); lstrcpyW(g_geo_names[j], g_geo_names[j - 1]); lstrcpyW(g_geo_names[j - 1], t);
                g = g_geos[j]; g_geos[j] = g_geos[j - 1]; g_geos[j - 1] = g;
                j--;
            }
        }
    }
    (void)cmp_names;
    user_format(cur, ARRAYSIZE(cur));
    for (i = 0; i < g_nlocales; i++) { litems[i] = g_locale_names[i]; if (!lstrcmpiW(g_locales[i], cur)) lsel = i; }
    for (i = 0; i < g_ngeos; i++) { gitems[i] = g_geo_names[i]; if (g_geos[i] == geo) gsel = i; }
    y = st_head(y, L"Country or region");
    st_combo(&y, L"Stained Glass and apps might use your country or region to give you local content", gitems, g_ngeos, gsel, CMD_COUNTRY);
    y = st_head(y, L"Regional format");
    st_combo(&y, L"Stained Glass formats dates and times based on your language and regional preferences.", litems, g_nlocales, lsel, CMD_FORMAT);
    y = st_head(y, L"Regional format data");
    GetLocalTime(&now);
    {
        /* the data as the user has it: the format's, with what was changed in
         * "Change data formats" */
        static const WCHAR *const DAYS[] = { L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday", L"Sunday" };
        WCHAR fmt[80];
        intl_value(cur, L"iFirstDayOfWeek", LOCALE_IFIRSTDAYOFWEEK, fmt, ARRAYSIZE(fmt));
        if (fmt[0] >= L'0' && fmt[0] <= L'6') y = st_row(y, L"First day of the week", DAYS[fmt[0] - L'0']);
        intl_value(cur, L"sShortDate", LOCALE_SSHORTDATE, fmt, ARRAYSIZE(fmt));
        if (GetDateFormatEx(cur, 0, &now, fmt, buf, ARRAYSIZE(buf), NULL)) y = st_row(y, L"Short date", buf);
        intl_value(cur, L"sLongDate", LOCALE_SLONGDATE, fmt, ARRAYSIZE(fmt));
        if (GetDateFormatEx(cur, 0, &now, fmt, sample, ARRAYSIZE(sample), NULL)) y = st_row(y, L"Long date", sample);
        intl_value(cur, L"sShortTime", LOCALE_SSHORTTIME, fmt, ARRAYSIZE(fmt));
        if (GetTimeFormatEx(cur, 0, &now, fmt, buf, ARRAYSIZE(buf))) y = st_row(y, L"Short time", buf);
        intl_value(cur, L"sTimeFormat", LOCALE_STIMEFORMAT, fmt, ARRAYSIZE(fmt));
        if (GetTimeFormatEx(cur, 0, &now, fmt, buf, ARRAYSIZE(buf))) y = st_row(y, L"Long time", buf);
        intl_value(cur, L"sCurrency", LOCALE_SCURRENCY, fmt, ARRAYSIZE(fmt));
        if (fmt[0]) y = st_row(y, L"Currency", fmt);
    }
    y += S(6);
    st_link(&y, L"Change data formats", CMD_DATAFORMATS);
}

/* Another regional format: every value of it, written where Windows keeps them,
 * and sg-FormatLocale naming it so a new program does not rewrite them again
 * (wine-sg 0168), then announced. */
static void apply_format(const WCHAR *name)
{
    WCHAR v[96], lcid[16];
    size_t i;
    _snwprintf(lcid, ARRAYSIZE(lcid), L"%08lx", LocaleNameToLCID(name, 0));
    reg_set_sz(HKEY_CURRENT_USER, INTL, L"LocaleName", name);
    reg_set_sz(HKEY_CURRENT_USER, INTL, L"Locale", lcid);
#ifndef SG_MUTANT_REGION_KEEP_OLD_VALUES
    for (i = 0; i < ARRAYSIZE(INTL_VALUES); i++)
        if (GetLocaleInfoEx(name, INTL_VALUES[i].type | LOCALE_NOUSEROVERRIDE, v, ARRAYSIZE(v)))
            reg_set_sz(HKEY_CURRENT_USER, INTL, INTL_VALUES[i].value, v);
    reg_set_sz(HKEY_CURRENT_USER, INTL, L"sg-FormatLocale", name);
#else
    (void)i; (void)v;
#endif
    announce_intl();
}

BOOL set_cmd_region(int id, int code, HWND ctl)
{
    int i = (int)SendMessageW(ctl, CB_GETCURSEL, 0, 0);
    if (id == CMD_DATAFORMATS) { navigate(PG_S_REGIONFMT); return TRUE; }
    if (code != CBN_SELCHANGE) return id == CMD_COUNTRY || id == CMD_FORMAT;
    if (id == CMD_COUNTRY && i >= 0 && i < g_ngeos) { SetUserGeoID(g_geos[i]); refresh_page(); return TRUE; }
    if (id == CMD_FORMAT && i >= 0 && i < g_nlocales) {
        apply_format(g_locales[i]);
        refresh_page();
        return TRUE;
    }
    return FALSE;
}

/* ---- Region > Change data formats ----------------------------------------------------------------
 * Windows 10's page: the first day of the week, short and long date, short
 * and long time, each a list of the format's own patterns (shown as today's
 * date or the time now in them), kept as the user's override of the format
 * with SetLocaleInfo -- which also updates what follows from them (iDate,
 * sDate, iTime, sTime ...) -- and announced (WM_SETTINGCHANGE "intl"). */
enum { CMD_FMT_DAY = CMD_PAGE_FIRST + 1, CMD_FMT_SDATE, CMD_FMT_LDATE, CMD_FMT_STIME, CMD_FMT_LTIME, CMD_FMT_CAL };
#define FMT_MAX 24
static struct fmt_list { WCHAR pat[FMT_MAX][80]; int n; } g_fmt[4];     /* short/long date, short/long time */
static const struct { const WCHAR *value; LCTYPE type; DWORD flags; BOOL time; } FMT_KINDS[4] = {
    { L"sShortDate", LOCALE_SSHORTDATE, DATE_SHORTDATE, FALSE }, { L"sLongDate", LOCALE_SLONGDATE, DATE_LONGDATE, FALSE },
    { L"sShortTime", LOCALE_SSHORTTIME, TIME_NOSECONDS, TRUE }, { L"sTimeFormat", LOCALE_STIMEFORMAT, 0, TRUE },
};

static void fmt_add(struct fmt_list *l, const WCHAR *pat)
{
    int i;
    if (!pat[0] || l->n >= FMT_MAX) return;
    for (i = 0; i < l->n; i++) if (!wcscmp(l->pat[i], pat)) return;
    lstrcpynW(l->pat[l->n++], pat, 80);
}

static struct fmt_list *g_fmt_fill;
static BOOL CALLBACK fmt_date_proc(LPWSTR pat, CALID cal, LPARAM lp)
{
    (void)lp;
    if (cal == CAL_GREGORIAN) fmt_add(g_fmt_fill, pat);
    return TRUE;
}
static BOOL CALLBACK fmt_time_proc(LPWSTR pat, LPARAM lp)
{
    (void)lp;
    fmt_add(g_fmt_fill, pat);
    return TRUE;
}

/* the same time with the other clock: h:mm tt <-> H:mm, as Windows offers both
 * (a 24-hour clock in English, a 12-hour one where 24 hours is the custom) */
static void fmt_other_clock(struct fmt_list *l)
{
    int i, n = l->n;
    for (i = 0; i < n; i++) {
        WCHAR out[80], *o = out;
        const WCHAR *p = l->pat[i];
        BOOL twelve = wcschr(p, L'h') != NULL;
        while (*p && o < out + 70) {
            if (*p == L'\'') {                        /* quoted text as it is */
                do *o++ = *p++; while (*p && *p != L'\'' && o < out + 70);
                if (*p) *o++ = *p++;
            } else if (twelve && *p == L't') {
                while (*p == L't') p++;
                while (o > out && o[-1] == L' ') o--;   /* "h:mm tt" -> "H:mm" */
                while (*p == L' ') p++;
            } else if (twelve && *p == L'h') { *o++ = L'H'; p++; }
            else if (!twelve && *p == L'H') { *o++ = L'h'; p++; }
            else *o++ = *p++;
        }
        *o = 0;
        if (!twelve) {                                  /* "H:mm" -> "h:mm tt" */
            if (o < out + 76) lstrcatW(out, L" tt");
        }
        fmt_add(l, out);
    }
}

static void fmt_load(const WCHAR *cur)
{
    int k;
    for (k = 0; k < 4; k++) {
        WCHAR now[80];
        g_fmt[k].n = 0;
        intl_value(cur, FMT_KINDS[k].value, FMT_KINDS[k].type, now, ARRAYSIZE(now));
        fmt_add(&g_fmt[k], now);
        /* the format's own default, so a changed one can be changed back */
        if (GetLocaleInfoEx(cur, FMT_KINDS[k].type | LOCALE_NOUSEROVERRIDE, now, ARRAYSIZE(now))) fmt_add(&g_fmt[k], now);
        g_fmt_fill = &g_fmt[k];
        if (FMT_KINDS[k].time) EnumTimeFormatsEx(fmt_time_proc, cur, FMT_KINDS[k].flags, 0);
        else EnumDateFormatsExEx(fmt_date_proc, cur, FMT_KINDS[k].flags, 0);
        if (FMT_KINDS[k].time) fmt_other_clock(&g_fmt[k]);
        else if (FMT_KINDS[k].flags == DATE_SHORTDATE) fmt_add(&g_fmt[k], L"yyyy-MM-dd");     /* ISO 8601, offered everywhere */
    }
}

void set_build_regionfmt(void)
{
    static const WCHAR *const DAYS[] = { L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday", L"Sunday" };
    static const WCHAR *const LABELS[4] = { L"Short date", L"Long date", L"Short time", L"Long time" };
    WCHAR cur[LOCALE_NAME_MAX_LENGTH], day[8], samples[FMT_MAX][128];
    const WCHAR *items[FMT_MAX];
    SYSTEMTIME now;
    int y = st_title(L"Change data formats"), k, i;
    user_format(cur, ARRAYSIZE(cur));
    fmt_load(cur);
    GetLocalTime(&now);
    {
        static const WCHAR *const CAL[] = { L"Gregorian Calendar" };
        EnableWindow(st_combo(&y, L"Calendar", CAL, 1, 0, CMD_FMT_CAL), FALSE);
    }
    intl_value(cur, L"iFirstDayOfWeek", LOCALE_IFIRSTDAYOFWEEK, day, ARRAYSIZE(day));
    st_combo(&y, L"First day of week", DAYS, 7, day[0] >= L'0' && day[0] <= L'6' ? day[0] - L'0' : 0, CMD_FMT_DAY);
    for (k = 0; k < 4; k++) {
        for (i = 0; i < g_fmt[k].n; i++) {
            BOOL ok = FMT_KINDS[k].time ? GetTimeFormatEx(cur, 0, &now, g_fmt[k].pat[i], samples[i], 128)
                                        : GetDateFormatEx(cur, 0, &now, g_fmt[k].pat[i], samples[i], 128, NULL);
            if (!ok) lstrcpynW(samples[i], g_fmt[k].pat[i], 128);
            items[i] = samples[i];
        }
        st_combo(&y, LABELS[k], items, g_fmt[k].n, 0, CMD_FMT_SDATE + k);
    }
}

BOOL set_cmd_regionfmt(int id, int code, HWND ctl)
{
    int i = (int)SendMessageW(ctl, CB_GETCURSEL, 0, 0), k = id - CMD_FMT_SDATE;
    if (code != CBN_SELCHANGE) return id >= CMD_FMT_DAY && id <= CMD_FMT_LTIME;
    if (id == CMD_FMT_DAY && i >= 0 && i < 7) {
        WCHAR v[2] = { (WCHAR)(L'0' + i), 0 };
        SetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK, v);
        announce_intl();
        return TRUE;
    }
    if (k >= 0 && k < 4 && i >= 0 && i < g_fmt[k].n) {
#ifdef SG_MUTANT_REGION_FORMAT_NOOP
        return TRUE;
#endif
        SetLocaleInfoW(LOCALE_USER_DEFAULT, FMT_KINDS[k].type, g_fmt[k].pat[i]);
        announce_intl();
        return TRUE;
    }
    return FALSE;
}
