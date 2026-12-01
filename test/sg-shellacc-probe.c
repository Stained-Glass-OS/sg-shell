/* sg-shellacc-probe -- what a screen reader and high contrast see of our own
 * shell surfaces, from another process (test/shellacc-check.sh):
 *
 *   rect CLASS            the first visible top-level or child window of CLASS:
 *                         "L T R B" of its client area on the screen, or "none"
 *   tree CLASS            its client object's children (MSAA, as UI Automation's
 *                         bridge reads them): "i|name|role|state-hex" a line
 *   wins CLASS            every window of CLASS (children too): "name|role|state-hex"
 *                         of each one's own client object
 *   close CLASS           WM_CLOSE to the top-level window of CLASS
 *   start                 opens Start (SgStartPanel's WM_USER+10, the Start button's)
 *   focus SECONDS FILE    EVENT_OBJECT_FOCUS out of context for SECONDS: "name|role"
 *                         a line in FILE (UTF-8), as Narrator hears them
 *
 * Roles are oleacc's role text (GetRoleTextW), so a line reads like Narrator.
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <windows.h>
#include <ole2.h>
#include <oleacc.h>
#include <stdio.h>

static const WCHAR *g_class;
static HWND g_found;
static FILE *g_out;

static BOOL CALLBACK find_child(HWND w, LPARAM lp)
{
    WCHAR cls[128];
    (void)lp;
    if (g_found) return FALSE;
    if (GetClassNameW(w, cls, ARRAYSIZE(cls)) && !lstrcmpiW(cls, g_class) && IsWindowVisible(w)) { g_found = w; return FALSE; }
    EnumChildWindows(w, find_child, 0);
    return !g_found;
}

static HWND find(const WCHAR *cls)
{
    g_class = cls; g_found = NULL;
    EnumWindows(find_child, 0);
    return g_found;
}

static void put(const WCHAR *fmt, ...)
{
    WCHAR line[1024];
    char u8[3072];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(line, ARRAYSIZE(line) - 1, fmt, ap);
    va_end(ap);
    line[ARRAYSIZE(line) - 1] = 0;
    WideCharToMultiByte(CP_UTF8, 0, line, -1, u8, sizeof(u8), NULL, NULL);
    fputs(u8, g_out);
    fflush(g_out);
}

static void describe(IAccessible *acc, VARIANT child, WCHAR *name, int ncap, WCHAR *role, int rcap, LONG *state)
{
    BSTR b = NULL;
    VARIANT v;
    name[0] = role[0] = 0; *state = 0;
    if (acc->lpVtbl->get_accName(acc, child, &b) == S_OK && b) { lstrcpynW(name, b, ncap); SysFreeString(b); }
    VariantInit(&v);
    if (acc->lpVtbl->get_accRole(acc, child, &v) == S_OK && V_VT(&v) == VT_I4) GetRoleTextW(V_I4(&v), role, rcap);
    VariantClear(&v);
    if (acc->lpVtbl->get_accState(acc, child, &v) == S_OK && V_VT(&v) == VT_I4) *state = V_I4(&v);
    VariantClear(&v);
}

static void CALLBACK on_focus(HWINEVENTHOOK h, DWORD ev, HWND hwnd, LONG obj, LONG child, DWORD tid, DWORD time)
{
    IAccessible *acc = NULL;
    VARIANT v;
    WCHAR name[256], role[64];
    LONG state;
    (void)h; (void)ev; (void)tid; (void)time;
    if (AccessibleObjectFromEvent(hwnd, obj, child, &acc, &v) != S_OK || !acc) return;
    describe(acc, v, name, ARRAYSIZE(name), role, ARRAYSIZE(role), &state);
    put(L"%ls|%ls\n", name, role);
    acc->lpVtbl->Release(acc);
}

static BOOL CALLBACK each_win(HWND w, LPARAM lp)
{
    WCHAR cls[128], name[256], role[64];
    IAccessible *acc;
    VARIANT self;
    LONG state;
    (void)lp;
    if (GetClassNameW(w, cls, ARRAYSIZE(cls)) && !lstrcmpiW(cls, g_class) &&
        AccessibleObjectFromWindow(w, OBJID_CLIENT, &IID_IAccessible, (void **)&acc) == S_OK)
    {
        V_VT(&self) = VT_I4; V_I4(&self) = CHILDID_SELF;
        describe(acc, self, name, ARRAYSIZE(name), role, ARRAYSIZE(role), &state);
        put(L"%ls|%ls|%lx\n", name, role, state);
        acc->lpVtbl->Release(acc);
    }
    return TRUE;
}

int wmain(int argc, WCHAR **argv)
{
    HWND w;
    g_out = stdout;
    CoInitialize(NULL);
    if (argc >= 3 && !lstrcmpW(argv[1], L"rect"))
    {
        RECT r; POINT p = { 0, 0 };
        if (!(w = find(argv[2]))) { put(L"none\n"); return 1; }
        GetClientRect(w, &r); ClientToScreen(w, &p);
        put(L"%ld %ld %ld %ld\n", p.x, p.y, p.x + r.right, p.y + r.bottom);
        return 0;
    }
    if (argc >= 2 && !lstrcmpW(argv[1], L"start"))     /* open Start, as the Start button does */
    {
        if (!(w = FindWindowW(L"SgStartPanel", NULL))) return 1;
        PostMessageW(w, WM_USER + 10, 0, 0);
        return 0;
    }
    if (argc >= 3 && !lstrcmpW(argv[1], L"close"))
    {
        if (!(w = FindWindowW(argv[2], NULL))) return 1;
        PostMessageW(w, WM_CLOSE, 0, 0);
        return 0;
    }
    if (argc >= 3 && !lstrcmpW(argv[1], L"tree"))
    {
        IAccessible *acc;
        LONG n = 0, i, state;
        WCHAR name[256], role[64];
        VARIANT v;
        if (!(w = find(argv[2]))) { put(L"none\n"); return 1; }
        if (AccessibleObjectFromWindow(w, OBJID_CLIENT, &IID_IAccessible, (void **)&acc) != S_OK) { put(L"noobject\n"); return 1; }
        acc->lpVtbl->get_accChildCount(acc, &n);
        V_VT(&v) = VT_I4; V_I4(&v) = CHILDID_SELF;
        describe(acc, v, name, ARRAYSIZE(name), role, ARRAYSIZE(role), &state);
        put(L"0|%ls|%ls|%lx\n", name, role, state);
        for (i = 1; i <= n; i++)
        {
            V_I4(&v) = i;
            describe(acc, v, name, ARRAYSIZE(name), role, ARRAYSIZE(role), &state);
            put(L"%ld|%ls|%ls|%lx\n", i, name, role, state);
        }
        acc->lpVtbl->Release(acc);
        return 0;
    }
    if (argc >= 3 && !lstrcmpW(argv[1], L"wins"))
    {
        g_class = argv[2];
        EnumWindows(each_win, 0);
        {
            HWND top = NULL;
            while ((top = FindWindowExW(NULL, top, NULL, NULL))) EnumChildWindows(top, each_win, 0);
        }
        return 0;
    }
    if (argc >= 4 && !lstrcmpW(argv[1], L"focus"))
    {
        DWORD end = GetTickCount() + _wtoi(argv[2]) * 1000;
        HWINEVENTHOOK hook;
        MSG msg;
        if (!(g_out = _wfopen(argv[3], L"w"))) return 1;
        hook = SetWinEventHook(EVENT_OBJECT_FOCUS, EVENT_OBJECT_FOCUS, NULL, on_focus, 0, 0, WINEVENT_OUTOFCONTEXT);
        if (!hook) return 1;
        put(L"ready\n");
        while ((LONG)(end - GetTickCount()) > 0)
        {
            MsgWaitForMultipleObjects(0, NULL, FALSE, 100, QS_ALLINPUT);
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        }
        UnhookWinEvent(hook);
        fclose(g_out);
        return 0;
    }
    put(L"usage: rect|tree|wins CLASS, focus SECONDS FILE\n");
    return 2;
}
