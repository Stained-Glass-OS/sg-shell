/* sg-control -- the classic tabbed applets (classic.c, sound.c, indexing.c)
 *
 * Copyright (C) 2026 Stained Glass OS contributors
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef SG_CLASSIC_H
#define SG_CLASSIC_H
#include <prsht.h>

/* a property sheet of empty pages whose controls are made in dialog units */
HWND cl_ctl(HWND dlg, const WCHAR *cls, const WCHAR *text, DWORD style, int x, int y, int w, int h, int id);
HWND cl_check(HWND dlg, const WCHAR *text, int x, int y, int w, int id, BOOL on);
HWND cl_radio(HWND dlg, const WCHAR *text, int x, int y, int w, int id, BOOL first, BOOL on);
BOOL cl_checked(HWND dlg, int id);
void cl_changed(HWND dlg);
void cl_page(PROPSHEETPAGEW *p, const WCHAR *title, DLGPROC proc);
int  cl_sheet(const WCHAR *caption, PROPSHEETPAGEW *pages, int n, int start);
void cl_announce(const WCHAR *what);

int folderopts_main(int which);     /* File Explorer Options: Options_RunDLL's 0 General, 7 View, 2 Search */
int sound_main(int tab);            /* mmsys.cpl: 0 Playback, 1 Recording, 2 Sounds, 3 Communications */
int indexing_main(void);            /* srchadmin.dll: Indexing Options */
#endif
