#!/bin/bash
. "$(dirname "$0")/scratch-home.sh"
# SG Store: the store's own Start shortcut for an app installed for the machine
# goes in the all-users Start menu, made inside the install's elevated step
# (ledger i1713). Notepad2's installer (Scope machine, C:\Program Files) makes
# no shortcut; the store made one in the installing person's Programs, so a
# second user had no Start entry for an app installed for everyone. Windows
# keeps a machine-wide install's shortcuts in %ProgramData%\Microsoft\Windows\
# Start Menu\Programs, which only an administrator writes and which every
# user's Start lists (sg-start reads it: test/start-check.sh).
#
# The person (the user running the gate) of a shared prefix installs a pinned
# app whose installer needs an administrator
# (ElevationRequirement) and puts its program in Program Files with an HKLM
# Uninstall entry and no shortcut; the broker's client is a stand-in
# (SG_ELEVATE) that consents, runs the command (SG_IN_BROKER) and notes
# whether the all-users shortcut is there when the elevated step ends:
#   - the installer's consent, then the store's own elevated step (its
#     helper) for the shortcut: it is in the all-users Start menu when that
#     step ends; none in the person's own Programs, the store's record names it;
#   - a shortcut the store made in the person's Programs before (an older
#     store) moves to the all-users Start menu with the next install (update);
#   - the app's uninstall (elevated) takes the all-users shortcut away;
#   - an installer for the person (HKCU entry, no administrator) still gets
#     the person's own shortcut;
#   - an installer that elevates itself (asInvoker, runas of its own copy, as
#     Notepad2's /uac does): the same (mutant SG_MUTANT_LINK_NO_CONSENT: only
#     a batch's helper, none of its own, leaves it the person's);
#   - mutant SG_MUTANT_STORELINK_PERSON (the old way) leaves it in the
#     person's Programs only.
# Needs wine-sg (0259, 0617, 8400), mingw and python3. As root (CI, unshare -r) a
# shared prefix's root is SYSTEM, already an administrator: no consent to give,
# and the gate checks the same shortcut made directly (all-users, not root's).
#
#   SG_WINE=<wine> test/store-machinelink-check.sh
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE="${SG_WINE:-${SG_WINE_DIR:-/opt/wine-sg}/bin/wine}"
WINESERVER="${SG_WINESERVER:-$(dirname "$WINE")/wineserver}"
[ -x "$WINESERVER" ] || WINESERVER="$(dirname "$WINE")/server/wineserver"
MINGW="${MINGW64:-x86_64-w64-mingw32-gcc}"
RC=0; HP=
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
for need in python3 "$MINGW"; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
[ -x "$WINE" ] || { echo "SKIP: no wine at $WINE"; exit 77; }

W=$(mktemp -d /var/tmp/sg-store-machinelink.XXXXXX); chmod 755 "$W"
PFX=$W/prefix
cleanup() {
    set +e
    WINEPREFIX=$PFX "$WINESERVER" -k 2>/dev/null
    [ -n "$HP" ] && kill "$HP" 2>/dev/null
    sleep 1
    chmod -R u+w "$W" 2>/dev/null
    rm -rf "$W"
}
trap cleanup EXIT INT TERM

STORE_SRC="$HERE/src/store/main.c $HERE/src/store/details.c $HERE/src/store/catalog.c $HERE/src/store/sysinstall.c $HERE/src/store/icons.c $HERE/src/store/msix.c $HERE/src/browser/fetch.c $HERE/src/browser/manifest.c $HERE/src/zip/zipcore.c"
STORE_LIBS="-lruntimeobject -lsetupapi -lwininet -lbcrypt -lshlwapi -lshell32 -lgdi32 -luser32 -ladvapi32 -lole32 -luuid -lwindowscodecs -lmsimg32 -lcomdlg32"
build() { # outfile [define]
    "$MINGW" -municode -mwindows -O1 -Wno-missing-field-initializers -I"$HERE/src/browser" -I"$HERE/src/store" -I"$HERE/src/zip" \
        ${2:+"-D$2"} -o "$1" $STORE_SRC $STORE_LIBS 2>>"$W/cc.log"
}
build "$W/store.exe" || { fail "the store does not build: $(tail -3 "$W/cc.log")"; exit 1; }
build "$W/mut-person.exe" SG_MUTANT_STORELINK_PERSON || { fail "mutant STORELINK_PERSON does not build"; exit 1; }
build "$W/mut-noconsent.exe" SG_MUTANT_LINK_NO_CONSENT || { fail "mutant LINK_NO_CONSENT does not build"; exit 1; }

# the installers: setup.exe ROOT -- the program in Program Files (HKLM) or the person's
# AppData\Local\Programs (HKCU), its Uninstall entry, and no shortcut; uninst.exe takes it away
mkdir -p "$W/www"
cat > "$W/setup.c" <<'EOC'
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
static void put(HKEY root, const WCHAR *dir)
{
    WCHAR prog[MAX_PATH], un[MAX_PATH], self[MAX_PATH], cmd[MAX_PATH + 8];
    HKEY k;
    swprintf(prog, MAX_PATH, L"%ls\\gateapp.exe", dir);
    swprintf(un, MAX_PATH, L"%ls\\uninst.exe", dir);
    GetModuleFileNameW(NULL, self, MAX_PATH);
    SHCreateDirectoryExW(NULL, dir, NULL);
    CopyFileW(self, prog, FALSE);
    CopyFileW(self, un, FALSE);
    if (RegCreateKeyExW(root, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GateApp", 0, NULL, 0,
                        KEY_WRITE, NULL, &k, NULL)) ExitProcess(3);
    RegSetValueExW(k, L"DisplayName", 0, REG_SZ, (const BYTE *)L"Gate App", 18);
    RegSetValueExW(k, L"DisplayVersion", 0, REG_SZ, (const BYTE *)L"1.0", 8);
    swprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\" /S", un);
    RegSetValueExW(k, L"UninstallString", 0, REG_SZ, (const BYTE *)cmd, (lstrlenW(cmd) + 1) * sizeof(WCHAR));
    RegSetValueExW(k, L"InstallLocation", 0, REG_SZ, (const BYTE *)dir, (lstrlenW(dir) + 1) * sizeof(WCHAR));
    RegSetValueExW(k, L"DisplayIcon", 0, REG_SZ, (const BYTE *)prog, (lstrlenW(prog) + 1) * sizeof(WCHAR));
    RegCloseKey(k);
}
int wmain(int argc, WCHAR **argv)
{
    WCHAR self[MAX_PATH], dir[MAX_PATH], *base;
    GetModuleFileNameW(NULL, self, MAX_PATH);
    base = wcsrchr(self, L'\\') ? wcsrchr(self, L'\\') + 1 : self;
    if (!_wcsicmp(base, L"gateapp.exe")) return 0;
    if (!_wcsicmp(base, L"uninst.exe")) {   /* the uninstaller: the program and the entry go */
        HKEY root = wcsstr(self, L"Program Files") ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
        lstrcpyW(dir, self); *wcsrchr(dir, L'\\') = 0;
        lstrcatW(dir, L"\\gateapp.exe");
        DeleteFileW(dir);
        RegDeleteTreeW(root, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GateApp");
        return 0;
    }
    if (argc > 1 && !_wcsicmp(argv[argc - 1], L"/uac")) {   /* asInvoker: asks for itself (Notepad2's /uac) */
        WCHAR params[] = L"/S /elevated";
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        DWORD code = 1;
        sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
        sei.lpVerb = L"runas"; sei.lpFile = self; sei.lpParameters = params; sei.nShow = SW_HIDE;
        if (!ShellExecuteExW(&sei) || !sei.hProcess) return 4;
        WaitForSingleObject(sei.hProcess, INFINITE);
        GetExitCodeProcess(sei.hProcess, &code);
        return (int)code;
    }
    if (argc > 1 && !_wcsicmp(argv[argc - 1], L"/user")) {
        SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, dir);
        lstrcatW(dir, L"\\Programs\\Gate App");
        put(HKEY_CURRENT_USER, dir);
    } else put(HKEY_LOCAL_MACHINE, L"C:\\Program Files\\Gate App");
    return 0;
}
EOC
"$MINGW" -municode -O2 -o "$W/www/setup.exe" "$W/setup.c" -ladvapi32 -lshell32 \
    || { fail "the stand-in installer does not build"; exit 1; }
SHA=$(sha256sum "$W/www/setup.exe" | cut -d' ' -f1)
PORT=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')
(cd "$W/www" && exec timeout 900 python3 -m http.server "$PORT" --bind 127.0.0.1 > "$W/http.log" 2>&1) & HP=$!

# the broker's client, consenting: the command run elevated (SG_IN_BROKER, as the broker's programs are),
# and whether the all-users shortcut was there when the elevated step ended
mkdir -m 777 "$W/out"
CDIR="$PFX/drive_c/ProgramData/Microsoft/Windows/Start Menu/Programs"
CLNK="$CDIR/Gate App.lnk"
APPD="$PFX/drive_c/Program Files/Gate App"
# only an administrator writes there (read-only to the person); as root (SYSTEM) everything is writable
LOCK=a-w; [ "$(id -u)" = 0 ] && LOCK=u+w
cat > "$W/elevate" <<EOS
#!/bin/sh
ready=""
code=""
while :; do
    case "\$1" in
    --ready) ready=\$2; shift 2 ;;
    --code) code=\$2; shift 2 ;;
    --wine) shift; break ;;
    *) break ;;
    esac
done
printf 'run %s\n' "\$*" >> "$W/out/elevate.log"
[ -n "\$ready" ] && printf 0 > "\$ready"
# as on Windows, only an administrator writes the all-users Start menu and the app's Program Files folder
chmod u+w "$CDIR"; [ -d "$APPD" ] && chmod -R u+w "$APPD"
SG_IN_BROKER=1 timeout 300 "$WINE" "\$@"
rc=\$?
chmod $LOCK "$CDIR"; [ -d "$APPD" ] && chmod -R $LOCK "$APPD"
if [ -e "$CLNK" ]; then echo "after link-present" >> "$W/out/elevate.log"; else echo "after link-absent" >> "$W/out/elevate.log"; fi
[ -n "\$code" ] && printf '%s' "\$rc" > "\$code"
exit \$rc
EOS
printf 'ready\ncode\n' > "$W/elevate.features"
chmod 755 "$W/elevate"

mkdir "$PFX"; chmod 2770 "$PFX"; touch "$PFX/.sg-system-prefix"
export WINEPREFIX=$PFX WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d"
unset DISPLAY
"$WINESERVER" -p
timeout 300 "$WINE" wineboot -i >/dev/null 2>&1
chmod $LOCK "$CDIR" || { fail "no all-users Start menu after wineboot"; exit 1; }
# the person's own Programs (as root, Wine's user folder is not named "root")
APPDATA_W=$(timeout 60 "$WINE" cmd /c 'echo %APPDATA%' 2>/dev/null | tr -d '\r')
LOCAL_W=$(timeout 60 "$WINE" cmd /c 'echo %LOCALAPPDATA%' 2>/dev/null | tr -d '\r')
PLNK=$(timeout 60 "$WINE" winepath -u "$APPDATA_W\Microsoft\Windows\Start Menu\Programs\Gate App.lnk" 2>/dev/null)
PAPP=$(timeout 60 "$WINE" winepath -u "$LOCAL_W\Programs\Gate App" 2>/dev/null)
case "$PLNK" in "$PFX"/*) ;; *) fail "the person's Programs folder: '$PLNK'"; exit 1 ;; esac
K='HKLM\Software\Stained Glass\Store\Apps'
reg() { timeout 60 "$WINE" reg add "$1" /v "$2" /d "$3" /f >/dev/null 2>&1; }
reg "$K\\01" Name 'Gate App'; reg "$K\\01" Tier windows; reg "$K\\01" Category Utilities
reg "$K\\01" Source "pin:http://127.0.0.1:$PORT/setup.exe|$SHA|exe|/S"
reg "$K\\01" PinVersion 1.0; reg "$K\\01" DetectName 'Gate App'; reg "$K\\01" ElevationRequirement elevationRequired
reg "$K\\02" Name 'Gate App'; reg "$K\\02" Tier windows; reg "$K\\02" Category Utilities
reg "$K\\02" Source "pin:http://127.0.0.1:$PORT/setup.exe|$SHA|exe|/user"
reg "$K\\02" PinVersion 1.0; reg "$K\\02" DetectName 'Gate App'
reg "$K\\03" Name 'Gate App'; reg "$K\\03" Tier windows; reg "$K\\03" Category Utilities
reg "$K\\03" Source "pin:http://127.0.0.1:$PORT/setup.exe|$SHA|exe|/uac"
reg "$K\\03" PinVersion 1.0; reg "$K\\03" DetectName 'Gate App'

as_other() { # exe args...
    local exe=$1; shift
    env SG_ELEVATE="$W/elevate" SG_ELEVATE_FEATURES="$W/elevate.features" SG_STORE_DUMP='C:\users\Public\dump' \
        SG_STORE_UNINSTALL_GRACE=3000 SG_STORE_UNINSTALL_GONE_WAIT=3000 \
        timeout 240 "$WINE" "$exe" "$@" >/dev/null 2>&1
}
install_as_other() { # exe ord -> the result line
    rm -f "$PFX/drive_c/users/Public/dump.result" "$W/out/elevate.log"
    as_other "$1" --install "$2"
    tr -d '\r' < "$PFX/drive_c/users/Public/dump.result" 2>/dev/null | grep "^result $2"
}
record() { # where the store's record (the person's, how it takes it away) says its shortcut for app 01 is
    r=$(timeout 60 "$WINE" reg query 'HKCU\Software\Stained Glass\Store\Shortcuts' /v 01 2>/dev/null | tr -d '\r' | grep 'REG_SZ')
    case "$r" in *ProgramData*) echo all ;; *AppData*) echo person ;; *) echo none ;; esac
}
gone() { # remove the app and every shortcut, as if never installed
    chmod u+w "$CDIR"; [ -d "$APPD" ] && chmod -R u+w "$APPD"; rm -rf "$APPD" "$CLNK" "$PLNK"; chmod $LOCK "$CDIR"
    timeout 60 "$WINE" reg delete 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\GateApp' /f >/dev/null 2>&1
    timeout 60 "$WINE" reg delete 'HKCU\Software\Stained Glass\Store\Shortcuts' /f >/dev/null 2>&1
}

# 1. a machine-wide install: the all-users Start menu, made by an administrator: the installer's
#    elevation ended with it, so the store's own elevated step (a consent of its own) makes it
out=$(install_as_other "$W/store.exe" 01)
echo "      $out"
LOG=$(cat "$W/out/elevate.log" 2>/dev/null)
case "$out" in "result 01 ok "*) pass "installed for the machine" ;; *) fail "the install: '$out' / $LOG" ;; esac
if [ "$(id -u)" = 0 ]; then
    echo "NOTE  as root (SYSTEM) the store writes the all-users Start menu itself: no consent of its own"
else
    grep '^run ' <<<"$LOG" | head -1 | grep -q 'setup.exe' && grep '^run ' <<<"$LOG" | tail -1 | grep -q -- '--elevated-helper' \
        && [ "$(grep -c '^run ' <<<"$LOG")" = 2 ] \
        && pass "the installer's consent, then the store's for its shortcut ($(grep '^run ' <<<"$LOG" | tail -1 | cut -c1-80))" \
        || fail "consents: $LOG"
    tail -1 <<<"$LOG" | grep -q '^after link-present' && pass "the shortcut is in the all-users Start menu when the store's elevated step ends" \
        || fail "after the store's elevated step: $LOG"
fi
[ -e "$CLNK" ] && [ ! -e "$PLNK" ] && pass "everyone's Start shortcut, not the person's own" \
    || fail "all-users: $([ -e "$CLNK" ] && echo yes || echo no), the person's: $([ -e "$PLNK" ] && echo yes || echo no)"
[ "$(record)" = all ] && pass "the store's record names the all-users one" || fail "the store's record: $(record)"
ls -l "$CLNK" 2>/dev/null | sed 's/^/      /'

# 2. the uninstall (as an administrator) takes the all-users shortcut away
rm -f "$PFX/drive_c/users/Public/dump.result" "$W/out/elevate.log"
as_other "$W/store.exe" --uninstall 01
out=$(tr -d '\r' < "$PFX/drive_c/users/Public/dump.result" 2>/dev/null | grep '^uninstall 01')
echo "      $out"
[ ! -e "$CLNK" ] && [ ! -e "$PFX/drive_c/Program Files/Gate App/gateapp.exe" ] && pass "uninstalled: the all-users shortcut went with it" \
    || fail "after the uninstall: '$out', shortcut $([ -e "$CLNK" ] && echo kept || echo gone)"

# 3. an older store's shortcut in the person's Programs moves to everyone's with the next install (update)
gone
timeout 60 "$WINE" "$W/www/setup.exe" >/dev/null 2>&1; chmod -R $LOCK "$APPD"   # installed, as before
out=$(install_as_other "$W/mut-person.exe" 01)
[ -e "$PLNK" ] && [ ! -e "$CLNK" ] && [ "$(record)" = person ] && pass "(an older store made the person's own: $out)" \
    || fail "setting up the older store's shortcut: '$out' person $([ -e "$PLNK" ] && echo yes || echo no) all $([ -e "$CLNK" ] && echo yes || echo no)"
out=$(install_as_other "$W/store.exe" 01)
[ -e "$CLNK" ] && [ ! -e "$PLNK" ] && [ "$(record)" = all ] && pass "the next install moved it to the all-users Start menu" \
    || fail "after the update: '$out' person $([ -e "$PLNK" ] && echo yes || echo no) all $([ -e "$CLNK" ] && echo yes || echo no)"

# 4. a per-user install keeps the person's own shortcut (no administrator, no all-users entry)
gone
out=$(install_as_other "$W/store.exe" 02)
echo "      $out"
[ -e "$PLNK" ] && [ ! -e "$CLNK" ] && [ ! -s "$W/out/elevate.log" ] && pass "a per-user install: the person's own shortcut, no consent" \
    || fail "per-user: '$out' person $([ -e "$PLNK" ] && echo yes || echo no) all $([ -e "$CLNK" ] && echo yes || echo no) consents $(grep -c '^run ' "$W/out/elevate.log" 2>/dev/null)"
rm -rf "$PAPP"
timeout 60 "$WINE" reg delete 'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\GateApp' /f >/dev/null 2>&1

# 5. an installer that asks for an administrator itself (asInvoker, runas of its own copy: Notepad2's
#    /uac): the store had no elevated step of its own, so it asks once more, for its shortcut alone
gone
out=$(install_as_other "$W/store.exe" 03)
echo "      $out"
LOG=$(cat "$W/out/elevate.log" 2>/dev/null)
[ -e "$CLNK" ] && [ ! -e "$PLNK" ] && { [ "$(id -u)" = 0 ] || grep '^run ' <<<"$LOG" | tail -1 | grep -q -- '--elevated-helper'; } \
    && pass "an installer that elevated itself: the store's own elevated step puts the shortcut in everyone's Start" \
    || fail "self-elevating installer: '$out' person $([ -e "$PLNK" ] && echo yes || echo no) all $([ -e "$CLNK" ] && echo yes || echo no): $LOG"
gone
out=$(install_as_other "$W/mut-noconsent.exe" 03)
if [ "$(id -u)" = 0 ]; then
    echo "NOTE  as root a folder's mode does not stop a write: mutant LINK_NO_CONSENT is checked as a user only"
else
    [ -e "$PLNK" ] && [ ! -e "$CLNK" ] && pass "MUTANT LINK_NO_CONSENT: the person's own only (gate catches it)" \
        || fail "LINK_NO_CONSENT not detected: '$out' person $([ -e "$PLNK" ] && echo yes || echo no) all $([ -e "$CLNK" ] && echo yes || echo no)"
fi

# 6. mutant: the old way
gone
out=$(install_as_other "$W/mut-person.exe" 01)
[ -e "$PLNK" ] && [ ! -e "$CLNK" ] && pass "MUTANT STORELINK_PERSON: the person's own only (gate catches it)" \
    || fail "STORELINK_PERSON not detected: '$out' person $([ -e "$PLNK" ] && echo yes || echo no) all $([ -e "$CLNK" ] && echo yes || echo no)"
echo
if [ "$RC" = 0 ]; then echo "RESULT: PASS"; else echo "RESULT: FAIL"; fi
exit "$RC"
