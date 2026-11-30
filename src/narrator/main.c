/* sg-narrator -- Narrator (narrator.exe; Win+Ctrl+Enter), the screen reader.
 *
 * Windows' Narrator reads what has the keyboard focus through UI Automation,
 * and so does this one: IUIAutomation's focus-changed events (Wine's
 * uiautomationcore, which also bridges MSAA's EVENT_OBJECT_FOCUS and the
 * standard IAccessible proxies of Win32 controls) give the element; its name,
 * control type, state (toggle, expand/collapse, selected, unavailable) and
 * value are spoken -- "Save, button"; "Word wrap, check box, checked";
 * "File name, edit, notes.txt". A window coming to the front is announced by
 * its title first ("Untitled - Notepad, window"), and when its focus is not
 * an element UI Automation knows, the window alone is. A focused control
 * changing state or value (a check box ticked with Space, a slider moved) is
 * spoken again: EVENT_OBJECT_STATECHANGE / VALUECHANGE / NAMECHANGE.
 *
 * TYPING. A low-level keyboard hook echoes each character typed ("Hear
 * characters as you type") and each word when it ends ("Hear words as you
 * type"). Never a password: into an element whose IsPassword is set Narrator
 * says "star" (UIA_IsPasswordPropertyId; MSAA's STATE_SYSTEM_PROTECTED).
 * Ctrl stops the speech, as on Windows.
 *
 * NARRATOR KEY. Insert (Windows also takes Caps Lock; X has already toggled
 * Caps Lock before any Windows program sees the key, so here Insert alone):
 *   Insert+Tab  read the focused item again    Insert+T  read the window title
 *   Insert+Plus / Insert+Minus  faster / slower  Insert+Esc  turn Narrator off
 *   Insert+F1   the list of commands
 *
 * SPEECH is SAPI (ISpVoice; Wine's msttsengine on eSpeak NG, wine-sg 9418), the
 * voice, speed, pitch and volume Windows keeps in HKCU\Software\Microsoft\
 * Narrator (SpeechVoice, SpeechSpeed 0-20, SpeechPitch 0-20, SpeechVolume
 * 0-100; EchoChars, EchoWords). Settings > Ease of Access > Narrator writes
 * them and tells a running Narrator (/reload).
 *
 * THE FOCUS RECTANGLE. Windows draws a box round what Narrator reads, for the
 * people beside the user: a topmost, click-through, never-active window
 * outlines the element's bounding rectangle.
 *
 * WHILE IT RUNS SPI_GETSCREENREADER says so (programs that ask behave as for
 * a screen reader), and Linux programs are read by Orca, their screen reader
 * through AT-SPI, when it is installed: started with `orca --replace`, ended
 * with `orca --quit` -- Windows programs have no AT-SPI side, so the two never
 * read the same thing.
 *
 * One instance (mutex Local\StainedGlassNarrator, window class SgNarrator --
 * what explorer's Win+Ctrl+Enter looks for: running, it is closed). A second
 * start hands its command line over (WM_COPYDATA): /close, /reload.
 *
 * SG_NARRATOR_DUMP=<file>: every utterance, a UTF-8 line each, and READY /
 * CLOSED (the gate's ears). SG_NARRATOR_MUTE=1: no audio (gates).
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#define COBJMACROS
#include <windows.h>
#include <ole2.h>
#include <oleacc.h>
#include <uiautomation.h>
#include <sapi.h>
#include <stdio.h>
#include <wchar.h>
#include "../sg-dpi.h"

#define CLASS_NAME   L"SgNarrator"
#define RECT_CLASS   L"SgNarratorRect"
#define REGKEY       L"Software\\Microsoft\\Narrator"
#define WM_APP_SAY   (WM_APP + 1)   /* lParam: heap WCHAR* (freed here), wParam: SAY_* */
#define WM_APP_RECT  (WM_APP + 2)   /* lParam: heap RECT* */
#define SAY_PURGE    1              /* stop what is being said first */
#define SAY_FOCUS    2              /* an element's description: queued after a title just said */
#define IDC_SETTINGS 101
#define IDC_EXIT     102
#define NARRATOR_VK  VK_INSERT

static HINSTANCE g_inst;
static HWND g_main, g_rect;
static WCHAR g_dump[MAX_PATH];
static BOOL g_mute, g_trace;
static ISpVoice *g_voice;
static IUIAutomation *g_uia;
static IUIAutomationFocusChangedEventHandler *g_handler;
static BOOL g_uia_events;               /* the UIA focus handler is registered */
static HWINEVENTHOOK g_hook_fg, g_hook_focus, g_hook_change;
static HHOOK g_kbhook;
static BOOL g_echo_chars = TRUE, g_echo_words = TRUE;
static int g_speed = 10, g_pitch = 10, g_volume = 100;
static DWORD g_title_tick;              /* when a window title was last said */
static BOOL g_narrator_down, g_narrator_used;
static WCHAR g_word[128];
static int g_word_len;
static BOOL g_orca;

/* what the focus handler (another thread) learnt of the focused element */
static CRITICAL_SECTION g_cs;
static WCHAR g_focus_text[1024];
static BOOL g_focus_password;
static BOOL g_focus_editable;   /* typing goes into text: echo it */
static HWND g_focus_hwnd;

/* ---- the gate's ears --------------------------------------------------------------------------- */
static void dump_line(const WCHAR *text)
{
    char buf[4096];
    HANDLE f;
    DWORD w;
    int n;
    if (!g_dump[0]) return;
    n = WideCharToMultiByte(CP_UTF8, 0, text, -1, buf, sizeof(buf) - 2, NULL, NULL);
    if (n <= 0) return;
    buf[n - 1] = '\n';
    f = CreateFileW(g_dump, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, buf, n, &w, NULL);
    CloseHandle(f);
}

/* ---- settings ---------------------------------------------------------------------------------- */
static DWORD reg_get(const WCHAR *name, DWORD def)
{
    DWORD v = def, size = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, REGKEY, name, RRF_RT_REG_DWORD, NULL, &v, &size)) v = def;
    return v;
}

static void reg_put(const WCHAR *name, DWORD v)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, REGKEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL)) return;
    RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE *)&v, sizeof(v));
    RegCloseKey(k);
}

/* the voice Settings chose (a SAPI token id), else the default one */
static void apply_voice(void)
{
    WCHAR id[512];
    DWORD size = sizeof(id);
    ISpObjectToken *token = NULL;
    if (!g_voice) return;
    if (!RegGetValueW(HKEY_CURRENT_USER, REGKEY, L"SpeechVoice", RRF_RT_REG_SZ, NULL, id, &size) && id[0])
    {
        if (SUCCEEDED(CoCreateInstance(&CLSID_SpObjectToken, NULL, CLSCTX_ALL, &IID_ISpObjectToken, (void **)&token)))
        {
            if (SUCCEEDED(ISpObjectToken_SetId(token, NULL, id, FALSE))) ISpVoice_SetVoice(g_voice, token);
            ISpObjectToken_Release(token);
        }
    }
    ISpVoice_SetRate(g_voice, g_speed - 10);
    ISpVoice_SetVolume(g_voice, (USHORT)g_volume);
}

static void load_settings(void)
{
    g_speed = (int)reg_get(L"SpeechSpeed", 10);
    if (g_speed < 0 || g_speed > 20) g_speed = 10;
    g_pitch = (int)reg_get(L"SpeechPitch", 10);
    if (g_pitch < 0 || g_pitch > 20) g_pitch = 10;
    g_volume = (int)reg_get(L"SpeechVolume", 100);
    if (g_volume < 0 || g_volume > 100) g_volume = 100;
    g_echo_chars = reg_get(L"EchoChars", 1) != 0;
    g_echo_words = reg_get(L"EchoWords", 1) != 0;
    apply_voice();
}

/* ---- speech ------------------------------------------------------------------------------------ */
static void say(const WCHAR *text, DWORD flags)
{
    WCHAR buf[1100];
    DWORD sp = SPF_ASYNC | SPF_IS_XML;
    const WCHAR *s;
    WCHAR *o = buf, *end = buf + ARRAYSIZE(buf) - 40;
    if (!text || !*text) return;
    if (flags & SAY_PURGE) sp |= SPF_PURGEBEFORESPEAK;
    dump_line(text);
    if (!g_voice || g_mute) return;
    /* the pitch as SAPI XML (ISpVoice has no SetPitch), the text escaped */
    o += swprintf(o, 40, L"<pitch absmiddle=\"%d\">", (g_pitch - 10));
    for (s = text; *s && o < end; s++)
    {
        if (*s == '<') { wcscpy(o, L"&lt;"); o += 4; }
        else if (*s == '&') { wcscpy(o, L"&amp;"); o += 5; }
        else if (*s == '>') { wcscpy(o, L"&gt;"); o += 4; }
        else *o++ = *s;
    }
    wcscpy(o, L"</pitch>");
    ISpVoice_Speak(g_voice, buf, sp, NULL);
}

static void stop_speech(void)
{
    if (g_voice && !g_mute) ISpVoice_Speak(g_voice, NULL, SPF_ASYNC | SPF_PURGEBEFORESPEAK, NULL);
}

/* from any thread: said on the main one */
static void post_say(const WCHAR *text, DWORD flags)
{
    WCHAR *copy = _wcsdup(text);
    if (copy && !PostMessageW(g_main, WM_APP_SAY, flags, (LPARAM)copy)) free(copy);
}

/* ---- describing an element --------------------------------------------------------------------- */
static const WCHAR *control_type_name(CONTROLTYPEID id)
{
    switch (id)
    {
    case UIA_ButtonControlTypeId: return L"button";
    case UIA_CalendarControlTypeId: return L"calendar";
    case UIA_CheckBoxControlTypeId: return L"check box";
    case UIA_ComboBoxControlTypeId: return L"combo box";
    case UIA_EditControlTypeId: return L"edit";
    case UIA_HyperlinkControlTypeId: return L"link";
    case UIA_ImageControlTypeId: return L"image";
    case UIA_ListItemControlTypeId: return L"list item";
    case UIA_ListControlTypeId: return L"list";
    case UIA_MenuControlTypeId: return L"menu";
    case UIA_MenuBarControlTypeId: return L"menu bar";
    case UIA_MenuItemControlTypeId: return L"menu item";
    case UIA_ProgressBarControlTypeId: return L"progress bar";
    case UIA_RadioButtonControlTypeId: return L"radio button";
    case UIA_ScrollBarControlTypeId: return L"scroll bar";
    case UIA_SliderControlTypeId: return L"slider";
    case UIA_SpinnerControlTypeId: return L"spinner";
    case UIA_StatusBarControlTypeId: return L"status bar";
    case UIA_TabControlTypeId: return L"tab";
    case UIA_TabItemControlTypeId: return L"tab item";
    case UIA_TextControlTypeId: return L"text";
    case UIA_ToolBarControlTypeId: return L"tool bar";
    case UIA_ToolTipControlTypeId: return L"tool tip";
    case UIA_TreeControlTypeId: return L"tree";
    case UIA_TreeItemControlTypeId: return L"tree item";
    case UIA_GroupControlTypeId: return L"group";
    case UIA_DataGridControlTypeId: return L"data grid";
    case UIA_DataItemControlTypeId: return L"item";
    case UIA_DocumentControlTypeId: return L"document";
    case UIA_SplitButtonControlTypeId: return L"split button";
    case UIA_WindowControlTypeId: return L"window";
    case UIA_PaneControlTypeId: return L"pane";
    case UIA_HeaderControlTypeId: return L"header";
    case UIA_HeaderItemControlTypeId: return L"header item";
    case UIA_TableControlTypeId: return L"table";
    case UIA_TitleBarControlTypeId: return L"title bar";
    case UIA_SeparatorControlTypeId: return L"separator";
    }
    return L"";
}

static void append(WCHAR *out, size_t cap, const WCHAR *part)
{
    size_t n = wcslen(out);
    if (!part || !*part || n + 3 >= cap) return;
    if (n) { out[n++] = ','; out[n++] = ' '; out[n] = 0; }
    lstrcpynW(out + n, part, (int)(cap - n));
}

/* "Name, type, state, value" -- what Narrator says of an element. The state and
 * value come from UIA's patterns (Toggle, ExpandCollapse, SelectionItem, Value,
 * RangeValue) and, for an element that has none of them -- a Win32 control
 * known only through its MSAA proxy --, from LegacyIAccessible's state and value. */
static void describe(IUIAutomationElement *el, WCHAR *out, size_t cap, BOOL *password, RECT *rect)
{
    BSTR name = NULL, value = NULL;
    CONTROLTYPEID type = 0;
    BOOL enabled = TRUE, pw = FALSE, got_toggle = FALSE, got_expand = FALSE, got_sel = FALSE, got_value = FALSE;
    BOOL selectable;
    int legacy_child = 0;
    IUnknown *pat = NULL;
    VARIANT v;
    out[0] = 0;
    IUIAutomationElement_get_CurrentName(el, &name);
    IUIAutomationElement_get_CurrentControlType(el, &type);
    IUIAutomationElement_get_CurrentIsEnabled(el, &enabled);
    IUIAutomationElement_get_CurrentIsPassword(el, &pw);
    if (rect && FAILED(IUIAutomationElement_get_CurrentBoundingRectangle(el, rect))) SetRectEmpty(rect);
    append(out, cap, name);
    if (!enabled) append(out, cap, L"unavailable");
    append(out, cap, control_type_name(type));
    selectable = type == UIA_ListItemControlTypeId || type == UIA_TabItemControlTypeId || type == UIA_TreeItemControlTypeId ||
                 type == UIA_DataItemControlTypeId;

    if (SUCCEEDED(IUIAutomationElement_GetCurrentPattern(el, UIA_TogglePatternId, &pat)) && pat)
    {
        enum ToggleState ts = ToggleState_Off;
        IUIAutomationTogglePattern *tp = NULL;
        if (SUCCEEDED(IUnknown_QueryInterface(pat, &IID_IUIAutomationTogglePattern, (void **)&tp)))
        {
            if (SUCCEEDED(IUIAutomationTogglePattern_get_CurrentToggleState(tp, &ts)))
            {
                got_toggle = TRUE;
                if (type == UIA_ButtonControlTypeId) append(out, cap, ts == ToggleState_On ? L"on" : L"off");
                else append(out, cap, ts == ToggleState_On ? L"checked" :
                            ts == ToggleState_Indeterminate ? L"partially checked" : L"not checked");
            }
            IUIAutomationTogglePattern_Release(tp);
        }
        IUnknown_Release(pat);
        pat = NULL;
    }
    if (SUCCEEDED(IUIAutomationElement_GetCurrentPattern(el, UIA_ExpandCollapsePatternId, &pat)) && pat)
    {
        enum ExpandCollapseState es;
        IUIAutomationExpandCollapsePattern *ep = NULL;
        if (SUCCEEDED(IUnknown_QueryInterface(pat, &IID_IUIAutomationExpandCollapsePattern, (void **)&ep)))
        {
            if (SUCCEEDED(IUIAutomationExpandCollapsePattern_get_CurrentExpandCollapseState(ep, &es)))
            {
                got_expand = TRUE;
                if (es != ExpandCollapseState_LeafNode)
                    append(out, cap, es == ExpandCollapseState_Expanded ? L"expanded" : L"collapsed");
            }
            IUIAutomationExpandCollapsePattern_Release(ep);
        }
        IUnknown_Release(pat);
        pat = NULL;
    }
    if (selectable && SUCCEEDED(IUIAutomationElement_GetCurrentPattern(el, UIA_SelectionItemPatternId, &pat)) && pat)
    {
        BOOL sel = FALSE;
        IUIAutomationSelectionItemPattern *sp = NULL;
        if (SUCCEEDED(IUnknown_QueryInterface(pat, &IID_IUIAutomationSelectionItemPattern, (void **)&sp)))
        {
            if (SUCCEEDED(IUIAutomationSelectionItemPattern_get_CurrentIsSelected(sp, &sel)))
            {
                got_sel = TRUE;
                if (sel) append(out, cap, L"selected");
            }
            IUIAutomationSelectionItemPattern_Release(sp);
        }
        IUnknown_Release(pat);
        pat = NULL;
    }
    if (SUCCEEDED(IUIAutomationElement_GetCurrentPattern(el, UIA_ValuePatternId, &pat)) && pat)
    {
        IUIAutomationValuePattern *vp = NULL;
        if (SUCCEEDED(IUnknown_QueryInterface(pat, &IID_IUIAutomationValuePattern, (void **)&vp)))
        {
            if (SUCCEEDED(IUIAutomationValuePattern_get_CurrentValue(vp, &value))) got_value = TRUE;
            else value = NULL;
            IUIAutomationValuePattern_Release(vp);
        }
        IUnknown_Release(pat);
        pat = NULL;
    }
    else if (SUCCEEDED(IUIAutomationElement_GetCurrentPattern(el, UIA_RangeValuePatternId, &pat)) && pat)
    {
        IUIAutomationRangeValuePattern *rp = NULL;
        double d;
        if (SUCCEEDED(IUnknown_QueryInterface(pat, &IID_IUIAutomationRangeValuePattern, (void **)&rp)))
        {
            if (SUCCEEDED(IUIAutomationRangeValuePattern_get_CurrentValue(rp, &d)))
            {
                WCHAR num[32];
                swprintf(num, ARRAYSIZE(num), L"%g", d);
                value = SysAllocString(num);
                got_value = TRUE;
            }
            IUIAutomationRangeValuePattern_Release(rp);
        }
        IUnknown_Release(pat);
        pat = NULL;
    }
    /* a Win32 control through its MSAA proxy: MSAA's state and value */
#ifdef SG_MUTANT_NARRATOR_NO_LEGACY
    if (0)
#endif
    if (SUCCEEDED(IUIAutomationElement_GetCurrentPattern(el, UIA_LegacyIAccessiblePatternId, &pat)) && pat)
    {
        IUIAutomationLegacyIAccessiblePattern *lp = NULL;
        DWORD st = 0;
        if (SUCCEEDED(IUnknown_QueryInterface(pat, &IID_IUIAutomationLegacyIAccessiblePattern, (void **)&lp)))
        {
            if (SUCCEEDED(IUIAutomationLegacyIAccessiblePattern_get_CurrentState(lp, &st)))
            {
                if (st & STATE_SYSTEM_PROTECTED) pw = TRUE;
                if (!got_toggle && (type == UIA_CheckBoxControlTypeId || type == UIA_RadioButtonControlTypeId))
                    append(out, cap, (st & STATE_SYSTEM_CHECKED) ? L"checked" :
                                     (st & STATE_SYSTEM_MIXED) ? L"partially checked" : L"not checked");
                else if (!got_toggle && (st & STATE_SYSTEM_PRESSED) && type == UIA_ButtonControlTypeId)
                    append(out, cap, L"pressed");
                if (!got_expand && (st & STATE_SYSTEM_EXPANDED)) append(out, cap, L"expanded");
                else if (!got_expand && (st & STATE_SYSTEM_COLLAPSED)) append(out, cap, L"collapsed");
                if (!got_sel && selectable && (st & STATE_SYSTEM_SELECTED)) append(out, cap, L"selected");
            }
            if (!got_value && SUCCEEDED(IUIAutomationLegacyIAccessiblePattern_get_CurrentValue(lp, &value))) got_value = TRUE;
            if (selectable && !legacy_child &&
                FAILED(IUIAutomationLegacyIAccessiblePattern_get_CurrentChildId(lp, &legacy_child)))
                legacy_child = 0;
            IUIAutomationLegacyIAccessiblePattern_Release(lp);
        }
        IUnknown_Release(pat);
        pat = NULL;
    }
    if (got_value && !pw)
    {
        if (value && *value && (!name || wcscmp(name, value)))
        {
            WCHAR shortv[400];
            lstrcpynW(shortv, value, ARRAYSIZE(shortv));
            append(out, cap, shortv);
        }
        else if (type == UIA_EditControlTypeId && (!value || !*value)) append(out, cap, L"blank");
    }
    if (password) *password = pw;
    /* "3 of 10" where the provider knows (Windows 10's PositionInSet/SizeOfSet) */
    VariantInit(&v);
    if (SUCCEEDED(IUIAutomationElement_GetCurrentPropertyValue(el, 30152 /* PositionInSet */, &v)) && V_VT(&v) == VT_I4 &&
        V_I4(&v) > 0)
    {
        int pos = V_I4(&v);
        VariantClear(&v);
        if (SUCCEEDED(IUIAutomationElement_GetCurrentPropertyValue(el, 30153 /* SizeOfSet */, &v)) && V_VT(&v) == VT_I4 &&
            V_I4(&v) >= pos)
        {
            WCHAR num[48];
            swprintf(num, ARRAYSIZE(num), L"%d of %d", pos, V_I4(&v));
            append(out, cap, num);
        }
    }
    else if (legacy_child > 0)
    {
        /* an MSAA item: its child id is its place, the control's child count the set */
        GUITHREADINFO gti = { sizeof(gti) };
        IAccessible *acc = NULL;
        LONG count = 0;
        if (GetGUIThreadInfo(0, &gti) && gti.hwndFocus &&
            SUCCEEDED(AccessibleObjectFromWindow(gti.hwndFocus, OBJID_CLIENT, &IID_IAccessible, (void **)&acc)) && acc)
        {
            if (SUCCEEDED(IAccessible_get_accChildCount(acc, &count)) && count >= legacy_child)
            {
                WCHAR num[48];
                swprintf(num, ARRAYSIZE(num), L"%d of %ld", legacy_child, count);
                append(out, cap, num);
            }
            IAccessible_Release(acc);
        }
    }
    VariantClear(&v);
    SysFreeString(name);
    SysFreeString(value);
}

/* the parts of NEW not in OLD ("Word wrap, check box, checked" after "..., not checked": "checked") */
static void changed_parts(const WCHAR *old, const WCHAR *new, WCHAR *out, size_t cap)
{
    WCHAR buf[1024], obuf[1024], *tok, *ctx = NULL;
    out[0] = 0;
    lstrcpynW(buf, new, ARRAYSIZE(buf));
    for (tok = wcstok_s(buf, L",", &ctx); tok; tok = wcstok_s(NULL, L",", &ctx))
    {
        WCHAR *o, *octx = NULL;
        BOOL found = FALSE;
        while (*tok == ' ') tok++;
        if (!*tok) continue;
        lstrcpynW(obuf, old, ARRAYSIZE(obuf));
        for (o = wcstok_s(obuf, L",", &octx); o && !found; o = wcstok_s(NULL, L",", &octx))
        {
            while (*o == ' ') o++;
            found = !wcscmp(o, tok);
        }
        if (!found) append(out, cap, tok);
    }
}

#define SAY_CHANGE 4    /* a change of the focused element: only what changed */

static void focus_element(IUIAutomationElement *el, DWORD flags)
{
    WCHAR text[1024], old[1024], diff[1024];
    BOOL pw = FALSE;
    RECT r, *rp;
    UIA_HWND h = 0;
    CONTROLTYPEID type = 0;
    IUIAutomationElement_get_CurrentNativeWindowHandle(el, &h);
    IUIAutomationElement_get_CurrentControlType(el, &type);
    /* a control's window object (its HWND provider) rather than the control: its
     * client object, MSAA's control, follows -- that one is said */
    if (type == UIA_WindowControlTypeId && (!h || (GetWindowLongW((HWND)h, GWL_STYLE) & WS_CHILD)))
    {
        IUIAutomationElement *focus = NULL;
        CONTROLTYPEID ftype = 0;
        if (!g_uia || FAILED(IUIAutomation_GetFocusedElement(g_uia, &focus)) || !focus) return;
        IUIAutomationElement_get_CurrentControlType(focus, &ftype);
        if (ftype != UIA_WindowControlTypeId) focus_element(focus, flags);
        IUIAutomationElement_Release(focus);
        return;
    }
    describe(el, text, ARRAYSIZE(text), &pw, &r);
    EnterCriticalSection(&g_cs);
    lstrcpynW(old, g_focus_text, ARRAYSIZE(old));
    lstrcpynW(g_focus_text, text, ARRAYSIZE(g_focus_text));
    g_focus_password = pw;
    if (!(flags & SAY_CHANGE))
    {
        g_focus_editable = type == UIA_EditControlTypeId || type == UIA_DocumentControlTypeId ||
                           type == UIA_ComboBoxControlTypeId;
        g_word_len = 0;
    }
    if (h) g_focus_hwnd = (HWND)h;
    LeaveCriticalSection(&g_cs);
    if ((rp = malloc(sizeof(*rp)))) { *rp = r; if (!PostMessageW(g_main, WM_APP_RECT, 0, (LPARAM)rp)) free(rp); }
    if (flags & SAY_CHANGE)
    {
        /* text typed into an edit is echoed as it is typed, not read back */
        if (type == UIA_EditControlTypeId || type == UIA_DocumentControlTypeId) return;
        changed_parts(old, text, diff, ARRAYSIZE(diff));
        if (diff[0]) post_say(diff, SAY_PURGE);
        return;
    }
    if (text[0]) post_say(text, flags);
}

/* ---- UI Automation's focus-changed events (its own thread) ------------------------------------- */
static HRESULT WINAPI fh_QueryInterface(IUIAutomationFocusChangedEventHandler *iface, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IUIAutomationFocusChangedEventHandler))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI fh_AddRef(IUIAutomationFocusChangedEventHandler *iface) { (void)iface; return 2; }
static ULONG WINAPI fh_Release(IUIAutomationFocusChangedEventHandler *iface) { (void)iface; return 1; }
static HRESULT WINAPI fh_HandleFocusChangedEvent(IUIAutomationFocusChangedEventHandler *iface, IUIAutomationElement *sender)
{
    (void)iface;
    if (sender) focus_element(sender, SAY_FOCUS);
    return S_OK;
}
static IUIAutomationFocusChangedEventHandlerVtbl fh_vtbl =
{
    fh_QueryInterface, fh_AddRef, fh_Release, fh_HandleFocusChangedEvent
};
static IUIAutomationFocusChangedEventHandler fh_obj = { &fh_vtbl };

/* ---- WinEvents (the main thread) --------------------------------------------------------------- */
static BOOL own_window(HWND hwnd)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    return pid == GetCurrentProcessId();
}

/* the element MSAA has for an event, through UIA (or MSAA's own name and role when UIA has none) */
static void msaa_event_element(HWND hwnd, LONG obj, LONG child, DWORD flags)
{
    IAccessible *acc = NULL;
    VARIANT vchild;
    IUIAutomationElement *el = NULL;
    if (FAILED(AccessibleObjectFromEvent(hwnd, obj, child, &acc, &vchild)) || !acc) return;
    if (g_uia && SUCCEEDED(IUIAutomation_ElementFromIAccessible(g_uia, acc, V_VT(&vchild) == VT_I4 ? V_I4(&vchild) : 0, &el)) && el)
    {
        focus_element(el, flags);
        IUIAutomationElement_Release(el);
    }
    else
    {
        BSTR name = NULL;
        WCHAR text[512] = L"";
        if (SUCCEEDED(IAccessible_get_accName(acc, vchild, &name)) && name) append(text, ARRAYSIZE(text), name);
        SysFreeString(name);
        if (text[0]) say(text, flags & SAY_PURGE);
    }
    IAccessible_Release(acc);
    VariantClear(&vchild);
}

static void say_window(HWND hwnd)
{
    WCHAR title[512], text[600];
    if (!hwnd || !GetWindowTextW(hwnd, title, ARRAYSIZE(title)) || !title[0]) return;
    swprintf(text, ARRAYSIZE(text), L"%ls, window", title);
    say(text, SAY_PURGE);
    g_title_tick = GetTickCount();
}

#define TIMER_FOCUS 1
static DWORD g_focus_said;      /* when an element was last described */

/* what has the focus, through UIA: after a window came to the front with no
 * focus event of its own (its focus did not move) */
static void say_focused_now(void)
{
    IUIAutomationElement *el = NULL;
    if (g_uia && SUCCEEDED(IUIAutomation_GetFocusedElement(g_uia, &el)) && el)
    {
        UIA_HWND h = 0;
        IUIAutomationElement_get_CurrentNativeWindowHandle(el, &h);
        if (!h || !own_window((HWND)h)) focus_element(el, SAY_FOCUS);
        IUIAutomationElement_Release(el);
    }
}

static void CALLBACK win_event(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG obj, LONG child, DWORD thread, DWORD time)
{
    (void)hook; (void)thread; (void)time;
    if (g_trace)
    {
        WCHAR t[128];
        swprintf(t, ARRAYSIZE(t), L"EVENT %04lx hwnd %p obj %ld child %ld", event, hwnd, obj, child);
        dump_line(t);
    }
    if (!hwnd || own_window(hwnd)) return;
    switch (event)
    {
    case EVENT_SYSTEM_FOREGROUND:
        say_window(hwnd);
        SetTimer(g_main, TIMER_FOCUS, 350, NULL);
        break;
    case EVENT_OBJECT_FOCUS:
        if (!g_uia_events) msaa_event_element(hwnd, obj, child, SAY_FOCUS);
        else if (child != CHILDID_SELF && obj == OBJID_CLIENT)
        {
            /* an item inside a control (a list's): UI Automation's focus events
             * follow windows, so the item is asked for here */
            IUIAutomationElement *el = NULL;
            if (g_uia && SUCCEEDED(IUIAutomation_GetFocusedElement(g_uia, &el)) && el)
            {
                focus_element(el, SAY_FOCUS);
                IUIAutomationElement_Release(el);
            }
        }
        break;
    case EVENT_OBJECT_STATECHANGE:
    case EVENT_OBJECT_VALUECHANGE:
    case EVENT_OBJECT_NAMECHANGE:
    {
        /* the focused control's own change: what changed is said */
        IUIAutomationElement *el = NULL;
        HWND focus;
        GUITHREADINFO gti = { sizeof(gti) };
        focus = GetGUIThreadInfo(0, &gti) ? gti.hwndFocus : NULL;
        if (obj != OBJID_CLIENT || hwnd != focus || !g_uia) break;
        if (SUCCEEDED(IUIAutomation_GetFocusedElement(g_uia, &el)) && el)
        {
            focus_element(el, SAY_CHANGE);
            IUIAutomationElement_Release(el);
        }
        break;
    }
    }
}

/* ---- the keyboard ------------------------------------------------------------------------------ */
static void say_focus_again(void)
{
    WCHAR text[1024];
    EnterCriticalSection(&g_cs);
    lstrcpynW(text, g_focus_text, ARRAYSIZE(text));
    LeaveCriticalSection(&g_cs);
    if (g_uia)
    {
        IUIAutomationElement *el = NULL;
        if (SUCCEEDED(IUIAutomation_GetFocusedElement(g_uia, &el)) && el)
        {
            describe(el, text, ARRAYSIZE(text), NULL, NULL);
            IUIAutomationElement_Release(el);
        }
    }
    say(text[0] ? text : L"No item", SAY_PURGE);
}

static void flush_word(void)
{
    if (g_word_len && g_echo_words)
    {
        g_word[g_word_len] = 0;
        say(g_word, 0);
    }
    g_word_len = 0;
}

static const WCHAR *char_name(WCHAR c)
{
    switch (c)
    {
    case ' ': return L"space";
    case '.': return L"dot";
    case ',': return L"comma";
    case '!': return L"exclamation";
    case '?': return L"question";
    case '-': return L"dash";
    case '\'': return L"apostrophe";
    case '"': return L"quote";
    case ':': return L"colon";
    case ';': return L"semicolon";
    case '/': return L"slash";
    case '\\': return L"backslash";
    case '@': return L"at";
    case '#': return L"number";
    case '$': return L"dollar";
    case '%': return L"percent";
    case '&': return L"and";
    case '*': return L"star";
    case '(': return L"left paren";
    case ')': return L"right paren";
    case '+': return L"plus";
    case '=': return L"equals";
    case '_': return L"underscore";
    }
    return NULL;
}

static void echo_key(const KBDLLHOOKSTRUCT *k)
{
    BYTE ks[256] = { 0 };
    WCHAR ch[4], text[32];
    BOOL pw, editable;
    HKL hkl = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), NULL));
    int n;
    if (k->vkCode == VK_BACK) { if (g_word_len) g_word_len--; return; }
    if (k->vkCode == VK_RETURN) { flush_word(); return; }
    if (k->vkCode == VK_TAB) { g_word_len = 0; return; }
    if (GetAsyncKeyState(VK_CONTROL) < 0 || GetAsyncKeyState(VK_MENU) < 0 || GetAsyncKeyState(VK_LWIN) < 0 ||
        GetAsyncKeyState(VK_RWIN) < 0)
        return;
    if (GetAsyncKeyState(VK_SHIFT) < 0) ks[VK_SHIFT] = 0x80;
    if (GetKeyState(VK_CAPITAL) & 1) ks[VK_CAPITAL] = 1;
    n = ToUnicodeEx(k->vkCode, k->scanCode, ks, ch, ARRAYSIZE(ch), 4 /* do not change the keyboard state */, hkl);
    if (n != 1 || ch[0] < ' ') return;
    EnterCriticalSection(&g_cs);
    pw = g_focus_password;
    editable = g_focus_editable;
    LeaveCriticalSection(&g_cs);
    if (!editable && !pw) return;
#ifndef SG_MUTANT_NARRATOR_PW_ECHO
    if (pw)
    {
        if (g_echo_chars) say(L"star", SAY_PURGE);
        return;
    }
#endif
    if (g_echo_chars)
    {
        const WCHAR *nm = char_name(ch[0]);
        if (nm) lstrcpynW(text, nm, ARRAYSIZE(text));
        else if (IsCharUpperW(ch[0]) && IsCharAlphaW(ch[0])) swprintf(text, ARRAYSIZE(text), L"cap %lc", ch[0]);
        else { text[0] = ch[0]; text[1] = 0; }
        say(text, SAY_PURGE);
    }
    if (IsCharAlphaNumericW(ch[0]) || ch[0] == '\'')
    {
        if (g_word_len < (int)ARRAYSIZE(g_word) - 1) g_word[g_word_len++] = ch[0];
    }
    else flush_word();
}

static void show_commands(void)
{
    say(L"Narrator commands. Insert plus Tab, read the item. Insert plus T, read the window title. "
        L"Insert plus plus, faster. Insert plus minus, slower. Insert plus Escape, turn off Narrator. "
        L"Control, stop reading.", SAY_PURGE);
}

static void change_speed(int delta)
{
    WCHAR text[64];
    g_speed += delta;
    if (g_speed < 0) g_speed = 0;
    if (g_speed > 20) g_speed = 20;
    reg_put(L"SpeechSpeed", (DWORD)g_speed);
    if (g_voice) ISpVoice_SetRate(g_voice, g_speed - 10);
    swprintf(text, ARRAYSIZE(text), L"Speed %d", g_speed);
    say(text, SAY_PURGE);
}

/* a Narrator command: TRUE when the key is ours (not passed on) */
static BOOL narrator_command(DWORD vk)
{
    switch (vk)
    {
    case VK_TAB: say_focus_again(); return TRUE;
    case 'T':
    {
        HWND fg = GetForegroundWindow();
        WCHAR title[512];
        if (fg && GetWindowTextW(fg, title, ARRAYSIZE(title))) say(title, SAY_PURGE);
        else say(L"No window", SAY_PURGE);
        return TRUE;
    }
    case VK_OEM_PLUS: case VK_ADD: change_speed(1); return TRUE;
    case VK_OEM_MINUS: case VK_SUBTRACT: change_speed(-1); return TRUE;
    case VK_ESCAPE: PostMessageW(g_main, WM_CLOSE, 0, 0); return TRUE;
    case VK_F1: show_commands(); return TRUE;
    }
    return FALSE;
}

static LRESULT CALLBACK kb_hook(int code, WPARAM wp, LPARAM lp)
{
    const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)lp;
    BOOL down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
    if (code != HC_ACTION || (k->flags & LLKHF_INJECTED && k->dwExtraInfo == 0x5347))
        return CallNextHookEx(NULL, code, wp, lp);
    if (k->vkCode == NARRATOR_VK)
    {
        if (down) { if (!g_narrator_down) g_narrator_used = FALSE; g_narrator_down = TRUE; return 1; }
        g_narrator_down = FALSE;
        if (!g_narrator_used)
        {
            /* Insert pressed on its own: the program gets its Insert after all */
            INPUT in[2] = { 0 };
            in[0].type = in[1].type = INPUT_KEYBOARD;
            in[0].ki.wVk = in[1].ki.wVk = NARRATOR_VK;
            in[0].ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
            in[1].ki.dwFlags = KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP;
            in[0].ki.dwExtraInfo = in[1].ki.dwExtraInfo = 0x5347;
            SendInput(2, in, sizeof(INPUT));
        }
        return 1;
    }
    if (g_narrator_down)
    {
        if (down && narrator_command(k->vkCode)) { g_narrator_used = TRUE; return 1; }
        if (!down && (k->vkCode == VK_TAB || k->vkCode == 'T' || k->vkCode == VK_OEM_PLUS || k->vkCode == VK_ADD ||
                      k->vkCode == VK_OEM_MINUS || k->vkCode == VK_SUBTRACT || k->vkCode == VK_ESCAPE || k->vkCode == VK_F1))
            return 1;
    }
    if (down && (k->vkCode == VK_LCONTROL || k->vkCode == VK_RCONTROL || k->vkCode == VK_CONTROL))
        stop_speech();
    else if (down)
        echo_key(k);
    return CallNextHookEx(NULL, code, wp, lp);
}

/* ---- the focus rectangle ----------------------------------------------------------------------- */
static LRESULT CALLBACK rect_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps;
        RECT cr;
        HDC dc = BeginPaint(hwnd, &ps);
        HBRUSH blue = CreateSolidBrush(RGB(0x00, 0x78, 0xd7)), key = CreateSolidBrush(RGB(255, 0, 255));
        int t = MulDiv(3, (int)sg_dpi_for(hwnd), 96);
        GetClientRect(hwnd, &cr);
        FillRect(dc, &cr, blue);
        InflateRect(&cr, -t, -t);
        FillRect(dc, &cr, key);
        DeleteObject(blue);
        DeleteObject(key);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void move_rect(const RECT *r)
{
    int t = MulDiv(3, (int)sg_dpi_for(NULL), 96);
    if (!g_rect) return;
    if (IsRectEmpty(r) || r->right - r->left > 20000 || r->bottom - r->top > 20000)
    {
        ShowWindow(g_rect, SW_HIDE);
        return;
    }
    SetWindowPos(g_rect, HWND_TOPMOST, r->left - t, r->top - t, r->right - r->left + 2 * t, r->bottom - r->top + 2 * t,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_rect, NULL, TRUE);
}

/* ---- Linux programs: Orca ---------------------------------------------------------------------- */
static void orca(const WCHAR *arg)
{
    static const WCHAR exe[] = L"\\\\?\\unix\\usr\\bin\\orca";
    WCHAR cmd[128];
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    if (GetEnvironmentVariableW(L"SG_NARRATOR_NO_ORCA", cmd, 4)) return;
    if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) return;
    swprintf(cmd, ARRAYSIZE(cmd), L"orca %ls", arg);
    if (CreateProcessW(exe, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        g_orca = TRUE;
    }
}

/* ---- the window -------------------------------------------------------------------------------- */
static HFONT g_font;

static void layout(HWND hwnd)
{
    UINT dpi = sg_dpi_for(hwnd);
    int m = MulDiv(16, dpi, 96), bw = MulDiv(160, dpi, 96), bh = MulDiv(30, dpi, 96);
    RECT cr;
    GetClientRect(hwnd, &cr);
    SetWindowPos(GetDlgItem(hwnd, 100), NULL, m, m, cr.right - 2 * m, MulDiv(48, dpi, 96), SWP_NOZORDER);
    SetWindowPos(GetDlgItem(hwnd, IDC_SETTINGS), NULL, m, cr.bottom - m - bh, bw, bh, SWP_NOZORDER);
    SetWindowPos(GetDlgItem(hwnd, IDC_EXIT), NULL, m * 2 + bw, cr.bottom - m - bh, bw, bh, SWP_NOZORDER);
}

static void make_font(HWND hwnd)
{
    NONCLIENTMETRICSW ncm = { sizeof(ncm) };
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    ncm.lfMessageFont.lfHeight = -MulDiv(9, (int)sg_dpi_for(hwnd), 72);
    if (g_font) DeleteObject(g_font);
    g_font = CreateFontIndirectW(&ncm.lfMessageFont);
}

static void reload(void)
{
    load_settings();
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        HWND c;
        make_font(hwnd);
        c = CreateWindowExW(0, L"STATIC", L"Narrator is reading what is on the screen. Press Insert + F1 for its commands, "
                            L"or the Start key + Ctrl + Enter to turn it off.", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hwnd,
                            (HMENU)100, g_inst, NULL);
        SendMessageW(c, WM_SETFONT, (WPARAM)g_font, 0);
        c = CreateWindowExW(0, L"BUTTON", L"Narrator settings", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 0, 0,
                            hwnd, (HMENU)IDC_SETTINGS, g_inst, NULL);
        SendMessageW(c, WM_SETFONT, (WPARAM)g_font, 0);
        c = CreateWindowExW(0, L"BUTTON", L"Turn off Narrator", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 0, 0,
                            hwnd, (HMENU)IDC_EXIT, g_inst, NULL);
        SendMessageW(c, WM_SETFONT, (WPARAM)g_font, 0);
        return 0;
    }
    case WM_SIZE: layout(hwnd); return 0;
    case WM_DPICHANGED:
    {
        const RECT *r = (const RECT *)lp;
        make_font(hwnd);
        SendMessageW(GetDlgItem(hwnd, 100), WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(GetDlgItem(hwnd, IDC_SETTINGS), WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(GetDlgItem(hwnd, IDC_EXIT), WM_SETFONT, (WPARAM)g_font, TRUE);
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    case WM_COMMAND:
        if (LOWORD(wp) == IDC_SETTINGS) ShellExecuteW(NULL, NULL, L"ms-settings:easeofaccess-narrator", NULL, NULL, SW_SHOWNORMAL);
        else if (LOWORD(wp) == IDC_EXIT) PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
    case WM_COPYDATA:
    {
        const COPYDATASTRUCT *cds = (const COPYDATASTRUCT *)lp;
        WCHAR args[64] = L"";
        if (cds->cbData && cds->lpData) lstrcpynW(args, cds->lpData, (int)min(ARRAYSIZE(args), cds->cbData / sizeof(WCHAR) + 1));
        if (wcsstr(args, L"/close")) PostMessageW(hwnd, WM_CLOSE, 0, 0);
        else if (wcsstr(args, L"/reload")) reload();
        return TRUE;
    }
    case WM_APP_SAY:
    {
        WCHAR *text = (WCHAR *)lp;
        DWORD flags = (DWORD)wp;
        /* a control's description right after its window's title follows it; otherwise it interrupts */
        if ((flags & SAY_FOCUS) && GetTickCount() - g_title_tick > 600) flags |= SAY_PURGE;
        if (flags & SAY_FOCUS)
        {
            /* the same element announced twice at once (the control's focus, then its item's) */
            static WCHAR last[1024];
            if (GetTickCount() - g_focus_said < 700 && !wcscmp(last, text)) { free(text); return 0; }
            lstrcpynW(last, text, ARRAYSIZE(last));
            g_focus_said = GetTickCount();
        }
        say(text, flags);
        free(text);
        return 0;
    }
    case WM_TIMER:
        if (wp == TIMER_FOCUS)
        {
            KillTimer(hwnd, TIMER_FOCUS);
            if (GetTickCount() - g_focus_said > 500) say_focused_now();
        }
        return 0;
    case WM_APP_RECT:
        move_rect((RECT *)lp);
        free((void *)lp);
        return 0;
    case WM_CLOSE:
        if (g_voice && !g_mute)
        {
            ISpVoice_Speak(g_voice, L"Exiting Narrator", SPF_ASYNC | SPF_PURGEBEFORESPEAK, NULL);
            ISpVoice_WaitUntilDone(g_voice, 3000);
        }
        dump_line(L"Exiting Narrator");
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void hand_over(const WCHAR *cmdline)
{
    HWND other = FindWindowW(CLASS_NAME, NULL);
    COPYDATASTRUCT cds;
    WCHAR args[64];
    if (!other) return;
    lstrcpynW(args, cmdline && *cmdline ? cmdline : L"", ARRAYSIZE(args));
    cds.dwData = 0x5347;
    cds.cbData = (DWORD)((wcslen(args) + 1) * sizeof(WCHAR));
    cds.lpData = args;
    if (*args) SendMessageW(other, WM_COPYDATA, 0, (LPARAM)&cds);
    else SetForegroundWindow(other);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmdline, int show)
{
    WNDCLASSEXW wc = { sizeof(wc) };
    WCHAR tmp[8];
    HANDLE mutex;
    MSG msg;
    HRESULT hr;
    UINT dpi;
    (void)prev; (void)show;

    g_inst = inst;
    if (!GetEnvironmentVariableW(L"SG_NARRATOR_DUMP", g_dump, MAX_PATH)) g_dump[0] = 0;
    g_mute = GetEnvironmentVariableW(L"SG_NARRATOR_MUTE", tmp, ARRAYSIZE(tmp)) > 0;
    g_trace = GetEnvironmentVariableW(L"SG_NARRATOR_TRACE", tmp, ARRAYSIZE(tmp)) > 0 && tmp[0] != 0;

    mutex = CreateMutexW(NULL, TRUE, L"Local\\StainedGlassNarrator");
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        hand_over(cmdline);
        return 0;
    }
    if (cmdline && wcsstr(cmdline, L"/close")) return 0;
    InitializeCriticalSection(&g_cs);
    sg_dpi_init();
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    if (FAILED(CoCreateInstance(&CLSID_SpVoice, NULL, CLSCTX_ALL, &IID_ISpVoice, (void **)&g_voice))) g_voice = NULL;
    load_settings();

    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = CLASS_NAME;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    RegisterClassExW(&wc);
    wc.lpfnWndProc = rect_proc;
    wc.hbrBackground = NULL;
    wc.hIcon = NULL;
    wc.lpszClassName = RECT_CLASS;
    RegisterClassExW(&wc);

    dpi = sg_dpi_for(NULL);
    g_main = CreateWindowExW(0, CLASS_NAME, L"Narrator", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                             CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(380, dpi, 96), MulDiv(150, dpi, 96), NULL, NULL, inst, NULL);
    g_rect = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                             RECT_CLASS, NULL, WS_POPUP, 0, 0, 1, 1, NULL, NULL, inst, NULL);
    SetLayeredWindowAttributes(g_rect, RGB(255, 0, 255), 0, LWA_COLORKEY);
    /* on the taskbar, not in the way: the program being read keeps the focus */
    ShowWindow(g_main, SW_SHOWMINNOACTIVE);

    SystemParametersInfoW(SPI_SETSCREENREADER, TRUE, NULL, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    say(L"Starting Narrator", SAY_PURGE);

    hr = CoCreateInstance(&CLSID_CUIAutomation, NULL, CLSCTX_INPROC_SERVER, &IID_IUIAutomation, (void **)&g_uia);
    if (SUCCEEDED(hr) && g_uia)
    {
        g_handler = &fh_obj;
        g_uia_events = SUCCEEDED(IUIAutomation_AddFocusChangedEventHandler(g_uia, NULL, g_handler));
    }
    else g_uia = NULL;
    if (GetEnvironmentVariableW(L"SG_NARRATOR_NO_UIA_EVENTS", tmp, ARRAYSIZE(tmp)) && g_uia_events)
    {
        IUIAutomation_RemoveFocusChangedEventHandler(g_uia, g_handler);
        g_uia_events = FALSE;
    }
    g_hook_fg = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, win_event, 0, 0, WINEVENT_OUTOFCONTEXT);
    g_hook_focus = SetWinEventHook(EVENT_OBJECT_FOCUS, EVENT_OBJECT_FOCUS, NULL, win_event, 0, 0, WINEVENT_OUTOFCONTEXT);
    g_hook_change = SetWinEventHook(EVENT_OBJECT_STATECHANGE, EVENT_OBJECT_VALUECHANGE, NULL, win_event, 0, 0,
                                    WINEVENT_OUTOFCONTEXT);
    g_kbhook = SetWindowsHookExW(WH_KEYBOARD_LL, kb_hook, inst, 0);
    orca(L"--replace");
    {
        WCHAR ready[64];
        swprintf(ready, ARRAYSIZE(ready), L"READY uia=%d voice=%d", g_uia_events, g_voice != NULL);
        dump_line(ready);
    }
    /* what has the focus now */
    if (GetForegroundWindow() && !own_window(GetForegroundWindow()))
    {
        say_window(GetForegroundWindow());
        SetTimer(g_main, TIMER_FOCUS, 350, NULL);
    }

    while (GetMessageW(&msg, NULL, 0, 0) > 0)
    {
        if (IsDialogMessageW(g_main, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_orca) orca(L"--quit");
    if (g_kbhook) UnhookWindowsHookEx(g_kbhook);
    if (g_hook_fg) UnhookWinEvent(g_hook_fg);
    if (g_hook_focus) UnhookWinEvent(g_hook_focus);
    if (g_hook_change) UnhookWinEvent(g_hook_change);
    if (g_uia)
    {
        if (g_uia_events) IUIAutomation_RemoveFocusChangedEventHandler(g_uia, g_handler);
        IUIAutomation_Release(g_uia);
    }
    SystemParametersInfoW(SPI_SETSCREENREADER, FALSE, NULL, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    if (g_voice) ISpVoice_Release(g_voice);
    dump_line(L"CLOSED");
    CoUninitialize();
    CloseHandle(mutex);
    return 0;
}
