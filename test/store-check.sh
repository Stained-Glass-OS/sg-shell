#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate for SG Store (sg-store64.exe): the catalogue engine, the window, and
# system packages (Linux apps, .deb files).
#
# Against a winget-pkgs-shaped source served from this machine (python3 -m
# http.server), a stand-in installer (test/sg-store-fake.c), a gate catalogue
# in HKLM\Software\Stained Glass\Store, a dpkg status file of the gate's own
# and sg-admind run unprivileged (SG_ADMIN_TEST) with a stand-in apt-get:
#
#   A. --list: the Linux apps are listed last, in their own section, and the
#      Windows build of a program comes before its Linux build
#   B. David 2026-09-30: the Windows GIMP installed made the Linux GIMP look
#      installed -- a Linux app is detected by dpkg's state only, a Windows
#      program by its own name only (as a whole word: Git is not GitHub
#      Desktop; XnView is not XnView MP)
#   C. --check-updates marks an installed app with an older version as an
#      update and names the newer version
#   D. a download whose SHA-256 is not the manifest's is refused, never run
#   E. a winget manifest install; F. an installer we can run beats a portable
#      zip of the same arch; G. a zip holding the installer (Paint.NET's) is
#      unpacked and run; G3. a portable app (Godot's zip) put in the
#      person's WinGet Packages folder with its own entry; G4. an app package (MSIX)
#      added by PackageManager, found, opened and removed by its family name; H. a pinned install; H2. an IExpress package of MSIs;
#      H3. a runtime DLL out of a self-extracting package's cabinet (the
#      Visual Basic 6 runtime): installed, registered, detected, its page
#      (--page) with its licence and no Open, Uninstall
#   I. a Linux app installs through the elevated copy and sg-admind's
#      apt-install, with the progress window, and is then detected
#   I2. one of ours (SG Office: ours:apt:sg-office) installs the same way, is
#      registered in the Windows side as it installs (sg-admind imports its
#      registry defaults as the machine account), is detected from dpkg, and
#      Open starts its program by its App Paths name (Run)
#   J. a .deb: the "Install a Linux package" window says what it is (name,
#      version, maker), Install stages it and sg-admind's deb-install installs
#      it; a file that is not a package is refused; File Explorer's .deb verb
#      (defaults/85-sg-store.reg) opens that window
#   E2. Open starts the installed program: its DisplayIcon program, else its
#      Start shortcut (never its uninstaller's)
#   K. the window: searching filters the whole catalogue; the Linux apps
#      category; the keyboard (Down selects, Esc back to the search box)
#   L. David 2026-10-01: an app with a Windows and a Linux build is one card
#      (no duplicates), suggesting the Linux build unless Prefer=windows, the
#      installed build first; its picture (Icon) is fetched, cached and drawn;
#      a second Install waits its turn (the queue); Uninstall runs a Windows
#      program's QuietUninstallString, and apt-get remove (sg-admind's
#      apt-remove) for a Linux app -- never one of the system's own packages
#   K2. David 2026-10-04: a click on an app opens its page -- where it comes
#      from, its whole description (winget's locale manifest; apt-cache for a
#      Linux app), site, licence, size; Back and Esc return to the list
#   M. David 2026-10-03: several apps at once, the administrator asked once:
#      --install-batch of two Linux apps starts one elevated helper, which
#      runs both apt installs and then goes; another process is refused by
#      it; in the window, check boxes and Install selected (N) install them
#
# Mutants (built here from source) -- each must turn it red:
#   SG_MUTANT_NOHASH      installs an unverified download
#   SG_MUTANT_LINUXMIXED  files Linux apps among the Windows programs
#   SG_MUTANT_LINUXBYNAME detects a Linux app by a Windows program's name (the bug)
#   SG_MUTANT_SUBSTRING   matches names anywhere ("Git" in "GitHub Desktop")
#   SG_MUTANT_NOUPDATE    never notices a newer version
#   SG_MUTANT_ANYTYPE     picks a portable zip over a runnable installer
#   SG_MUTANT_NOZIP       does not unpack a zipped installer
#   SG_MUTANT_ONEFILE     takes a zipped installer out alone (MobaXterm's MSI: code 67, no .dat)
#   SG_MUTANT_NOPORTABLE  cannot install a portable app (Godot: "can't be run here yet")
#   SG_MUTANT_NOSEARCH    the search box filters nothing
#   SG_MUTANT_STORE_ALWAYS_LIGHT  draws light in dark mode (David 2026-10-02: it switched only half)
#   SG_MUTANT_NOCUSTOM    drops a manifest's Custom switches (Opera stopped with 103)
#   SG_MUTANT_NOLAUNCH    Open shows Apps & features instead of starting the program
#   SG_MUTANT_UNINSTNAMED an app named as an uninstaller (BCUninstaller.exe) is taken for its own uninstaller
#   SG_MUTANT_CACHEDSETUP a bundle's cached installer (Package Cache, its entry's icon) is opened as its program
#   SG_MUTANT_CONSOLEICON an entry whose icon is a console launcher (Android Studio's studio.exe) is opened so, not by its Start shortcut
#   SG_MUTANT_KEEPDEADLINKS an uninstalled app's own Desktop shortcut into its removed folder stays (GeoGebra)
#   SG_MUTANT_NOSUITEFOLDER a suite's shortcuts in its own Start folder (FreeOffice's TextMaker) are not its programs
#   SG_MUTANT_NOELEVATE   ignores ElevationRequirement: elevationRequired
#   SG_MUTANT_NOCATALOGELEVATE ignores the catalogue entry's ElevationRequirement
#   SG_MUTANT_NOINNOSCOPE runs an Inno Setup installer without /ALLUSERS or /CURRENTUSER
#   SG_MUTANT_NOSWEEP     leaves what an ended Store left of its downloads
#   SG_MUTANT_NODEPENDS   ignores a catalogue entry's Depends
#   SG_MUTANT_NOPINDEPENDS ignores a pinned entry's Depends (CCleaner: WebView2)
#   SG_MUTANT_NOSUCCESSCODES ignores a manifest's InstallerSuccessCodes (WebView2's 0x80040828)
#   SG_MUTANT_NOSTOREDEP  cannot depend on another catalogue app (store:N; CutePDF needs MFC 4.2)
#   SG_MUTANT_PIDREUSE    takes a program older than the uninstaller, whose parent's id it got, for its child
#   SG_MUTANT_DEPRECORD   trusts its record of a dependency it installed once, though it was uninstalled (DYMO: .NET 8)
#   SG_MUTANT_NO429RETRY  gives up on the first 429 (too many requests)
#   SG_MUTANT_NOBESTMATCH a search's exact name match keeps its section's place
#   SG_MUTANT_NOREGISTER  an installer's missing Uninstall entry is not written for it
#   SG_MUTANT_NOWOWCU     misses per-user entries under HKCU\Software\WOW6432Node
#   SG_MUTANT_NOPLUS      refuses a winget id with + (Notepad++.Notepad++)
#   SG_MUTANT_NODESKTOP   runs a Linux app's desktop entry as a program
#   SG_MUTANT_NOUNINSTALL offers no Uninstall for a system package (SG Office)
#   SG_MUTANT_NOPAIR      lists both builds of an app as apps of their own
#   SG_MUTANT_NOOTHERBUILD  an installed build's page offers no other build
#   SG_MUTANT_ADMINMACHINE  an administrator's session gets the machine's installer (Joplin's /allusers: code 2)
#   SG_MUTANT_NOSCOPEPIN    the catalogue's Scope "machine" is ignored (Total Commander's user entry: code 3)
#   SG_MUTANT_NOMIRROR      asks GitHub's API for every version, not the project server's list (403 after 60)
#   SG_MUTANT_WAITLASTMESSAGE  waits for an uninstaller left up at its last message (CutePDF: 20 minutes)
#   SG_MUTANT_NOSTARTLINK   an app whose installer made no Start shortcut is not found in Start (Winamp, AIMP)
#   SG_MUTANT_SHALLOWSTART  looks for the installer's Start shortcut a folder deep: GOG GALAXY's (two down) not
#                           found, the store made its own, to the notifications renderer
#   SG_MUTANT_KEEPSTORELINK the store's own shortcut stays when the app has its own in Start (two in Start)
#   SG_MUTANT_NOSEED        an app's first settings (Everything's folders to index) are not written
#   SG_MUTANT_SEEDEMPTYKEPT an empty settings file (TreeSize Free's 0-byte GlobalOptions.xml) is kept, not seeded
#   SG_MUTANT_NOCDN         manifests only from raw.githubusercontent.com (429 to a busy address), not winget's CDN
#   SG_MUTANT_PACKAGE_NO_MANIFEST  the app package window reads no manifest (refuses every .msix)
#   SG_MUTANT_NOCDNHASH     a CDN manifest taken without checking its SHA-256 against winget's version data
#   SG_MUTANT_RECORDASUSER  the store's own record of a machine-folder program uninstalls as the person
#   SG_MUTANT_NOREGISTERWAIT  a program the store records, put in place after its installer returned, is not recorded
#   SG_MUTANT_NODETECTREGISTER  ...nor when it turns up later (Dropbox: no Uninstall)
#   SG_MUTANT_BATCH_PER_APP  asks for an administrator per app in a batch
#   SG_MUTANT_HELPER_ANYONE  the batch's elevated helper runs anyone's request
#   SG_MUTANT_NOICON      keeps the letter badges
#   SG_MUTANT_NOQUEUE     ignores an Install while another runs (the old store)
#   SG_MUTANT_NOQUIET     runs the uninstaller's UI, not its QuietUninstallString
#   SG_MUTANT_SHOWPARTS   takes a hidden part's entry (SystemComponent) for the app's
#   SG_MUTANT_NONSISSILENT runs an NSIS uninstaller without a quiet command as it is (no /S)
#   SG_MUTANT_NSISTAIL puts /S after NSIS's _?=DIR (read as part of the folder)
#   SG_MUTANT_NOBITROCK runs a BitRock InstallBuilder uninstaller without --mode unattended
#   SG_MUTANT_NOINNOVERYSILENT runs an Inno Setup uninstaller with its entry's /SILENT (its questions show)
#   SG_MUTANT_NOINSTALLTREE says Installed when an installer that relaunched itself exits (DYMO Label)
#   SG_MUTANT_NOELEVATEDTREE does not follow a consent-run installer's parentless copy
#   SG_MUTANT_NODISKHINT  a failed install on a nearly full drive does not say so (Edge: "code 91")
#   SG_MUTANT_NOCHROMIUMFORCE leaves a Chromium-family uninstaller (--uninstall) asking
#   SG_MUTANT_NOCATALOGSCOPE ignores a catalogue Scope where the manifest names none (ocenaudio)
#   SG_MUTANT_NOINVOKER   runs a user-scope installer without __COMPAT_LAYER=RunAsInvoker (Kdenlive)
#   SG_MUTANT_NOUNINVOKER runs a person's own (HKCU) uninstaller as its manifest asks (Kdenlive)
#   SG_MUTANT_NOMACHINEELEVATE runs the machine's uninstaller the person cannot change as the person (NVDA)
#   SG_MUTANT_NOMSIELEVATE runs a machine MSI's "MsiExec.exe /X{...}" as the person (Blender, 1627)
#   SG_MUTANT_NOINSTALLARGS keeps the manifest's quiet switches over the catalogue's InstallArgs (Dropbox)
#   SG_MUTANT_NOUNINSTARGS leaves out the catalogue's UninstallArgs (Total Commander's /7)
#   SG_MUTANT_NOREPLACEARGS keeps the entry's own quiet arguments over an "=ARGS" (Proton Mail)
#   SG_MUTANT_NOMSIQUIET removes an MSI with its full UI (DYMO Connect's removed nothing)
#   SG_MUTANT_NOFORGET   never offers to take an app whose uninstaller is gone off the list
#   SG_MUTANT_NOCLOSEAPP runs the uninstaller while the app still runs
#   SG_MUTANT_NOPARTS    stops after the first of an app's listed parts (DYMO Connect's MSI stayed)
#   SG_MUTANT_PARTBYCMD  takes the same entry, its command read again without /S, for another part (Emacs)
#   SG_MUTANT_NOMSIX     no app packages: winget's msix installers "can't be run here" (Teams)
#   SG_MUTANT_PKGFIRST   removes a package past the installer that put it in (eM Client's MSI)
#   SG_MUTANT_WRAPPEDLEAVE runs that installer's uninstaller and leaves its machine package
#   SG_MUTANT_NOFRAMEWORK  no framework for an app package that needs one Windows comes with (Keeper)
#   SG_MUTANT_NOSHUTDOWN   an app package's update while it runs is refused (0x80073D02), not closed first
#   SG_MUTANT_DOTNAME      a download whose address has a dot but no installer extension keeps it (Deezer)
#   SG_MUTANT_NOCABDLL    cannot take a runtime out of a package's cabinet (H3)
#   SG_MUTANT_NOCAB64     leaves a runtime's 64-bit build out of system32 (H3)
#   SG_MUTANT_WHOLEHIT    a card cut by the window's bottom edge has no buttons to click (W2)
#   SG_MUTANT_NO_SELECT_ALL  Ctrl+A in the search box selects nothing (K2)
#   SG_MUTANT_MULTI_INSTANCE each start opens another store (the walk found 20 open)
#   SG_MUTANT_NOTREE      waits for the uninstaller only, not the child it hands off to (Opera)
#   SG_MUTANT_NOAFTERWAIT  done when the entry goes, while the uninstaller still removes shortcuts (Wireshark)
#   SG_MUTANT_SYSTEMUNINSTALL offers Uninstall for a part of the system (SG PDF), then fails
#   SG_MUTANT_NONESTEDFILE ignores NestedInstallerFiles: a zip with two programs cannot be installed (CutePDF)
#
# Needs wine-sg, mingw, Xvfb, xdotool, ImageMagick, python3, dpkg-deb; skips
# (77) without them. SG_STORE_EXE tests another build.
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_STORE_EXE:-$HERE/build/sg-store64.exe}"
OUT="$HERE/build"
MINGW="${MINGW64:-x86_64-w64-mingw32-gcc}"
RC=0; XP=""; HP=""; AP=""
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }

# Our own apps' Open runs what they install: a Linux one (SG Mail) its
# .desktop file, a Windows one a program this package installs -- SG Mail's
# entry named an sg-mail.exe nothing provides, and Open did nothing (David
# 2026-10-05).
bad=$(awk '/^\[/ { s = ""; r = "" } /^"Source"=/ { s = $0 } /^"Run"=/ { r = $0; if (s ~ /"ours:/) print r }' "$HERE/defaults/85-sg-store.reg" |
    sed 's/^"Run"="//; s/"$//' | while IFS= read -r run; do
        case "$run" in
            /usr/share/applications/*.desktop|/usr/bin/*) ;;
            /*) echo "$run" ;;
            *.exe) grep -q "build/${run%.exe}64.exe" "$HERE/debian/rules" || echo "$run" ;;
        esac
    done)
[ -z "$bad" ] && pass "our own apps' Open runs something they install" || fail "our apps' Run names nothing installed: $bad"

for need in Xvfb xdotool import python3 dpkg-deb openssl osslsigncode "$MINGW"; do command -v "$need" >/dev/null || { echo "SKIP: $need missing"; exit 77; }; done
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }

T=$(mktemp -d /var/tmp/sg-store-check.XXXXXX); chmod 755 "$T"
# shellcheck disable=SC2317
cleanup() {
    WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null
    [ -n "$XP" ] && kill "$XP" 2>/dev/null
    [ -n "$HP" ] && kill "$HP" 2>/dev/null
    [ -n "$AP" ] && kill "$AP" 2>/dev/null
    rm -f "$T/admind-run"; [ -n "${AP2:-}" ] && kill "$AP2" 2>/dev/null
    [ -n "${SG_KEEP:-}" ] || rm -rf "$T"
}
trap cleanup EXIT INT TERM

STORE_SRC="$HERE/src/store/main.c $HERE/src/store/details.c $HERE/src/store/catalog.c $HERE/src/store/sysinstall.c $HERE/src/store/icons.c $HERE/src/store/msix.c $HERE/src/browser/fetch.c $HERE/src/browser/manifest.c $HERE/src/zip/zipcore.c"
STORE_LIBS="-lruntimeobject -lsetupapi -lwininet -lbcrypt -lshlwapi -lshell32 -lgdi32 -luser32 -ladvapi32 -lole32 -luuid -lwindowscodecs -lmsimg32 -lcomdlg32"
build_mut() { # define outfile
    # shellcheck disable=SC2086
    "$MINGW" -municode -mwindows -O1 -Wno-missing-field-initializers -I"$HERE/src/browser" -I"$HERE/src/store" -I"$HERE/src/zip" \
        "-D$1" -o "$2" $STORE_SRC $STORE_LIBS 2>>"$T/cc.log"
}
for m in NOHASH LINUXMIXED LINUXBYNAME SUBSTRING NOUPDATE ANYTYPE NOZIP NOSEARCH NOCUSTOM NOLAUNCH NOELEVATE NOWOWCU NOPLUS NODESKTOP NODEPINSTALL NOUNINSTALL NOPAIR NOICON NOQUEUE NOQUIET NOIEXPRESS NOCABDLL WHOLEHIT BATCH_PER_APP HELPER_ANYONE STORE_ALWAYS_LIGHT NO_SELECT_ALL MULTI_INSTANCE NOTREE NONESTEDFILE SYSTEMUNINSTALL NOINNOSCOPE NOSWEEP NODEPENDS DEPRECORD PIDREUSE NO429RETRY NOBESTMATCH NOREGISTER SHOWPARTS NONSISSILENT NOBITROCK NOINNOVERYSILENT NOCHROMIUMFORCE NOINVOKER NOUNINVOKER NOMACHINEELEVATE NOUNINSTARGS NOINSTALLARGS NOMSIQUIET NOFORGET NOCLOSEAPP NOPARTS NSISTAIL NODISKHINT NOINSTALLTREE NOELEVATEDTREE NEEDEDBYSYSTEM ALTSKIP NOSQUASH NOAFTERWAIT NOPINDEPENDS NOSUCCESSCODES NOSTOREDEP NOOTHERBUILD RECORDASUSER NOCAB64 ADMINMACHINE NOSCOPEPIN NOMIRROR WAITLASTMESSAGE NOSTARTLINK NOSEED SEEDEMPTYKEPT NOCDN NOCDNHASH NOREGISTERWAIT NODETECTREGISTER SHALLOWSTART KEEPSTORELINK NOMSIELEVATE NOPORTABLE ONEFILE PARTBYCMD NOMSIX PKGFIRST WRAPPEDLEAVE NOFRAMEWORK NOSHUTDOWN DOTNAME NOREPLACEARGS UNINSTNAMED NOSUITEFOLDER KEEPDEADLINKS PACKAGE_NO_MANIFEST NOCATALOGELEVATE NOCATALOGSCOPE CACHEDSETUP CONSOLEICON VCREDIST_PROVIDED; do
    build_mut "SG_MUTANT_$m" "$T/mut-$(echo $m | tr 'A-Z' 'a-z').exe" || fail "mutant $m does not build: $(tail -3 "$T/cc.log")"
done

# the stand-ins
"$MINGW" -municode -O1 -o "$T/store-fake.exe" "$HERE/test/sg-store-fake.c" -lole32 -luuid -lshell32 || { fail "the stand-ins do not build"; exit 1; }
# a windowed build of the stand-in: Open passes over a console program its entry names as its icon when
# the app has a Start shortcut (CONSOLEICON), so a program that must be taken as the icon is a windowed one
"$MINGW" -municode -mwindows -O1 -o "$T/store-fake-gui.exe" "$HERE/test/sg-store-fake.c" -lole32 -luuid -lshell32 || { fail "the windowed stand-in does not build"; exit 1; }
"$MINGW" -municode -O1 -o "$T/store-height.exe" "$HERE/test/sg-store-height.c" -luser32 || { fail "the stand-ins do not build"; exit 1; }

# --- the source: winget-pkgs' layout on this machine ---------------------------------------------
W="$T/www"
mkdir -p "$W/api/f/Fake" "$W/api/b/Bad" "$W/raw/f/Fake/App/1.10.0" "$W/raw/b/Bad/Hash/2.0" "$W/files" \
         "$W/raw/f/Fake/Pick/2.0" "$W/raw/f/Fake/Zip/5.1" "$W/raw/f/Fake/Plus++/1.0" \
         "$W/raw/f/Fake/InnoM/1.0" "$W/raw/f/Fake/InnoU/1.0" "$W/raw/f/Fake/Scopes/1.0" \
         "$W/raw/f/Fake/Port/1.0" "$W/raw/f/Fake/NoScope/1.0"
cp "$T/store-fake.exe" "$W/files/store-fake.exe"
# an address with a dot but no extension of an installer's (Deezer's .../artifact-win32-x86-8.0.10)
cp "$T/store-fake.exe" "$W/files/artifact-win32-x86-1.0"
SHA=$(sha256sum "$W/files/store-fake.exe" | cut -d' ' -f1)
# a zip that holds the installer (and a readme), as Paint.NET's does
python3 - "$W/files/zipped.zip" "$T/store-fake.exe" <<'EOF'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1], "w", zipfile.ZIP_DEFLATED) as z:
    z.write(sys.argv[2], "zipped.5.1.install.x64.exe")
    z.writestr("readme.txt", "the installer is beside me\n")
    # and another program, as CutePDF's zip holds converter.exe beside its
    # installer: the manifest's NestedInstallerFiles says which one to run
    z.writestr("converter.exe", "MZ not the installer\n")
EOF
ZSHA=$(sha256sum "$W/files/zipped.zip" | cut -d' ' -f1)
# a portable app: a zip of the program's own files, no installer (Godot's)
python3 - "$W/files/port.zip" "$T/store-fake.exe" <<'EOF'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1], "w", zipfile.ZIP_DEFLATED) as z:
    z.write(sys.argv[2], "bin/port.exe")
    z.writestr("data/readme.txt", "the program's own files\n")
EOF
PSHA=$(sha256sum "$W/files/port.zip" | cut -d' ' -f1)
PORT=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')
printf '[{"name": "1.9.0", "type": "dir"}, {"name": "1.10.0", "type": "dir"}]' > "$W/api/f/Fake/App"
printf '[{"name": "2.0", "type": "dir"}]' > "$W/api/b/Bad/Hash"
printf '[{"name": "2.0", "type": "dir"}]' > "$W/api/f/Fake/Pick"
printf '[{"name": "5.1", "type": "dir"}]' > "$W/api/f/Fake/Zip"
printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/Plus++"
printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/InnoM"
printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/InnoU"
printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/Scopes"
printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/NoScope"
printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/Port"
cat > "$W/raw/f/Fake/Port/1.0/Fake.Port.installer.yaml" <<EOF
PackageIdentifier: Fake.Port
PackageVersion: 1.0
InstallerType: zip
NestedInstallerType: portable
NestedInstallerFiles:
- RelativeFilePath: bin/port.exe
  PortableCommandAlias: port
Installers:
- Architecture: x64
  InstallerUrl: http://127.0.0.1:$PORT/files/port.zip
  InstallerSha256: $PSHA
ManifestType: installer
EOF
# one installer offered for both scopes, as Total Commander's (machine /AHN*, user /AH)
# a manifest that names no scope (ocenaudio's): the catalogue's Scope decides
cat > "$W/raw/f/Fake/NoScope/1.0/Fake.NoScope.installer.yaml" <<EOF
PackageIdentifier: Fake.NoScope
PackageVersion: 1.0
InstallerType: nullsoft
Installers:
- Architecture: x64
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
ManifestType: installer
EOF
cat > "$W/raw/f/Fake/Scopes/1.0/Fake.Scopes.installer.yaml" <<EOF
PackageIdentifier: Fake.Scopes
PackageVersion: 1.0
InstallerType: exe
Installers:
- Architecture: x64
  Scope: user
  InstallerSwitches:
    Silent: /gate-user-scope
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
- Architecture: x64
  Scope: machine
  InstallerSwitches:
    Silent: /gate-machine-scope
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
ManifestType: installer
EOF
# Inno Setup installers of one scope each, as RawTherapee's (machine) and a per-user one
for sc in M:machine U:user; do
cat > "$W/raw/f/Fake/Inno${sc%%:*}/1.0/Fake.Inno${sc%%:*}.installer.yaml" <<EOF
PackageIdentifier: Fake.Inno${sc%%:*}
PackageVersion: 1.0
InstallerType: inno
Installers:
- Architecture: x64
  Scope: ${sc#*:}
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
ManifestType: installer
EOF
done
# an id with + in it, as Notepad++.Notepad++
cat > "$W/raw/f/Fake/Plus++/1.0/Fake.Plus++.installer.yaml" <<EOF
PackageIdentifier: Fake.Plus++
PackageVersion: 1.0
InstallerType: nullsoft
Installers:
- Architecture: x64
  InstallerSwitches:
    Silent: /S /plus-id
  InstallerUrl: http://127.0.0.1:$PORT/files/artifact-win32-x86-1.0
  InstallerSha256: $SHA
EOF
cat > "$W/raw/f/Fake/App/1.10.0/Fake.App.installer.yaml" <<EOF
PackageIdentifier: Fake.App
PackageVersion: 1.10.0
InstallerType: nullsoft
Scope: machine
InstallerSwitches:
  Silent: /S /gate-silent
Installers:
- Architecture: x86
  InstallerUrl: http://127.0.0.1:$PORT/files/wrong-arch.exe
  InstallerSha256: 0000000000000000000000000000000000000000000000000000000000000000
- Architecture: x64
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
ManifestType: installer
EOF
cat > "$W/raw/b/Bad/Hash/2.0/Bad.Hash.installer.yaml" <<EOF
PackageIdentifier: Bad.Hash
PackageVersion: 2.0
InstallerType: nullsoft
Installers:
- Architecture: x64
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: 1111111111111111111111111111111111111111111111111111111111111111
EOF
# the portable zip first, as winget-pkgs lists Notepad++'s: same arch, same scope
cat > "$W/raw/f/Fake/Pick/2.0/Fake.Pick.installer.yaml" <<EOF
PackageIdentifier: Fake.Pick
PackageVersion: 2.0
Installers:
- Architecture: x64
  InstallerType: zip
  NestedInstallerType: portable
  Scope: machine
  InstallerUrl: http://127.0.0.1:$PORT/files/portable.zip
  InstallerSha256: 2222222222222222222222222222222222222222222222222222222222222222
- Architecture: x64
  InstallerType: nullsoft
  Scope: machine
  InstallerSwitches:
    Silent: /S /picked-nullsoft
    Custom: /gate-custom=1
  ElevationRequirement: elevationRequired
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
ManifestType: installer
EOF
cat > "$W/raw/f/Fake/Zip/5.1/Fake.Zip.installer.yaml" <<EOF
PackageIdentifier: Fake.Zip
PackageVersion: 5.1
InstallerType: zip
NestedInstallerType: exe
NestedInstallerFiles:
- RelativeFilePath: zipped.5.1.install.x64.exe
InstallerSwitches:
  Silent: /auto /from-zip
Installers:
- Architecture: x64
  InstallerUrl: http://127.0.0.1:$PORT/files/zipped.zip
  InstallerSha256: $ZSHA
ManifestType: installer
EOF
# what Fake App says about itself (its locale manifest): the details page's text
cat > "$W/raw/f/Fake/App/1.10.0/Fake.App.locale.en-US.yaml" <<'EOF'
PackageIdentifier: Fake.App
PackageVersion: 1.10.0
PackageLocale: en-US
Publisher: Fake Makers
PublisherUrl: https://fake.example
PackageName: Fake App
PackageUrl: https://fake.example/app
License: MIT
ShortDescription: A fake app for the gate.
Description: |-
  Fake App's first paragraph, the long one,
  over two lines.

  Its second paragraph: everything it does.
ManifestType: defaultLocale
ManifestVersion: 1.6.0
EOF
(cd "$W" && exec python3 "$HERE/test/store-httpd.py" "$PORT" > "$T/http.log" 2>&1) & HP=$!

Xvfb -displayfd 3 -screen 0 1024x768x24 -nolisten tcp 3>"$T/display" >/dev/null 2>&1 & XP=$!
i=0; while [ ! -s "$T/display" ] && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
DPY=$(cat "$T/display" 2>/dev/null); [ -n "$DPY" ] || { echo "FAIL  Xvfb did not start"; exit 1; }
export DISPLAY=":$DPY" WINEPREFIX="$T/pfx" WINEARCH=win64 WINEDLLOVERRIDES='mscoree,mshtml=;winemenubuilder.exe=d' WINEDEBUG=-all
export PATH="$WINE_DIR/bin:$PATH"
export SG_BROWSER_LIST_URL="http://127.0.0.1:$PORT/api/" SG_BROWSER_RAW_URL="http://127.0.0.1:$PORT/raw/"
# the project server's version list: none here (404) but in its own cases, so the rest asks the API
export SG_BROWSER_LATEST_URL="http://127.0.0.1:$PORT/latest.tsv"
# its index of winget's CDN folders, and the CDN: likewise only in their own cases
export SG_BROWSER_INDEX_URL="http://127.0.0.1:$PORT/index.tsv" SG_BROWSER_CDN_URL="http://127.0.0.1:$PORT/cdn/"
wine wineboot --init >/dev/null 2>&1; wineserver -w
reg() { wine reg add "$@" /f >/dev/null 2>&1; }

# --- sg-admind, unprivileged, with a stand-in apt-get --------------------------------------------
S="$T/spool"; B="$T/bin"; DEBS="$T/debs"
mkdir -p "$S/requests" "$S/replies" "$B" "$DEBS" "$T/work"
chmod 700 "$S/requests" "$DEBS"
: > "$T/dpkg-status"; : > "$T/installed"; : > "$T/apt.log"
# apt-get: records how it was called, reports progress on APT::Status-Fd, and
# "installs": the package goes into dpkg's status (the store's view) and the
# installed list (the stand-in dpkg-query's)
cat > "$B/apt-get" <<EOF
#!/bin/sh
fd=; last=
for a in "\$@"; do case \$a in APT::Status-Fd=*) fd=\${a#APT::Status-Fd=} ;; esac; last=\$a; done
printf '%s\n' "\$*" >> "$T/apt.log"
case " \$* " in *" update "*) exit 0 ;; esac
# -s: what would go (only the package asked for); remove: out of dpkg's
# status and the installed list
case " \$* " in *" -s "*) case " \$* " in *" remove "*) echo "Remv \$last [9.9-gate]" ;; esac; exit 0 ;; esac
case " \$* " in *" remove "*)
    awk -v p="Package: \$last" 'BEGIN { RS = ""; ORS = "\\n\\n" } index(\$0 "\\n", p "\\n") != 1' "$T/dpkg-status" > "$T/dpkg-status.n"
    mv "$T/dpkg-status.n" "$T/dpkg-status"; grep -v "^\$last " "$T/installed" > "$T/installed.n"; mv "$T/installed.n" "$T/installed"
    [ -n "\$fd" ] && eval "printf 'pmstatus:x:50:Removing the gate package\n' >&\$fd"
    exit 0 ;;
esac
[ -n "\$fd" ] && eval "printf 'dlstatus:x:40:Downloading the gate package\npmstatus:x:30:Unpacking the gate package\n' >&\$fd"
sleep 1
[ -n "\$fd" ] && eval "printf 'pmstatus:x:90:Setting up the gate package\n' >&\$fd"
if [ -f "\$last" ]; then name=\$(dpkg-deb -f "\$last" Package); ver=\$(dpkg-deb -f "\$last" Version)
else name=\$last; ver=9.9-gate; fi
printf 'Package: %s\nStatus: install ok installed\nVersion: %s\n\n' "\$name" "\$ver" >> "$T/dpkg-status"
printf '%s %s\n' "\$name" "\$ver" >> "$T/installed"
EOF
cat > "$B/dpkg-query" <<EOF
#!/bin/sh
[ "\$1" = -L ] && { printf '/usr/share/doc/%s\n/usr/share/stained-glass/defaults.d/89-sg-office.reg\n' "\$2"; exit 0; }
eval "pkg=\\\${\$#}"
v=\$(sed -n "s/^\$pkg //p" "$T/installed" | tail -1)
[ -n "\$v" ] || exit 1
printf 'installed %s' "\$v"
EOF
# runuser: the registration step (importing a package's registry defaults
# as the machine account) -- recorded
cat > "$B/runuser" <<EOF
#!/bin/sh
printf 'runuser %s\n' "\$*" >> "$T/apt.log"
EOF
chmod +x "$B"/*
SG_ADMIN_SYSTEM_UID=$(id -u)
export SG_ADMIN_TEST=1 SG_ADMIN_SPOOL="$S" SG_ADMIN_PATH="$B" SG_ADMIN_SYSTEM_UID SG_ADMIN_DEBS="$DEBS" SG_ADMIN_WORK="$T/work"
( while :; do python3 "$HERE/admin/sg-admind" 2>>"$T/admind.log"; sleep 0.3; done ) & AP=$!
export SG_STORE_DIRECT=1 SG_DEBINFO="$HERE/src/store/sg-debinfo" SG_APPINFO="$HERE/src/store/sg-appinfo" SG_APTCACHE="$B/apt-cache"
# the package lists, as apt-cache reads them, for the details page
cat > "$B/apt-cache" <<'EOF'
#!/bin/sh
case "$1 $*" in
show*sg-gate-tool*) printf 'Package: sg-gate-tool\nVersion: 2.5-1\nInstalled-Size: 2048\nMaintainer: Gate Team <gate@example.org>\nSection: utils\nHomepage: https://gate.example.org\nDescription-en: a tool for the gate\n The gate tool long description, first paragraph.\n .\n Second paragraph of the gate tool.\nDescription-md5: 0\n' ;;
policy*sg-gate-tool*) printf 'sg-gate-tool:\n  Installed: (none)\n  Candidate: 2.5-1\n  Version table:\n     2.5-1 500\n        500 http://deb.debian.org/debian trixie/main amd64 Packages\n' ;;
esac
EOF
chmod 755 "$B/apt-cache"
SG_DPKG_STATUS=$(wine winepath -w "$T/dpkg-status" 2>/dev/null | tr -d '\r'); export SG_DPKG_STATUS

# --- the gate's catalogue ------------------------------------------------------------------------
K='HKLM\Software\Stained Glass\Store\Apps'
wine reg delete "$K" /f >/dev/null 2>&1
app() { # ord name category tier source detect
    reg "$K\\$1" /v Name /d "$2"; reg "$K\\$1" /v Publisher /d 'The gate'
    reg "$K\\$1" /v Description /d "$2, a gate app."; reg "$K\\$1" /v Category /d "$3"
    reg "$K\\$1" /v Tier /d "$4"; reg "$K\\$1" /v Source /d "$5"
    [ -n "${6:-}" ] && reg "$K\\$1" /v DetectName /d "$6"
}
app 01 'Fake App' Browsers windows 'winget:Fake.App' 'Fake App'
app 02 'Pinned App' Utilities windows "pin:http://127.0.0.1:$PORT/files/store-fake.exe|$SHA|nullsoft|/S" 'Pinned App'
reg "$K\\02" /v PinVersion /d '3.0'
app 04 'Tampered App' Utilities windows 'winget:Bad.Hash' 'Bad'
app 05 'GIMP' Graphics windows 'winget:Fake.Gimp' 'GIMP'
app 06 'Git' Development windows 'winget:Fake.Git' 'Git'
app 07 'XnView' Graphics windows 'winget:Fake.XnView' 'XnView|!XnView MP'
app 08 'Pick App' Utilities windows 'winget:Fake.Pick' 'Pick App'
app 09 'Zip App' Graphics windows 'winget:Fake.Zip' 'Zip App'
app 0A 'Inno Machine' Graphics windows 'winget:Fake.InnoM' 'Inno Machine'
app 0B 'Inno User' Graphics windows 'winget:Fake.InnoU' 'Inno User'
app 0C 'Two Scopes' Utilities windows 'winget:Fake.Scopes' 'Two Scopes'
app 0D 'Port App' Development windows 'winget:Fake.Port' 'Port App'
app L1 'GIMP' Graphics linux 'linux:apt:gimp' 'GIMP'
app L2 'Gate Tool' Utilities linux 'linux:apt:sg-gate-tool'
wineserver -w

G="$WINEPREFIX/drive_c/gate"; mkdir -p "$G"
export SG_STORE_DUMP='C:\gate\dump'
D="$G/dump"
field() { sed -n "s/^$1 //p" "${2:-$D}" 2>/dev/null | head -1; }
appline() { grep "^app $1 " "$D" 2>/dev/null | head -1; }
kv() { echo "$1" | tr ' ' '\n' | sed -n "s/^$2=//p"; }
run() { rm -f "$D" "$D.result"; wine "${SG_MUT:-$EXE}" "$@" >/dev/null 2>&1; }
# the list's order, as ordinals
view() { field view | cut -d' ' -f2-; }
pos() { echo " $(view) " | tr ' ' '\n' | grep -n "^$1\$" | cut -d: -f1; }
uninstall() { reg "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\$1" /v DisplayName /d "$2"
              reg "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\$1" /v DisplayVersion /d "$3"; }
ununinstall() { wine reg delete "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\$1" /f >/dev/null 2>&1; }

# --- A. the Linux apps: listed last, in their own section ---------------------------------------
# what an ended Store left of its downloads: an old folder (and its part file) goes at the start, one
# written to within the hour stays (a download may be going on in it)
TMPD="$WINEPREFIX/drive_c/users/$USER/AppData/Local/Temp"; mkdir -p "$TMPD/StainedGlass-Browser-0old" "$TMPD/StainedGlass-Browser-0new"
echo part > "$TMPD/StainedGlass-Browser-0old/chrome.msi"; echo part > "$TMPD/StainedGlass-Browser-0new/chrome.msi"
touch -d '3 hours ago' "$TMPD/StainedGlass-Browser-0old"
sweep_check() { # label
    if [ ! -e "$TMPD/StainedGlass-Browser-0old" ] && [ -e "$TMPD/StainedGlass-Browser-0new/chrome.msi" ]; then echo gone; else echo kept; fi
}
run --list
[ "$(sweep_check)" = gone ] && pass "the Store takes away an old download folder, not one written to within the hour" \
    || fail "download sweep: $(ls "$TMPD" | grep StainedGlass-Browser | tr '\n' ' ')"
mkdir -p "$TMPD/StainedGlass-Browser-0old"; echo part > "$TMPD/StainedGlass-Browser-0old/chrome.msi"; touch -d '3 hours ago' "$TMPD/StainedGlass-Browser-0old"
SG_MUT="$T/mut-nosweep.exe" run --list
[ "$(sweep_check)" = kept ] && pass "MUTANT NOSWEEP leaves it (gate catches it)" || fail "NOSWEEP not detected"
rm -rf "$TMPD/StainedGlass-Browser-0old" "$TMPD/StainedGlass-Browser-0new"
run --list
[ "$(field catalog)" = 14 ] && pass "the catalogue loads (14 apps)" || fail "catalog '$(field catalog)'"
[ "$(kv "$(appline L1)" section)" = Linux ] && pass "a Linux app is in the Linux apps section" || fail "L1: $(appline L1)"
[ "$(kv "$(appline 05)" section)" = Graphics ] && pass "a Windows program is in its category" || fail "05: $(appline 05)"
[ -n "$(pos L1)" ] && [ "$(pos L1)" -gt "$(pos 09)" ] && [ "$(pos L1)" -gt "$(pos 02)" ] && [ "$(pos L2)" -gt "$(pos 02)" ] \
    && pass "the Linux apps come after every other app" || fail "view: $(view)"
[ "$(pos 05)" -lt "$(pos L1)" ] && pass "the Windows GIMP is listed (suggested) before the Linux GIMP" || fail "view: $(view)"
SG_MUT="$T/mut-linuxmixed.exe" run --list
[ "$(pos L1)" -lt "$(pos 09)" ] 2>/dev/null && pass "MUTANT LINUXMIXED files the Linux GIMP among the graphics apps (gate catches it)" \
    || fail "LINUXMIXED not detected: $(view)"

# --- B. detection: each kind by its own evidence -------------------------------------------------
uninstall GIMP_is1 'GIMP 3.2.6' 3.2.6
uninstall GitHubDesktop 'GitHub Desktop' 3.4.0
uninstall XnViewMP 'XnView MP 1.12.1' 1.12.1
wineserver -w
run --list
[ "$(kv "$(appline 05)" state)" = installed ] && pass "the Windows GIMP is detected by its Uninstall entry" || fail "05: $(appline 05)"
[ "$(kv "$(appline L1)" state)" = not-installed ] && pass "the Windows GIMP does not make the Linux GIMP look installed (David's report)" \
    || fail "L1: $(appline L1)"
[ "$(kv "$(appline 06)" state)" = not-installed ] && pass "\"GitHub Desktop\" is not Git" || fail "06: $(appline 06)"
[ "$(kv "$(appline 07)" state)" = not-installed ] && pass "\"XnView MP\" is not XnView" || fail "07: $(appline 07)"
SG_MUT="$T/mut-linuxbyname.exe" run --list
[ "$(kv "$(appline L1)" state)" = installed ] && pass "MUTANT LINUXBYNAME shows the Linux GIMP installed (gate catches it)" || fail "LINUXBYNAME not detected"
SG_MUT="$T/mut-substring.exe" run --list
[ "$(kv "$(appline 06)" state)" = installed ] && pass "MUTANT SUBSTRING takes GitHub Desktop for Git (gate catches it)" || fail "SUBSTRING not detected"
printf 'Package: gimp\nStatus: install ok installed\nVersion: 3.0.4-3\n\nPackage: other\nStatus: deinstall ok config-files\nVersion: 1\n\n' > "$T/dpkg-status"
uninstall Git_is1 'Git' 2.55.0
uninstall XnView_is1 'XnView 2.52.7' 2.52.7
wineserver -w
run --list
[ "$(kv "$(appline L1)" state)" = installed ] && [ "$(kv "$(appline L1)" installed)" = 3.0.4-3 ] \
    && pass "the Linux GIMP is detected from dpkg's status (3.0.4-3)" || fail "L1: $(appline L1)"
[ "$(kv "$(appline 06)" state)" = installed ] && [ "$(kv "$(appline 07)" state)" = installed ] \
    && pass "Git and XnView are detected by their own names" || fail "06/07: $(appline 06) / $(appline 07)"
: > "$T/dpkg-status"
for k in GIMP_is1 GitHubDesktop XnViewMP Git_is1 XnView_is1; do ununinstall $k; done
wineserver -w

# the real catalogue's DetectName rules, against what the installers write
# (/var/tmp/detect-audit, 2026-10-26): .NET 10's name lost its " - "; Edge's
# rule took the WebView2 runtime, Git's Git LFS, Temurin 21's the 17 JDK
realdet() { awk -v k="Apps\\\\$1]" 'index($0, k) {s=1; next} /^\[/ {s=0} s && /^"DetectName"=/' "$HERE/defaults/85-sg-store.reg" | sed 's/^"DetectName"="//; s/"$//; s/\\\\/\\/g'; }
detcase() { # ord realord name
    app "$1" "$3" Development windows "winget:Fake.Det$1" "$(realdet "$2")"
}
detcase 15 101 'Dotnet Ten'; detcase 16 94 'Edge'; detcase 17 49 'Git Real'; detcase 18 57 'Temurin 21'
uninstall DotNet10 'Microsoft Windows Desktop Runtime 10.0.14 (x64)' 10.0.14
uninstall EdgeWV 'Microsoft Edge WebView2 Runtime' 155.0.4283.62
uninstall GitLFS 'Git LFS version 3.7.1' 3.7.1
uninstall Temurin17 'Eclipse Temurin JDK with Hotspot 17.0.16+8 (x64)' 17.0.16.8
wineserver -w
run --list
[ "$(kv "$(appline 15)" state)" = installed ] && pass ".NET Desktop Runtime 10 is detected by its real name (no \" - \")" || fail "15: $(appline 15)"
[ "$(kv "$(appline 16)" state)" = not-installed ] && pass "the WebView2 runtime is not Edge" || fail "16: $(appline 16)"
[ "$(kv "$(appline 17)" state)" = not-installed ] && pass "Git LFS is not Git" || fail "17: $(appline 17)"
[ "$(kv "$(appline 18)" state)" = not-installed ] && pass "the Temurin 17 JDK is not Temurin 21" || fail "18: $(appline 18)"
uninstall Edge 'Microsoft Edge' 141.0.1; uninstall GitReal 'Git' 2.55.0; uninstall Temurin21 'Eclipse Temurin JDK with Hotspot 21.0.8+9 (x64)' 21.0.8.9
wineserver -w
run --list
[ "$(kv "$(appline 16)" state)" = installed ] && [ "$(kv "$(appline 17)" state)" = installed ] && [ "$(kv "$(appline 18)" state)" = installed ] \
    && pass "Edge, Git and Temurin 21 are detected by their own entries" || fail "16/17/18: $(appline 16) / $(appline 17) / $(appline 18)"
for k in DotNet10 EdgeWV GitLFS Temurin17 Edge GitReal Temurin21; do ununinstall $k; done
for o in 15 16 17 18; do wine reg delete "$K\\$o" /f >/dev/null 2>&1; done
wineserver -w

# a 32-bit installer's per-user entry: Wine files it under HKCU\Software\WOW6432Node
# (Kdenlive, BleachBit said "Installed." and stayed "Install")
reg 'HKCU\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Git' /v DisplayName /d 'Git'
reg 'HKCU\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Git' /v DisplayVersion /d '2.55.0'
wineserver -w
run --list
[ "$(kv "$(appline 06)" state)" = installed ] && pass "a per-user entry under HKCU\\Software\\WOW6432Node is seen (Kdenlive, BleachBit)" || fail "06 (HKCU WOW6432Node): $(appline 06)"
SG_MUT="$T/mut-nowowcu.exe" run --list
[ "$(kv "$(appline 06)" state)" = not-installed ] && pass "MUTANT NOWOWCU misses it (gate catches it)" || fail "NOWOWCU not detected: $(appline 06)"
wine reg delete 'HKCU\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Git' /f >/dev/null 2>&1
wineserver -w

# --- C. update detection --------------------------------------------------------------------------
uninstall FakeApp 'Fake App' 1.0.0
wineserver -w
run --check-updates
a01=$(appline 01)
[ "$(kv "$a01" installed)" = 1.0.0 ] && pass "an installed app's version is detected (1.0.0)" || fail "01 installed '$(kv "$a01" installed)'"
[ "$(kv "$a01" available)" = 1.10.0 ] && pass "the newer available version is resolved (1.10.0)" || fail "01 available '$(kv "$a01" available)'"
[ "$(kv "$a01" state)" = update ] && pass "the app is marked as an update" || fail "01 state '$(kv "$a01" state)'"
SG_MUT="$T/mut-noupdate.exe" run --check-updates
[ "$(kv "$(appline 01)" state)" != update ] && pass "MUTANT NOUPDATE misses the update (gate catches it)" || fail "NOUPDATE not detected by the gate"
# the project server's list of newest versions (freesoft.page/winget/latest.tsv) in place of GitHub's
# API, which answers 60 requests an hour to an address: a walk of the Store ran out ("answered 403")
mv "$W/api/f/Fake/App" "$W/api-app.off"
printf 'Fake.Other\t3.0\nfake.app\t1.10.0\n' > "$W/latest.tsv"
run --check-updates
[ "$(kv "$(appline 01)" available)" = 1.10.0 ] && pass "the newest version comes from the project server's list, GitHub's API not asked" \
    || fail "version list: $(appline 01)"
SG_MUT="$T/mut-nomirror.exe" run --check-updates
[ "$(kv "$(appline 01)" available)" != 1.10.0 ] && pass "MUTANT NOMIRROR asks GitHub's API (gate catches it)" || fail "NOMIRROR not detected: $(appline 01)"
mv "$W/api-app.off" "$W/api/f/Fake/App"
printf 'Fake.App\t9.9.9\n' > "$W/latest.tsv"
run --check-updates
[ "$(kv "$(appline 01)" available)" = 1.10.0 ] && pass "...a version the list names that has no manifest (yet): GitHub's newest" \
    || fail "stale list: $(appline 01)"
printf 'Fake.Other\t3.0\n' > "$W/latest.tsv"
run --check-updates
[ "$(kv "$(appline 01)" available)" = 1.10.0 ] && pass "...a package the list lacks: GitHub's" || fail "not in list: $(appline 01)"
rm -f "$W/latest.tsv"
ununinstall FakeApp; wineserver -w

# --- D. a tampered download is refused ------------------------------------------------------------
rm -f "$G/setup.log"
run --install 04
[ ! -e "$G/setup.log" ] && pass "a download whose SHA-256 is not the manifest's is refused, the installer never runs" \
    || fail "the tampered installer ran: $(cat "$G/setup.log" 2>/dev/null)"
grep -qi 'SHA-256' "$D.result" 2>/dev/null && pass "and the reason names the SHA-256 mismatch" || fail "result '$(cat "$D.result" 2>/dev/null)'"
rm -f "$G/setup.log"
SG_MUT="$T/mut-nohash.exe" run --install 04
[ -e "$G/setup.log" ] && pass "MUTANT NOHASH runs the unverified installer (gate catches it)" || fail "NOHASH not detected by the gate"
ununinstall FakeApp; rm -f "$G/setup.log"; wineserver -w
# a failed install on a nearly full system drive says so; with room, it does not
ununinstall FakeApp; rm -f "$G/setup.log"; wineserver -w
run --install 04
grep -qi 'nearly full' "$D.result" 2>/dev/null && fail "a failed install with room speaks of a full drive: $(cat "$D.result")" \
    || pass "a failed install with room says nothing of the drive"
rm -f "$D.result"; SG_STORE_FREE_MB=1300 run --install 04
grep -q 'nearly full (1.3 GB free)' "$D.result" 2>/dev/null && pass "a failed install on a nearly full drive says so (1.3 GB free)" \
    || fail "full drive: $(cat "$D.result" 2>/dev/null)"
rm -f "$D.result"; SG_STORE_FREE_MB=1300 SG_MUT="$T/mut-nodiskhint.exe" run --install 04
grep -q 'nearly full' "$D.result" 2>/dev/null && fail "NODISKHINT not detected by the gate" \
    || pass "MUTANT NODISKHINT leaves the person with the installer's code (gate catches it)"
ununinstall FakeApp; rm -f "$G/setup.log"; wineserver -w

# --- E. a winget manifest install -----------------------------------------------------------------
SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' \
    wine "$EXE" --install 01 >/dev/null 2>&1; ec=$?
[ "$ec" = 0 ] && pass "--install through the manifest succeeds" || fail "install 01 exit $ec: $(cat "$D.result" 2>/dev/null)"
grep -q '/S /gate-silent' "$G/setup.log" 2>/dev/null && pass "run with the manifest's silent switches" || fail "setup.log '$(cat "$G/setup.log" 2>/dev/null)'"
[ -f "$WINEPREFIX/drive_c/Program Files/Fake App/app.exe" ] && pass "the app is installed" || fail "app.exe not installed"
grep -q '^elevated 01 0' "$D.result" 2>/dev/null && pass "as the user: its manifest asks for no administrator" || fail "01 elevated: $(cat "$D.result" 2>/dev/null)"
run --list
[ "$(kv "$(appline 01)" state)" = installed ] && [ "$(kv "$(appline 01)" installed)" = 1.10.0 ] \
    && pass "and is then detected as installed (1.10.0)" || fail "after install: $(appline 01)"

# the catalogue's InstallArgs in place of the manifest's quiet switches (Dropbox: "--silent"; its "/s"
# still showed "Installation complete" and waited)
installargs_case() { # EXE -- the installer's arguments
    ununinstall FakeApp; rm -f "$G/setup.log"; wineserver -w
    reg "$K\\01" /v InstallArgs /d '/gate-own --silent'
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' \
        wine "$1" --install 01 >/dev/null 2>&1
    wine reg delete "$K\\01" /v InstallArgs /f >/dev/null 2>&1
    tr '\n' ' ' < "$G/setup.log" 2>/dev/null
}
r=$(installargs_case "$EXE")
case "$r" in *"/gate-own --silent"*"/gate-silent"*|*"/gate-silent"*"/gate-own"*) fail "InstallArgs added to, not in place of: $r" ;;
    *"/gate-own --silent"*) pass "the catalogue's InstallArgs replace the manifest's quiet switches (Dropbox --silent)" ;; *) fail "InstallArgs: $r" ;; esac
r=$(installargs_case "$T/mut-noinstallargs.exe")
case "$r" in *"/gate-own"*) fail "NOINSTALLARGS not detected: $r" ;; *"/gate-silent"*) pass "MUTANT NOINSTALLARGS keeps the manifest's (gate catches it)" ;; *) fail "NOINSTALLARGS case: $r" ;; esac

# an installer that starts a copy of itself and exits at once (InstallShield's
# setup.exe from %TEMP%: DYMO Label 8): the store waits for the copy -- the app
# is installed when --install returns
ununinstall FakeApp; wineserver -w
relaunched() {   # EXE -> the entry right after the store returns: 0 there
    SG_FAKE_RELAUNCH=4000 SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' \
        wine "$1" --install 01 >/dev/null 2>&1
    wine reg query "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\FakeApp" >/dev/null 2>&1; r=$?
    wineserver -w; ununinstall FakeApp; wineserver -w
    return $r
}
relaunched "$EXE" && pass "an installer that hands its work to a copy of itself and exits: installed when the store says so" \
    || fail "the store returned before the relaunched installer's copy had installed"
relaunched "$T/mut-noinstalltree.exe" && fail "NOINSTALLTREE not detected by the gate" \
    || pass "MUTANT NOINSTALLTREE says Installed before it is (gate catches it)"
# the same through the administrator's helper (a batch; app 08's manifest asks
# for an administrator): the helper names the installer's process, the store
# waits for its copy (DYMO Label 8 on qa4, elevated)
ununinstall PickApp; wineserver -w
relaunched_batch() {
    SG_FAKE_RELAUNCH=4000 SG_FAKE_KEY=PickApp SG_FAKE_DISPLAY='Pick App' SG_FAKE_VERSION=2.0 SG_FAKE_DIR='Pick App' \
        timeout 300 wine "$1" --install-batch 08 >/dev/null 2>&1
    wine reg query "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PickApp" >/dev/null 2>&1; r=$?
    wineserver -w; ununinstall PickApp; wineserver -w
    return $r
}
relaunched_batch "$EXE" && pass "...and when an administrator's helper ran it (a batch, elevationRequired)" \
    || fail "batch: the store returned before the relaunched installer's copy had installed"
relaunched_batch "$T/mut-noinstalltree.exe" && fail "NOINSTALLTREE (batch) not detected by the gate" \
    || pass "MUTANT NOINSTALLTREE in a batch too (gate catches it)"

# and when the consent prompt ran it: the installer is then the elevation
# broker's child, of no parent here, and its copy too (SG_FAKE_ORPHAN starts
# the copy from Unix): a process of no parent that appears while it runs is
# one of its roots
relaunched_orphan() {
    SG_FAKE_ORPHAN=1 SG_FAKE_WINE="$WINE_DIR/bin/wine" SG_FAKE_RELAUNCH=4000 SG_FAKE_KEY=PickApp SG_FAKE_DISPLAY='Pick App' \
        SG_FAKE_VERSION=2.0 SG_FAKE_DIR='Pick App' timeout 300 wine "$1" --install 08 >/dev/null 2>&1
    wine reg query "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PickApp" >/dev/null 2>&1; r=$?
    wineserver -w; ununinstall PickApp; wineserver -w
    return $r
}
relaunched_orphan "$EXE" && pass "...and when its copy has no parent (the consent prompt's broker started it)" \
    || fail "consent path: the store returned before the parentless copy had installed"
relaunched_orphan "$T/mut-noelevatedtree.exe" && fail "NOELEVATEDTREE not detected by the gate" \
    || pass "MUTANT NOELEVATEDTREE says Installed before it is (gate catches it)"

SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' \
    wine "$EXE" --install 01 >/dev/null 2>&1   # as E left it, for what follows

# --- F. an installer we can run beats a portable zip ---------------------------------------------
rm -f "$G/setup.log"
SG_FAKE_KEY=PickApp SG_FAKE_DISPLAY='Pick App' SG_FAKE_VERSION=2.0 SG_FAKE_DIR='Pick App' \
    wine "$EXE" --install 08 >/dev/null 2>&1; ec=$?
[ "$ec" = 0 ] && grep -q '/picked-nullsoft' "$G/setup.log" 2>/dev/null \
    && pass "the runnable installer is picked over a portable zip of the same arch" || fail "install 08 exit $ec: $(cat "$D.result" "$G/setup.log" 2>/dev/null)"
grep -q '/S /picked-nullsoft /gate-custom=1' "$G/setup.log" 2>/dev/null \
    && pass "and run with its Custom switches after the silent ones (Opera's /allusers)" || fail "no Custom switches: $(cat "$G/setup.log" 2>/dev/null)"
grep -q '^elevated 08 1' "$D.result" 2>/dev/null \
    && pass "an installer whose manifest says elevationRequired is started as an administrator (foobar2000, Mp3tag)" \
    || fail "elevationRequired not elevated: $(cat "$D.result" 2>/dev/null)"
rm -f "$G/setup.log"; ununinstall PickApp
SG_FAKE_KEY=PickApp SG_FAKE_DISPLAY='Pick App' SG_FAKE_VERSION=2.0 SG_FAKE_DIR='Pick App' \
    wine "$T/mut-noelevate.exe" --install 08 >/dev/null 2>&1
grep -q '^elevated 08 0' "$D.result" 2>/dev/null \
    && pass "MUTANT NOELEVATE runs it as the user (gate catches it)" || fail "NOELEVATE not detected: $(cat "$D.result" 2>/dev/null)"
# the catalogue says elevationRequired where neither manifest does (Bitvise's unattended setup,
# asInvoker, exits 131 as the user): its installer is started as an administrator, pin or winget
ununinstall PickApp
app R1 'Elevated Pin' Utilities windows "pin:http://127.0.0.1:$PORT/files/store-fake.exe|$SHA|nullsoft|/S" 'Elevated Pin'
reg "$K\\R1" /v ElevationRequirement /d elevationRequired
app R2 'Elevated App' Utilities windows 'winget:Fake.App' 'Elevated App'
reg "$K\\R2" /v ElevationRequirement /d elevationRequired
SG_FAKE_KEY=ElevApp SG_FAKE_DISPLAY='Elevated App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Elevated App' \
    wine "$EXE" --install R2 >/dev/null 2>&1
grep -q '^elevated R2 1' "$D.result" 2>/dev/null \
    && pass "a catalogue entry's ElevationRequirement starts a winget installer as an administrator (Bitvise)" \
    || fail "catalogue ElevationRequirement (winget) not elevated: $(cat "$D.result" 2>/dev/null)"
ununinstall ElevApp
SG_FAKE_KEY=ElevPin SG_FAKE_DISPLAY='Elevated Pin' SG_FAKE_VERSION=3.0 SG_FAKE_DIR='Elevated Pin' \
    wine "$EXE" --install R1 >/dev/null 2>&1
grep -q '^elevated R1 1' "$D.result" 2>/dev/null \
    && pass "...and a pinned one" || fail "catalogue ElevationRequirement (pin) not elevated: $(cat "$D.result" 2>/dev/null)"
ununinstall ElevPin
SG_FAKE_KEY=ElevApp SG_FAKE_DISPLAY='Elevated App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Elevated App' \
    wine "$T/mut-nocatalogelevate.exe" --install R2 >/dev/null 2>&1
grep -q '^elevated R2 0' "$D.result" 2>/dev/null \
    && pass "MUTANT NOCATALOGELEVATE runs it as the user (gate catches it)" \
    || fail "NOCATALOGELEVATE not detected: $(cat "$D.result" 2>/dev/null)"
ununinstall ElevApp
wine reg delete "$K\\R1" /f >/dev/null 2>&1; wine reg delete "$K\\R2" /f >/dev/null 2>&1
rm -f "$G/setup.log"; ununinstall PickApp
SG_FAKE_KEY=PickApp SG_FAKE_DISPLAY='Pick App' SG_FAKE_VERSION=2.0 SG_FAKE_DIR='Pick App' \
    wine "$T/mut-nocustom.exe" --install 08 >/dev/null 2>&1
grep -q '/picked-nullsoft' "$G/setup.log" 2>/dev/null && ! grep -q 'gate-custom' "$G/setup.log" \
    && pass "MUTANT NOCUSTOM drops the Custom switches (gate catches it)" || fail "NOCUSTOM not detected: $(cat "$G/setup.log" 2>/dev/null)"
rm -f "$G/setup.log"; ununinstall PickApp
# --- an Inno Setup installer is told the scope of its manifest entry, as winget does ----------------
rm -f "$G/setup.log" "$G/layer.log"
SG_FAKE_KEY=InnoM SG_FAKE_DISPLAY='Inno Machine' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Inno Machine' \
    wine "$EXE" --install 0A >/dev/null 2>&1
grep -q '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /ALLUSERS' "$G/setup.log" 2>/dev/null && grep -q '^elevated 0A 1' "$D.result" 2>/dev/null \
    && [ ! -e "$G/layer.log" ] \
    && pass "Inno, machine scope: /ALLUSERS, as an administrator (RawTherapee, GIMP)" || fail "Inno machine: $(cat "$G/setup.log" "$D.result" 2>/dev/null)"
rm -f "$G/setup.log"; ununinstall InnoM
SG_FAKE_KEY=InnoU SG_FAKE_DISPLAY='Inno User' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Inno User' \
    wine "$EXE" --install 0B >/dev/null 2>&1
grep -q '/SP- /CURRENTUSER' "$G/setup.log" 2>/dev/null && grep -q '^elevated 0B 0' "$D.result" 2>/dev/null \
    && pass "Inno, user scope: /CURRENTUSER, as the user" || fail "Inno user: $(cat "$G/setup.log" "$D.result" 2>/dev/null)"
# ... and as the user even when its manifest asks for the highest level (Kdenlive's NSIS, /CurrentUser):
# an administrator's elevation is sgsystem, whose profile it installed into
grep -qx 'RunAsInvoker' "$G/layer.log" 2>/dev/null \
    && pass "a user-scope installer runs with __COMPAT_LAYER=RunAsInvoker (Kdenlive)" || fail "user scope, layer: '$(cat "$G/layer.log" 2>/dev/null)'"
rm -f "$G/setup.log" "$G/layer.log"; ununinstall InnoU
SG_FAKE_KEY=InnoU SG_FAKE_DISPLAY='Inno User' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Inno User' \
    wine "$T/mut-noinvoker.exe" --install 0B >/dev/null 2>&1
grep -q '/CURRENTUSER' "$G/setup.log" 2>/dev/null && [ ! -e "$G/layer.log" ] \
    && pass "MUTANT NOINVOKER runs it without RunAsInvoker (gate catches it)" || fail "NOINVOKER not detected: $(cat "$G/layer.log" 2>/dev/null)"
rm -f "$G/setup.log" "$G/layer.log"; ununinstall InnoU
# a manifest without a scope and the catalogue's Scope=user (ocenaudio): run as the person too
app R3 'NoScope App' Media windows 'winget:Fake.NoScope' 'NoScope App'
reg "$K\\R3" /v Scope /d user
SG_FAKE_KEY=NoScope SG_FAKE_DISPLAY='NoScope App' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='NoScope App' \
    wine "$EXE" --install R3 >/dev/null 2>&1
grep -qx 'RunAsInvoker' "$G/layer.log" 2>/dev/null && grep -q '^elevated R3 0' "$D.result" 2>/dev/null \
    && pass "the catalogue's Scope=user fills a manifest's missing scope: run as the person (ocenaudio)" \
    || fail "catalogue Scope=user, layer '$(cat "$G/layer.log" 2>/dev/null)' $(grep R3 "$D.result" 2>/dev/null)"
rm -f "$G/setup.log" "$G/layer.log"; ununinstall NoScope
SG_FAKE_KEY=NoScope SG_FAKE_DISPLAY='NoScope App' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='NoScope App' \
    wine "$T/mut-nocatalogscope.exe" --install R3 >/dev/null 2>&1
[ ! -e "$G/layer.log" ] \
    && pass "MUTANT NOCATALOGSCOPE ignores the catalogue's scope (gate catches it)" || fail "NOCATALOGSCOPE not detected: $(cat "$G/layer.log" 2>/dev/null)"
rm -f "$G/setup.log" "$G/layer.log"; ununinstall NoScope
wine reg delete "$K\\R3" /f >/dev/null 2>&1
SG_FAKE_KEY=InnoM SG_FAKE_DISPLAY='Inno Machine' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Inno Machine' \
    wine "$T/mut-noinnoscope.exe" --install 0A >/dev/null 2>&1
grep -q '/SP-' "$G/setup.log" 2>/dev/null && ! grep -q 'ALLUSERS' "$G/setup.log" \
    && pass "MUTANT NOINNOSCOPE runs it without its scope (gate catches it)" || fail "NOINNOSCOPE not detected: $(cat "$G/setup.log" 2>/dev/null)"
rm -f "$G/setup.log"; ununinstall InnoM
# --- which scope's installer, when a package offers both -------------------------------------------
# winget's default: the person's, in an administrator's session too (the machine's, /allusers, made
# Joplin's and Obsidian's installers stop with code 2); the catalogue's Scope "machine" takes the
# machine's (Total Commander's user entry /AH still writes Program Files: code 3 as the person)
scopes() { # exe [catalogue scope]
    rm -f "$G/setup.log"
    [ -n "${2:-}" ] && reg "$K\\0C" /v Scope /d "$2"
    SG_FAKE_KEY=Scopes SG_FAKE_DISPLAY='Two Scopes' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Two Scopes' \
        wine "$1" --install 0C >/dev/null 2>&1
    wine reg delete "$K\\0C" /v Scope /f >/dev/null 2>&1
    cat "$G/setup.log" 2>/dev/null; rm -f "$G/setup.log"; ununinstall Scopes
}
r=$(SG_STORE_FAKE_LIMITED=1 SG_USER_ADMIN=1 scopes "$EXE")
case "$r" in *gate-user-scope*) pass "an administrator's session takes the person's installer, as winget does (Joplin)";;
    *) fail "admin session, scope: '$r'";; esac
r=$(SG_STORE_FAKE_LIMITED=1 scopes "$EXE")
case "$r" in *gate-user-scope*) pass "...a standard user's too";; *) fail "standard user, scope: '$r'";; esac
r=$(SG_STORE_FAKE_LIMITED=1 SG_USER_ADMIN=1 scopes "$EXE" machine)
case "$r" in *gate-machine-scope*) pass "the catalogue's Scope machine takes the machine's (Total Commander)";;
    *) fail "Scope machine: '$r'";; esac
r=$(SG_STORE_FAKE_LIMITED=1 SG_USER_ADMIN=1 scopes "$T/mut-adminmachine.exe")
case "$r" in *gate-machine-scope*) pass "MUTANT ADMINMACHINE gives the administrator the machine's installer (gate catches it)";;
    *) fail "ADMINMACHINE not detected: '$r'";; esac
r=$(SG_STORE_FAKE_LIMITED=1 SG_USER_ADMIN=1 scopes "$T/mut-noscopepin.exe" machine)
case "$r" in *gate-user-scope*) pass "MUTANT NOSCOPEPIN ignores the catalogue's Scope (gate catches it)";;
    *) fail "NOSCOPEPIN not detected: '$r'";; esac
SG_MUT="$T/mut-anytype.exe" run --install 08
[ ! -e "$G/setup.log" ] && pass "MUTANT ANYTYPE picks the portable zip and installs nothing (gate catches it)" || fail "ANYTYPE not detected"

# --- E2. Open starts the installed program (it opened Apps & features) ---------------------------
# Fake App (01, still installed): its Uninstall entry's DisplayIcon is its program.
# Pick App (08): the DisplayIcon is its uninstaller; its Start shortcut is the way.
launched() { i=0; while ! grep -q "$1" "$G/launch.log" 2>/dev/null && [ $i -lt 60 ]; do sleep 0.25; i=$((i + 1)); done
             grep -q "$1" "$G/launch.log" 2>/dev/null; }
rm -f "$G/launch.log"
run --open 01
launched 'app.exe' && pass "Open starts the program its Uninstall entry names (DisplayIcon)" \
    || fail "Open 01 started nothing: $(cat "$G/launch.log" 2>/dev/null)"
rm -f "$G/launch.log"
SG_FAKE_LINK=1 SG_FAKE_KEY=PickApp SG_FAKE_DISPLAY='Pick App' SG_FAKE_VERSION=2.0 SG_FAKE_DIR='Pick App' \
    wine "$EXE" --install 08 >/dev/null 2>&1
run --open 08
launched 'from-shortcut' && ! grep -q 'uninstall' "$G/launch.log" \
    && pass "no program in DisplayIcon (an uninstaller): its Start shortcut, not the Uninstall one" \
    || fail "Open 08: $(cat "$G/launch.log" 2>/dev/null)"
rm -f "$G/launch.log"
wine "$T/mut-nolaunch.exe" --open 01 >/dev/null 2>&1; sleep 3
[ ! -e "$G/launch.log" ] && pass "MUTANT NOLAUNCH opens Apps & features, never the program (gate catches it)" \
    || fail "NOLAUNCH not detected: $(cat "$G/launch.log" 2>/dev/null)"
# An app that is an uninstaller itself: its program, GateUninstaller.exe, named as the app (Bulk Crap
# Uninstaller's BCUninstaller.exe), is the program; its own unins000.exe is not
UD="$WINEPREFIX/drive_c/Program Files/Gate Uninstaller"; UK='HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\GateUn_is1'
mkdir -p "$UD"; cp "$W/files/store-fake.exe" "$UD/GateUninstaller.exe"; cp "$W/files/store-fake.exe" "$UD/unins000.exe"
reg "$UK" /v DisplayName /d 'GateUninstaller 6.3'; reg "$UK" /v DisplayVersion /d '6.3'
reg "$UK" /v DisplayIcon /d 'C:\Program Files\Gate Uninstaller\GateUninstaller.exe'
reg "$UK" /v UninstallString /d '"C:\Program Files\Gate Uninstaller\unins000.exe"'
app 0U 'Gate Uninstaller' Utilities windows 'winget:Fake.Unin' 'GateUninstaller'
rm -f "$G/launch.log"
run --open 0U
launched 'GateUninstaller' && pass "an app that is an uninstaller itself opens its program (Bulk Crap Uninstaller), not Apps & features" \
    || fail "Open 0U: $(cat "$G/launch.log" 2>/dev/null)"
rm -f "$G/launch.log"
wine "$T/mut-uninstnamed.exe" --open 0U >/dev/null 2>&1; sleep 3
[ ! -e "$G/launch.log" ] && pass "MUTANT UNINSTNAMED takes it for an uninstaller and opens Apps & features (gate catches it)" \
    || fail "UNINSTNAMED not detected: $(cat "$G/launch.log" 2>/dev/null)"
rm -f "$G/launch.log"; wine reg delete "$K\\0U" /f >/dev/null 2>&1; ununinstall GateUn_is1; rm -rf "$UD"
# A WiX bundle (Mumble 1.5): its entry's DisplayIcon is its cached installer in Package Cache, named
# as nothing in particular (mumble_client-1.5.939-x64.exe); Open started that -- the bundle's
# Modify/Repair/Uninstall window. The program is its Start shortcut's.
app 0B 'Gate Bundle' Communication windows 'winget:Fake.Pick' 'Gate Bundle'
SG_FAKE_LINK=1 SG_FAKE_KEY=GateBundle SG_FAKE_DISPLAY='Gate Bundle' SG_FAKE_VERSION=1.5 SG_FAKE_DIR='Gate Bundle' \
    wine "$EXE" --install 0B >/dev/null 2>&1
CD="$WINEPREFIX/drive_c/ProgramData/Package Cache/{5A1B2C3D-0000-4000-8000-00000000BBBB}"
mkdir -p "$CD"; cp "$T/store-fake-gui.exe" "$CD/app.exe"
reg 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\GateBundle' /v DisplayIcon \
    /d 'C:\ProgramData\Package Cache\{5A1B2C3D-0000-4000-8000-00000000BBBB}\app.exe,0'
rm -f "$G/launch.log"
run --open 0B
launched 'from-shortcut' && pass "a bundle whose icon is its cached installer (Package Cache) opens its program, not the installer" \
    || fail "Open 0B: $(cat "$G/launch.log" 2>/dev/null)"
rm -f "$G/launch.log"
wine "$T/mut-cachedsetup.exe" --open 0B >/dev/null 2>&1; sleep 3
grep -q 'from-shortcut' "$G/launch.log" 2>/dev/null \
    && fail "CACHEDSETUP not detected: $(cat "$G/launch.log" 2>/dev/null)" \
    || pass "MUTANT CACHEDSETUP opens the cached installer (gate catches it)"
rm -f "$G/launch.log"; wine reg delete "$K\\0B" /f >/dev/null 2>&1; ununinstall GateBundle; rm -rf "$CD" "$WINEPREFIX/drive_c/Program Files/Gate Bundle"
rm -f "$WINEPREFIX/drive_c/ProgramData/Microsoft/Windows/Start Menu/Programs/Gate Bundle.lnk" \
    "$WINEPREFIX/drive_c/ProgramData/Microsoft/Windows/Start Menu/Programs/Uninstall Gate Bundle.lnk"
# An entry whose icon is a console launcher (Android Studio's DisplayIcon is bin\studio.exe; its Start
# shortcut starts studio64.exe): Open opened a terminal window beside the IDE. The app's own Start
# shortcut is opened instead (the gate's app.exe is a console program).
app 0Q 'Gate Console Icon' Development windows 'winget:Fake.Pick' 'Gate Console Icon'
SG_FAKE_LINK=1 SG_FAKE_KEY=GateConsoleIcon SG_FAKE_DISPLAY='Gate Console Icon' SG_FAKE_VERSION=2.1 SG_FAKE_DIR='Gate Console Icon' \
    wine "$EXE" --install 0Q >/dev/null 2>&1
reg 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\GateConsoleIcon' /v DisplayIcon \
    /d 'C:\Program Files\Gate Console Icon\app.exe,0'
rm -f "$G/launch.log"
run --open 0Q
launched 'from-shortcut' && pass "an entry whose icon is a console launcher (Android Studio's studio.exe) opens its Start shortcut" \
    || fail "Open 0Q: $(cat "$G/launch.log" 2>/dev/null)"
rm -f "$G/launch.log"
wine "$T/mut-consoleicon.exe" --open 0Q >/dev/null 2>&1; sleep 3
grep -q 'from-shortcut' "$G/launch.log" 2>/dev/null \
    && fail "CONSOLEICON not detected: $(cat "$G/launch.log" 2>/dev/null)" \
    || pass "MUTANT CONSOLEICON opens the console launcher (gate catches it)"
rm -f "$G/launch.log"; wine reg delete "$K\\0Q" /f >/dev/null 2>&1; ununinstall GateConsoleIcon
rm -rf "$WINEPREFIX/drive_c/Program Files/Gate Console Icon"
rm -f "$WINEPREFIX/drive_c/ProgramData/Microsoft/Windows/Start Menu/Programs/Gate Console Icon.lnk" \
    "$WINEPREFIX/drive_c/ProgramData/Microsoft/Windows/Start Menu/Programs/Uninstall Gate Console Icon.lnk"
# A suite whose programs are not named as it (FreeOffice: TextMaker, PlanMaker in "SoftMaker FreeOffice
# 2024"), with no program for its icon (an MSI's entry has none): the shortcuts in its own Start folder
app 0S 'Pick Suite' Productivity windows 'winget:Fake.Pick' 'Pick Suite'
SG_FAKE_LINK=1 SG_FAKE_KEY=PickSuite SG_FAKE_DISPLAY='Pick Suite 2024' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Pick Suite' \
    SG_FAKE_LINKDIR='Pick Suite 2024' SG_FAKE_LINKNAME='Writer' wine "$EXE" --install 0S >/dev/null 2>&1
rm -f "$G/launch.log"
run --open 0S
launched 'from-shortcut' && pass "a suite's program is the shortcut in its own Start folder (FreeOffice's TextMaker), not Apps & features" \
    || fail "Open 0S: $(cat "$G/launch.log" 2>/dev/null)"
rm -f "$G/launch.log"
wine "$T/mut-nosuitefolder.exe" --open 0S >/dev/null 2>&1; sleep 3
! grep -q 'from-shortcut' "$G/launch.log" 2>/dev/null && pass "MUTANT NOSUITEFOLDER misses the suite's shortcut (gate catches it)" \
    || fail "NOSUITEFOLDER not detected: $(cat "$G/launch.log" 2>/dev/null)"
wine taskkill /f /im sg-settings64.exe >/dev/null 2>&1
rm -f "$G/launch.log"; wine reg delete "$K\\0S" /f >/dev/null 2>&1; ununinstall PickSuite
rm -rf "$WINEPREFIX/drive_c/ProgramData/Microsoft/Windows/Start Menu/Programs/Pick Suite 2024" \
    "$WINEPREFIX/drive_c/ProgramData/Microsoft/Windows/Start Menu/Programs/Uninstall Pick Suite 2024.lnk"
# An app whose own install hook made Desktop shortcuts its uninstaller leaves (GeoGebra, Squirrel):
# after the uninstall, the one to its removed program goes; one to a file still in its folder and
# one to another program stay
deskfind() { find "$WINEPREFIX/drive_c/users" "$HOME" -path '*/Desktop/*' -name "$1" 2>/dev/null | head -1; }
app 0K 'Desk Gate' Utilities windows 'winget:Fake.Pick' 'Desk Gate'
for round in real mutant; do
    SG_FAKE_DESKLINK='Desk Gate' SG_FAKE_KEY=DeskGate SG_FAKE_DISPLAY='Desk Gate' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Desk Gate' \
        wine "$EXE" --install 0K >/dev/null 2>&1
    dl=$(deskfind 'Desk Gate.lnk')
    [ -n "$dl" ] || { fail "0K: the stand-in made no Desktop shortcut"; break; }
    if [ $round = real ]; then
        rm -f "$D.result"; SG_FAKE_DESKLINK='Desk Gate' wine "$EXE" --uninstall 0K >/dev/null 2>&1
        [ ! -e "$dl" ] && pass "after an uninstall, the app's own Desktop shortcut to its removed program is taken away (GeoGebra)" \
            || fail "0K: dead Desktop shortcut stayed: $dl ($(cat "$D.result" 2>/dev/null))"
        [ -n "$(deskfind 'Desk Gate Tool.lnk')" ] && [ -n "$(deskfind 'Desk Gate Other.lnk')" ] \
            && pass "...one to a file still there, and one to another program, stay" || fail "0K: a live shortcut went"
    else
        rm -f "$D.result"; SG_FAKE_DESKLINK='Desk Gate' wine "$T/mut-keepdeadlinks.exe" --uninstall 0K >/dev/null 2>&1; ec=$?
        [ -e "$dl" ] && pass "MUTANT KEEPDEADLINKS leaves it (gate catches it)" \
            || fail "KEEPDEADLINKS not detected: exit $ec, $(cat "$D.result" 2>/dev/null), was $dl, now $(deskfind 'Desk Gate*.lnk')"
    fi
    for f in 'Desk Gate.lnk' 'Desk Gate Tool.lnk' 'Desk Gate Other.lnk'; do f=$(deskfind "$f"); [ -n "$f" ] && rm -f "$f"; done
    ununinstall DeskGate; rm -rf "$WINEPREFIX/drive_c/Program Files/Desk Gate"
done
wine reg delete "$K\\0K" /f >/dev/null 2>&1
# A Linux app whose Run is its desktop entry: gio launch starts it (the
# Store's newer Linux apps name their .desktop, not a guessed program path)
if [ -x /usr/bin/gio ]; then
    printf '[Desktop Entry]\nType=Application\nName=Gate Linux\nExec=sh -c "echo linux-desktop >> %s/launch.log"\n' "$G" \
        > "$T/gate-linux.desktop"
    app L3 'Gate Linux' Utilities linux 'linux:apt:sg-gate-linux'
    reg "$K\\L3" /v Run /d "$T/gate-linux.desktop"
    rm -f "$G/launch.log"
    run --open L3
    launched 'linux-desktop' && pass "Open starts a Linux app by its desktop entry (gio launch)" \
        || fail "Open L3 (desktop entry): $(cat "$G/launch.log" 2>/dev/null)"
    rm -f "$G/launch.log"
    wine "$T/mut-nodesktop.exe" --open L3 >/dev/null 2>&1; sleep 3
    ! grep -q 'linux-desktop' "$G/launch.log" 2>/dev/null \
        && pass "MUTANT NODESKTOP runs the .desktop file as a program (gate catches it)" || fail "NODESKTOP not detected"
else
    echo "SKIP  Open by desktop entry (no /usr/bin/gio)"
fi
wine taskkill /f /im sg-settings64.exe >/dev/null 2>&1
rm -f "$G/setup.log"; ununinstall PickApp
rm -f "$WINEPREFIX/drive_c/ProgramData/Microsoft/Windows/Start Menu/Programs/"*Pick\ App*.lnk

# --- G. a zip holding the installer ---------------------------------------------------------------
dlcount() { find "$WINEPREFIX/drive_c/users" -maxdepth 5 -type d -name 'StainedGlass-Browser-*' 2>/dev/null | wc -l; }
DL0=$(dlcount)
rm -f "$G/setup.log"
SG_FAKE_KEY=ZipApp SG_FAKE_DISPLAY='Zip App' SG_FAKE_VERSION=5.1 SG_FAKE_DIR='Zip App' SG_FAKE_BESIDE=readme.txt \
    wine "$EXE" --install 09 >/dev/null 2>&1; ec=$?
[ "$ec" = 0 ] && grep -q '/auto /from-zip' "$G/setup.log" 2>/dev/null \
    && pass "a zipped installer (checked by the zip's SHA-256) is unpacked and run" || fail "install 09 exit $ec: $(cat "$D.result" "$G/setup.log" 2>/dev/null)"
[ -f "$WINEPREFIX/drive_c/Program Files/Zip App/app.exe" ] && pass "the zipped app is installed" || fail "zip app not installed"
rm -f "$G/setup.log"; ununinstall ZipApp
SG_MUT="$T/mut-nozip.exe" run --install 09
[ ! -e "$G/setup.log" ] && pass "MUTANT NOZIP installs nothing (gate catches it)" || fail "NOZIP not detected"
[ "$(dlcount)" = "$DL0" ] && pass "the unpacked zip is taken away after" \
    || fail "the unpacked zip is left in Temp: $DL0 -> $(dlcount) download folders"
rm -f "$G/setup.log"; ununinstall ZipApp
SG_FAKE_KEY=ZipApp SG_FAKE_DISPLAY='Zip App' SG_FAKE_VERSION=5.1 SG_FAKE_DIR='Zip App' SG_FAKE_BESIDE=readme.txt SG_MUT="$T/mut-onefile.exe" run --install 09
[ ! -e "$G/setup.log" ] && pass "MUTANT ONEFILE takes the installer out alone, without the file it reads (gate catches it)" || fail "ONEFILE not detected"
rm -f "$G/setup.log"; ununinstall ZipApp
SG_FAKE_KEY=ZipApp SG_FAKE_DISPLAY='Zip App' SG_FAKE_VERSION=5.1 SG_FAKE_DIR='Zip App' SG_MUT="$T/mut-nonestedfile.exe" run --install 09
[ ! -e "$G/setup.log" ] && pass "MUTANT NONESTEDFILE cannot pick between two programs (gate catches it)" || fail "NONESTEDFILE not detected"
rm -f "$G/setup.log"; ununinstall ZipApp

# --- G3. a portable app (a zip of its files: Godot) ------------------------------------------------
portdir() { find "$WINEPREFIX/drive_c/users" -type d -path '*/AppData/Local/Microsoft/WinGet/Packages/Fake.Port__SgStore' 2>/dev/null | head -1; }
PUN='HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\Fake.Port__SgStore'
rm -f "$D.result"; wine "$EXE" --install 0D >/dev/null 2>&1; ec=$?
P=$(portdir)
[ "$ec" = 0 ] && [ -n "$P" ] && [ -f "$P/bin/port.exe" ] && [ -f "$P/data/readme.txt" ] \
    && pass "a portable app's zip is put whole in the person's WinGet Packages folder" || fail "portable install 0D exit $ec: $(cat "$D.result" 2>/dev/null)"
wine reg query "$PUN" /v DisplayIcon 2>/dev/null | grep -q 'bin.port\.exe' \
    && pass "with an Uninstall entry of its own, the program as its icon" || fail "portable entry: $(wine reg query "$PUN" 2>&1 | tr -d '\r')"
rm -f "$D.result"; wine "$EXE" --uninstall 0D >/dev/null 2>&1
grep -q '^uninstall 0D ok' "$D.result" 2>/dev/null && [ ! -d "$P" ] && ! wine reg query "$PUN" >/dev/null 2>&1 \
    && pass "Uninstall takes its folder and its entry away" || fail "portable uninstall: $(cat "$D.result" 2>/dev/null); dir $(ls "$P" 2>&1 | head -2)"
rm -f "$D.result"; SG_MUT="$T/mut-noportable.exe" run --install 0D
[ -z "$(portdir)" ] && pass "MUTANT NOPORTABLE installs nothing (gate catches it)" || fail "NOPORTABLE not detected"

# --- G4. an app package (MSIX: Teams, PowerToys' newer releases) ---------------------------------
# winget's msix installer type: added for the person by PackageManager, found, opened (its
# AppUserModelID, shell:AppsFolder) and removed by its family name (PackageFamily) -- it has no
# Uninstall entry. Its signer's certificate is in the machine's TrustedPeople (a sideloaded
# package, as on Windows); before that the package is refused and PackageManager's text shown.
MX="$T/msix"; mkdir -p "$MX" "$W/raw/f/Fake/Pkg/1.0"
PUBL='CN=Stained Glass Store Gate'
python3 "$HERE/test/mkmsix.py" package "$MX/pkg.msix" --name SG.StoreGatePackage --version 1.2.3.0 \
    --publisher "$PUBL" --display-name 'Package App' --app 'App:app.exe::Package App' \
    --file "$T/store-fake.exe:app.exe" >/dev/null \
    && openssl req -x509 -newkey rsa:2048 -nodes -keyout "$MX/signer.key" -out "$MX/signer.pem" -days 2 \
        -subj '/CN=Stained Glass Store Gate' -addext 'basicConstraints=critical,CA:FALSE' \
        -addext 'keyUsage=critical,digitalSignature' -addext 'extendedKeyUsage=codeSigning' 2>/dev/null \
    && osslsigncode sign -certs "$MX/signer.pem" -key "$MX/signer.key" -h sha256 -in "$MX/pkg.msix" \
        -out "$W/files/pkg.msix" >/dev/null 2>&1 \
    || fail "G4 fixture: the package could not be made (mkmsix.py, openssl, osslsigncode)"
MSHA=$(sha256sum "$W/files/pkg.msix" | cut -d' ' -f1)
# its family name: the name, and the publisher's id (the first 8 bytes of SHA-256 of its UTF-16
# name, in Crockford's base 32)
PFN=$(python3 -c '
import hashlib, sys
d = hashlib.sha256(sys.argv[2].encode("utf-16-le")).digest()[:8]
n = int.from_bytes(d, "big") << 1
a = "0123456789abcdefghjkmnpqrstvwxyz"
print(sys.argv[1] + "_" + "".join(a[(n >> (60 - 5 * i)) & 31] for i in range(13)))' SG.StoreGatePackage "$PUBL")
printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/Pkg"
cat > "$W/raw/f/Fake/Pkg/1.0/Fake.Pkg.installer.yaml" <<EOF
PackageIdentifier: Fake.Pkg
PackageVersion: 1.0
InstallerType: msix
PackageFamilyName: $PFN
Installers:
- Architecture: x64
  InstallerUrl: http://127.0.0.1:$PORT/files/pkg.msix
  InstallerSha256: $MSHA
ManifestType: installer
EOF
app 0E 'Package App' Productivity windows 'winget:Fake.Pkg'
reg "$K\\0E" /v PackageFamily /d "$PFN"
wineserver -w
pkgstate() { rm -f "$D"; wine "${SG_MUT:-$EXE}" --list >/dev/null 2>&1; sed -n 's/^app 0E .*state=\([a-z-]*\).*/\1/p' "$D" | head -1; }
# not trusted yet: refused, with what PackageManager said
rm -f "$D.result"; wine "$EXE" --install 0E >/dev/null 2>&1; ec=$?
[ "$ec" != 0 ] && grep -q '^result 0E fail .*not installed (0x800[bB]' "$D.result" 2>/dev/null \
    && pass "an app package whose signer is not trusted is refused, PackageManager's error shown" \
    || fail "untrusted package: exit $ec: $(cat "$D.result" 2>/dev/null)"
# the signer's certificate in the machine's TrustedPeople (its registry store: the serialized
# certificate under its SHA-1 thumbprint), as installing a sideloaded package's .cer puts it
openssl x509 -in "$MX/signer.pem" -outform DER -out "$MX/signer.cer"
TP=$(python3 -c '
import hashlib, struct, sys
der = open(sys.argv[1], "rb").read()
print(hashlib.sha1(der).hexdigest().upper(), (struct.pack("<III", 32, 1, len(der)) + der).hex())' "$MX/signer.cer")
wine reg add "HKLM\\Software\\Microsoft\\SystemCertificates\\TrustedPeople\\Certificates\\${TP% *}" /v Blob /t REG_BINARY \
    /d "${TP#* }" /f >/dev/null 2>&1
wineserver -w
rm -f "$D.result"; wine "$EXE" --install 0E >/dev/null 2>&1; ec=$?
[ "$ec" = 0 ] && grep -q '^result 0E ok' "$D.result" 2>/dev/null \
    && pass "an app package (winget's msix) installs through PackageManager" || fail "package install: exit $ec: $(cat "$D.result" 2>/dev/null)"
[ "$(pkgstate)" = installed ] && pass "...and is found by its family name (no Uninstall entry)" || fail "package state: $(grep '^app 0E ' "$D" 2>/dev/null)"
rm -f "$G/launch.log"
run --open 0E
launched '' && pass "Open starts the package's app (its AppUserModelID)" || fail "package Open started nothing"
rm -f "$D.result"; wine "$EXE" --uninstall 0E >/dev/null 2>&1; ec=$?
[ "$ec" = 0 ] && grep -q '^uninstall 0E ok' "$D.result" 2>/dev/null && [ "$(pkgstate)" = not-installed ] \
    && pass "Uninstall removes the package" || fail "package uninstall: exit $ec: $(cat "$D.result" 2>/dev/null); state $(pkgstate)"
# an update while the package's program runs (Windows refuses with 0x80073D02 unless told to
# close it): the store closes it, as winget does (ForceTargetApplicationShutdown)
python3 "$HERE/test/mkmsix.py" package "$MX/pkg2.msix" --name SG.StoreGatePackage --version 1.2.4.0 \
    --publisher "$PUBL" --display-name 'Package App' --app 'App:app.exe::Package App' \
    --file "$T/store-fake.exe:app.exe" >/dev/null \
    && osslsigncode sign -certs "$MX/signer.pem" -key "$MX/signer.key" -h sha256 -in "$MX/pkg2.msix" \
        -out "$W/files/pkg2.msix" >/dev/null 2>&1 || fail "G4 update fixture could not be made"
pkgver() { rm -f "$D"; wine "$EXE" --list >/dev/null 2>&1; sed -n 's/^app 0E .*installed=\([0-9.]*\).*/\1/p' "$D" | head -1; }
pkgv() { # VERSION: serve 1.2.3.0 (pkg.msix, winget 1.0) or 1.2.4.0 (pkg2.msix, winget 1.1) as the newest
    if [ "$1" = 2 ]; then
        printf '[{"name": "1.0", "type": "dir"}, {"name": "1.1", "type": "dir"}]' > "$W/api/f/Fake/Pkg"
        mkdir -p "$W/raw/f/Fake/Pkg/1.1"
        sed -e "s/PackageVersion: 1.0/PackageVersion: 1.1/; s/pkg.msix/pkg2.msix/; s/$MSHA/$(sha256sum "$W/files/pkg2.msix" | cut -d' ' -f1)/" \
            "$W/raw/f/Fake/Pkg/1.0/Fake.Pkg.installer.yaml" > "$W/raw/f/Fake/Pkg/1.1/Fake.Pkg.installer.yaml"
    else printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/Pkg"; rm -rf "$W/raw/f/Fake/Pkg/1.1"; fi
}
updrun() { # EXE -> the update's result, and the version after
    pkgv 1; wine "$EXE" --install 0E >/dev/null 2>&1
    rm -f "$G/launch.log"; touch "$G/hold"; run --open 0E
    i=0; until [ -s "$G/launch.log" ] || [ $i -ge 40 ]; do sleep 0.25; i=$((i + 1)); done
    pkgv 2; rm -f "$D.result"; wine "$1" --install 0E >/dev/null 2>&1
    echo "$(sed -n 's/^result 0E \([a-z]*\).*/\1/p' "$D.result" 2>/dev/null | head -1) $(pkgver)"
    rm -f "$G/hold"; sleep 1; wine "$EXE" --uninstall 0E >/dev/null 2>&1; pkgv 1
}
r=$(updrun "$EXE")
[ "$r" = "ok 1.2.4.0" ] && pass "an app package's update while its program runs closes it and installs (winget's way)" \
    || fail "package update while running: $r / $(cat "$D.result" 2>/dev/null)"
r=$(updrun "$T/mut-noshutdown.exe")
case "$r" in "fail 1.2.3.0") pass "MUTANT NOSHUTDOWN is refused while the program runs (gate catches it)" ;;
             *) fail "NOSHUTDOWN not detected: $r" ;; esac
rm -f "$D.result"; SG_MUT="$T/mut-nomsix.exe" run --install 0E
[ "$(SG_MUT="$T/mut-nomsix.exe" pkgstate)" != installed ] && pass "MUTANT NOMSIX can't install it (gate catches it)" || fail "NOMSIX not detected"
# an app package whose framework Windows comes with and its manifest leaves out (Keeper and
# TradingView: VCLibs UWPDesktop): PackageManager says which is missing, the store installs that
# framework's winget package (the catalogue's Frameworks) and adds the app again
python3 "$HERE/test/mkmsix.py" package "$MX/fw.msix" --name SG.GateFramework --version 1.0.0.0 --framework \
    --publisher "$PUBL" --file "$T/store-fake.exe:fw.bin" >/dev/null \
    && python3 "$HERE/test/mkmsix.py" package "$MX/needy.msix" --name SG.StoreGateNeedy --version 1.0.0.0 \
        --publisher "$PUBL" --display-name 'Needy Package' --dep SG.GateFramework:1.0.0.0 \
        --app 'App:app.exe::Needy Package' --file "$T/store-fake.exe:app.exe" >/dev/null \
    && osslsigncode sign -certs "$MX/signer.pem" -key "$MX/signer.key" -h sha256 -in "$MX/fw.msix" -out "$W/files/fw.msix" >/dev/null 2>&1 \
    && osslsigncode sign -certs "$MX/signer.pem" -key "$MX/signer.key" -h sha256 -in "$MX/needy.msix" -out "$W/files/needy.msix" >/dev/null 2>&1 \
    || fail "G4 framework fixture could not be made"
mkdir -p "$W/raw/f/Fake/Fw/1.0" "$W/raw/f/Fake/NeedyPkg/1.0"
for pk in Fw:fw NeedyPkg:needy; do
    printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/${pk%%:*}"
    cat > "$W/raw/f/Fake/${pk%%:*}/1.0/Fake.${pk%%:*}.installer.yaml" <<EOF
PackageIdentifier: Fake.${pk%%:*}
PackageVersion: 1.0
InstallerType: msix
Installers:
- Architecture: x64
  InstallerUrl: http://127.0.0.1:$PORT/files/${pk#*:}.msix
  InstallerSha256: $(sha256sum "$W/files/${pk#*:}.msix" | cut -d' ' -f1)
ManifestType: installer
EOF
done
NPFN=$(python3 -c '
import hashlib, sys
d = hashlib.sha256(sys.argv[2].encode("utf-16-le")).digest()[:8]
n = int.from_bytes(d, "big") << 1
a = "0123456789abcdefghjkmnpqrstvwxyz"
print(sys.argv[1] + "_" + "".join(a[(n >> (60 - 5 * i)) & 31] for i in range(13)))' SG.StoreGateNeedy "$PUBL")
app 0G 'Needy Package' Productivity windows 'winget:Fake.NeedyPkg'
reg "$K\\0G" /v PackageFamily /d "$NPFN"
reg 'HKLM\Software\Stained Glass\Store\Frameworks' /v 'SG.GateFramework' /d 'Fake.Fw'
wineserver -w
needypkg() { # exe -> the install's result line (kept in $T/needy.result)
    rm -f "$D.result"; wine "$1" --install 0G >/dev/null 2>&1
    cp "$D.result" "$T/needy.result" 2>/dev/null
    sed -n 's/^result 0G \([a-z]*\).*/\1/p' "$D.result" 2>/dev/null | head -1
    pkgstate0G=$(rm -f "$D"; wine "$EXE" --list >/dev/null 2>&1; sed -n 's/^app 0G .*state=\([a-z-]*\).*/\1/p' "$D" | head -1)
    [ "$pkgstate0G" = installed ] && wine "$EXE" --uninstall 0G >/dev/null 2>&1
}
r=$(needypkg "$T/mut-noframework.exe")
[ "$r" = fail ] && grep -q 'Provide the framework' "$T/needy.result" 2>/dev/null \
    && pass "MUTANT NOFRAMEWORK stops at the missing framework (gate catches it)" || fail "NOFRAMEWORK not detected: $r / $(cat "$T/needy.result" 2>/dev/null)"
r=$(needypkg "$EXE")
[ "$r" = ok ] && pass "an app package's missing framework (one Windows comes with) is installed from winget first" \
    || fail "framework install: $r / $(cat "$T/needy.result" 2>/dev/null)"
# a package its own installer puts in (eM Client: an "Updater" MSI, run elevated, adds the app
# package for the machine): found by its family, but Uninstall runs that installer's uninstaller,
# as Settings would -- the person cannot remove the machine's package
app 0F 'Wrapped Package' Productivity windows 'winget:Fake.Pkg' 'Wrapped Pkg'
reg "$K\\0F" /v PackageFamily /d "$PFN"
wineserver -w
wrapped() { # exe -> "<uninstaller runs> <package state after>"
    SG_FAKE_KEY=WrapPkg SG_FAKE_DISPLAY='Wrapped Pkg' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Wrapped Pkg' wine "$EXE" --install 01 >/dev/null 2>&1
    wine "$EXE" --install 0E >/dev/null 2>&1
    rm -f "$G/uninstall.log" "$D.result"
    wine "$1" --uninstall 0F >/dev/null 2>&1
    echo "$([ -s "$G/uninstall.log" ] && echo ran || echo not-run) $(pkgstate)"
    wine "$EXE" --uninstall 0E >/dev/null 2>&1; ununinstall WrapPkg; sleep 0.5
}
r=$(wrapped "$EXE")
[ "$r" = "ran not-installed" ] && pass "a package its own installer put in: that installer's uninstaller, then the package, by one elevated copy (eM Client)" \
    || fail "wrapped package uninstall: $r / $(cat "$D.result" 2>/dev/null)"
r=$(wrapped "$T/mut-pkgfirst.exe")
[ "$r" = "not-run not-installed" ] && pass "MUTANT PKGFIRST removes the package past its installer (gate catches it)" || fail "PKGFIRST not detected: $r"
r=$(wrapped "$T/mut-wrappedleave.exe")
[ "$r" = "ran installed" ] && pass "MUTANT WRAPPEDLEAVE leaves the machine's package behind (gate catches it)" || fail "WRAPPEDLEAVE not detected: $r"

# --- G2. a package's dependencies first (TortoiseGit needs Git) ----------------------------------
mkdir -p "$W/api/f/Fake" "$W/raw/f/Fake/Dep/1.0" "$W/raw/f/Fake/Needy/1.0"
printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/Dep"
printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/Needy"
cat > "$W/raw/f/Fake/Dep/1.0/Fake.Dep.installer.yaml" <<EOF
PackageIdentifier: Fake.Dep
PackageVersion: 1.0
InstallerType: nullsoft
Installers:
- Architecture: x64
  InstallerSwitches:
    Silent: /S /dep-installed
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
EOF
cat > "$W/raw/f/Fake/Needy/1.0/Fake.Needy.installer.yaml" <<EOF
PackageIdentifier: Fake.Needy
PackageVersion: 1.0
InstallerType: nullsoft
Installers:
- Architecture: x64
  InstallerSwitches:
    Silent: /S /needy
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
  Dependencies:
    PackageDependencies:
    - PackageIdentifier: Fake.Dep
      MinimumVersion: 1.0
    - PackageIdentifier: Microsoft.VCRedist.2015+.x64
EOF
# the Visual C++ redistributable: the system does not claim it (wine-sg 8622, i1211), so it is installed
# like any dependency, and its catalogue entry (as 376) tells whether it is there
mkdir -p "$W/api/m/Microsoft/VCRedist/2015+" "$W/raw/m/Microsoft/VCRedist/2015+/x64/14.52.37029.0"
printf '[{"name": "14.52.37029.0", "type": "dir"}]' > "$W/api/m/Microsoft/VCRedist/2015+/x64"
cat > "$W/raw/m/Microsoft/VCRedist/2015+/x64/14.52.37029.0/Microsoft.VCRedist.2015+.x64.installer.yaml" <<EOF
PackageIdentifier: Microsoft.VCRedist.2015+.x64
PackageVersion: 14.52.37029.0
InstallerType: nullsoft
Installers:
- Architecture: x64
  InstallerSwitches:
    Silent: /S /vcredist
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
EOF
app 10 'Needy App' Development windows 'winget:Fake.Needy' 'Needy App'
app 1V 'Visual C++ runtime (64-bit)' Development windows 'winget:Microsoft.VCRedist.2015+.x64' 'Microsoft Visual C++ * Redistributable (x64)'
VCARP='HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\{0d1e2f3a-gate-vcredist}'
wineserver -w
needy() { SG_FAKE_KEY=NeedyApp SG_FAKE_DISPLAY='Needy App' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Needy App' \
              wine "${SG_MUT:-$EXE}" --install 10 >/dev/null 2>&1; }
rm -f "$G/setup.log"; hl=$(wc -l < "$T/http.log")
needy; ec=$?
[ "$ec" = 0 ] && pass "--install of a package with dependencies succeeds" || fail "install 10 exit $ec: $(cat "$D.result" 2>/dev/null)"
[ "$(grep -n -- '/dep-installed' "$G/setup.log" 2>/dev/null | head -1 | cut -d: -f1)" = 1 ] && grep -q -- '/needy' "$G/setup.log" \
    && pass "its dependency is installed first, then the package" || fail "setup.log: $(tr '\n' '|' < "$G/setup.log" 2>/dev/null)"
vl=$(grep -n -- '/vcredist' "$G/setup.log" 2>/dev/null | head -1 | cut -d: -f1); nl=$(grep -n -- '/needy' "$G/setup.log" 2>/dev/null | head -1 | cut -d: -f1)
[ -n "$vl" ] && [ -n "$nl" ] && [ "$vl" -lt "$nl" ] && tail -n +"$((hl + 1))" "$T/http.log" | grep -qi vcredist \
    && pass "the Visual C++ redistributable it needs, not on the system, is fetched and installed first (TortoiseGit's MFC)" \
    || fail "the Visual C++ redistributable was not installed: setup.log $(tr '\n' '|' < "$G/setup.log" 2>/dev/null)"
# Microsoft's redistributable, installed, has its entry (its bundle's, in the 32-bit view)
wine reg add "$VCARP" /v DisplayName /d 'Microsoft Visual C++ v14 Redistributable (x64) - 14.52.37029' /reg:32 /f >/dev/null 2>&1
wine reg add "$VCARP" /v DisplayVersion /d '14.52.37029.0' /reg:32 /f >/dev/null 2>&1
needy
[ "$(grep -c -- '/dep-installed' "$G/setup.log" 2>/dev/null)" = 1 ] && [ "$(grep -c -- '/vcredist' "$G/setup.log")" = 1 ] \
    && [ "$(grep -c -- '/needy' "$G/setup.log")" = 2 ] \
    && pass "installed again, neither dependency is installed twice (the redistributable is found installed)" \
    || fail "setup.log: $(tr '\n' '|' < "$G/setup.log" 2>/dev/null)"
wine reg delete 'HKLM\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
wine reg delete 'HKCU\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
wine reg delete "$VCARP" /reg:32 /f >/dev/null 2>&1
rm -f "$G/setup.log"
SG_MUT="$T/mut-nodepinstall.exe" needy
! grep -q -- '/dep-installed' "$G/setup.log" 2>/dev/null && pass "MUTANT NODEPINSTALL skips the dependency (gate catches it)" \
    || fail "NODEPINSTALL not detected"
wine reg delete 'HKLM\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
wine reg delete 'HKCU\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
rm -f "$G/setup.log"
SG_MUT="$T/mut-vcredist_provided.exe" needy
grep -q -- '/dep-installed' "$G/setup.log" 2>/dev/null && ! grep -q -- '/vcredist' "$G/setup.log" \
    && pass "MUTANT VCREDIST_PROVIDED takes the redistributable as the system's and skips it (gate catches it)" \
    || fail "VCREDIST_PROVIDED not detected: $(tr '\n' '|' < "$G/setup.log" 2>/dev/null)"
wine reg delete 'HKLM\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
wine reg delete 'HKCU\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
wine reg delete "$K\\10" /f >/dev/null 2>&1; wine reg delete "$K\\1V" /f >/dev/null 2>&1; ununinstall NeedyApp; rm -f "$G/setup.log"; wineserver -w
# what the catalogue says a package needs beside its manifest (Depends): DYMO Connect's setup skips its
# .NET 8 prerequisite when silent
mkdir -p "$W/raw/f/Fake/Lonely/1.0"; printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/Lonely"
cat > "$W/raw/f/Fake/Lonely/1.0/Fake.Lonely.installer.yaml" <<EOF
PackageIdentifier: Fake.Lonely
PackageVersion: 1.0
InstallerType: nullsoft
Installers:
- Architecture: x64
  InstallerSwitches:
    Silent: /S /lonely
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
EOF
app 11 'Lonely App' Development windows 'winget:Fake.Lonely' 'Lonely App'
reg "$K\\11" /v Depends /d 'Fake.Dep'
wineserver -w
lonely() { SG_FAKE_KEY=LonelyApp SG_FAKE_DISPLAY='Lonely App' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Lonely App' \
               wine "${SG_MUT:-$EXE}" --install 11 >/dev/null 2>&1; }
rm -f "$G/setup.log"
lonely
[ "$(grep -n -- '/dep-installed' "$G/setup.log" 2>/dev/null | head -1 | cut -d: -f1)" = 1 ] && grep -q -- '/lonely' "$G/setup.log" \
    && pass "a catalogue entry's Depends is installed first (DYMO Connect: .NET 8)" || fail "Depends: $(tr '\n' '|' < "$G/setup.log" 2>/dev/null)"
wine reg delete 'HKLM\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
wine reg delete 'HKCU\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
rm -f "$G/setup.log"; ununinstall LonelyApp
SG_MUT="$T/mut-nodepends.exe" lonely
! grep -q -- '/dep-installed' "$G/setup.log" 2>/dev/null && grep -q -- '/lonely' "$G/setup.log" 2>/dev/null \
    && pass "MUTANT NODEPENDS skips it (gate catches it)" || fail "NODEPENDS not detected: $(tr '\n' '|' < "$G/setup.log" 2>/dev/null)"
# an exit code the manifest lists as success (InstallerSuccessCodes) is not a
# failure: WebView2's installer ends with 0x80040828 (-2147219416) when a
# runtime is there already, and CCleaner's install stopped on it (qa4)
mkdir -p "$W/raw/f/Fake/Coded/1.0"; printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/Coded"
cat > "$W/raw/f/Fake/Coded/1.0/Fake.Coded.installer.yaml" <<EOF
PackageIdentifier: Fake.Coded
PackageVersion: 1.0
InstallerType: exe
InstallerSuccessCodes:
- -2147219416
Installers:
- Architecture: x64
  InstallerSwitches:
    Silent: /coded
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
EOF
app 14 'Coded App' Development windows 'winget:Fake.Coded' 'Coded App'
wineserver -w
coded() { # EXE -> the result line
    ununinstall CodedApp
    SG_FAKE_EXIT=-2147219416 SG_FAKE_KEY=CodedApp SG_FAKE_DISPLAY='Coded App' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Coded App' \
        SG_MUT="$1" run --install 14
    head -1 "$D.result" 2>/dev/null; ununinstall CodedApp
}
case "$(coded "$EXE")" in "result 14 ok"*) pass "an exit code the manifest lists as success installs (WebView2's 0x80040828)" ;;
                          *) fail "success code: $(coded "$EXE")" ;; esac
case "$(coded "$T/mut-nosuccesscodes.exe")" in *"code -2147219416"*) pass "MUTANT NOSUCCESSCODES calls it a failure (gate catches it)" ;;
                          *) fail "NOSUCCESSCODES not detected: $(coded "$T/mut-nosuccesscodes.exe")" ;; esac
wine reg delete "$K\\14" /f >/dev/null 2>&1; wineserver -w
# a dependency on another of the catalogue's apps (store:N): a runtime only a
# pinned download has (CutePDF's printer setup needs MFC 4.2)
app 19 'Store Dep' Development windows "pin:http://127.0.0.1:$PORT/files/store-fake.exe|$SHA|nullsoft|/S /storedep" 'Store Dep Missing'
reg "$K\\19" /v PinVersion /d '1.0'
app 20 'Needs Store Dep' Development windows "pin:http://127.0.0.1:$PORT/files/store-fake.exe|$SHA|nullsoft|/S /needsdep" 'Needs Store Dep'
reg "$K\\20" /v PinVersion /d '1.0'
reg "$K\\20" /v Depends /d 'store:19'
wineserver -w
storedep() { # EXE -> setup.log on one line
    rm -f "$G/setup.log"; ununinstall NeedsDep
    SG_FAKE_KEY=NeedsDep SG_FAKE_DISPLAY='Needs Store Dep' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Needs Dep' wine "$1" --install 20 >/dev/null 2>&1
    tr '\n' '|' < "$G/setup.log" 2>/dev/null; ununinstall NeedsDep
}
case "$(storedep "$EXE")" in *storedep*needsdep*) pass "a dependency on another catalogue app (store:N) is installed first (CutePDF: MFC 4.2)" ;;
                             *) fail "store:N dependency: $(storedep "$EXE")" ;; esac
case "$(storedep "$T/mut-nostoredep.exe")" in *needsdep*) fail "NOSTOREDEP not detected" ;;
                             *) pass "MUTANT NOSTOREDEP cannot install it (gate catches it)" ;; esac
wine reg delete "$K\\19" /f >/dev/null 2>&1; wine reg delete "$K\\20" /f >/dev/null 2>&1; wineserver -w
# a pinned download's Depends too (CCleaner 7 needs the WebView2 runtime)
app 13 'Pinned Lonely' Development windows "pin:http://127.0.0.1:$PORT/files/store-fake.exe|$SHA|nullsoft|/S /pinlonely" 'Pinned Lonely'
reg "$K\\13" /v PinVersion /d '1.0'
reg "$K\\13" /v Depends /d 'Fake.Dep'
wineserver -w
pinlonely() { # EXE -> setup.log on one line
    wine reg delete 'HKLM\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
    wine reg delete 'HKCU\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
    rm -f "$G/setup.log"; ununinstall PinnedLonely
    SG_FAKE_KEY=PinnedLonely SG_FAKE_DISPLAY='Pinned Lonely' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Pinned Lonely' \
        wine "$1" --install 13 >/dev/null 2>&1
    tr '\n' '|' < "$G/setup.log" 2>/dev/null; ununinstall PinnedLonely
}
case "$(pinlonely "$EXE")" in *dep-installed*pinlonely*) pass "a pinned entry's Depends is installed first (CCleaner: WebView2)" ;;
                              *) fail "pinned Depends: $(pinlonely "$EXE")" ;; esac
case "$(pinlonely "$T/mut-nopindepends.exe")" in *dep-installed*) fail "NOPINDEPENDS not detected" ;;
                              *pinlonely*) pass "MUTANT NOPINDEPENDS skips it (gate catches it)" ;; *) fail "NOPINDEPENDS case broken" ;; esac
wine reg delete "$K\\13" /f >/dev/null 2>&1; wineserver -w
# a dependency the store installed once (recorded) and that was uninstalled since -- the catalogue lists it
# and does not find it -- is installed again: DYMO Connect stopped with code 91 after .NET 8 was uninstalled
app 12 'Dep App' Development windows 'winget:Fake.Dep' 'Never Installed Dep'
wineserver -w
deptwice() {   # EXE -> how often the dependency ran in two installs
    wine reg delete 'HKLM\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
    wine reg delete 'HKCU\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
    rm -f "$G/setup.log"; ununinstall LonelyApp
    SG_MUT="$1" lonely; ununinstall LonelyApp; SG_MUT="$1" lonely
    grep -c -- '/dep-installed' "$G/setup.log" 2>/dev/null
}
r=$(deptwice "$EXE")
[ "$r" = 2 ] && pass "a recorded dependency the catalogue no longer finds is installed again (DYMO Connect: .NET 8)" || fail "dependency again: ran $r time(s)"
r=$(deptwice "$T/mut-deprecord.exe")
[ "$r" = 1 ] && pass "MUTANT DEPRECORD trusts the stale record (gate catches it)" || fail "DEPRECORD not detected: ran $r time(s)"
wine reg delete "$K\\12" /f >/dev/null 2>&1
wine reg delete "$K\\11" /f >/dev/null 2>&1; ununinstall LonelyApp; ununinstall DepApp; rm -f "$G/setup.log"; wineserver -w
wine reg delete 'HKLM\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1
wine reg delete 'HKCU\Software\Stained Glass\Store\Dependencies' /f >/dev/null 2>&1

# GitHub answers 429 to a busy address (Python 3.13's manifest in a walk of the whole Store): asked again
# after its Retry-After; after three 429s the message says so in words
mkdir -p "$W/raw/f/Fake/Throttled/1.0" "$W/api/f/Fake"; printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/Throttled"
cat > "$W/raw/f/Fake/Throttled/1.0/Fake.Throttled.installer.yaml" <<EOF
PackageIdentifier: Fake.Throttled
PackageVersion: 1.0
InstallerType: nullsoft
Installers:
- Architecture: x64
  InstallerSwitches:
    Silent: /S /throttled
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
EOF
app 11 'Throttled App' Development windows 'winget:Fake.Throttled' 'Throttled App'
wineserver -w
throttled() { rm -f "$D.result"; SG_FAKE_KEY=ThrottledApp SG_FAKE_DISPLAY='Throttled App' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Throttled App' \
                  wine "${SG_MUT:-$EXE}" --install 11 >/dev/null 2>&1; }
echo 2 > "$W/throttle"; rm -f "$G/setup.log"
throttled; ec=$?
[ "$ec" = 0 ] && grep -q -- '/throttled' "$G/setup.log" 2>/dev/null && [ "$(cat "$W/throttle")" = 0 ] \
    && pass "a manifest answered 429 twice is asked again and installs" || fail "429 retry: exit $ec, throttle $(cat "$W/throttle"): $(cat "$D.result" 2>/dev/null)"
ununinstall ThrottledApp; echo 5 > "$W/throttle"; rm -f "$G/setup.log"
throttled; ec=$?
[ "$ec" != 0 ] && grep -q 'too many requests' "$D.result" 2>/dev/null && [ "$(cat "$W/throttle")" = 2 ] \
    && pass "after three 429s it stops and says so in words" || fail "429 x3: exit $ec, throttle $(cat "$W/throttle"): $(cat "$D.result" 2>/dev/null)"
echo 1 > "$W/throttle"; rm -f "$G/setup.log"
SG_MUT="$T/mut-no429retry.exe" throttled
! grep -q -- '/throttled' "$G/setup.log" 2>/dev/null && pass "MUTANT NO429RETRY fails on one 429 (gate catches it)" || fail "NO429RETRY not detected"
rm -f "$W/throttle"; wine reg delete "$K\\11" /f >/dev/null 2>&1; ununinstall ThrottledApp; rm -f "$G/setup.log"; wineserver -w

# an installer that writes no Uninstall entry (DOSBox 0.74-3's): the catalogue says where its program
# goes and its uninstaller; the store writes the entry (the person's own) and takes it away once the
# program is gone
mkdir -p "$W/raw/f/Fake/Bare/1.0"; printf '[{"name": "1.0", "type": "dir"}]' > "$W/api/f/Fake/Bare"
cat > "$W/raw/f/Fake/Bare/1.0/Fake.Bare.installer.yaml" <<EOF
PackageIdentifier: Fake.Bare
PackageVersion: 1.0
InstallerType: nullsoft
Installers:
- Architecture: x64
  InstallerSwitches:
    Silent: /S /bare
  InstallerUrl: http://127.0.0.1:$PORT/files/store-fake.exe
  InstallerSha256: $SHA
EOF
app 11 'Bare App' Games windows 'winget:Fake.Bare' 'Bare App'
reg "$K\\11" /v RegisterDir /d '%ProgramFiles%\Bare App'
reg "$K\\11" /v RegisterProgram /d 'app.exe'
reg "$K\\11" /v RegisterUninstall /d 'uninst.exe /rmfiles /S'
wineserver -w
BK='HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\SgStore-11'
bare() { rm -f "$D.result"; SG_FAKE_NOKEY=1 SG_FAKE_DIR='Bare App' wine "${SG_MUT:-$EXE}" --install 11 >/dev/null 2>&1; }
bare; ec=$?
run --list
[ "$ec" = 0 ] && [ "$(kv "$(appline 11)" state)" = installed ] && wine reg query "$BK" /v UninstallString 2>/dev/null | grep -q 'uninst.exe" /rmfiles /S' \
    && pass "a program its installer did not register is registered by the store and detected (DOSBox)" \
    || fail "unregistered install: exit $ec, $(appline 11); $(wine reg query "$BK" 2>&1 | tr -d '\r' | tr '\n' '|')"
rm -f "$D.result"; wine "$EXE" --uninstall 11 >/dev/null 2>&1; ec=$?
run --list
[ "$ec" = 0 ] && [ ! -e "$WINEPREFIX/drive_c/Program Files/Bare App/app.exe" ] && ! wine reg query "$BK" >/dev/null 2>&1 \
    && [ "$(kv "$(appline 11)" state)" = not-installed ] \
    && pass "...Uninstall runs its uninstaller, and the store's entry goes with the program" \
    || fail "unregistered uninstall: exit $ec, $(cat "$D.result" 2>/dev/null); $(appline 11)"
# Dropbox: its offline installer returns while its updater service still puts
# the client in place. The store waits for the program, and records it
# whenever it turns up later
late() { # MUTANT-EXE WAIT-MS DELAY-S: install with app.exe arriving DELAY-S later
    local app="$WINEPREFIX/drive_c/Program Files/Bare App/app.exe"
    rm -f "$D.result"; rm -rf "$WINEPREFIX/drive_c/Program Files/Bare App"
    ( sleep "$3"; cp "$WINEPREFIX/drive_c/Program Files/Bare App/uninst.exe" "$app" ) &
    lp=$!
    SG_FAKE_NOKEY=1 SG_FAKE_LATE=1 SG_FAKE_DIR='Bare App' SG_STORE_REGISTER_WAIT=$2 wine "$1" --install 11 >/dev/null 2>&1
    wait "$lp"   # only it: the gate has helpers of its own in the background
}
late "$EXE" 30000 6; ec=$?
run --list
[ "$(kv "$(appline 11)" state)" = installed ] && wine reg query "$BK" /v UninstallString >/dev/null 2>&1 \
    && pass "a program put in place after its installer returned is recorded: Uninstall offered (Dropbox)" \
    || fail "late program: $(appline 11); $(wine reg query "$BK" 2>&1 | tr -d '\r' | tr '\n' '|')"
wine reg delete "$BK" /f >/dev/null 2>&1
late "$T/mut-noregisterwait.exe" 30000 6
wine reg query "$BK" >/dev/null 2>&1 && fail "NOREGISTERWAIT not detected" \
    || pass "MUTANT NOREGISTERWAIT records nothing (gate catches it)"
# ...one that turns up after the store stopped waiting: recorded when the store looks again
run --list
[ "$(kv "$(appline 11)" state)" = installed ] && wine reg query "$BK" >/dev/null 2>&1 \
    && pass "...and one that turned up later is recorded when the store looks again" \
    || fail "later program: $(appline 11)"
wine reg delete "$BK" /f >/dev/null 2>&1
SG_MUT="$T/mut-nodetectregister.exe" run --list
[ "$(kv "$(appline 11)" state)" = installed ] && fail "NODETECTREGISTER not detected" \
    || pass "MUTANT NODETECTREGISTER leaves it unrecorded (gate catches it)"
rm -rf "$WINEPREFIX/drive_c/Program Files/Bare App"; wineserver -w
# ...and when the program is in the machine's folder, which the person cannot
# change (DOSBox, installed as an administrator), its uninstaller runs as an
# administrator: the record is the person's, the program the machine's
record_case() { # EXE -- the elevated line of the uninstall's result
    bare; chmod a-w "$WINEPREFIX/drive_c/Program Files/Bare App/uninst.exe"
    rm -f "$D.result"; SG_MUT="$1" run --uninstall 11
    chmod u+w "$WINEPREFIX/drive_c/Program Files/Bare App/uninst.exe" 2>/dev/null
    grep '^elevated 11' "$D.result" 2>/dev/null
    wine reg delete "$BK" /f >/dev/null 2>&1; rm -rf "$WINEPREFIX/drive_c/Program Files/Bare App"; wineserver -w
}
r=$(record_case "$EXE")
[ "$r" = "elevated 11 1" ] && pass "...its uninstaller in a folder the person cannot change runs as an administrator (DOSBox)" || fail "store record, machine folder: '$r'"
r=$(record_case "$T/mut-recordasuser.exe")
[ "$r" = "elevated 11 0" ] && pass "MUTANT RECORDASUSER runs DOSBox's uninstaller as the person (gate catches it)" || fail "RECORDASUSER not detected: '$r'"
SG_MUT="$T/mut-noregister.exe" bare
SG_MUT="$T/mut-noregister.exe" run --list   # the store records it when it looks, too
[ "$(kv "$(appline 11)" state)" != installed ] && pass "MUTANT NOREGISTER leaves it undetected (gate catches it)" || fail "NOREGISTER not detected"
wine reg delete "$BK" /f >/dev/null 2>&1; rm -rf "$WINEPREFIX/drive_c/Program Files/Bare App"; wine reg delete "$K\\11" /f >/dev/null 2>&1; wineserver -w

# --- H. a pinned install --------------------------------------------------------------------------
rm -f "$G/setup.log"
SG_FAKE_KEY=PinnedApp SG_FAKE_DISPLAY='Pinned App' SG_FAKE_VERSION=3.0 SG_FAKE_DIR='Pinned App' \
    wine "$EXE" --install 02 >/dev/null 2>&1; ec=$?
[ "$ec" = 0 ] && pass "a pinned entry installs (SHA-256 checked from the catalogue)" || fail "install 02 exit $ec: $(cat "$D.result" 2>/dev/null)"
[ -f "$WINEPREFIX/drive_c/Program Files/Pinned App/app.exe" ] && pass "the pinned app is installed" || fail "pinned app.exe not installed"
# a winget id with + in it (Notepad++.Notepad++ was "not a package name")
reg "$K\\04" /v Source /d 'winget:Fake.Plus++'
rm -f "$G/setup.log"
SG_FAKE_KEY=PlusApp SG_FAKE_DISPLAY='Bad' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Plus App' wine "$EXE" --install 04 >/dev/null 2>&1; ec=$?
[ "$ec" = 0 ] && grep -q '/S /plus-id' "$G/setup.log" 2>/dev/null && pass "a winget id with + in it installs (Notepad++), from an address with no .exe (Deezer)" \
    || fail "install of Fake.Plus++ exit $ec: $(cat "$D.result" "$G/setup.log" 2>/dev/null)"
ununinstall PlusApp
rm -f "$G/setup.log" "$D.result"
SG_FAKE_KEY=PlusApp SG_FAKE_DISPLAY='Bad' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Plus App' wine "$T/mut-dotname.exe" --install 04 >/dev/null 2>&1
grep -q '/S /plus-id' "$G/setup.log" 2>/dev/null && fail "DOTNAME not detected: the installer ran" \
    || pass "MUTANT DOTNAME keeps the .1.0 name and cannot start it (gate catches it)"
rm -f "$G/setup.log"
SG_FAKE_KEY=PlusApp SG_FAKE_DISPLAY='Bad' SG_FAKE_VERSION=1.0 SG_FAKE_DIR='Plus App' wine "$T/mut-noplus.exe" --install 04 >/dev/null 2>&1
grep -q 'not a package name' "$D.result" 2>/dev/null && [ ! -e "$G/setup.log" ] && pass "MUTANT NOPLUS refuses the id (gate catches it)" \
    || fail "NOPLUS not detected: $(cat "$D.result" 2>/dev/null)"
reg "$K\\04" /v Source /d 'winget:Bad.Hash'; ununinstall PlusApp
ununinstall FakeApp; ununinstall PinnedApp
rm -rf "$WINEPREFIX/drive_c/Program Files/Plus App" "$WINEPREFIX/drive_c/Program Files/Fake App" "$WINEPREFIX/drive_c/Program Files/Pinned App" "$WINEPREFIX/drive_c/Program Files/Pick App" "$WINEPREFIX/drive_c/Program Files/Zip App"
wineserver -w

# the desktop the windows below live on
reg 'HKCU\Software\Wine\Explorer' /v Desktop /d shell
reg 'HKCU\Software\Wine\Explorer\Desktops' /v shell /d 1024x768
wineserver -w
WINEDEBUG=trace+explorer wine explorer /desktop=shell,1024x768 > "$T/explorer.out" 2>&1 &
i=0; while ! grep -q 'desktop message loop starting' "$T/explorer.out" 2>/dev/null && [ $i -lt 60 ]; do sleep 0.5; i=$((i + 1)); done

# click the (screen) centre the dump FILE names for "hit WHAT"
click() { xy=$(grep "^hit $2 " "$1" 2>/dev/null | tail -1 | awk '{ print $(NF-1), $NF }'); [ -n "$xy" ] || return 1
          xdotool mousemove "${xy% *}" "${xy#* }" click 1; }
waitfor() { i=0; while ! grep -q "$2" "$1" 2>/dev/null && [ $i -lt "${3:-80}" ]; do sleep 0.25; i=$((i + 1)); done; grep -q "$2" "$1" 2>/dev/null; }

# --- H2. an IExpress package of MSIs (SQL Server Compact's runtime) -------------------------------
# Two MSIs, x86 then x64, under one consent; the "x64" one may only install
# after the x86 one (as SQL Server Compact's x64 MSI needs its x86 one).
# (The desktop is up: wineserver -w would wait for it forever.)
if command -v wixl >/dev/null; then
    M="$WINEPREFIX/drive_c/gate/msis"; mkdir -p "$M"
    gate_msi() { # file name condition
        cat > "$T/$1.wxs" <<EOF2
<?xml version="1.0"?>
<Wix xmlns="http://schemas.microsoft.com/wix/2006/wi">
  <Product Id="*" Name="$2" Language="1033" Version="1.0.0" Manufacturer="The gate" UpgradeCode="$(python3 -c 'import uuid; print(uuid.uuid4())')">
    <Package InstallerVersion="200" Compressed="yes" InstallScope="perMachine"/>
    <Media Id="1" Cabinet="g.cab" EmbedCab="yes"/>
    $3
    <Directory Id="TARGETDIR" Name="SourceDir">
      <Component Id="C" Guid="$(python3 -c 'import uuid; print(uuid.uuid4())')">
        <RegistryValue Root="HKLM" Key="Software\SgGateCompact" Name="$1" Type="string" Value="1" KeyPath="yes"/>
      </Component>
    </Directory>
    <Feature Id="F" Level="1"><ComponentRef Id="C"/></Feature>
  </Product>
</Wix>
EOF2
        wixl -o "$M/$1.msi" "$T/$1.wxs" 2>>"$T/cc.log"; }
    gate_msi compact_x86 'Gate Compact x86' ''
    gate_msi compact_x64 'Gate Compact x64' '<Property Id="X86"><RegistrySearch Id="S" Root="HKLM" Key="Software\SgGateCompact" Name="compact_x86" Type="raw"/></Property><Condition Message="the x86 one first">X86</Condition>'
    reg "$K\\10" /v Name /d 'Gate Compact'; reg "$K\\10" /v Tier /d windows
    reg "$K\\10" /v Source /d "pin:http://127.0.0.1:$PORT/files/store-fake.exe|$SHA|iexpress-msi|"
    reg "$K\\10" /v DetectName /d 'Gate Compact'
    sleep 1
    compact() { for v in x86 x64; do { wine reg query 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall' /s /reg:32
                wine reg query 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall' /s /reg:64; } 2>/dev/null \
                | grep -q "Gate Compact $v" || return 1; done; }
    rm -f "$G/setup.log"
    SG_FAKE_MSIS='C:\gate\msis' wine "$EXE" --install 10 >/dev/null 2>&1; ec=$?
    grep -q '/Q /T:.* /C' "$G/setup.log" 2>/dev/null && pass "an IExpress package is unpacked (/Q /T: /C)" || fail "setup.log '$(cat "$G/setup.log" 2>/dev/null)'"
    [ "$ec" = 0 ] && compact && pass "and its MSIs install, x86 first (the x64 one needs it)" \
        || fail "install 10 exit $ec: $(cat "$D.result" 2>/dev/null)"
    grep -q '^elevated 10 1' "$D.result" 2>/dev/null && pass "as an administrator" || fail "10 elevated: $(cat "$D.result" 2>/dev/null)"
    for v in x64 x86; do wine msiexec /x "C:\\gate\\msis\\compact_$v.msi" /quiet >/dev/null 2>&1; done
    sleep 1
    SG_FAKE_MSIS='C:\gate\msis' wine "$T/mut-noiexpress.exe" --install 10 >/dev/null 2>&1
    ! compact && pass "MUTANT NOIEXPRESS installs neither (gate catches it)" || fail "NOIEXPRESS not detected"
    wine reg delete "$K\\10" /f >/dev/null 2>&1; sleep 1
else
    echo "NOTE  no wixl (msitools): the IExpress package install is not checked"
fi

# --- H3. a runtime out of a self-extracting package's cabinet (the Visual Basic 6 runtime) -------
# David 2026-10-05: Meedio's plug-ins need MSVBVM60.DLL, which Microsoft now
# offers only inside Windows XP SP3's package. Its stand-in: a program stub
# (with a decoy "MSCF") and a cabinet holding i386\gatert.dl_, a one-file
# cabinet of a 32-bit DLL whose DllRegisterServer marks the registry. The
# DLL lands in the 32-bit system folder, registered, with an Uninstall entry
# the store detects -- as an administrator, once; its page shows the
# catalogue's licence and no Open (nothing to open); Uninstall removes it.
if command -v i686-w64-mingw32-gcc >/dev/null; then
    cat > "$T/gatert.c" <<'EOF2'
#include <windows.h>
__declspec(dllexport) HRESULT WINAPI DllRegisterServer(void)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"Software\\SgGateRuntime", 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL)) return E_FAIL;
    RegSetValueExW(k, L"Registered", 0, REG_SZ, (const BYTE *)L"1", 4);
    RegCloseKey(k);
    return S_OK;
}
EOF2
    i686-w64-mingw32-gcc -shared -O2 -Wl,--kill-at -o "$T/gatert.dll" "$T/gatert.c" 2>>"$T/cc.log" \
        && python3 "$HERE/test/store-cab.py" "$T/inner.cab" "gatert.dll=$T/gatert.dll" \
        && python3 "$HERE/test/store-cab.py" "$T/outer.cab" "i386\\other.dl_=$T/gatert.c" "i386\\gatert.dl_=$T/inner.cab" \
        && { head -c 3000 /dev/zero; printf 'MSCF\001\002\003\004'; head -c 999 /dev/zero; cat "$T/outer.cab"; } > "$W/files/gate-sp.exe" \
        || fail "the runtime's stand-in package does not build: $(tail -3 "$T/cc.log")"
    RSHA=$(sha256sum "$W/files/gate-sp.exe" | cut -d' ' -f1)
    reg "$K\\11" /v Name /d 'Gate Runtime'; reg "$K\\11" /v Tier /d windows; reg "$K\\11" /v Category /d Development
    reg "$K\\11" /v Source /d "pin:http://127.0.0.1:$PORT/files/gate-sp.exe|$RSHA|cab-dll|i386\\gatert.dl_|gatert.dll|Gate Runtime|1.2.3"
    reg "$K\\11" /v PinVersion /d 1.2.3; reg "$K\\11" /v DetectName /d 'Gate Runtime'
    reg "$K\\11" /v License /d 'Proprietary: the gate maker'"'"'s licence'
    reg "$K\\11" /v Homepage /d 'https://gate.example/runtime'
    sleep 1
    RT="$WINEPREFIX/drive_c/windows/syswow64/gatert.dll"
    rt_reg() { wine reg query 'HKLM\Software\SgGateRuntime' /v Registered /reg:32 2>/dev/null | grep -q 'REG_SZ *1'; }
    wine "$EXE" --install 11 >/dev/null 2>&1; ec=$?
    [ "$ec" = 0 ] && cmp -s "$RT" "$T/gatert.dll" && pass "a runtime is taken out of the package's cabinet (and its .dl_) into the 32-bit system folder" \
        || fail "install 11 exit $ec: $(cat "$D.result" 2>/dev/null); $(ls -la "$RT" 2>&1)"
    rt_reg && pass "...and registered (its 32-bit DllRegisterServer ran)" || fail "gatert.dll not registered"
    grep -q '^elevated 11 1' "$D.result" 2>/dev/null && pass "...as an administrator" || fail "11 elevated: $(cat "$D.result" 2>/dev/null)"
    run --list
    [ "$(kv "$(appline 11)" state)" = installed ] && [ "$(kv "$(appline 11)" installed)" = 1.2.3 ] \
        && pass "the store sees it installed (its Uninstall entry), version 1.2.3" || fail "after install: $(appline 11)"
    # its page, as sg-notify's question opens it
    rm -f "$D"
    wine "$EXE" --page 11 >/dev/null 2>&1 &
    if waitfor "$D" '^detail 11 ready=1' 60; then
        sleep 1
        [ "$(field detail-license)" = "Proprietary: the gate maker's licence" ] && [ "$(field detail-homepage)" = https://gate.example/runtime ] \
            && pass "--page opens its page: its licence and site (the catalogue's)" || fail "page facts: $(field detail-license) | $(field detail-homepage)"
        grep -q '^hit open 11 ' "$D" && fail "a runtime offers Open (nothing to open)" || pass "...and no Open: a runtime has nothing to open"
        grep -q '^hit uninstall 11 ' "$D" && pass "...but Uninstall" || fail "no Uninstall on the runtime's page"
        import -window root "$OUT/store-runtime.png" 2>/dev/null
    else fail "--page 11 did not open its page: $(grep '^detail' "$D" 2>/dev/null | head -2 | tr '\n' '|')"; fi
    wine taskkill /f /im sg-store64.exe >/dev/null 2>&1; sleep 0.5
    rm -f "$D.result"
    wine "$EXE" --uninstall 11 >/dev/null 2>&1
    [ ! -e "$RT" ] && ! { wine reg query 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\SG-gatert.dll' /reg:32 >/dev/null 2>&1; } \
        && pass "Uninstall removes it and its entry" || fail "uninstall 11: $(cat "$D.result" 2>/dev/null); $(ls "$RT" 2>&1)"
    wine reg delete 'HKLM\Software\SgGateRuntime' /f /reg:32 >/dev/null 2>&1
    # both builds from one package (the 64-bit MFC 4.2 runtime: XP x64 SP2
    # holds amd64\mfc42.dl_ and the 32-bit amd64\wow\wmfc42.dl_, which unpacks
    # as wmfc42.dll): the 32-bit one into syswow64 under the DLL's name, the
    # 64-bit one into system32 (CutePDF's 64-bit save helper)
    RT64="$WINEPREFIX/drive_c/windows/system32/gatert.dll"
    if x86_64-w64-mingw32-gcc -shared -O2 -o "$T/gatert64.dll" "$T/gatert.c" 2>>"$T/cc.log" \
        && python3 "$HERE/test/store-cab.py" "$T/inner64.cab" "gatert.dll=$T/gatert64.dll" \
        && python3 "$HERE/test/store-cab.py" "$T/innerw.cab" "wgatert.dll=$T/gatert.dll" \
        && python3 "$HERE/test/store-cab.py" "$T/outer64.cab" "amd64\\gatert.dl_=$T/inner64.cab" "amd64\\wow\\wgatert.dl_=$T/innerw.cab" \
        && { head -c 2000 /dev/zero; cat "$T/outer64.cab"; } > "$W/files/gate-sp64.exe"; then
        RSHA64=$(sha256sum "$W/files/gate-sp64.exe" | cut -d' ' -f1)
        reg "$K\\11" /v Source /d "pin:http://127.0.0.1:$PORT/files/gate-sp64.exe|$RSHA64|cab-dll|amd64\\wow\\wgatert.dl_|gatert.dll|Gate Runtime|1.2.3|amd64\\gatert.dl_"
        sleep 1
        both() { rm -f "$D.result"; wine "$1" --install 11 >/dev/null 2>&1
                 cmp -s "$RT" "$T/gatert.dll" && echo 32; cmp -s "$RT64" "$T/gatert64.dll" && echo 64; }
        r=$(both "$EXE" | tr '\n' ' ')
        [ "$r" = "32 64 " ] && pass "a runtime's 32-bit and 64-bit builds from one package: syswow64 and system32 (MFC 4.2 for CutePDF)" \
            || fail "both builds: '$r' $(cat "$D.result" 2>/dev/null)"
        rm -f "$D.result"; wine "$EXE" --uninstall 11 >/dev/null 2>&1
        [ ! -e "$RT" ] && [ ! -e "$RT64" ] && pass "...Uninstall removes both" || fail "uninstall both: $(ls "$RT" "$RT64" 2>&1)"
        wine reg delete 'HKLM\Software\SgGateRuntime' /f /reg:32 >/dev/null 2>&1
        r=$(both "$T/mut-nocab64.exe" | tr '\n' ' ')
        [ "$r" = "32 " ] && pass "MUTANT NOCAB64 leaves the 64-bit build out (gate catches it)" || fail "NOCAB64 not detected: '$r'"
        rm -f "$D.result"; wine "$EXE" --uninstall 11 >/dev/null 2>&1; rm -f "$RT" "$RT64"
        wine reg delete 'HKLM\Software\SgGateRuntime' /f /reg:32 >/dev/null 2>&1
        reg "$K\\11" /v Source /d "pin:http://127.0.0.1:$PORT/files/gate-sp.exe|$RSHA|cab-dll|i386\\gatert.dl_|gatert.dll|Gate Runtime|1.2.3"
        sleep 1
    else fail "the 64-bit runtime stand-in does not build: $(tail -3 "$T/cc.log")"; fi
    wine "$T/mut-nocabdll.exe" --install 11 >/dev/null 2>&1
    [ ! -e "$RT" ] && pass "MUTANT NOCABDLL installs nothing (gate catches it)" || fail "NOCABDLL not detected"
    wine reg delete "$K\\11" /f >/dev/null 2>&1; sleep 1
else
    echo "NOTE  no i686-w64-mingw32-gcc: the runtime (cab-dll) install is not checked"
fi

# --- I. a Linux app, through the consent (direct here) and sg-admind ------------------------------
rm -f "$D" "$D.result" "$D.sys"
wine "$EXE" --install L2 >/dev/null 2>&1 & IP=$!
if waitfor "$D.sys" '^result ' 120; then
    grep -q '^result ok' "$D.sys" && pass "the elevated copy's request is answered: installed" || fail "result: $(grep '^result' "$D.sys")"
    grep -q '^progress [0-9]* .*gate package' "$D.sys" && pass "apt's progress reaches the progress window" || fail "no progress: $(cat "$D.sys")"
    import -window root "$OUT/store-apt-progress.png" 2>/dev/null
    grep -q 'install sg-gate-tool' "$T/apt.log" && pass "sg-admind ran apt-get install sg-gate-tool" || fail "apt.log: $(cat "$T/apt.log")"
else fail "the elevated install did not finish: $(cat "$D.sys" 2>/dev/null) / $(tail -3 "$T/admind.log")"; fi
# installed, the progress window goes by itself (no Close click: the Store
# walk found it waiting for one), and the store's --install with it
i=0; while pgrep -f -- '[-]-elevated-apt.*sg-gate-tool' >/dev/null && [ $i -lt 24 ]; do sleep 0.25; i=$((i + 1)); done
pgrep -f -- '[-]-elevated-apt.*sg-gate-tool' >/dev/null && left=1 || left=0
[ $left = 0 ] && pass "installed, the progress window closes by itself" || fail "the progress window waited for a click"
[ $left = 0 ] || click "$D.sys" close
i=0; while kill -0 $IP 2>/dev/null && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
kill $IP 2>/dev/null; wait $IP 2>/dev/null; ec=$?
[ "$ec" = 0 ] && grep -q '^result L2 ok' "$D.result" 2>/dev/null && pass "the store's --install of the Linux app succeeds" || fail "install L2 exit $ec: $(cat "$D.result" 2>/dev/null)"
run --list
[ "$(kv "$(appline L2)" state)" = installed ] && [ "$(kv "$(appline L2)" installed)" = 9.9-gate ] \
    && pass "and it is then detected from dpkg's status" || fail "L2 after: $(appline L2)"

# --- I2. one of ours: SG Office's way -------------------------------------------------------------
reg "$K\\O5" /v Name /d 'Our Suite'
reg "$K\\O5" /v Publisher /d 'Stained Glass OS'
reg "$K\\O5" /v Tier /d ours
reg "$K\\O5" /v Source /d 'ours:apt:sg-office'
reg "$K\\O5" /v DetectName /d 'Our Suite'
reg "$K\\O5" /v Run /d 'gate-suite.exe'
cp "$T/store-fake.exe" "$G/app.exe"
reg 'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\gate-suite.exe' /ve /d 'C:\gate\app.exe'
sleep 0.5
run --list
[ "$(kv "$(appline O5)" tier)" = ours ] && [ "$(kv "$(appline O5)" state)" = not-installed ] \
    && pass "our own suite (ours:apt) is listed, not installed" || fail "O5 before: $(appline O5)"
rm -f "$D" "$D.result" "$D.sys"; : > "$T/apt.log"
wine "$EXE" --install O5 >/dev/null 2>&1 & IP=$!
if waitfor "$D.sys" '^result ' 120; then
    grep -q '^result ok' "$D.sys" && pass "it installs through the elevated copy and sg-admind's apt-install" || fail "O5 result: $(grep '^result' "$D.sys")"
else fail "the install of our suite did not finish: $(cat "$D.sys" 2>/dev/null) / $(tail -3 "$T/admind.log")"; fi
i=0; while kill -0 $IP 2>/dev/null && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
kill $IP 2>/dev/null; wait $IP 2>/dev/null
grep -q ' install sg-office$' "$T/apt.log" && pass "apt-get install sg-office (it brings the editors)" || fail "apt.log: $(cat "$T/apt.log")"
grep -q '^runuser -u sgsystem -- .*sg-register /usr/share/stained-glass/defaults.d/89-sg-office.reg$' "$T/apt.log" \
    && pass "registered as it installs (its registry defaults, imported as the machine account): no restart" \
    || fail "not registered: $(cat "$T/apt.log")"
run --list
[ "$(kv "$(appline O5)" state)" = installed ] && pass "and it is detected from dpkg's status" || fail "O5 after: $(appline O5)"
rm -f "$G/launch.log"
run --open O5
launched 'app.exe' && pass "Open starts our suite's program by its App Paths name (Run)" \
    || fail "Open O5 started nothing: $(cat "$G/launch.log" 2>/dev/null)"
rm -f "$G/launch.log"
wine "$T/mut-nolaunch.exe" --open O5 >/dev/null 2>&1; sleep 3
[ ! -e "$G/launch.log" ] && pass "MUTANT NOLAUNCH does not start it (gate catches it)" || fail "NOLAUNCH not detected for O5"
# --- I3. Uninstall: our suite, through the consent and sg-admind's apt-remove ----------------------
rm -f "$D" "$D.result" "$D.sys"; : > "$T/apt.log"
wine "$EXE" --uninstall O5 >/dev/null 2>&1 & IP=$!
if waitfor "$D.sys" '^result ' 120; then
    grep -q '^result ok' "$D.sys" && pass "Uninstall goes through the elevated copy and sg-admind's apt-remove" || fail "O5 uninstall: $(grep '^result' "$D.sys")"
else fail "the uninstall did not finish: $(cat "$D.sys" 2>/dev/null) / $(tail -3 "$T/admind.log")"; fi
i=0; while kill -0 $IP 2>/dev/null && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
kill $IP 2>/dev/null; wait $IP 2>/dev/null
grep -q '^uninstall O5 ok' "$D.result" 2>/dev/null && pass "the store's --uninstall succeeds" || fail "uninstall O5: $(cat "$D.result" 2>/dev/null)"
# (taking its registrations out of the Windows side: test/admind-check.sh)
grep -q -- '^-y .* remove sg-office$' "$T/apt.log" && pass "sg-admind ran apt-get remove sg-office" || fail "apt.log: $(cat "$T/apt.log")"
run --list
[ "$(kv "$(appline O5)" state)" = not-installed ] && pass "and it is then not installed (dpkg's status)" || fail "O5 after uninstall: $(appline O5)"
# the mutant offers no Uninstall: the Linux app stays
rm -f "$D.result"; : > "$T/apt.log"
wine "$T/mut-nouninstall.exe" --uninstall L2 >/dev/null 2>&1
grep -q '^uninstall L2 fail' "$D.result" 2>/dev/null && ! grep -q ' remove ' "$T/apt.log" \
    && pass "MUTANT NOUNINSTALL cannot uninstall (gate catches it)" || fail "NOUNINSTALL not detected: $(cat "$D.result" 2>/dev/null)"
# a part of the system (SG PDF): no Uninstall, and no administrator asked for
# a removal sg-admind refuses anyway (the walk 2026-10-20)
app O6 'Gate PDF' Productivity ours 'ours:apt:sg-gate-pdf'
printf 'Package: sg-gate-pdf\nStatus: install ok installed\nVersion: 1.0\n\n' >> "$T/dpkg-status"
sysuninstall() { # exe -> "result elevated"
    rm -f "$D" "$D.result" "$D.sys"; : > "$T/apt.log"
    wine "$1" --uninstall O6 >/dev/null 2>&1 & IP=$!
    i=0; while kill -0 $IP 2>/dev/null && [ $i -lt 60 ]; do sleep 0.25; i=$((i + 1)); done
    kill $IP 2>/dev/null; wait $IP 2>/dev/null
    echo "$(sed -n 's/^uninstall O6 \([a-z]*\).*/\1/p' "$D.result" 2>/dev/null) $([ -e "$D.sys" ] && echo elevated || echo none)"
}
[ "$(sysuninstall "$EXE")" = "fail none" ] && grep -q 'a part of Stained Glass OS' "$D.result" \
    && pass "a part of the system has no Uninstall (and asks no administrator)" || fail "O6: $(cat "$D.result" 2>/dev/null) / $([ -e "$D.sys" ] && echo asked)"
[ "$(sysuninstall "$T/mut-systemuninstall.exe")" != "fail none" ] && pass "MUTANT SYSTEMUNINSTALL goes for it (gate catches it)" \
    || fail "SYSTEMUNINSTALL not detected"
wine reg delete "$K\\O6" /f >/dev/null 2>&1
wine taskkill /f /im sg-settings64.exe >/dev/null 2>&1
# a Linux app a part of the system needs (Thunderbird, which SG Mail depends
# on): no Uninstall either -- apt would take the part with it and sg-admind
# refuses (the walk 2026-10-21). One that is only an alternative can go when
# another of the alternatives is installed; when none is (firefox-esr |
# firefox, firefox not there: qa4 2026-10-25), it cannot.
app L7 'Gate Mail Engine' Internet linux 'linux:apt:gate-tb'
app L8 'Gate Alt Engine' Internet linux 'linux:apt:gate-alt'
app L9 'Gate Browser ESR' Internet linux 'linux:apt:gate-esr'
printf 'Package: gate-tb\nStatus: install ok installed\nVersion: 1:158\n\nPackage: gate-alt\nStatus: install ok installed\nVersion: 2\n\n' >> "$T/dpkg-status"
printf 'Package: gate-other\nStatus: install ok installed\nVersion: 3\n\nPackage: gate-esr\nStatus: install ok installed\nVersion: 153\n\n' >> "$T/dpkg-status"
printf 'Package: gate-rel\nStatus: deinstall ok config-files\nVersion: 140\n\n' >> "$T/dpkg-status"
printf 'Package: sg-gate-mail\nStatus: install ok installed\nVersion: 1.0\nDepends: libc6 (>= 2.3), gate-tb (>= 1:128), gate-other | gate-alt, gate-esr | gate-rel\n\n' >> "$T/dpkg-status"
needuninstall() { # exe ord -> "result elevated"
    rm -f "$D" "$D.result" "$D.sys"; : > "$T/apt.log"
    wine "$1" --uninstall "$2" >/dev/null 2>&1 & IP=$!
    i=0; while kill -0 $IP 2>/dev/null && [ $i -lt 60 ]; do sleep 0.25; i=$((i + 1)); done
    kill $IP 2>/dev/null; wait $IP 2>/dev/null
    echo "$(sed -n "s/^uninstall $2 \\([a-z]*\\).*/\\1/p" "$D.result" 2>/dev/null) $([ -e "$D.sys" ] && echo elevated || echo none)"
}
[ "$(needuninstall "$EXE" L7)" = "fail none" ] && grep -q 'needed by sg-gate-mail, a part of Stained Glass OS' "$D.result" \
    && pass "a Linux app a part of the system depends on has no Uninstall (and says which part)" || fail "L7: $(cat "$D.result" 2>/dev/null) / $([ -e "$D.sys" ] && echo asked)"
[ "$(needuninstall "$EXE" L8)" != "fail none" ] && pass "one that is only an alternative of a part's dependency can be uninstalled" \
    || fail "L8 refused: $(cat "$D.result" 2>/dev/null)"
[ "$(needuninstall "$EXE" L9)" = "fail none" ] && grep -q 'needed by sg-gate-mail' "$D.result" \
    && pass "an alternative whose others are not installed has no Uninstall (Firefox ESR)" || fail "L9: $(cat "$D.result" 2>/dev/null)"
[ "$(needuninstall "$T/mut-altskip.exe" L9)" != "fail none" ] && pass "MUTANT ALTSKIP goes for it (gate catches it)" \
    || fail "ALTSKIP not detected"
wine reg delete "$K\\L9" /f >/dev/null 2>&1
[ "$(needuninstall "$T/mut-neededbysystem.exe" L7)" != "fail none" ] && pass "MUTANT NEEDEDBYSYSTEM goes for it (gate catches it)" \
    || fail "NEEDEDBYSYSTEM not detected"
wine reg delete "$K\\L7" /f >/dev/null 2>&1
wine reg delete "$K\\L8" /f >/dev/null 2>&1
wine taskkill /f /im sg-settings64.exe >/dev/null 2>&1
wine reg delete "$K\\O5" /f >/dev/null 2>&1

# --- J. a .deb file -------------------------------------------------------------------------------
P="$T/pkg"; mkdir -p "$P/DEBIAN" "$P/usr/share/doc/sg-gate-hello"
cat > "$P/DEBIAN/control" <<'EOF'
Package: sg-gate-hello
Version: 1.2-3
Architecture: all
Maintainer: Gate Maker <gate@example.org>
Installed-Size: 12
Homepage: https://example.org/hello
Description: Hello from the SG Store gate
 A package the gate builds.
EOF
echo hello > "$P/usr/share/doc/sg-gate-hello/README"
dpkg-deb --root-owner-group --build "$P" "$G/hello.deb" >/dev/null 2>&1 || fail "the gate's .deb does not build"
printf 'not a package\n' > "$G/notadeb.deb"
rm -f "$D" "$D.sys"
wine "$EXE" --deb 'C:\gate\hello.deb' >/dev/null 2>&1 & DP=$!
if waitfor "$D" '^hit install ' 80; then
    [ "$(field valid)" = 1 ] && [ "$(field package)" = sg-gate-hello ] && [ "$(field version)" = 1.2-3 ] \
        && pass "the .deb window names the package and version (sg-gate-hello 1.2-3)" || fail "deb dump: $(cat "$D")"
    [ "$(field maker)" = 'Gate Maker <gate@example.org>' ] && pass "and who made it" || fail "maker '$(field maker)'"
    import -window root "$OUT/store-deb.png" 2>/dev/null
    : > "$T/apt.log"
    click "$D" install
    if waitfor "$D.sys" '^result ' 120; then
        grep -q '^result ok' "$D.sys" && pass "Install: the elevated copy stages it and sg-admind installs it" || fail "deb result: $(grep '^result' "$D.sys") / $(tail -3 "$T/admind.log")"
        grep -q 'install .*/package.deb' "$T/apt.log" && pass "with apt-get install of sg-admind's own copy (dependencies come too)" || fail "apt.log: $(cat "$T/apt.log")"
        [ -z "$(ls -A "$DEBS")" ] && pass "and the staged copy is gone" || fail "left in the staging folder: $(ls "$DEBS")"
        sleep 0.5; click "$D.sys" close
        waitfor "$D" '^result 0 ' 40 && pass "the .deb window says it is installed: $(field result | cut -d' ' -f2-)" || fail "deb window result: $(cat "$D")"
        import -window root "$OUT/store-deb-done.png" 2>/dev/null
    else fail "the .deb install did not finish: $(cat "$D.sys" 2>/dev/null) / $(tail -3 "$T/admind.log")"; fi
    click "$D" close
else fail "the .deb window did not open: $(cat "$D" 2>/dev/null)"; fi
sleep 0.5; kill $DP 2>/dev/null; wait $DP 2>/dev/null
# not a package: refused, no Install
rm -f "$D"
wine "$EXE" --deb 'C:\gate\notadeb.deb' >/dev/null 2>&1 & DP=$!
if waitfor "$D" '^hit close ' 60; then
    [ "$(field valid)" = 0 ] && ! grep -q '^hit install ' "$D" && pass "a file that is not a package is refused (no Install)" || fail "notadeb: $(cat "$D")"
    grep -q '^error .*not a Linux software package' "$D" && pass "and says why" || fail "error '$(field error)'"
    click "$D" close
else fail "the refusal window did not open: $(cat "$D" 2>/dev/null)"; fi
sleep 0.5; kill $DP 2>/dev/null; wait $DP 2>/dev/null
# File Explorer's verb: HKCR\.deb from defaults/85-sg-store.reg, pointed at this build
wine regedit /S "$(wine winepath -w "$HERE/defaults/85-sg-store.reg" 2>/dev/null | tr -d '\r')" >/dev/null 2>&1
winexe=$(wine winepath -w "$EXE" 2>/dev/null | tr -d '\r')
cmd=$(wine reg query 'HKLM\Software\Classes\SG.LinuxPackage\shell\open\command' /ve 2>/dev/null | tr -d '\r' | sed -n 's/.*REG_SZ *//p')
case "$cmd" in *sg-store64.exe*--deb*'%1'*) pass "HKCR\\.deb installs with SG Store (--deb \"%1\")" ;; *) fail ".deb verb: '$cmd'" ;; esac
reg 'HKLM\Software\Classes\SG.LinuxPackage\shell\open\command' /ve /d "\"$winexe\" --deb \"%1\""
sleep 0.5
rm -f "$D"
wine start /unix "$G/hello.deb" >/dev/null 2>&1
if waitfor "$D" '^deb-window 1' 80; then pass "double-clicking a .deb (ShellExecute) opens the Install a Linux package window"
    click "$D" cancel
else fail "ShellExecute of a .deb did not open the window: $(cat "$D" 2>/dev/null)"; fi
sleep 0.5; wine taskkill /f /im sg-store64.exe >/dev/null 2>&1
# --- J2. an app package (.msix): what it is, from its manifest, and Install ----------------------
python3 - "$G" <<'PY'
import sys, zipfile
g = sys.argv[1]
m = ('<?xml version="1.0" encoding="utf-8"?>\n<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10">'
     '<Identity Name="SG.GatePackage" Publisher="CN=Gate Maker &amp; Co, O=Gate" Version="1.2.3.0" ProcessorArchitecture="x64"/>'
     '<Properties><DisplayName>Gate Package</DisplayName><PublisherDisplayName>Gate Maker</PublisherDisplayName></Properties></Package>')
with zipfile.ZipFile(g + '/gate.msix', 'w') as z:
    z.writestr('AppxManifest.xml', m)
    z.writestr('Gate.exe', 'MZ')
b = ('<?xml version="1.0" encoding="UTF-8"?><Bundle xmlns="http://schemas.microsoft.com/appx/2013/bundle">'
     '<Identity Name="SG.GateBundle" Publisher="CN=Bundle Maker" Version="4.5.6.0"/></Bundle>')
with zipfile.ZipFile(g + '/gate.msixbundle', 'w') as z:
    z.writestr('AppxMetadata/AppxBundleManifest.xml', b)
with zipfile.ZipFile(g + '/notapackage.msix', 'w') as z:
    z.writestr('readme.txt', 'no manifest here')
PY
rm -f "$D"
wine "$EXE" --package 'C:\gate\gate.msix' >/dev/null 2>&1 & DP=$!
if waitfor "$D" '^hit install ' 80; then
    [ "$(field valid)" = 1 ] && [ "$(field name)" = SG.GatePackage ] && [ "$(field version)" = 1.2.3.0 ] && [ "$(field display)" = 'Gate Package' ] \
        && pass "the app package window names the package, its display name and version (from AppxManifest.xml)" || fail "package dump: $(cat "$D")"
    [ "$(field maker)" = 'Gate Maker' ] && [ "$(field bundle)" = 0 ] && pass "and its publisher" || fail "maker '$(field maker)'"
    import -window root "$OUT/store-package.png" 2>/dev/null
    click "$D" install
    waitfor "$D" '^result ' 120 && pass "Install hands it to PackageManager and says how it went: $(field result | cut -c1-80)" \
        || fail "the package install did not finish: $(cat "$D")"
    click "$D" close
else fail "the app package window did not open: $(cat "$D" 2>/dev/null)"; fi
sleep 0.5; kill $DP 2>/dev/null; wait $DP 2>/dev/null
rm -f "$D"
wine "$EXE" --package 'C:\gate\gate.msixbundle' >/dev/null 2>&1 & DP=$!
if waitfor "$D" '^hit install ' 60; then
    [ "$(field bundle)" = 1 ] && [ "$(field name)" = SG.GateBundle ] && [ "$(field maker)" = 'Bundle Maker' ] \
        && pass "a bundle: its AppxBundleManifest.xml, the publisher from the certificate's name" || fail "bundle dump: $(cat "$D")"
    click "$D" cancel
else fail "the bundle window did not open: $(cat "$D" 2>/dev/null)"; fi
sleep 0.5; kill $DP 2>/dev/null; wait $DP 2>/dev/null
rm -f "$D"
wine "$EXE" --package 'C:\gate\notapackage.msix' >/dev/null 2>&1 & DP=$!
if waitfor "$D" '^hit close ' 60; then
    [ "$(field valid)" = 0 ] && ! grep -q '^hit install ' "$D" && grep -q '^error .*not an app package' "$D" \
        && pass "a file without a package manifest is refused, and says why" || fail "notapackage: $(cat "$D")"
    click "$D" close
else fail "the package refusal window did not open: $(cat "$D" 2>/dev/null)"; fi
sleep 0.5; kill $DP 2>/dev/null; wait $DP 2>/dev/null
rm -f "$D"
wine "$T/mut-package_no_manifest.exe" --package 'C:\gate\gate.msix' >/dev/null 2>&1 & DP=$!
if waitfor "$D" '^hit close ' 60 && [ "$(field valid)" = 0 ]; then pass "MUTANT PACKAGE_NO_MANIFEST refuses the package (gate catches it)"; click "$D" close
else fail "PACKAGE_NO_MANIFEST not detected: $(cat "$D" 2>/dev/null)"; fi
sleep 0.5; kill $DP 2>/dev/null; wait $DP 2>/dev/null
for x in .msix .msixbundle .appx .appxbundle; do
    [ "$(wine reg query "HKLM\\Software\\Classes\\$x" /ve 2>/dev/null | tr -d '\r' | sed -n 's/.*REG_SZ *//p')" = SG.AppPackage ] || fail "HKCR\\$x is not SG.AppPackage"
done
cmd=$(wine reg query 'HKLM\Software\Classes\SG.AppPackage\shell\open\command' /ve 2>/dev/null | tr -d '\r' | sed -n 's/.*REG_SZ *//p')
case "$cmd" in *sg-store64.exe*--package*'%1'*) pass "HKCR\\.msix/.msixbundle/.appx/.appxbundle install with SG Store (--package \"%1\")" ;; *) fail ".msix verb: '$cmd'" ;; esac
reg 'HKLM\Software\Classes\SG.AppPackage\shell\open\command' /ve /d "\"$winexe\" --package \"%1\""
sleep 0.5
rm -f "$D"
wine start /unix "$G/gate.msix" >/dev/null 2>&1
if waitfor "$D" '^package-window 1' 80; then pass "double-clicking a .msix (ShellExecute) opens the Install an app package window"
    click "$D" cancel
else fail "ShellExecute of a .msix did not open the window: $(cat "$D" 2>/dev/null)"; fi
sleep 0.5; wine taskkill /f /im sg-store64.exe >/dev/null 2>&1
# the real catalogue's DetectName against what the makers' installers really
# register (the store walk 2026-10-20: Java 8 and Corretto 21 installed, but
# the store never saw them, so offered no Uninstall)
uninstall GateTemurin8 'Eclipse Temurin JRE with Hotspot 8u504-b01 (x64)' 8.0.504
uninstall GateCorretto 'Amazon Corretto (x64)' 21.0.9
run --list
[ "$(kv "$(appline 102)" state)" = installed ] && [ "$(kv "$(appline 105)" state)" = installed ] \
    && pass "the catalogue knows Temurin 8 and Corretto by the names their installers register" \
    || fail "real names: $(appline 102) / $(appline 105)"
ununinstall GateTemurin8; ununinstall GateCorretto
wine reg delete "$K" /f >/dev/null 2>&1      # the real catalogue came with the .reg: back to the gate's
sleep 0.5

# --- K. the window: search, the Linux apps category, the keyboard ---------------------------------
app 01 'Fake App' Browsers windows 'winget:Fake.App' 'Fake App'
app 05 'GIMP' Graphics windows 'winget:Fake.Gimp' 'GIMP'
app 06 'Git' Development windows 'winget:Fake.Git' 'Git'
app 07 'XnView' Graphics windows 'winget:Fake.XnView' 'XnView|!XnView MP'
app L1 'GIMP' Graphics linux 'linux:apt:gimp' 'GIMP'
app L2 'Gate Tool' Utilities linux 'linux:apt:sg-gate-tool'
reg "$K\\06" /v Description /d 'Distributed version control for source code.'
reg "$K\\05" /v Description /d 'Image editor; its own source is kept in git.'
: > "$T/dpkg-status"
sleep 0.5
window_checks() { # exe label -- returns the view after typing "gimp"
    rm -f "$D"
    wine "$1" >/dev/null 2>&1 &
    waitfor "$D" '^window 1' 60 || { echo "NOWINDOW"; return; }
    sleep 0.8
    click "$D" "search -"; sleep 0.4
    xdotool type --delay 60 gimp; sleep 1
    field view
}
v=$(window_checks "$EXE")
if [ "$v" != NOWINDOW ]; then
    pass "the window opens"
    import -window root "$OUT/store-search.png" 2>/dev/null
    [ "$(field search)" = gimp ] && pass "typing goes to the search box" || fail "search '$(field search)'"
    [ "$v" = "2 05 L1" ] && pass "searching \"gimp\" lists both GIMPs, the Windows one first ($v)" || fail "view after 'gimp': '$v'"
    xdotool key Escape; sleep 0.3; xdotool type --delay 60 'source code'; sleep 1
    [ "$(field view)" = "1 06" ] && pass "search looks in descriptions too (\"source code\" -> Git)" || fail "view '$(field view)'"
    xdotool key Escape; sleep 0.3; xdotool type --delay 60 'xn-view'; sleep 1
    [ "$(field view)" = "1 07" ] && pass "search ignores punctuation in names (\"xn-view\" -> XnView, as \"codeblocks\" -> Code::Blocks)" || fail "view after 'xn-view': '$(field view)'"
    xdotool key Escape; sleep 0.3; xdotool type --delay 60 'git'; sleep 1
    [ "$(field view)" = "2 06 05" ] && pass "the app the search names exactly comes first, its section before the others (\"git\" -> Git, then GIMP)" \
        || fail "view after 'git': '$(field view)'"
    xdotool key Escape; sleep 0.6
    [ "$(field view | cut -d' ' -f1)" = 6 ] && pass "Esc clears the search" || fail "after Esc: '$(field view)' search '$(field search)'"
    click "$D" "category Linux" && sleep 0.8
    [ "$(field category)" = 'Linux apps' ] && [ "$(field view)" = "2 L2 L1" ] && pass "the Linux apps category lists only the Linux apps" \
        || fail "category '$(field category)' view '$(field view)'"
    import -window root "$OUT/store-linux.png" 2>/dev/null
    click "$D" "category All" && sleep 0.6
    xdotool key Tab; sleep 0.4; xdotool key Down; sleep 0.6
    first=$(field view | cut -d' ' -f2); sel=$(field selected)
    [ "$sel" != - ] && [ -n "$sel" ] && pass "Down in the list selects an app ($sel)" || fail "selected '$sel' (first $first)"
    xdotool key Escape; sleep 0.5
    [ "$(field focus)" = search ] && pass "Esc in the list goes back to the search box" || fail "focus '$(field focus)'"
    # full width: the cards take two columns, not one narrow one in the middle
    # maximized by a double-click on its title bar (Win+Up depends on the
    # desktop's hotkeys having the keyboard, which a gate cannot count on)
    xdotool mousemove 300 16 click --repeat 2 --delay 120 1; sleep 1.5
    xdotool key Down; sleep 0.6
    [ "$(field columns)" = 2 ] && pass "a wide window shows the cards in two columns" || fail "columns '$(field columns)' at full width"
    import -window root "$OUT/store-wide.png" 2>/dev/null
else fail "the window did not open"; fi
wine taskkill /f /im sg-store64.exe >/dev/null 2>&1; sleep 0.5
v=$(window_checks "$T/mut-nosearch.exe")
[ "$v" != NOWINDOW ] && [ "$v" != "2 05 L1" ] && pass "MUTANT NOSEARCH lists everything after \"gimp\" (gate catches it)" || fail "NOSEARCH not detected ('$v')"
wine taskkill /f /im mut-nosearch.exe >/dev/null 2>&1
rm -f "$D"; wine "$T/mut-nosquash.exe" >/dev/null 2>&1 &
if waitfor "$D" '^window 1' 60; then
    sleep 0.8; click "$D" "search -"; sleep 0.4; xdotool type --delay 60 xn-view; sleep 1
    [ "$(field view)" != "1 07" ] && pass "MUTANT NOSQUASH finds nothing for \"xn-view\" (gate catches it)" || fail "NOSQUASH not detected"
else fail "NOSQUASH: the window did not open"; fi
wine taskkill /f /im mut-nosquash.exe >/dev/null 2>&1
rm -f "$D"; wine "$T/mut-nobestmatch.exe" >/dev/null 2>&1 &
if waitfor "$D" '^window 1' 60; then
    sleep 0.8; click "$D" "search -"; sleep 0.4; xdotool type --delay 60 git; sleep 1
    [ "$(field view)" = "2 05 06" ] && pass "MUTANT NOBESTMATCH lists GIMP's section first (gate catches it)" || fail "NOBESTMATCH not detected ('$(field view)')"
else fail "NOBESTMATCH: no window"; fi
wine taskkill /f /im mut-nobestmatch.exe >/dev/null 2>&1

# --- K3. dark mode: what it draws is dark too, not only its search box -------------------------
dark_check() { # exe -- "MODE LUMA": the dump's mode and the window's background's brightness
    rm -f "$D"
    wine reg add 'HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize' /v AppsUseLightTheme /t REG_DWORD /d 0 /f >/dev/null 2>&1
    wine "$1" >/dev/null 2>&1 &
    waitfor "$D" '^window 1' 60 || { echo "NOWINDOW"; return; }
    sleep 1.2
    w=$(xdotool search --name 'SG Store' 2>/dev/null | tail -1)
    eval "$(xdotool getwindowgeometry --shell "$w" 2>/dev/null)"
    # the background, left of the cards near the window's bottom
    l=$(import -window root -crop "1x1+$((X + 6))+$((Y + HEIGHT - 8))" -colorspace gray -format '%[fx:int(255*u)]' info: 2>/dev/null)
    echo "$(field mode) ${l:-?}"
    wine reg add 'HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize' /v AppsUseLightTheme /t REG_DWORD /d 1 /f >/dev/null 2>&1
}
v=$(dark_check "$EXE")
case "$v" in "dark "[0-9]*) [ "${v#dark }" -lt 80 ] && pass "in dark mode the Store draws dark (mode dark, background $v)" || fail "dark mode, light background: $v";;
    *) fail "dark mode: '$v'";; esac
import -window root "$OUT/store-dark.png" 2>/dev/null
wine taskkill /f /im sg-store64.exe >/dev/null 2>&1; sleep 0.5
v=$(dark_check "$T/mut-store_always_light.exe")
case "$v" in "light "*|*" "2[0-9][0-9]) pass "MUTANT STORE_ALWAYS_LIGHT draws light in dark mode (gate catches it: $v)";; *) fail "STORE_ALWAYS_LIGHT not detected ('$v')";; esac
wine taskkill /f /im mut-store_always_light.exe >/dev/null 2>&1; sleep 0.5

# --- K2. an app's page (David 2026-10-04): a click on it, not its buttons, says more -------------
# where it comes from, the whole description, its site and licence; Back
rm -f "$D"
wine "$EXE" >/dev/null 2>&1 &
if waitfor "$D" '^window 1' 60; then
    sleep 0.8
    click "$D" "search -"; sleep 0.4; xdotool type --delay 60 fake; sleep 1
    click "$D" "card 01" && waitfor "$D" '^detail 01 ready=1' 60
    if grep -q '^detail 01 ready=1' "$D"; then
        pass "a click on Fake App opens its page"
        grep -q "^detail-desc Fake App's first paragraph, the long one,|over two lines.||Its second paragraph: everything it does.$" "$D" \
            && pass "...with its whole description, from the winget repository's locale manifest" || fail "description: $(field detail-desc)"
        grep -q '^detail-source .*winget catalog lists it (Fake.App).*checksum' "$D" && pass "...where it comes from (its maker's site, as winget lists it, checked)" \
            || fail "source: $(field detail-source)"
        [ "$(field detail-homepage)" = https://fake.example/app ] && [ "$(field detail-license)" = MIT ] && [ "$(field detail-version)" = 1.10.0 ] \
            && pass "...its site, licence and latest version" || fail "facts: $(field detail-homepage) $(field detail-license) $(field detail-version)"
        grep -q '^hit install 01 ' "$D" && pass "...and its Install button" || fail "no Install on the page"
        import -window root "$OUT/store-details.png" 2>/dev/null
        click "$D" "back -"; sleep 1
        [ "$(field detail)" = - ] && [ "$(field search)" = fake ] && pass "Back returns to the list as it was (the search kept)" || fail "after Back: detail '$(field detail)' search '$(field search)'"
        # Ctrl+A in the search box selects it: typing replaces the search
        click "$D" "search -"; sleep 0.4; xdotool key ctrl+a; sleep 0.3; xdotool type --delay 60 gim; sleep 1
        [ "$(field search)" = gim ] && pass "Ctrl+A in the search box selects it: typing replaces the search" || fail "Ctrl+A then typing: search '$(field search)'"
        xdotool key ctrl+a; sleep 0.3; xdotool type --delay 60 fake; sleep 1
    else fail "a click on the card did not open its page: $(grep '^detail' "$D" | head -3 | tr '\n' '|')"; fi
    xdotool key Escape; sleep 0.4; xdotool key Escape; sleep 0.6     # to the search box, then cleared
    click "$D" "category Linux" && sleep 0.8
    click "$D" "card L2" && waitfor "$D" '^detail L2 ready=1' 60
    grep -q '^detail-desc The gate tool long description, first paragraph.||Second paragraph of the gate tool.$' "$D" \
        && pass "a Linux app's page has the package's long description (apt-cache)" || fail "Linux description: $(field detail-desc)"
    grep -q "^detail-source .*package sg-gate-tool from deb.debian.org (Debian's own repository)" "$D" \
        && pass "...and the repository apt gets it from" || fail "Linux source: $(field detail-source)"
    [ "$(field detail-size)" = "2.0 MB" ] && pass "...and its installed size" || fail "size: $(field detail-size)"
    xdotool key Escape; sleep 0.8
    [ "$(field detail)" = - ] && pass "Esc closes the page" || fail "Esc: detail '$(field detail)'"
else fail "the window did not open (details)"; fi
wine taskkill /f /im sg-store64.exe >/dev/null 2>&1; sleep 0.5
# mutant: Ctrl+A selects nothing -- the typing is added to the search
rm -f "$D"
wine "$T/mut-no_select_all.exe" >/dev/null 2>&1 &
if waitfor "$D" '^window 1' 60; then
    sleep 0.8
    click "$D" "search -"; sleep 0.4; xdotool type --delay 60 fake; sleep 1; xdotool key ctrl+a; sleep 0.3; xdotool type --delay 60 gim; sleep 1
    [ "$(field search)" != gim ] && pass "MUTANT NO_SELECT_ALL caught (search '$(field search)')" || fail "MUTANT NO_SELECT_ALL not caught"
else fail "the mutant's window did not open"; fi
wine taskkill /f /im mut-no_select_all.exe >/dev/null 2>&1; sleep 0.5

# --- L. one app, two builds; its picture; the queue; Uninstall -----------------------------------
reg "$K\\05" /v Linux /d L1
sleep 0.5
run --list
grep -q '^pair 05 L1 choice=linux target=L1$' "$D" && pass "GIMP's Windows and Linux builds are one app, suggesting the Linux build" \
    || fail "pair: $(grep '^pair' "$D")"
case " $(view) " in *" L1 "*) fail "the Linux GIMP is still listed on its own: $(view)" ;;
    *) pass "the Linux GIMP is no card of its own: no app is listed twice ($(view))" ;; esac
SG_MUT="$T/mut-nopair.exe" run --list
case " $(view) " in *" 05 "*" L1 "*) pass "MUTANT NOPAIR lists GIMP twice (gate catches it)" ;; *) fail "NOPAIR not detected: $(view)" ;; esac
reg "$K\\05" /v Prefer /d windows
run --list
grep -q '^pair 05 L1 choice=windows target=05$' "$D" && pass "Prefer=windows suggests the Windows build (a browser and its sign-on)" \
    || fail "Prefer=windows: $(grep '^pair' "$D")"
wine reg delete "$K\\05" /v Prefer /f >/dev/null 2>&1
uninstall GIMP_is1 'GIMP' 3.0
sleep 0.5
run --list
grep -q '^pair 05 L1 choice=linux target=05$' "$D" && pass "the build that is installed is the card's (Open, Uninstall)" \
    || fail "installed build: $(grep '^pair' "$D")"
# ...and its page still offers the other build (Thunderbird: the Linux app
# comes with the system; its Windows program was out of reach)
for exe in "$EXE" "$T/mut-nootherbuild.exe"; do
    rm -f "$D"
    wine "$exe" --page 05 >/dev/null 2>&1 &
    if waitfor "$D" '^detail 05' 60; then
        sleep 1
        if [ "$exe" = "$EXE" ]; then
            grep -q '^hit install L1 ' "$D" && pass "...and its page offers the Linux build beside it (Also as a Linux app: Install)" \
                || fail "no Install of the other build: $(grep '^hit' "$D" | head -8 | tr '\n' '|')"
        else
            grep -q '^hit install L1 ' "$D" && fail "MUTANT NOOTHERBUILD not caught" || pass "MUTANT NOOTHERBUILD caught (no other build on the page)"
        fi
    else fail "--page 05 did not open ($exe)"; fi
    wine taskkill /f /im "$(basename "$exe")" >/dev/null 2>&1; sleep 0.5
done
ununinstall GIMP_is1; sleep 0.5

# pictures: a PNG and an ICO from the web, drawn on the cards, cached
convert -size 64x64 xc:'#ff0000' "PNG32:$W/files/icon.png" 2>/dev/null
convert -size 32x32 xc:'#00ff00' "$W/files/icon.ico" 2>/dev/null
app 08 'Pick App' Utilities windows 'winget:Fake.Pick' 'Pick App'
reg "$K\\01" /v Icon /d "http://127.0.0.1:$PORT/files/icon.png"
reg "$K\\08" /v Icon /d "http://127.0.0.1:$PORT/files/icon.ico"
reg "$K\\01" /v Description /d 'Fake App, a queue-test app.'
reg "$K\\08" /v Description /d 'Pick App, a queue-test app.'
sleep 0.5
export SG_STORE_ICON_CACHE='C:\gate\icons'
store_window() { # exe -- opens it on "queue-test"; FALSE if it did not open
    rm -f "$D"
    SG_STORE_YES=1 SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' SG_FAKE_SLEEP=5000 \
        wine "$1" --search queue-test >/dev/null 2>&1 &
    waitfor "$D" '^window 1' 60 || return 1
    waitfor "$D" '^icons 2' 60
    sleep 1
}
pixel() { # dump verb ord -> the screen's colour at that hit, as #RRGGBB
    xy=$(grep "^hit $2 $3 " "$1" 2>/dev/null | tail -1 | awk '{ print $(NF-1), $NF }'); [ -n "$xy" ] || { echo none; return; }
    import -window root -crop "1x1+${xy% *}+${xy#* }" -depth 8 txt:- 2>/dev/null | grep -o '#[0-9A-Fa-f]\{6\}' | head -1
}
if store_window "$EXE"; then
    [ "$(field icons)" = 2 ] && pass "both pictures (PNG, ICO) are fetched" || fail "icons '$(field icons)'"
    [ "$(pixel "$D" icon 01 | tr a-f A-F)" = '#FF0000' ] && pass "the card shows its picture, not a letter" || fail "01's picture: $(pixel "$D" icon 01)"
    [ "$(pixel "$D" icon 08 | tr a-f A-F)" = '#00FF00' ] && pass "an ICO's too" || fail "08's picture: $(pixel "$D" icon 08)"
    [ "$(ls "$G/icons" 2>/dev/null | wc -l)" = 2 ] && pass "and they are cached for next time" || fail "cache: $(ls "$G/icons" 2>/dev/null)"
    import -window root "$OUT/store-icons.png" 2>/dev/null
    rm -f "$G/setup.log"
    click "$D" "install 01"; sleep 0.8; click "$D" "install 08"; sleep 1
    grep -q '^queued 08 install' "$D" && pass "a second Install while one runs waits its turn" || fail "not queued: $(grep -E '^(queued|app 0[18])' "$D")"
    import -window root "$OUT/store-queue.png" 2>/dev/null
    i=0; while ! { grep -q '^app 08 .*state=\(done\|installed\)' "$D" && grep -q '^app 01 .*state=\(done\|installed\)' "$D"; } && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
    [ "$(grep -c -- '/gate-silent\|/picked-nullsoft' "$G/setup.log" 2>/dev/null)" = 2 ] && head -1 "$G/setup.log" | grep -q -- '/gate-silent' \
        && pass "then installs: one after the other, in the order asked" || fail "setup.log: $(tr '\n' '|' < "$G/setup.log" 2>/dev/null)"
    rm -f "$G/uninstall.log"
    waitfor "$D" '^hit uninstall 01 ' 20; click "$D" "uninstall 01"
    i=0; while ! grep -q '^app 01 .*state=not-installed' "$D" && [ $i -lt 60 ]; do sleep 0.5; i=$((i + 1)); done
    grep -q '/quiet' "$G/uninstall.log" 2>/dev/null && grep -q '^app 01 .*state=not-installed' "$D" \
        && pass "Uninstall runs its QuietUninstallString, and the app is gone" || fail "uninstall: $(cat "$G/uninstall.log" 2>/dev/null) / $(appline 01)"
else fail "the window (pictures, queue) did not open"; fi
wine taskkill /f /im sg-store64.exe >/dev/null 2>&1; sleep 0.5
ununinstall FakeApp; ununinstall PickApp; sleep 0.5
if store_window "$T/mut-noicon.exe"; then
    [ "$(pixel "$D" icon 01)" = none ] && pass "MUTANT NOICON draws letters (gate catches it)" || fail "NOICON not detected"
else fail "the NOICON window did not open"; fi
wine taskkill /f /im mut-noicon.exe >/dev/null 2>&1; sleep 0.5
if store_window "$T/mut-noqueue.exe"; then
    rm -f "$G/setup.log"
    click "$D" "install 01"; sleep 0.8; click "$D" "install 08"; sleep 8
    ! grep -q -- '/picked-nullsoft' "$G/setup.log" 2>/dev/null && pass "MUTANT NOQUEUE drops the second Install (gate catches it)" \
        || fail "NOQUEUE not detected"
else fail "the NOQUEUE window did not open"; fi
wine taskkill /f /im mut-noqueue.exe >/dev/null 2>&1; sleep 0.5
ununinstall FakeApp; ununinstall PickApp; sleep 0.5
# headless, and the uninstaller's UI for the mutant
SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
rm -f "$G/uninstall.log"
SG_MUT="$T/mut-noquiet.exe" run --uninstall 01
grep -q '/ui' "$G/uninstall.log" 2>/dev/null && ! grep -q '/quiet' "$G/uninstall.log" && pass "MUTANT NOQUIET runs the uninstaller's UI (gate catches it)" \
    || fail "NOQUIET not detected: $(cat "$G/uninstall.log" 2>/dev/null)"
ununinstall FakeApp; sleep 0.5
# a hidden part named like the app (SystemComponent 1: Python 3.13's bundle has
# a dozen MSIs, "Python 3.13.9 Executables (64-bit)"), listed before the app's
# own entry: the app's entry is the one uninstalled, the part is not the app
parts_case() { # EXE -- what the uninstaller was asked, and the state after
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    q=$(wine reg query 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v QuietUninstallString 2>/dev/null | tr -d '\r' | sed -n 's/.*REG_SZ *//p' | sed 's|/quiet.*|/wrongpart|')
    P='HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\AFakeAppPart'
    reg "$P" /v DisplayName /d 'Fake App Core (64-bit)'; reg "$P" /v SystemComponent /t REG_DWORD /d 1; reg "$P" /v QuietUninstallString /d "$q"
    rm -f "$G/uninstall.log"
    SG_MUT="$1" run --uninstall 01
    printf '%s|%s' "$(tr '\n' ' ' < "$G/uninstall.log" 2>/dev/null)" "$(wine reg query "$P" >/dev/null 2>&1 && echo part-left)"
    ununinstall FakeApp; ununinstall AFakeAppPart; sleep 0.5
}
r=$(parts_case "$EXE")
case "$r" in *wrongpart*) fail "a hidden part was uninstalled for the app: $r" ;;
             *quiet*) pass "a hidden part named like the app (SystemComponent) is passed over: the app's own entry is uninstalled" ;;
             *) fail "parts: $r" ;; esac
r=$(parts_case "$T/mut-showparts.exe")
case "$r" in *wrongpart*) pass "MUTANT SHOWPARTS uninstalls the hidden part instead (gate catches it)" ;;
             *) fail "SHOWPARTS not detected: $r" ;; esac
# an NSIS uninstaller with no quiet command (Scribus 1.6.6): its window and
# question waited for a click; the store runs it with NSIS's /S
nsis_case() { # EXE NSIS(1|0) -- what the uninstaller was asked
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    wine reg delete 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v QuietUninstallString /f >/dev/null 2>&1
    [ "$2" = 1 ] && printf '\357\276\255\336NullsoftInst' >> "$WINEPREFIX/drive_c/Program Files/Fake App/uninst.exe"
    rm -f "$G/uninstall.log"
    SG_MUT="$1" run --uninstall 01
    tr '\n' ' ' < "$G/uninstall.log" 2>/dev/null
    ununinstall FakeApp; sleep 0.5
}
r=$(nsis_case "$EXE" 1)
case "$r" in *"/ui /S"*) pass "an NSIS uninstaller with no quiet command runs with /S (Scribus)" ;; *) fail "NSIS uninstall: $r" ;; esac
r=$(nsis_case "$EXE" 0)
case "$r" in *"/ui"*" /S"*|*"/ui /S"*) fail "/S given to an uninstaller that is not NSIS's: $r" ;; *"/ui"*) pass "...and not to one that is not NSIS's" ;; *) fail "non-NSIS uninstall: $r" ;; esac
r=$(nsis_case "$T/mut-nonsissilent.exe" 1)
case "$r" in *"/S"*) fail "NONSISSILENT not detected: $r" ;; *) pass "MUTANT NONSISSILENT leaves the NSIS uninstaller waiting for a click (gate catches it)" ;; esac
# an entry that names its folder with NSIS's _?= (foobar2000: "uninstall.exe
# _?=C:\Program Files\foobar2000"): NSIS reads the rest of the line as the
# folder, so /S goes before it -- after it, the uninstaller looked in
# "...foobar2000 /S", took the entry off the list and removed no file
nsis_tail_case() { # EXE -- what the uninstaller was asked
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    wine reg delete 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v QuietUninstallString /f >/dev/null 2>&1
    printf '\357\276\255\336NullsoftInst' >> "$WINEPREFIX/drive_c/Program Files/Fake App/uninst.exe"
    u=$(wine reg query 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v UninstallString 2>/dev/null | tr -d '\r' | sed -n 's/.*REG_SZ *//p')
    wine reg add 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v UninstallString /d "$u _?=C:\Program Files\Fake App" /f >/dev/null 2>&1
    rm -f "$G/uninstall.log"
    SG_MUT="$1" run --uninstall 01
    tr '\n' ' ' < "$G/uninstall.log" 2>/dev/null
    ununinstall FakeApp; sleep 0.5
}
r=$(nsis_tail_case "$EXE")
case "$r" in *"/ui /S _?=C:\Program Files\Fake App"*) pass "/S goes before NSIS's _?=DIR, which stays last (foobar2000)" ;; *) fail "NSIS _?= uninstall: $r" ;; esac
r=$(nsis_tail_case "$T/mut-nsistail.exe")
case "$r" in *"_?=C:\Program Files\Fake App /S"*) pass "MUTANT NSISTAIL puts /S inside the folder (gate catches it)" ;; *) fail "NSISTAIL not detected: $r" ;; esac
# a BitRock InstallBuilder uninstaller with no quiet command (SQLiteStudio
# 3.4): "Do you want to uninstall SQLiteStudio and all of its modules?" waited
# for a click; the store runs it with its silent mode, --mode unattended
bitrock_case() { # EXE BITROCK(1|0) -- what the uninstaller was asked
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    wine reg delete 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v QuietUninstallString /f >/dev/null 2>&1
    [ "$2" = 1 ] && printf '\000BitRock Installer\000' >> "$WINEPREFIX/drive_c/Program Files/Fake App/uninst.exe"
    rm -f "$G/uninstall.log"
    SG_MUT="$1" run --uninstall 01
    tr '\n' ' ' < "$G/uninstall.log" 2>/dev/null
    ununinstall FakeApp; sleep 0.5
}
r=$(bitrock_case "$EXE" 1)
case "$r" in *"/ui --mode unattended"*) pass "a BitRock InstallBuilder uninstaller with no quiet command runs with --mode unattended (SQLiteStudio)" ;; *) fail "BitRock uninstall: $r" ;; esac
r=$(bitrock_case "$EXE" 0)
case "$r" in *"--mode"*) fail "--mode given to an uninstaller that is not BitRock's: $r" ;; *"/ui"*) pass "...and not to one that is not BitRock's" ;; *) fail "non-BitRock uninstall: $r" ;; esac
r=$(bitrock_case "$T/mut-nobitrock.exe" 1)
case "$r" in *"--mode"*) fail "NOBITROCK not detected: $r" ;; *"/ui"*) pass "MUTANT NOBITROCK leaves SQLiteStudio's uninstaller asking (gate catches it)" ;; *) fail "NOBITROCK run: $r" ;; esac
# an Inno Setup uninstaller (unins000.exe): its entry's quiet command "/SILENT"
# still shows the program's own questions (DOSBox-X: "keep the configuration
# file dosbox-x.conf?" waited for a click); the store gives winget's Inno
# switches, /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
inno_case() { # EXE NAME QUIETARGS -- what the uninstaller was asked
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    cp "$WINEPREFIX/drive_c/Program Files/Fake App/uninst.exe" "$WINEPREFIX/drive_c/Program Files/Fake App/$2"
    u=$(wine reg query 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v UninstallString 2>/dev/null | tr -d '\r' | sed -n 's/.*REG_SZ *//p')
    wine reg add 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v QuietUninstallString /d "$(printf '%s' "$u" | sed "s/uninst\.exe/$2/") $3" /f >/dev/null 2>&1
    rm -f "$G/uninstall.log"
    SG_MUT="$1" run --uninstall 01
    tr '\n' ' ' < "$G/uninstall.log" 2>/dev/null
    ununinstall FakeApp; sleep 0.5
}
r=$(inno_case "$EXE" unins000.exe /SILENT)
case "$r" in *"/VERYSILENT /SUPPRESSMSGBOXES /NORESTART"*) pass "an Inno uninstaller's /SILENT becomes /VERYSILENT /SUPPRESSMSGBOXES /NORESTART (DOSBox-X)" ;; *) fail "Inno uninstall: $r" ;; esac
r=$(inno_case "$EXE" uninst.exe /SILENT)
case "$r" in *VERYSILENT*) fail "/VERYSILENT given to an uninstaller that is not Inno's: $r" ;; *"/SILENT"*) pass "...and not to one that is not Inno's" ;; *) fail "non-Inno /SILENT uninstall: $r" ;; esac
r=$(inno_case "$T/mut-noinnoverysilent.exe" unins000.exe /SILENT)
case "$r" in *VERYSILENT*) fail "NOINNOVERYSILENT not detected: $r" ;; *"/SILENT"*) pass "MUTANT NOINNOVERYSILENT leaves DOSBox-X's question waiting (gate catches it)" ;; *) fail "NOINNOVERYSILENT run: $r" ;; esac
# a Chromium-family uninstaller ("setup.exe --uninstall": Vivaldi, Brave):
# its "Are you sure?" waited for a click; --force-uninstall removes it quietly
chromium_case() { # EXE -- what the uninstaller was asked
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    wine reg delete 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v QuietUninstallString /f >/dev/null 2>&1
    u=$(wine reg query 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v UninstallString 2>/dev/null | tr -d '\r' | sed -n 's/.*REG_SZ *//p')
    wine reg add 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v UninstallString /d "$u --uninstall --system-level" /f >/dev/null 2>&1
    rm -f "$G/uninstall.log"
    SG_MUT="$1" run --uninstall 01
    tr '\n' ' ' < "$G/uninstall.log" 2>/dev/null
    ununinstall FakeApp; sleep 0.5
}
r=$(chromium_case "$EXE")
case "$r" in *"--uninstall --system-level --force-uninstall"*) pass "a Chromium-family uninstaller (--uninstall) runs with --force-uninstall (Vivaldi)" ;; *) fail "Chromium uninstall: $r" ;; esac
r=$(chromium_case "$T/mut-nochromiumforce.exe")
case "$r" in *"--force-uninstall"*) fail "NOCHROMIUMFORCE not detected: $r" ;; *) pass "MUTANT NOCHROMIUMFORCE leaves Vivaldi's uninstaller asking (gate catches it)" ;; esac
# the machine's uninstaller (its entry in HKLM) that the person cannot change
# runs as an administrator from the start: NVDA's (asInvoker) never asked,
# could remove nothing as the person and the store said "not removed"
machine_case() { # EXE WRITABLE(1|0) -- the elevated line of the result
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    [ "$2" = 0 ] && chmod a-w "$WINEPREFIX/drive_c/Program Files/Fake App/uninst.exe"
    rm -f "$D.result"
    SG_MUT="$1" run --uninstall 01
    chmod u+w "$WINEPREFIX/drive_c/Program Files/Fake App/uninst.exe" 2>/dev/null
    grep '^elevated 01' "$D.result" 2>/dev/null
    ununinstall FakeApp; sleep 0.5
}
r=$(machine_case "$EXE" 0)
[ "$r" = "elevated 01 1" ] && pass "the machine's uninstaller the person cannot change runs as an administrator (NVDA)" || fail "NVDA case: '$r'"
r=$(machine_case "$EXE" 1)
[ "$r" = "elevated 01 0" ] && pass "...one the person can change runs as them" || fail "writable machine uninstaller: '$r'"
r=$(machine_case "$T/mut-nomachineelevate.exe" 0)
[ "$r" = "elevated 01 0" ] && pass "MUTANT NOMACHINEELEVATE runs NVDA's uninstaller as the person (gate catches it)" || fail "NOMACHINEELEVATE not detected: '$r'"
# the machine's Windows Installer product: its entry's uninstaller is the bare
# "MsiExec.exe /X{...}", which the writable test above never found (it looked
# in the store's folder), so it ran as the person and failed with 1627
# (Blender, qa4 release 620); as Programs and Features does, it asks first
msi_case() { # EXE -- the elevated line of the result
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    wine reg delete 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v QuietUninstallString /f >/dev/null 2>&1
    wine reg add 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v UninstallString /d 'MsiExec.exe /X{0F4B6E2A-5A1D-4C3B-9E8F-1D2C3B4A5F60}' /f >/dev/null 2>&1
    rm -f "$D.result"
    SG_MUT="$1" run --uninstall 01
    grep '^elevated 01' "$D.result" 2>/dev/null
    ununinstall FakeApp; sleep 0.5
}
r=$(msi_case "$EXE")
[ "$r" = "elevated 01 1" ] && pass "a machine MSI's uninstall (MsiExec.exe /X) runs as an administrator (Blender)" || fail "machine MSI case: '$r'"
r=$(msi_case "$T/mut-nomsielevate.exe")
[ "$r" = "elevated 01 0" ] && pass "MUTANT NOMSIELEVATE runs it as the person (gate catches it)" || fail "NOMSIELEVATE not detected: '$r'"
# the catalogue's quiet switch for an uninstaller with none in its entry
# (Total Commander's tcunin64.exe /7: its Uninstall/Repair/Cancel waited)
reg "$K\\01" /v UninstallArgs /d '/7'
r=$(nsis_case "$EXE" 0)
case "$r" in *"/ui /7"*) pass "an uninstaller with no quiet command runs with the catalogue's UninstallArgs (Total Commander)" ;; *) fail "UninstallArgs: $r" ;; esac
r=$(nsis_case "$EXE" 1)
case "$r" in *"/ui /7"*" /S"*|*"/ui /S"*) fail "UninstallArgs and /S both given: $r" ;; *"/ui /7"*) pass "...in place of NSIS's /S" ;; *) fail "UninstallArgs on NSIS: $r" ;; esac
r=$(nsis_case "$T/mut-nouninstargs.exe" 0)
case "$r" in *"/7"*) fail "NOUNINSTARGS not detected: $r" ;; *) pass "MUTANT NOUNINSTARGS leaves Total Commander's uninstaller asking (gate catches it)" ;; esac
wine reg delete "$K\\01" /v UninstallArgs /f >/dev/null 2>&1
# "=ARGS" replaces the entry's own quiet arguments (Proton Mail: Squirrel's
# "Update.exe --uninstall -s" said "Missing required value for option '-s'")
replace_case() { # EXE -- what the uninstaller was asked
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    rm -f "$G/uninstall.log"
    SG_MUT="$1" run --uninstall 01
    tr '\n' ' ' < "$G/uninstall.log" 2>/dev/null
    ununinstall FakeApp; sleep 0.5
}
reg "$K\\01" /v UninstallArgs /d '=/key=FakeApp --uninstall -s 1'
r=$(replace_case "$EXE")
case "$r" in *"/quiet"*) fail "=ARGS kept the entry's own: $r" ;; *"/key=FakeApp --uninstall -s 1"*) pass "an UninstallArgs of =ARGS runs the entry's quiet uninstaller with those arguments instead (Proton Mail)" ;; *) fail "=ARGS: $r" ;; esac
r=$(replace_case "$T/mut-noreplaceargs.exe")
case "$r" in *"-s 1"*) fail "NOREPLACEARGS not detected: $r" ;; *) pass "MUTANT NOREPLACEARGS runs Proton Mail's broken quiet command (gate catches it)" ;; esac
wine reg delete "$K\\01" /v UninstallArgs /f >/dev/null 2>&1
# an MSI's entry (MsiExec.exe /I{GUID}): removed with /X, quietly (/qn): DYMO
# Connect's InstallShield-built MSI ended in 4 s with its full UI and
# removed nothing. A stand-in MsiExec.exe (the entry names it by its full
# path) logs what it is given and removes the entry on /qn.
mkdir -p "$G/msi"; cp "$T/store-fake.exe" "$G/msi/MsiExec.exe"
GUID='{5EAF0001-0000-4000-8000-00000000D730}'
msi_case() {
    reg "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\$GUID" /v DisplayName /d 'Fake App'
    reg "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\$GUID" /v WindowsInstaller /t REG_DWORD /d 1
    reg "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\$GUID" /v UninstallString /t REG_EXPAND_SZ /d "C:\\gate\\msi\\MsiExec.exe /I$GUID"
    rm -f "$G/uninstall.log"
    SG_STORE_UNINSTALL_GRACE=1000 SG_MUT="$1" run --uninstall 01
    tr '\n' ' ' < "$G/uninstall.log" 2>/dev/null; appline 01
    ununinstall "$GUID"; sleep 0.5
}
r=$(msi_case "$EXE")
case "$r" in *"/X$GUID /qn"*"state=not-installed"*) pass "an MSI is removed with /X, quietly (/qn: DYMO Connect's removed nothing with its UI)" ;; *) fail "MSI uninstall: $r" ;; esac
r=$(msi_case "$T/mut-nomsiquiet.exe")
case "$r" in *"/qn"*) fail "NOMSIQUIET not detected: $r" ;; *"/X$GUID"*) pass "MUTANT NOMSIQUIET runs the MSI's full UI and it stays (gate catches it)" ;; *) fail "NOMSIQUIET case: $r" ;; esac
# a person's own entry (HKCU): its uninstaller runs as them, RunAsInvoker --
# Kdenlive's ("highest") was elevated to sgsystem and removed nothing of bob's
person_case() { # EXE -- the uninstaller's log
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    u=$(wine reg query 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v UninstallString 2>/dev/null | tr -d '\r' | sed -n 's/.*REG_SZ *//p')
    ununinstall FakeApp
    wine reg add 'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v DisplayName /d 'Fake App' /f >/dev/null 2>&1
    wine reg add 'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v DisplayVersion /d '1.10.0' /f >/dev/null 2>&1
    wine reg add 'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v UninstallString /d "$u" /f >/dev/null 2>&1
    rm -f "$G/uninstall.log"
    SG_MUT="$1" run --uninstall 01
    tr '\n' ' ' < "$G/uninstall.log" 2>/dev/null
    wine reg delete 'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /f >/dev/null 2>&1; sleep 0.5
}
r=$(person_case "$EXE")
case "$r" in *"layer=RunAsInvoker"*) pass "a person's own entry: its uninstaller runs as them, RunAsInvoker (Kdenlive)" ;; *) fail "HKCU uninstall layer: $r" ;; esac
r=$(person_case "$T/mut-nouninvoker.exe")
case "$r" in *"layer="*) fail "NOUNINVOKER not detected: $r" ;; *"/ui"*) pass "MUTANT NOUNINVOKER runs it as its manifest asks (gate catches it)" ;; *) fail "NOUNINVOKER case: $r" ;; esac
# a program running since before the uninstall whose parent's id the
# uninstaller got (ids are reused) is not the uninstaller's child: the store
# waited on the gate's long-lived stand-ins for good. SG_STORE_FAKE_CHILD
# makes the store take it for a child, as a reused id would.
mkdir -p "$G/old"; cp "$T/store-fake.exe" "$G/old/old.exe"
oldchild_case() { # EXE -- seconds the uninstall took
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    # an uninstaller that leaves the entry (as NOMSIQUIET's MSI did): the store waits while its tree runs
    wine reg delete 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v QuietUninstallString /f >/dev/null 2>&1
    wine reg add 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v UninstallString /d 'C:\windows\system32\cmd.exe /c exit 0' /f >/dev/null 2>&1
    rm -f "$G/old.pid"
    SG_FAKE_PIDFILE='C:\gate\old.pid' wine 'C:\gate\old\old.exe' /stay >/dev/null 2>&1 &
    i=0; while [ ! -s "$G/old.pid" ] && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
    sleep 3   # born well before the uninstaller
    t0=$(date +%s)
    SG_STORE_FAKE_CHILD=$(tr -d '\r\n' < "$G/old.pid") SG_STORE_UNINSTALL_GRACE=1000 SG_MUT="$1" run --uninstall 01
    echo $(( $(date +%s) - t0 ))
    ununinstall FakeApp; wine taskkill /f /im old.exe >/dev/null 2>&1; sleep 0.5
}
r=$(oldchild_case "$EXE")
[ "$r" -lt 30 ] && pass "a program older than the uninstaller is not waited on as its child (${r} s)" || fail "old program waited on: ${r} s"
r=$(oldchild_case "$T/mut-pidreuse.exe")
[ "$r" -ge 40 ] && pass "MUTANT PIDREUSE waits on it until it ends (${r} s; gate catches it)" || fail "PIDREUSE not detected: ${r} s"
# an entry whose uninstaller is gone (Scribus 1.6.6 on qa5: an earlier
# uninstall stopped half way): "could not be started (error 2)" for good. As
# Programs and Features does, the store asks to take it off the list; yes
# removes the entry (the machine's or the person's), nothing else.
gone_case() { # EXE ROOT YES -- the result line, then whether the entry is left
    reg "$2\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GoneApp" /v DisplayName /d 'Fake App'
    reg "$2\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GoneApp" /v UninstallString /d "\"C:\\gate\\gone\\uninst.exe\""
    SG_STORE_YES="$3" SG_MUT="$1" run --uninstall 01
    head -1 "$D.result" 2>/dev/null
    wine reg query "$2\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GoneApp" >/dev/null 2>&1 && echo LEFT || echo GONE
    wine reg delete "$2\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GoneApp" /f >/dev/null 2>&1; sleep 0.5
}
r=$(gone_case "$EXE" HKLM '' | tr '\n' ' ')
case "$r" in *"uninstall 01 fail"*"may have been uninstalled already"*LEFT*) pass "an app whose uninstaller is gone: the store says it may be uninstalled already, and the entry stays unasked" ;; *) fail "gone, no answer: $r" ;; esac
r=$(gone_case "$EXE" HKLM 1 | tr '\n' ' ')
case "$r" in *"uninstall 01 ok"*GONE*) pass "...yes takes the machine's entry off the list (Scribus)" ;; *) fail "gone, HKLM yes: $r" ;; esac
r=$(gone_case "$EXE" HKCU 1 | tr '\n' ' ')
case "$r" in *"uninstall 01 ok"*GONE*) pass "...and a person's own entry" ;; *) fail "gone, HKCU yes: $r" ;; esac
r=$(gone_case "$T/mut-noforget.exe" HKLM 1 | tr '\n' ' ')
case "$r" in *"could not be started (error"*LEFT*) pass "MUTANT NOFORGET leaves it listed for good (gate catches it)" ;; *) fail "NOFORGET not detected: $r" ;; esac
# the app still running when it is uninstalled (Dropbox in the person's
# session: its files in use, 510 MB left behind): the store closes what runs
# from the app's folder first -- and nothing from elsewhere
mkdir -p "$G/keep"; cp "$T/store-fake.exe" "$G/keep/keep.exe"
running_case() { # EXE -- the uninstaller's log, then whether the outside program still runs
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    wine 'C:\Program Files\Fake App\app.exe' /stay >/dev/null 2>&1 &
    wine 'C:\gate\keep\keep.exe' /stay >/dev/null 2>&1 &
    sleep 3
    rm -f "$G/uninstall.log"
    SG_MUT="$1" run --uninstall 01
    tr '\n' ' ' < "$G/uninstall.log" 2>/dev/null
    [ -n "$(sg_own_pids keep.exe)" ] && echo KEPT || echo KILLED   # this gate's (its prefix), never the person's
    sg_kill_own keep.exe; sg_kill_own app.exe /stay; ununinstall FakeApp; sleep 0.5
}
r=$(running_case "$EXE" | tr '\n' ' ')
case "$r" in *app-running*) fail "the app still ran when its uninstaller did: $r" ;;
             *"/quiet"*KEPT*) pass "the app, still running, is closed before its uninstaller runs (Dropbox), and nothing else" ;;
             *) fail "running app: $r" ;; esac
r=$(running_case "$T/mut-nocloseapp.exe" | tr '\n' ' ')
case "$r" in *app-running*) pass "MUTANT NOCLOSEAPP uninstalls it while it runs (gate catches it)" ;; *) fail "NOCLOSEAPP not detected: $r" ;; esac
# two parts listed under the app's name (DYMO Connect 1.6: an NSIS wrapper's
# entry and its MSI's): the wrapper's uninstaller took only itself away and
# the store said "not removed"; the store goes on to the part that is left
parts2_case() { # EXE -- what was run, and the result
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    reg "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\$GUID" /v DisplayName /d 'Fake App'
    reg "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\$GUID" /v UninstallString /t REG_EXPAND_SZ /d "C:\\gate\\msi\\MsiExec.exe /I$GUID"
    rm -f "$G/uninstall.log"
    SG_STORE_UNINSTALL_GRACE=1000 SG_MUT="$1" run --uninstall 01
    tr '\n' ' ' < "$G/uninstall.log" 2>/dev/null; head -1 "$D.result" 2>/dev/null
    ununinstall FakeApp; ununinstall "$GUID"; sleep 0.5
}
r=$(parts2_case "$EXE" | tr '\n' ' ')
case "$r" in *"/quiet"*"/X$GUID /qn"*"uninstall 01 ok"*) pass "an app listed twice (a wrapper and its MSI): both parts' uninstallers run, and it is removed (DYMO Connect)" ;;
             *) fail "two parts: $r" ;; esac
r=$(parts2_case "$T/mut-noparts.exe" | tr '\n' ' ')
case "$r" in *"/X$GUID"*) fail "NOPARTS not detected: $r" ;; *"uninstall 01 fail"*) pass "MUTANT NOPARTS leaves the MSI installed (gate catches it)" ;; *) fail "NOPARTS case: $r" ;; esac
# an uninstaller that hands off to a child (Opera's): done when the child is,
# not "not removed" while its window is still up
handoff() { # exe -> ok|fail
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    SG_FAKE_HANDOFF=6000 SG_STORE_UNINSTALL_GRACE=1000 SG_MUT="$1" run --uninstall 01
    sed -n 's/^uninstall 01 \([a-z]*\).*/\1/p' "$D.result" 2>/dev/null | head -1
    ununinstall FakeApp; sleep 0.5
}
[ "$(handoff "$EXE")" = ok ] && pass "an uninstaller that hands off to a child is waited for" || fail "hand-off uninstall: $(cat "$D.result" 2>/dev/null)"
[ "$(handoff "$T/mut-notree.exe")" = fail ] && pass "MUTANT NOTREE gives up while the child still works (gate catches it)" || fail "NOTREE not detected"
# an NSIS uninstaller takes its entry away first and its Start-menu
# shortcuts after: the store stopped watching when the entry went, and the
# all-users shortcuts stayed (Wireshark, Mp3tag on qa4)
afterwait() { # exe -> done|early
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    rm -f "$G/after.log"
    # 15 s: longer than the dead-shortcut step's own wait for the app's files (10 s),
    # which would otherwise cover for a store that stopped waiting for the uninstaller
    SG_FAKE_HANDOFF=1 SG_FAKE_AFTER=15000 SG_STORE_UNINSTALL_GRACE=30000 SG_MUT="$1" run --uninstall 01
    [ -s "$G/after.log" ] && echo done || echo early
    sleep 16; ununinstall FakeApp; sleep 0.5
}
[ "$(afterwait "$EXE")" = done ] && pass "an uninstaller still at work after its entry goes is waited for (NSIS shortcuts)" || fail "uninstall done before the shortcuts went"
[ "$(afterwait "$T/mut-noafterwait.exe")" = early ] && pass "MUTANT NOAFTERWAIT is done while its shortcuts are still there (gate catches it)" || fail "NOAFTERWAIT not detected"
# an NSIS uninstaller (run elevated: its copy in no process the store sees)
# deletes its own file first and its entry last: read again, the entry's
# command had no /S (no NSIS file to see), the store took that for another
# part, ran it again, found it gone and said "Taken off the list" (Emacs and
# Kodi on qa4, release 648). The same entry is the same part: wait for it.
selfgone() { # exe -> ok|fail|stuck
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    wine reg delete 'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\FakeApp' /v QuietUninstallString /f >/dev/null 2>&1
    printf '\357\276\255\336NullsoftInst' >> "$WINEPREFIX/drive_c/Program Files/Fake App/uninst.exe"
    rm -f "$D" "$D.result" "$G/uninstall.log"
    SG_FAKE_SELFGONE=5000 SG_FAKE_WINE="$WINE_DIR/bin/wine" SG_STORE_UNINSTALL_GRACE=30000 \
        timeout 90 wine "$1" --uninstall 01 >/dev/null 2>&1
    r=$(sed -n 's/^uninstall 01 \([a-z]*\).*/\1/p' "$D.result" 2>/dev/null | head -1)
    echo "${r:-stuck} $(grep -c . "$G/uninstall.log" 2>/dev/null)"
    sleep 6; ununinstall FakeApp; sleep 0.5
}
r=$(selfgone "$EXE")
[ "$r" = "ok 1" ] && pass "an NSIS uninstaller that deletes itself before its entry is run once and waited for (Emacs)" \
    || fail "self-deleting uninstaller: $r / $(cat "$D.result" 2>/dev/null)"
r=$(selfgone "$T/mut-partbycmd.exe")
[ "$r" != "ok 1" ] && pass "MUTANT PARTBYCMD runs it again as another part (gate catches it)" || fail "PARTBYCMD not detected: $r"
# its entry gone, the uninstaller stays up at its last message waiting for OK (CutePDF's "has been
# removed from your system ... restart"): the store said "Uninstalling..." for 20 minutes
lastmsg() { # exe -> ok|fail|stuck
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$EXE" --install 01 >/dev/null 2>&1
    rm -f "$D" "$D.result"
    SG_FAKE_AFTER=120000 SG_STORE_UNINSTALL_GONE_WAIT=2000 SG_STORE_UNINSTALL_GRACE=1000 \
        timeout 60 wine "$1" --uninstall 01 >/dev/null 2>&1
    r=$(sed -n 's/^uninstall 01 \([a-z]*\).*/\1/p' "$D.result" 2>/dev/null | head -1)
    echo "${r:-stuck}"
    wine taskkill /f /im uninst.exe >/dev/null 2>&1; sleep 1; ununinstall FakeApp; sleep 0.5
}
[ "$(lastmsg "$EXE")" = ok ] && pass "an uninstaller left up at its last message, its entry gone: uninstalled, the message left to the person (CutePDF)" \
    || fail "last message: $(cat "$D.result" 2>/dev/null)"
[ "$(lastmsg "$T/mut-waitlastmessage.exe")" = stuck ] && pass "MUTANT WAITLASTMESSAGE waits on it (gate catches it)" || fail "WAITLASTMESSAGE not detected"
# an app whose installer made no Start shortcut (Winamp's and AIMP's quiet installs): the store makes one,
# to the program Open starts, and takes it away with the app -- Start's search said "No results" for an
# installed app. Fake App's Uninstall entry is the machine's: the shortcut is everyone's, in the all-users
# Start menu, as a machine-wide installer's own (i1713; test/store-machinelink-check.sh)
startlnk() { # exe [env...] -> what is in Start after the install; after the uninstall
    exe=$1; shift
    find "$WINEPREFIX/drive_c" -iname 'Fake App.lnk' -delete 2>/dev/null
    rm -f "$D" "$D.result"
    env "$@" SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$exe" --install 01 >/dev/null 2>&1
    l=$(find "$WINEPREFIX/drive_c/users" "$WINEPREFIX/drive_c/ProgramData" -iname 'Fake App.lnk' 2>/dev/null | head -1)
    case "$l" in
        */users/*/Programs/*) grep -a -q 'app\.exe' "$l" && echo -n "mine-app.exe " || echo -n "mine-other " ;;
        */ProgramData/*) case " $* " in
            *" SG_FAKE_LINK=1 "*) echo -n "installer's " ;;
            *) grep -a -q 'app\.exe' "$l" && echo -n "everyone's-app.exe " || echo -n "everyone's-other " ;; esac ;;
        *) echo -n "none " ;;
    esac
    SG_STORE_UNINSTALL_GRACE=1000 wine "$exe" --uninstall 01 >/dev/null 2>&1
    [ -n "$(find "$WINEPREFIX/drive_c/users" "$WINEPREFIX/drive_c/ProgramData" -iname 'Fake App.lnk' 2>/dev/null)" ] && echo "left" || echo "gone"
    ununinstall FakeApp; find "$WINEPREFIX/drive_c" -iname '*Fake App.lnk' -delete 2>/dev/null; sleep 0.5
}
r=$(startlnk "$EXE")
[ "$r" = "everyone's-app.exe gone" ] && pass "an app installed with no Start shortcut gets one (everyone's: a machine-wide app; to its program), gone with it (Winamp)" || fail "Start shortcut: $r"
r=$(startlnk "$EXE" SG_FAKE_NOICON=1)
[ "$r" = "everyone's-app.exe gone" ] && pass "...its entry showing no program: the one in its folder (AIMP)" || fail "Start shortcut, no icon: $r"
r=$(startlnk "$EXE" SG_FAKE_LINK=1)
case "$r" in "installer's"*) pass "...not when its installer made one";; *) fail "an installer's own shortcut: $r";; esac
r=$(startlnk "$T/mut-nostartlink.exe")
case "$r" in none*) pass "MUTANT NOSTARTLINK leaves it out of Start (gate catches it)";; *) fail "NOSTARTLINK not detected: $r";; esac
# an installer's shortcut two folders down (GOG GALAXY's: GOG.com\GOG GALAXY\), and beside the program
# another named as the app (its notifications renderer): the store makes no shortcut of its own -- it
# made one to the renderer, Start opened that, and it shut itself down
nested() { # exe -> "own" when only the installer's shortcut is in Start, else what else is there
    exe=$1
    find "$WINEPREFIX/drive_c" -iname 'Fake App.lnk' -delete 2>/dev/null
    rm -f "$D" "$D.result"
    SG_FAKE_LINK=1 SG_FAKE_LINKDIR='Vendor\Fake App' SG_FAKE_DECOY=1 SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' \
        SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$exe" --install 01 >/dev/null 2>&1
    l=$(find "$WINEPREFIX/drive_c/users" "$WINEPREFIX/drive_c/ProgramData" -iname 'Fake App.lnk' 2>/dev/null | grep -v '/Vendor/' | head -1)
    if [ -z "$l" ]; then echo own; elif grep -a -q 'Renderer' "$l"; then echo "mine-renderer"; else echo "mine-other"; fi
}
nested_clean() {
    SG_STORE_UNINSTALL_GRACE=1000 wine "$EXE" --uninstall 01 >/dev/null 2>&1
    ununinstall FakeApp; find "$WINEPREFIX/drive_c" -iname '*Fake App.lnk' -delete 2>/dev/null
    rm -rf "$WINEPREFIX/drive_c/ProgramData/Microsoft/Windows/Start Menu/Programs/Vendor" "$WINEPREFIX/drive_c/Program Files/Fake App"
    wine reg delete 'HKCU\Software\Stained Glass\Store\Shortcuts' /v 01 /f >/dev/null 2>&1; sleep 0.5
}
r=$(nested "$EXE"); nested_clean
[ "$r" = own ] && pass "an installer's shortcut two folders down is found: the store makes none (GOG GALAXY)" || fail "nested shortcut: $r"
r=$(nested "$T/mut-shallowstart.exe"); nested_clean
[ "$r" = mine-renderer ] && pass "MUTANT SHALLOWSTART makes its own, to the renderer (gate catches it)" || fail "SHALLOWSTART not detected: $r"
# one the store made before it looked that deep goes when the list is next shown: never two in Start
extra() { # exe -> "gone" or "left": the store's own shortcut, the app having its own
    nested "$EXE" >/dev/null
    u=$(ls -d "$WINEPREFIX"/drive_c/users/*/AppData/Roaming/Microsoft/Windows/Start\ Menu/Programs | grep -v Public | head -1)
    cp "$(find "$WINEPREFIX/drive_c/ProgramData" -iname 'Fake App.lnk' | head -1)" "$u/Fake App.lnk"
    reg 'HKCU\Software\Stained Glass\Store\Shortcuts' /v 01 /d "C:\\users\\$(echo "$u" | sed 's,.*/users/\([^/]*\)/.*,\1,')\\AppData\\Roaming\\Microsoft\\Windows\\Start Menu\\Programs\\Fake App.lnk"
    rm -f "$D" "$D.result"; wine "$1" --list >/dev/null 2>&1
    [ -e "$u/Fake App.lnk" ] && echo left || echo gone
    nested_clean
}
r=$(extra "$EXE")
[ "$r" = gone ] && pass "the store's own shortcut goes once the app has its own in Start" || fail "store's extra shortcut: $r"
r=$(extra "$T/mut-keepstorelink.exe")
[ "$r" = left ] && pass "MUTANT KEEPSTORELINK leaves two in Start (gate catches it)" || fail "KEEPSTORELINK not detected: $r"
# the app's first settings (Everything: the folders to index), written once, never over the person's own
reg "$K\\01" /v SettingsFile /d '%APPDATA%\Fake App\fake.ini'
reg "$K\\01" /v SettingsLine1 /d '[Fake]'
reg "$K\\01" /v SettingsLine2 /d 'folders="C:\\"'
seed() { # exe [own] -> the settings file's text after the install ("none" when there is none)
    ini=$(ls -d "$WINEPREFIX"/drive_c/users/*/AppData/Roaming | grep -v Public | head -1)/Fake\ App/fake.ini
    rm -f "$ini"
    [ "${2:-}" = own ] && { mkdir -p "$(dirname "$ini")"; printf 'mine\r\n' > "$ini"; }
    [ "${2:-}" = empty ] && { mkdir -p "$(dirname "$ini")"; : > "$ini"; }
    rm -f "$D" "$D.result"
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$1" --install 01 >/dev/null 2>&1
    [ -f "$ini" ] && tr -d '\r' < "$ini" | tr '\n' '|' || echo none
    SG_STORE_UNINSTALL_GRACE=1000 wine "$1" --uninstall 01 >/dev/null 2>&1
    ununinstall FakeApp; find "$WINEPREFIX/drive_c" -iname '*Fake App.lnk' -delete 2>/dev/null; rm -f "$ini"; sleep 0.5
}
r=$(seed "$EXE")
[ "$r" = '[Fake]|folders="C:\\"|' ] && pass "an app's first settings written after its install (Everything: C:\\ to index)" || fail "first settings: $r"
r=$(seed "$EXE" own)
[ "$r" = 'mine|' ] && pass "...never over the person's own settings" || fail "first settings over the person's own: $r"
# an empty file is no settings (TreeSize Free's installer starts it once: a 0-byte GlobalOptions.xml)
r=$(seed "$EXE" empty)
[ "$r" = '[Fake]|folders="C:\\"|' ] && pass "...and written over an empty file (no settings either)" || fail "first settings over an empty file: $r"
r=$(seed "$T/mut-seedemptykept.exe" empty)
[ -z "$r" ] && pass "MUTANT SEEDEMPTYKEPT leaves the empty file (gate catches it)" || fail "SEEDEMPTYKEPT not detected: $r"
r=$(seed "$T/mut-noseed.exe")
[ "$r" = none ] && pass "MUTANT NOSEED writes no settings (gate catches it)" || fail "NOSEED not detected: $r"
wine reg delete "$K\\01" /v SettingsFile /f >/dev/null 2>&1

# --- winget's CDN: its own copies of the manifests ------------------------------------------------
# raw.githubusercontent.com answers 429 to a busy address: SumatraPDF's install stopped there in a
# walk. versionData.mszyml (the Compression API's MSZIP) names each version's manifest there and its
# SHA-256; the project server's index.tsv names the folder.
mkzyml() { # text-file mszyml-file
    python3 -c 'import struct, sys, zlib
d = open(sys.argv[1], "rb").read(); c = zlib.compressobj(9, zlib.DEFLATED, -15); z = c.compress(d) + c.flush()
open(sys.argv[2], "wb").write(b"\x0a\x51\xe5\xc0\x18\x00\x3f\x02" + struct.pack("<QQ", len(d), len(d)) + struct.pack("<I", len(z) + 2) + b"CK" + z)' "$1" "$2"
}
mkdir -p "$W/cdn/packages/Fake.App/0a1b2c3d" "$W/cdn/manifests/f/Fake/App/1.10.0"
cp "$W/files/store-fake.exe" "$W/files/cdn-other.exe"
cdnmf() { # installer file name -> the merged manifest, as the CDN keeps a version (keys in order, one file)
    cat <<EOF
Description: 'Fake App from winget''s CDN, its first line,
  and its second.

  A second paragraph.'
InstallerSwitches:
  Silent: /S /gate-silent
InstallerType: nullsoft
Installers:
- Architecture: x64
  InstallerSha256: $SHA
  InstallerUrl: http://127.0.0.1:$PORT/files/$1
License: MIT
ManifestType: merged
PackageIdentifier: Fake.App
PackageName: Fake App
PackageVersion: 1.10.0
PublisherUrl: https://fake.example/cdn
Scope: machine
ShortDescription: "From winget\u2019s CDN \u2013 \"escaped\", caf\u00e9 \U0001F600\x21"
EOF
}
cdnmf store-fake.exe > "$W/cdn/manifests/f/Fake/App/1.10.0/77"
MS=$(sha256sum "$W/cdn/manifests/f/Fake/App/1.10.0/77" | cut -c1-64)
printf 'sV: 1.0\nvD:\n- v: 1.10.0\n  rP: manifests/f/Fake/App/1.10.0/77\n  s256H: %s\n- v: 1.0.0\n  rP: manifests/f/Fake/App/1.0.0/77\n  s256H: %s\n' \
    "$MS" 0000000000000000000000000000000000000000000000000000000000000000 > "$T/vd.yaml"
mkzyml "$T/vd.yaml" "$W/cdn/packages/Fake.App/0a1b2c3d/versionData.mszyml"
printf 'Fake.App\t1.10.0\n' > "$W/latest.tsv"
printf 'Fake.Other\t3.0\tffffffff\nFake.App\t1.10.0\t0a1b2c3d\n' > "$W/index.tsv"
cdninstall() { # exe -> "ok|fail <file the installer came from> <raw manifests asked>"
    : > "$T/http.log"
    rm -f "$D" "$D.result"
    SG_FAKE_KEY=FakeApp SG_FAKE_DISPLAY='Fake App' SG_FAKE_VERSION=1.10.0 SG_FAKE_DIR='Fake App' wine "$1" --install 01 >/dev/null 2>&1
    grep -q '^result 01 ok' "$D.result" 2>/dev/null && r=ok || r=fail
    f=$(grep -a -o 'GET /files/[a-z-]*\.exe' "$T/http.log" | tail -1 | sed 's,.*/,,')
    echo "$r ${f:-none} raw=$(grep -a -c 'GET /raw/f/Fake/App' "$T/http.log")"
    SG_STORE_UNINSTALL_GRACE=1000 wine "$1" --uninstall 01 >/dev/null 2>&1
    ununinstall FakeApp; find "$WINEPREFIX/drive_c" -iname '*Fake App.lnk' -delete 2>/dev/null; sleep 0.5
}
mv "$W/raw/f/Fake/App" "$W/raw-app.off"
r=$(cdninstall "$EXE")
[ "$r" = "ok store-fake.exe raw=0" ] && pass "a package's manifest from winget's CDN, GitHub not asked (SumatraPDF stopped at its 429)" || fail "CDN install: $r"
r=$(cdninstall "$T/mut-nocdn.exe")
case "$r" in fail*) pass "MUTANT NOCDN needs GitHub's copy (gate catches it)";; *) fail "NOCDN not detected: $r";; esac
rm -f "$D"; wine "$EXE" --page 01 >/dev/null 2>&1 &
waitfor "$D" '^detail 01 ready=1' 60
[ "$(field detail-desc)" = "Fake App from winget's CDN, its first line, and its second.||A second paragraph." ] \
    && pass "the details page from it too: a quoted description over lines, its paragraphs" || fail "CDN details: '$(field detail-desc)' ($(field detail-error))"
[ "$(field detail-summary)" = "From winget’s CDN – \"escaped\", café 😀!" ] \
    && pass "a double-quoted value's escapes (\\u2013, \\U, \\x, \\\"): the characters, not 'u2013' (FreeOffice's description)" || fail "escapes: '$(field detail-summary)'"
wine taskkill /f /im sg-store64.exe >/dev/null 2>&1; sleep 0.5
mv "$W/raw-app.off" "$W/raw/f/Fake/App"
# a manifest that is not the one winget's version data names (its SHA-256): not taken, GitHub's is
cdnmf cdn-other.exe > "$W/cdn/manifests/f/Fake/App/1.10.0/77"
r=$(cdninstall "$EXE")
[ "$r" = "ok store-fake.exe raw=1" ] && pass "...a CDN manifest whose SHA-256 is not winget's: not taken, GitHub's instead" || fail "CDN hash: $r"
r=$(cdninstall "$T/mut-nocdnhash.exe")
case "$r" in *cdn-other.exe*) pass "MUTANT NOCDNHASH takes it (gate catches it)";; *) fail "NOCDNHASH not detected: $r";; esac
rm -rf "$W/cdn" "$W/index.tsv" "$W/latest.tsv" "$W/files/cdn-other.exe"

# --- M. several apps, one consent ------------------------------------------------------------------
"$MINGW" -municode -O1 -o "$T/helperprobe.exe" "$HERE/test/sg-store-helperprobe.c" || fail "the helper probe does not build"
app L3 'Gate Two' Utilities linux 'linux:apt:sg-gate-two'
app L4 'Gate Three' Utilities linux 'linux:apt:sg-gate-three'
sleep 1   # (the desktop is up: wineserver -w would wait for it forever)
batch() { # exe -- installs L3 and L4 as one batch; the probe asks its helper too
    rm -f "$D" "$D.result" "$D.helper" "$G/pwned"; : > "$T/apt.log"
    wine "$1" --install-batch L3 L4 >/dev/null 2>&1 & BP=$!
    waitfor "$D.helper" '^helper ' 120
    hp=$(sed -n 's/^helper [0-9]* //p' "$D.helper" | head -1 | tr -d '\r')
    [ -n "$hp" ] && wine "$T/helperprobe.exe" "$hp" 'C:\windows\system32\cmd.exe' '/c echo x > C:\gate\pwned' > "$T/probe.out" 2>&1
    i=0; while kill -0 $BP 2>/dev/null && [ $i -lt 240 ]; do sleep 0.5; i=$((i + 1)); done
    kill $BP 2>/dev/null; wait $BP 2>/dev/null
}
batch "$EXE"
grep -q '^result L3 ok' "$D.result" 2>/dev/null && grep -q '^result L4 ok' "$D.result" 2>/dev/null \
    && grep -q 'install sg-gate-two' "$T/apt.log" && grep -q 'install sg-gate-three' "$T/apt.log" \
    && pass "a batch of two Linux apps: both installed (apt-get install each)" || fail "batch: $(cat "$D.result" 2>/dev/null) / $(cat "$T/apt.log")"
[ "$(grep -c '^helper ' "$D.helper" 2>/dev/null)" = 1 ] && pass "under one consent: one elevated helper for both" \
    || fail "consents in the batch: $(grep -c '^helper ' "$D.helper" 2>/dev/null)"
grep -q 'reply !refused' "$T/probe.out" && [ ! -e "$G/pwned" ] && pass "the helper refuses another process (it ran nothing for it)" \
    || fail "the helper answered another process: $(cat "$T/probe.out") $(ls "$G/pwned" 2>/dev/null)"
sleep 1; pgrep -f -- '[-]-elevated-helper' >/dev/null && fail "the helper stayed after the batch" || pass "and the helper goes when the batch is done"
# mutants: a consent per app; a helper that runs anyone's request
wine reg add 'HKLM\Software\Stained Glass\Store' /f >/dev/null 2>&1
for n in two three; do awk -v p="Package: sg-gate-$n" 'BEGIN { RS = ""; ORS = "\n\n" } index($0 "\n", p "\n") != 1' "$T/dpkg-status" > "$T/dpkg-status.n"; mv "$T/dpkg-status.n" "$T/dpkg-status"; grep -v "^sg-gate-$n " "$T/installed" > "$T/installed.n"; mv "$T/installed.n" "$T/installed"; done
batch "$T/mut-batch_per_app.exe"
[ "$(grep -c '^helper ' "$D.helper" 2>/dev/null || echo 0)" != 1 ] && pass "MUTANT BATCH_PER_APP: no one helper (gate catches it)" || fail "BATCH_PER_APP not detected"
for n in two three; do awk -v p="Package: sg-gate-$n" 'BEGIN { RS = ""; ORS = "\n\n" } index($0 "\n", p "\n") != 1' "$T/dpkg-status" > "$T/dpkg-status.n"; mv "$T/dpkg-status.n" "$T/dpkg-status"; grep -v "^sg-gate-$n " "$T/installed" > "$T/installed.n"; mv "$T/installed.n" "$T/installed"; done
batch "$T/mut-helper_anyone.exe"
[ -e "$G/pwned" ] && pass "MUTANT HELPER_ANYONE runs another process's request (gate catches it)" || fail "HELPER_ANYONE not detected: $(cat "$T/probe.out")"
# --- W2. a card cut by the window's bottom edge: its button is still clickable ---------------
# (regression walk 2026-10-05: Archive Manager's Open, the last card of a
# search, did nothing until scrolled into full view)
cutcard() { # exe -- "Y BOTTOM": the cut button's hit and the client area's bottom, or "none"
    store_window "$1" || { echo none; wine taskkill /f /im "$(basename "$1")" >/dev/null 2>&1; return; }
    hl=$(grep -E '^hit (install|open) ' "$D" | head -1)
    v=$(echo "$hl" | awk '{ print $2 " " $3 }'); y=$(echo "$hl" | awk '{ print $NF }')
    if [ -n "$y" ]; then
        b=$(wine "$T/store-height.exe" $((y + 4)) 2>/dev/null | tr -d '\r' | awk '{ print $2 }')
        sleep 1; xdotool key ctrl+f; sleep 1.5
        y2=$(grep "^hit $v " "$D" | tail -1 | awk '{ print $NF }')
        echo "${y2:-none} ${b:-?} $v"
    else echo none; fi
    wine taskkill /f /im "$(basename "$1")" >/dev/null 2>&1; sleep 0.5
}
set -- $(cutcard "$EXE")
[ "$1" != none ] && [ -n "${2:-}" ] && [ "$1" -lt "$2" ] 2>/dev/null \
    && pass "a card cut by the window's bottom edge keeps its button clickable ($3 $4 at y $1, the window ends at $2)" \
    || fail "the cut card's button: hit '$*'"
set -- $(cutcard "$T/mut-wholehit.exe")
[ "$1" = none ] && pass "MUTANT WHOLEHIT: the cut card's button is dead (gate catches it)" || fail "WHOLEHIT not detected: $*"

# the window: check boxes, Install selected (2)
ununinstall FakeApp; ununinstall PickApp; sleep 0.5
if store_window "$EXE"; then
    click "$D" "check 01"; sleep 0.8; click "$D" "check 08"; sleep 0.8
    grep -q '^checked 01' "$D" && grep -q '^checked 08' "$D" && grep -q '^hit installsel ' "$D" \
        && pass "two apps checked: Install selected appears" || fail "checks: $(grep -E '^(checked|hit installsel)' "$D")"
    click "$D" "installsel -"; sleep 1.5
    grep -q '^batch 1' "$D" && pass "Install selected installs them as one batch" || fail "no batch: $(grep '^batch' "$D")"
    i=0; while ! { grep -q '^app 01 .*state=\(installed\|done\)' "$D" && grep -q '^app 08 .*state=\(installed\|done\)' "$D" && grep -q '^batch 0' "$D"; } && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
    grep -q '^app 01 .*state=\(installed\|done\)' "$D" && grep -q '^app 08 .*state=\(installed\|done\)' "$D" && grep -q '^batch 0' "$D" \
        && pass "both installed, and the batch is over" || fail "after Install selected: $(appline 01) / $(appline 08) / $(grep '^batch' "$D")"
else fail "the window (check boxes) did not open"; fi
wine taskkill /f /im sg-store64.exe >/dev/null 2>&1; sleep 0.5
ununinstall FakeApp; ununinstall PickApp

# one SG Store: a second start brings the open one forward with its search, and goes
second_start() { # exe -> "exited|stayed instances search"
    store_window "$1" || { echo none; return; }
    first=$!
    wine "$1" --search second-start >/dev/null 2>&1 &
    p=$!; i=0; while kill -0 $p 2>/dev/null && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
    kill -0 $p 2>/dev/null && st=stayed || st=exited
    n=0; kill -0 "$first" 2>/dev/null && n=1             # the first store is still the one
    [ "$st" = stayed ] && n=$((n + 1))
    sleep 1; echo "$st $n $(field search)"
    wine taskkill /f /im "$(basename "$1")" >/dev/null 2>&1; sleep 0.5
}
set -- $(second_start "$EXE")
[ "$1 $2 $3" = "exited 1 second-start" ] && pass "starting SG Store again brings the open one forward with its search" \
    || fail "second start: $*"
set -- $(second_start "$T/mut-multi_instance.exe")
[ "$1" != exited ] || [ "$2" != 1 ] && pass "MUTANT MULTI_INSTANCE opens a second store (gate catches it)" || fail "MULTI_INSTANCE not detected: $*"

[ $RC = 0 ] && echo "store-check: all passed" || echo "store-check: FAILED"
exit $RC
