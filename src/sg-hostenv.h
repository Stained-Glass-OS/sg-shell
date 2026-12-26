/* sg-hostenv.h: a variable of the Linux session (XDG_RUNTIME_DIR, XDG_CONFIG_HOME, ...) for a Windows program.
 *
 * Wine 12 hands every XDG_ variable over as WINE_HOST_XDG_...; Wine 10 did under its own name. Asked for by that
 * name alone it is not there any more: Remote Desktop could not pass a password on, Credential Manager found no
 * keyring (ledger i1856). As GetEnvironmentVariableW, trying both.
 * SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef SG_HOSTENV_H
#define SG_HOSTENV_H
#include <windows.h>
static inline DWORD sg_host_env(const WCHAR *name, WCHAR *buf, DWORD size)
{
#ifndef SG_MUTANT_HOST_ENV_PLAIN
    WCHAR host[64] = L"WINE_HOST_";
    DWORD n;
    if (lstrlenW(name) < 50 && (n = GetEnvironmentVariableW(lstrcatW(host, name), buf, size))) return n;
#endif
    return GetEnvironmentVariableW(name, buf, size);
}
#endif
