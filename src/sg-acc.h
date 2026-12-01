/* sg-acc.h -- what a screen reader (Narrator) reads of a window we draw
 * ourselves: an IAccessible (MSAA) for its client area whose children are
 * the window's items -- the Start menu's apps and tiles, a list we paint --,
 * handed out on WM_GETOBJECT, and EVENT_OBJECT_FOCUS when the keyboard moves
 * to another item. UI Automation reads it through its MSAA bridge, as on
 * Windows. Child ids are item index + 1.
 *
 *   static const struct sg_acc_items items = { count, name, role, state, rect, focus };
 *   case WM_GETOBJECT: { LRESULT r; if (sg_acc_getobject(hwnd, wp, lp, &items, &r)) return r; break; }
 *   ... the keyboard moved: sg_acc_focus(hwnd, index);
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef SG_ACC_H
#define SG_ACC_H


#include <windows.h>
#include <ole2.h>
#include <oleacc.h>

struct sg_acc_items
{
    LONG (*count)(void);
    BOOL (*name)(LONG i, WCHAR *buf, int cap);     /* the item's name */
    LONG (*role)(LONG i);                          /* ROLE_SYSTEM_* */
    LONG (*state)(LONG i);                         /* STATE_SYSTEM_* beyond focusable/focused */
    BOOL (*rect)(LONG i, RECT *client);            /* in the window's client coordinates */
    LONG (*focus)(void);                           /* the keyboard's item, -1 none */
    LONG window_role;                              /* the client area's role (ROLE_SYSTEM_LIST, _MENUPOPUP...) */
    const WCHAR *window_name;
};

struct sg_acc
{
    IAccessible IAccessible_iface;
    LONG ref;
    HWND hwnd;
    const struct sg_acc_items *items;
};

static inline struct sg_acc *sg_acc_impl(IAccessible *iface) { return CONTAINING_RECORD(iface, struct sg_acc, IAccessible_iface); }

/* an item from a child id, -1 for the window, -2 for none */
static inline LONG sg_acc_child(struct sg_acc *a, VARIANT v)
{
    LONG c;
    if (V_VT(&v) != VT_I4) return -2;
    c = V_I4(&v);
    if (c == CHILDID_SELF) return -1;
    return c >= 1 && c <= a->items->count() ? c - 1 : -2;
}

static HRESULT WINAPI sg_acc_QueryInterface(IAccessible *iface, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IDispatch) || IsEqualIID(riid, &IID_IAccessible))
    {
        *out = iface;
        iface->lpVtbl->AddRef(iface);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI sg_acc_AddRef(IAccessible *iface) { return InterlockedIncrement(&sg_acc_impl(iface)->ref); }
static ULONG WINAPI sg_acc_Release(IAccessible *iface)
{
    struct sg_acc *a = sg_acc_impl(iface);
    LONG r = InterlockedDecrement(&a->ref);
    if (!r) HeapFree(GetProcessHeap(), 0, a);
    return r;
}
static HRESULT WINAPI sg_acc_GetTypeInfoCount(IAccessible *i, UINT *n) { (void)i; *n = 0; return S_OK; }
static HRESULT WINAPI sg_acc_GetTypeInfo(IAccessible *i, UINT n, LCID l, ITypeInfo **t) { (void)i; (void)n; (void)l; *t = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sg_acc_GetIDsOfNames(IAccessible *i, REFIID r, LPOLESTR *n, UINT c, LCID l, DISPID *d)
{ (void)i; (void)r; (void)n; (void)c; (void)l; (void)d; return E_NOTIMPL; }
static HRESULT WINAPI sg_acc_Invoke(IAccessible *i, DISPID d, REFIID r, LCID l, WORD f, DISPPARAMS *p, VARIANT *v, EXCEPINFO *e, UINT *a)
{ (void)i; (void)d; (void)r; (void)l; (void)f; (void)p; (void)v; (void)e; (void)a; return E_NOTIMPL; }

static HRESULT WINAPI sg_acc_get_accParent(IAccessible *iface, IDispatch **out)
{
    return AccessibleObjectFromWindow(sg_acc_impl(iface)->hwnd, OBJID_WINDOW, &IID_IDispatch, (void **)out);
}
static HRESULT WINAPI sg_acc_get_accChildCount(IAccessible *iface, LONG *n) { *n = sg_acc_impl(iface)->items->count(); return S_OK; }
static HRESULT WINAPI sg_acc_get_accChild(IAccessible *iface, VARIANT v, IDispatch **out)
{
    *out = NULL;
    return sg_acc_child(sg_acc_impl(iface), v) >= 0 ? S_FALSE : E_INVALIDARG;
}
static HRESULT WINAPI sg_acc_get_accName(IAccessible *iface, VARIANT v, BSTR *out)
{
    struct sg_acc *a = sg_acc_impl(iface);
    LONG c = sg_acc_child(a, v);
    WCHAR buf[512];
    *out = NULL;
    if (c == -2) return E_INVALIDARG;
    if (c == -1)
    {
        /* no fixed name: the window's text (a link, a button we draw) */
        if (!a->items->window_name && !GetWindowTextW(a->hwnd, buf, ARRAYSIZE(buf))) return S_FALSE;
        *out = SysAllocString(a->items->window_name ? a->items->window_name : buf);
        return S_OK;
    }
    if (!a->items->name(c, buf, ARRAYSIZE(buf)) || !buf[0]) return S_FALSE;
    *out = SysAllocString(buf);
    return S_OK;
}
static HRESULT WINAPI sg_acc_get_accValue(IAccessible *iface, VARIANT v, BSTR *out) { (void)iface; (void)v; *out = NULL; return S_FALSE; }
static HRESULT WINAPI sg_acc_get_accDescription(IAccessible *iface, VARIANT v, BSTR *out) { (void)iface; (void)v; *out = NULL; return S_FALSE; }
static HRESULT WINAPI sg_acc_get_accRole(IAccessible *iface, VARIANT v, VARIANT *out)
{
    struct sg_acc *a = sg_acc_impl(iface);
    LONG c = sg_acc_child(a, v);
    if (c == -2) return E_INVALIDARG;
    V_VT(out) = VT_I4;
    V_I4(out) = c == -1 ? a->items->window_role : a->items->role(c);
    return S_OK;
}
static HRESULT WINAPI sg_acc_get_accState(IAccessible *iface, VARIANT v, VARIANT *out)
{
    struct sg_acc *a = sg_acc_impl(iface);
    LONG c = sg_acc_child(a, v), st = STATE_SYSTEM_FOCUSABLE;
    GUITHREADINFO gti; gti.cbSize = sizeof(gti);
    BOOL focused = GetGUIThreadInfo(GetWindowThreadProcessId(a->hwnd, NULL), &gti) && gti.hwndFocus == a->hwnd;
    if (c == -2) return E_INVALIDARG;
    if (c >= 0)
    {
        st |= STATE_SYSTEM_SELECTABLE | a->items->state(c);
        if (focused && a->items->focus() == c) st |= STATE_SYSTEM_FOCUSED | STATE_SYSTEM_SELECTED;
    }
    else if (focused) st |= STATE_SYSTEM_FOCUSED;
    if (!IsWindowVisible(a->hwnd)) st |= STATE_SYSTEM_INVISIBLE;
    V_VT(out) = VT_I4;
    V_I4(out) = st;
    return S_OK;
}
static HRESULT WINAPI sg_acc_get_accHelp(IAccessible *i, VARIANT v, BSTR *o) { (void)i; (void)v; *o = NULL; return S_FALSE; }
static HRESULT WINAPI sg_acc_get_accHelpTopic(IAccessible *i, BSTR *f, VARIANT v, LONG *t) { (void)i; (void)v; *f = NULL; *t = 0; return S_FALSE; }
static HRESULT WINAPI sg_acc_get_accKeyboardShortcut(IAccessible *i, VARIANT v, BSTR *o) { (void)i; (void)v; *o = NULL; return S_FALSE; }
static HRESULT WINAPI sg_acc_get_accFocus(IAccessible *iface, VARIANT *out)
{
    struct sg_acc *a = sg_acc_impl(iface);
    GUITHREADINFO gti; gti.cbSize = sizeof(gti);
    LONG f;
    V_VT(out) = VT_EMPTY;
    if (!GetGUIThreadInfo(GetWindowThreadProcessId(a->hwnd, NULL), &gti) || gti.hwndFocus != a->hwnd) return S_FALSE;
    f = a->items->focus();
    V_VT(out) = VT_I4;
    V_I4(out) = f >= 0 ? f + 1 : CHILDID_SELF;
    return S_OK;
}
static HRESULT WINAPI sg_acc_get_accSelection(IAccessible *iface, VARIANT *out)
{
    LONG f = sg_acc_impl(iface)->items->focus();
    V_VT(out) = VT_EMPTY;
    if (f < 0) return S_FALSE;
    V_VT(out) = VT_I4;
    V_I4(out) = f + 1;
    return S_OK;
}
static HRESULT WINAPI sg_acc_get_accDefaultAction(IAccessible *iface, VARIANT v, BSTR *out)
{
    struct sg_acc *a = sg_acc_impl(iface);
    *out = NULL;
    if (sg_acc_child(a, v) == -1 && a->items->window_role == ROLE_SYSTEM_LINK) { *out = SysAllocString(L"Jump"); return S_OK; }
    if (sg_acc_child(a, v) < 0) return S_FALSE;
    *out = SysAllocString(L"Open");
    return S_OK;
}
static HRESULT WINAPI sg_acc_accSelect(IAccessible *i, LONG f, VARIANT v) { (void)i; (void)f; (void)v; return DISP_E_MEMBERNOTFOUND; }
static HRESULT WINAPI sg_acc_accLocation(IAccessible *iface, LONG *x, LONG *y, LONG *w, LONG *h, VARIANT v)
{
    struct sg_acc *a = sg_acc_impl(iface);
    LONG c = sg_acc_child(a, v);
    RECT r;
    POINT p;
    *x = *y = *w = *h = 0;
    if (c == -2) return E_INVALIDARG;
    if (c == -1) GetClientRect(a->hwnd, &r);
    else if (!a->items->rect(c, &r)) return S_FALSE;
    p.x = r.left; p.y = r.top;
    ClientToScreen(a->hwnd, &p);
    *x = p.x; *y = p.y; *w = r.right - r.left; *h = r.bottom - r.top;
    return S_OK;
}
static HRESULT WINAPI sg_acc_accNavigate(IAccessible *iface, LONG dir, VARIANT v, VARIANT *out)
{
    struct sg_acc *a = sg_acc_impl(iface);
    LONG c = sg_acc_child(a, v), n = a->items->count(), to = -1;
    V_VT(out) = VT_EMPTY;
    if (c == -2) return E_INVALIDARG;
    if (c == -1) to = dir == NAVDIR_FIRSTCHILD ? 0 : dir == NAVDIR_LASTCHILD ? n - 1 : -1;
    else if (dir == NAVDIR_NEXT || dir == NAVDIR_DOWN || dir == NAVDIR_RIGHT) to = c + 1;
    else if (dir == NAVDIR_PREVIOUS || dir == NAVDIR_UP || dir == NAVDIR_LEFT) to = c - 1;
    if (to < 0 || to >= n) return S_FALSE;
    V_VT(out) = VT_I4;
    V_I4(out) = to + 1;
    return S_OK;
}
static HRESULT WINAPI sg_acc_accHitTest(IAccessible *iface, LONG x, LONG y, VARIANT *out)
{
    struct sg_acc *a = sg_acc_impl(iface);
    POINT p = { x, y };
    RECT r;
    LONG i, n = a->items->count();
    V_VT(out) = VT_EMPTY;
    ScreenToClient(a->hwnd, &p);
    GetClientRect(a->hwnd, &r);
    if (!PtInRect(&r, p)) return S_FALSE;
    V_VT(out) = VT_I4;
    V_I4(out) = CHILDID_SELF;
    for (i = 0; i < n; i++)
        if (a->items->rect(i, &r) && PtInRect(&r, p)) { V_I4(out) = i + 1; break; }
    return S_OK;
}
static HRESULT WINAPI sg_acc_accDoDefaultAction(IAccessible *i, VARIANT v) { (void)i; (void)v; return DISP_E_MEMBERNOTFOUND; }
static HRESULT WINAPI sg_acc_put_accName(IAccessible *i, VARIANT v, BSTR s) { (void)i; (void)v; (void)s; return E_NOTIMPL; }
static HRESULT WINAPI sg_acc_put_accValue(IAccessible *i, VARIANT v, BSTR s) { (void)i; (void)v; (void)s; return E_NOTIMPL; }

static IAccessibleVtbl sg_acc_vtbl =
{
    sg_acc_QueryInterface, sg_acc_AddRef, sg_acc_Release, sg_acc_GetTypeInfoCount, sg_acc_GetTypeInfo,
    sg_acc_GetIDsOfNames, sg_acc_Invoke, sg_acc_get_accParent, sg_acc_get_accChildCount, sg_acc_get_accChild,
    sg_acc_get_accName, sg_acc_get_accValue, sg_acc_get_accDescription, sg_acc_get_accRole, sg_acc_get_accState,
    sg_acc_get_accHelp, sg_acc_get_accHelpTopic, sg_acc_get_accKeyboardShortcut, sg_acc_get_accFocus,
    sg_acc_get_accSelection, sg_acc_get_accDefaultAction, sg_acc_accSelect, sg_acc_accLocation, sg_acc_accNavigate,
    sg_acc_accHitTest, sg_acc_accDoDefaultAction, sg_acc_put_accName, sg_acc_put_accValue,
};

/* WM_GETOBJECT: our client area's object (TRUE, *result set) */
static inline BOOL sg_acc_getobject(HWND hwnd, WPARAM wp, LPARAM lp, const struct sg_acc_items *items, LRESULT *result)
{
    struct sg_acc *a;
#ifdef SG_MUTANT_NO_ACC
    return FALSE;
#endif
    if ((LONG)lp != OBJID_CLIENT) return FALSE;
    if (!(a = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*a)))) return FALSE;
    a->IAccessible_iface.lpVtbl = &sg_acc_vtbl;
    a->ref = 1;
    a->hwnd = hwnd;
    a->items = items;
    *result = LresultFromObject(&IID_IAccessible, wp, (IUnknown *)&a->IAccessible_iface);
    a->IAccessible_iface.lpVtbl->Release(&a->IAccessible_iface);
    return TRUE;
}

/* the keyboard moved to item I (-1: the window) */
static inline void sg_acc_focus(HWND hwnd, LONG i)
{
    NotifyWinEvent(EVENT_OBJECT_FOCUS, hwnd, OBJID_CLIENT, i >= 0 ? i + 1 : CHILDID_SELF);
}

#endif
