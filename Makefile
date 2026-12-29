# sg-shell — Windows 10-style panels for Stained Glass OS. See CLAUDE.md.
MINGW64 ?= x86_64-w64-mingw32-gcc
MINGW32 ?= i686-w64-mingw32-gcc
# Not CFLAGS: dpkg-buildpackage exports its own CFLAGS (no -municode),
# which would drop the Unicode entry point and break the link.
SG_CFLAGS := -O2 -municode -mwindows -Wall -Wextra
# Console subsystem: gpresult is a command-line tool whose report must reach the
# console/pipe it is run from, so it links -mconsole, not -mwindows.
SG_CON_CFLAGS := -O2 -municode -mconsole -Wall -Wextra
LIBS     = -lshell32 -lshlwapi -lgdi32 -luser32 -lole32 -loleaut32 -luuid -loleacc
BUILD    = build

PANELS = sg-taskbar sg-start
# The Control Panel is several files (src/control/) and needs more of Windows.
CONTROL_SRC  = $(wildcard src/control/*.c)
CONTROL_LIBS = -lcomctl32 -lshell32 -lgdi32 -luser32 -ladvapi32 -lmsimg32 -liphlpapi -lws2_32 \
               -lole32 -loleaut32 -luuid -loleacc -lwindowscodecs -lcomdlg32 -lshlwapi -lwininet -lversion -lwinspool -lsapi -lwinmm
# The network programs: sg-netclient.h and a common-controls 6 manifest.
NET_PANELS = sg-ncpa sg-netflyout
WINDRES64 ?= x86_64-w64-mingw32-windres
WINDRES32 ?= i686-w64-mingw32-windres
NET_LIBS = -lcomctl32 -luxtheme $(LIBS)
# Voice typing's toolbar (sg-dictate): its engine is sg-session's sg-dictate.
DICTATE_LIBS = -lshell32 -lgdi32 -luser32
# Compressed (zipped) Folders (sg-zip): our own inflate/deflate, src/zip/.
ZIP_SRC  = $(wildcard src/zip/*.c)
ZIP_LIBS = -lcomctl32 -lshell32 -lshlwapi -lgdi32 -luser32 -lole32 -lcomdlg32
# Media Player (sg-media): DirectShow (quartz, winegstreamer) and its own icon,
# drawn by src/sg-media-icon.py at build time.
MEDIA_LIBS = -lole32 -luuid -lstrmiids -lgdi32 -luser32 -lshell32 -lcomdlg32 -ladvapi32 -lmsimg32 -lruntimeobject
# Calculator (sg-calc): calc.exe. Its icon is drawn at build time (src/sg-calc-icon.py).
CALC_LIBS = -lgdi32 -luser32 -ladvapi32 -lm
# Photos (sg-photos): WIC, and its own icon drawn by src/sg-photos-icon.py at build time.
PHOTOS_LIBS = -lwindowscodecs -lole32 -luuid -lshlwapi -lshell32 -lcomctl32 -lcomdlg32 -lgdi32 -luser32 -lmsimg32
# Task Manager (sg-taskmgr): several files, an icon generated at build time.
TASKMGR_SRC  = $(wildcard src/taskmgr/*.c)
TASKMGR_LIBS = -lntdll -lversion -liphlpapi -ladvapi32 -lcomdlg32 -lshell32 -lgdi32 -luser32 -lole32 -luuid
# Paint (mspaint.exe): several files (src/paint/), WIC, an icon generated at build time.
PAINT_SRC  = $(wildcard src/paint/*.c)
PAINT_LIBS = -lcomdlg32 -lcomctl32 -lshell32 -lgdi32 -luser32 -lmsimg32 -lole32 -luuid -lwindowscodecs
# Sticky Notes (sg-sticky): src/sticky/.
STICKY_LIBS = -lcomctl32 -lshell32 -lgdi32 -luser32 -lole32 -luuid
# Snipping Tool (sg-snip): WIC for saving, its icon drawn at build time.
SNIP_LIBS = -lcomctl32 -lcomdlg32 -lshell32 -lgdi32 -luser32 -lole32 -luuid -lwindowscodecs -lmsimg32
# Character Map (sg-charmap): character names generated from the Unicode
# Character Database (Debian's unicode-data) into build/charmap-names.c.
CHARMAP_LIBS = -lcomctl32 -lgdi32 -luser32 -ladvapi32
UNICODE_DATA ?= /usr/share/unicode/UnicodeData.txt
# Magnifier (magnify.exe) and the On-Screen Keyboard (osk.exe): src/magnify/ and
# src/osk/, their icons drawn at build time.
MAGNIFY_LIBS = -lshell32 -ldwmapi -lmsimg32 -lgdi32 -luser32 -ladvapi32
OSK_LIBS     = -lwinmm -lshell32 -lgdi32 -luser32 -ladvapi32
# Narrator (narrator.exe, the screen reader): src/narrator/, UI Automation and SAPI.
NARRATOR_LIBS = -lole32 -loleaut32 -luuid -loleacc -lsapi -lshell32 -lgdi32 -luser32 -ladvapi32
# The touch keyboard (sg-touchkbd, TabTip.exe): src/touchkbd/.
TOUCHKBD_LIBS = -lshell32 -lgdi32 -luser32 -ladvapi32 -lmsimg32
# The administrative consoles (sg-mmc: services.msc, eventvwr.msc, devmgmt.msc,
# diskmgmt.msc, compmgmt.msc; the same program as sg-eventvwr for eventvwr.exe):
# src/mmc/, pictures drawn at build time by gen-icons.py.
MMC_SRC  = $(wildcard src/mmc/*.c)
MMC_LIBS = -lcomctl32 -lcomdlg32 -luxtheme -lsetupapi -liphlpapi -lws2_32 -lshell32 -ladvapi32 -lgdi32 -luser32 -lole32 -luuid
# Terminal (wt.exe): src/terminal/, its screen (vt.c) also built natively for its unit test.
TERMINAL_SRC  = $(wildcard src/terminal/*.c)
TERMINAL_LIBS = -lshell32 -lgdi32 -luser32 -ladvapi32 -lole32
# Alarms & Clock (sg-clock): src/clock/, its icon drawn at build time.
CLOCK_LIBS = -lwinmm -lshell32 -lgdi32 -luser32 -ladvapi32 -lm
# WordPad (wordpad.exe, write.exe): src/wordpad/, on RichEdit; .docx/.odt through our
# own readers and writers over src/zip/zipcore.c; its icon drawn at build time.
WORDPAD_SRC  = $(wildcard src/wordpad/*.c) src/zip/zipcore.c
WORDPAD_LIBS = -lcomctl32 -lcomdlg32 -lshell32 -lshlwapi -lgdi32 -luser32 -lmsimg32 -lole32 -loleaut32 -luuid \
               -lwindowscodecs -ladvapi32
# SG PDF (sg-pdf, the PDF viewer and editor): src/pdf/, its icon drawn at build
# time; MuPDF is sg-session's sg-pdf, reached through its bridge.
PDF_SRC  = $(wildcard src/pdf/*.c)
PDF_LIBS = -lcomctl32 -lcomdlg32 -lshell32 -lwinspool -lgdi32 -luser32 -ladvapi32 -lole32
# The font viewer (fontview.exe) and the Fonts folder (sg-fontview): src/fontview/,
# its icons drawn at build time.
FONTVIEW_SRC  = $(wildcard src/fontview/*.c)
FONTVIEW_LIBS = -lcomctl32 -lcomdlg32 -lshell32 -lshlwapi -lgdi32 -luser32 -ladvapi32 -lwinspool -lole32
# Get a web browser (sg-browser): src/browser/, WinINet and BCrypt; its
# manifest reader (manifest.c) is plain C, also built natively by its gate.
BROWSER_SRC  = $(wildcard src/browser/*.c) src/zip/zipcore.c
BROWSER_LIBS = -lsetupapi -lwininet -lbcrypt -lshlwapi -lshell32 -lgdi32 -luser32 -ladvapi32 -lole32
# SG Store (sg-store): src/store/, reusing "Get a web browser"'s download/verify/
# install engine (src/browser/fetch.c + manifest.c); its icon is drawn at build
# time. See docs/decisions/0017-sg-store.md.
STORE_SRC  = src/store/main.c src/store/details.c src/store/catalog.c src/store/sysinstall.c src/store/icons.c src/store/msix.c src/browser/fetch.c src/browser/manifest.c src/zip/zipcore.c
STORE_LIBS = -lruntimeobject -lsetupapi -lwininet -lbcrypt -lshlwapi -lshell32 -lgdi32 -luser32 -ladvapi32 -lole32 -luuid -lwindowscodecs -lmsimg32 -lcomdlg32
# Console tools (subsystem console), built the same way but without -mwindows.
# sg-roots: the code signing and time stamping roots, each marked with its uses (crypt32)
CONSOLE_TOOLS = sg-gpresult sg-roots

.PHONY: control-libs
# for the gates that build a mutant of Settings (test/control-libs.sh)
control-libs:
	@echo $(CONTROL_LIBS)

.PHONY: all build test clean test-appmode lint
all: build

build:
	@mkdir -p $(BUILD)
	@command -v $(MINGW64) >/dev/null 2>&1 || { echo "SKIP: $(MINGW64) not installed"; exit 0; }
	@for p in $(PANELS); do \
	    $(MINGW64) $(SG_CFLAGS) -o $(BUILD)/$$p'64'.exe $$(sh tools/sg-verres.sh $$p'64' $(BUILD) $(WINDRES64)) src/$$p.c $(LIBS) && echo "built $$p (64-bit)"; \
	    $(MINGW32) $(SG_CFLAGS) -o $(BUILD)/$$p'32'.exe $$(sh tools/sg-verres.sh $$p'32' $(BUILD) $(WINDRES32)) src/$$p.c $(LIBS) && echo "built $$p (32-bit)"; \
	done
	@# Remote Desktop Connection: a panel with its own icon (src/sg-mstsc-icon.py)
	@python3 src/sg-mstsc-icon.py $(BUILD)/sg-mstsc.ico
	@$(WINDRES64) -I src -I $(BUILD) src/sg-mstsc.rc -O coff -o $(BUILD)/sg-mstsc-res64.o
	@$(WINDRES32) -I src -I $(BUILD) src/sg-mstsc.rc -O coff -o $(BUILD)/sg-mstsc-res32.o
	@$(MINGW64) $(SG_CFLAGS) -o $(BUILD)/sg-mstsc64.exe $$(sh tools/sg-verres.sh sg-mstsc64 $(BUILD) $(WINDRES64)) src/sg-mstsc.c $(BUILD)/sg-mstsc-res64.o $(LIBS) -ladvapi32 && echo "built sg-mstsc (64-bit)"
	@$(MINGW32) $(SG_CFLAGS) -o $(BUILD)/sg-mstsc32.exe $$(sh tools/sg-verres.sh sg-mstsc32 $(BUILD) $(WINDRES32)) src/sg-mstsc.c $(BUILD)/sg-mstsc-res32.o $(LIBS) -ladvapi32 && echo "built sg-mstsc (32-bit)"
	@# Control Panel, with its own icon (src/control/gen-icon.py: smooth at every size)
	@python3 src/control/gen-icon.py $(BUILD)/sg-control.ico
	@$(WINDRES64) -I src/control -I $(BUILD) src/control/control.rc -O coff -o $(BUILD)/sg-control-res64.o
	@$(WINDRES32) -I src/control -I $(BUILD) src/control/control.rc -O coff -o $(BUILD)/sg-control-res32.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-control64.exe $(CONTROL_SRC) $(BUILD)/sg-control-res64.o $(CONTROL_LIBS) && echo "built sg-control (64-bit)"
	@$(MINGW32) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-control32.exe $(CONTROL_SRC) $(BUILD)/sg-control-res32.o $(CONTROL_LIBS) && echo "built sg-control (32-bit)"
	@# Settings (SystemSettings, ms-settings:) is the Control Panel's program in its own frame
	@# (src/control/settings.c), with its own icon and a common-controls 6 manifest.
	@python3 src/settings/gen-icon.py $(BUILD)/sg-settings.ico
	@$(WINDRES64) -I src/settings -I $(BUILD) src/settings/settings.rc -O coff -o $(BUILD)/sg-settings-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-settings64.exe $(CONTROL_SRC) $(BUILD)/sg-settings-res64.o $(CONTROL_LIBS) \
	    && echo "built sg-settings (64-bit)"
	@python3 src/sg-net-icon.py $(BUILD)/sg-net.ico
	@$(WINDRES64) -I src -I $(BUILD) src/sg-net.rc -O coff -o $(BUILD)/sg-net-res64.o
	@for p in $(NET_PANELS); do \
	    $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/$$p'64'.exe $$(sh tools/sg-verres.sh $$p'64' $(BUILD) $(WINDRES64)) src/$$p.c $(BUILD)/sg-net-res64.o $(NET_LIBS) \
	        && echo "built $$p (64-bit)"; \
	done
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-battery64.exe $$(sh tools/sg-verres.sh sg-battery64 $(BUILD) $(WINDRES64)) src/sg-battery.c \
	    -lshell32 -luser32 -lgdi32 -municode -mwindows && echo "built sg-battery (64-bit)"
	@# the taskbar clock's calendar flyout (sg-calendar)
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-calendar64.exe $$(sh tools/sg-verres.sh sg-calendar64 $(BUILD) $(WINDRES64)) src/sg-calendar.c \
	    -lshell32 -luser32 -lgdi32 -ladvapi32 && echo "built sg-calendar (64-bit)"
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-defender-notice64.exe $$(sh tools/sg-verres.sh sg-defender-notice64 $(BUILD) $(WINDRES64)) src/sg-defender-notice.c \
	    -lshell32 -luser32 -lgdi32 -ladvapi32 -municode -mwindows && echo "built sg-defender-notice (64-bit)"
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-restart-notice64.exe $$(sh tools/sg-verres.sh sg-restart-notice64 $(BUILD) $(WINDRES64)) src/sg-restart-notice.c \
	    -lshell32 -luser32 -lgdi32 -ladvapi32 -municode -mwindows && echo "built sg-restart-notice (64-bit)"
	@# the same popup for a kernel update that did not fit on the boot partition
	@# (sg-session's sg-boot-space-notify)
	@$(MINGW64) $(SG_CFLAGS) -DSG_BOOTSPACE -Wno-missing-field-initializers -o $(BUILD)/sg-bootspace-notice64.exe $$(sh tools/sg-verres.sh sg-bootspace-notice64 $(BUILD) $(WINDRES64)) src/sg-restart-notice.c \
	    -lshell32 -luser32 -lgdi32 -ladvapi32 -municode -mwindows && echo "built sg-bootspace-notice (64-bit)"
	@# the kiosk app's launcher (Settings > Accounts > Kiosk; sg-session's sg-kiosk runs it)
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-kiosk64.exe $$(sh tools/sg-verres.sh sg-kiosk64 $(BUILD) $(WINDRES64)) src/sg-kiosk.c \
	    -lshell32 -luser32 -lole32 -luuid -municode -mwindows && echo "built sg-kiosk (64-bit)"
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-volume64.exe $$(sh tools/sg-verres.sh sg-volume64 $(BUILD) $(WINDRES64)) src/sg-volume.c \
	    -lshell32 -luser32 -lgdi32 -municode -mwindows && echo "built sg-volume (64-bit)"
	@# sndvol.exe's program (wine-sg's system32 sndvol.exe hands off to it): the mixer, -f the flyout
	@$(MINGW64) $(SG_CFLAGS) -DSG_SNDVOL -Wno-missing-field-initializers -o $(BUILD)/sg-sndvol64.exe $$(sh tools/sg-verres.sh sg-sndvol64 $(BUILD) $(WINDRES64)) src/sg-volume.c \
	    -lshell32 -luser32 -lgdi32 -municode -mwindows && echo "built sg-sndvol (64-bit)"
	@# Linux programs' tray icons (sg-sni): sg-session's sg-sni-bridge feeds it
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-sni64.exe $$(sh tools/sg-verres.sh sg-sni64 $(BUILD) $(WINDRES64)) src/sg-sni.c \
	    -lshell32 -luser32 -lgdi32 -lole32 -lwindowscodecs -luuid -municode -mwindows && echo "built sg-sni (64-bit)"
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-notify64.exe $$(sh tools/sg-verres.sh sg-notify64 $(BUILD) $(WINDRES64)) src/sg-notify.c \
	    -lshell32 -luser32 -lgdi32 -ladvapi32 -municode -mwindows && echo "built sg-notify (64-bit)"
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-dictate64.exe $$(sh tools/sg-verres.sh sg-dictate64 $(BUILD) $(WINDRES64)) src/sg-dictate.c $(DICTATE_LIBS) \
	    && echo "built sg-dictate (64-bit)"
	@# the emoji panel (Win+. / Win+;): its table from Unicode's emoji-test.txt (unicode-data)
	@python3 src/emoji/gen-emoji.py /usr/share/unicode/emoji/emoji-test.txt $(BUILD)/emoji-data.h >/dev/null
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -I $(BUILD) -o $(BUILD)/sg-emoji64.exe $$(sh tools/sg-verres.sh sg-emoji64 $(BUILD) $(WINDRES64)) src/sg-emoji.c \
	    -ld2d1 -ldwrite -lole32 -luuid -luser32 -ladvapi32 && echo "built sg-emoji (64-bit)"
	@# clipboard history (Win+V)
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-clipboard64.exe $$(sh tools/sg-verres.sh sg-clipboard64 $(BUILD) $(WINDRES64)) src/sg-clipboard.c \
	    -luser32 -lgdi32 -ladvapi32 -lshell32 && echo "built sg-clipboard (64-bit)"
	@python3 src/zip/gen-icon.py $(BUILD)/sg-zip.ico
	@$(WINDRES64) -I src/zip -I $(BUILD) src/zip/sg-zip.rc -O coff -o $(BUILD)/sg-zip-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-zip64.exe $$(sh tools/sg-verres.sh sg-zip64 $(BUILD) $(WINDRES64)) $(ZIP_SRC) $(BUILD)/sg-zip-res64.o $(ZIP_LIBS) \
	    && echo "built sg-zip (64-bit)"
	@python3 src/sg-media-icon.py $(BUILD)/sg-media.ico
	@$(WINDRES64) -I $(BUILD) src/sg-media.rc -O coff -o $(BUILD)/sg-media-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-media64.exe $$(sh tools/sg-verres.sh sg-media64 $(BUILD) $(WINDRES64)) src/sg-media.c $(BUILD)/sg-media-res64.o $(MEDIA_LIBS) \
	    && echo "built sg-media (64-bit)"
	@python3 src/sg-calc-icon.py $(BUILD)/sg-calc.ico
	@$(WINDRES64) -I $(BUILD) src/sg-calc.rc -O coff -o $(BUILD)/sg-calc-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-calc64.exe $$(sh tools/sg-verres.sh sg-calc64 $(BUILD) $(WINDRES64)) src/sg-calc.c $(BUILD)/sg-calc-res64.o $(CALC_LIBS) \
	    && echo "built sg-calc (64-bit)"
	@python3 src/sg-photos-icon.py $(BUILD)/sg-photos.ico
	@$(WINDRES64) -I src -I $(BUILD) src/sg-photos.rc -O coff -o $(BUILD)/sg-photos-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-photos64.exe $$(sh tools/sg-verres.sh sg-photos64 $(BUILD) $(WINDRES64)) src/sg-photos.c $(BUILD)/sg-photos-res64.o $(PHOTOS_LIBS) \
	    && echo "built sg-photos (64-bit)"
	@python3 src/taskmgr/gen-icon.py $(BUILD)/sg-taskmgr.ico
	@$(WINDRES64) -I src -I $(BUILD) src/taskmgr/taskmgr.rc -O coff -o $(BUILD)/sg-taskmgr-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-taskmgr64.exe $(TASKMGR_SRC) \
	    $(BUILD)/sg-taskmgr-res64.o $(TASKMGR_LIBS) && echo "built sg-taskmgr (64-bit)"
	@python3 src/paint/gen-icon.py $(BUILD)/sg-paint.ico
	@$(WINDRES64) -I src/paint -I $(BUILD) src/paint/paint.rc -O coff -o $(BUILD)/sg-paint-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-paint64.exe $$(sh tools/sg-verres.sh sg-paint64 $(BUILD) $(WINDRES64)) $(PAINT_SRC) $(BUILD)/sg-paint-res64.o $(PAINT_LIBS) \
	    && echo "built sg-paint (64-bit)"
	@python3 src/sticky/gen-icon.py $(BUILD)/sg-sticky.ico
	@$(WINDRES64) -I src/sticky -I $(BUILD) src/sticky/sg-sticky.rc -O coff -o $(BUILD)/sg-sticky-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-sticky64.exe $$(sh tools/sg-verres.sh sg-sticky64 $(BUILD) $(WINDRES64)) src/sticky/sg-sticky.c $(BUILD)/sg-sticky-res64.o $(STICKY_LIBS) \
	    && echo "built sg-sticky (64-bit)"
	@python3 src/sg-snip-icon.py $(BUILD)/sg-snip.ico
	@$(WINDRES64) -I src -I $(BUILD) src/sg-snip.rc -O coff -o $(BUILD)/sg-snip-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-snip64.exe $$(sh tools/sg-verres.sh sg-snip64 $(BUILD) $(WINDRES64)) src/sg-snip.c $(BUILD)/sg-snip-res64.o $(SNIP_LIBS) \
	    && echo "built sg-snip (64-bit)"
	@python3 src/charmap/gen-names.py $(UNICODE_DATA) $(BUILD)/charmap-names.c
	@# Report a problem: testers' reports, a program run with debug logging (src/bugreport)
	@python3 src/bugreport/gen-icon.py $(BUILD)/sg-bugreport.ico
	@$(WINDRES64) -I src/bugreport -I $(BUILD) src/bugreport/sg-bugreport.rc -O coff -o $(BUILD)/sg-bugreport-res64.o
	@$(MINGW64) $(SG_CFLAGS) -o $(BUILD)/sg-bugreport64.exe src/bugreport/sg-bugreport.c \
	    $(BUILD)/sg-bugreport-res64.o -lcomdlg32 -lshlwapi -lversion $(LIBS) && echo "built sg-bugreport (64-bit)"
	@# Linux apps in Start: shortcuts for the .desktop apps, and their launcher (src/linuxapps)
	@$(MINGW64) $(SG_CFLAGS) -o $(BUILD)/sg-linuxapp64.exe $$(sh tools/sg-verres.sh sg-linuxapp64 $(BUILD) $(WINDRES64)) src/linuxapps/sg-linuxapp.c -lshell32 -lole32 -luuid \
	    && echo "built sg-linuxapp (64-bit)"
	@# Linux Terminal (Administrator): a root shell after the user's password (src/rootterm)
	@python3 src/rootterm/gen-icon.py $(BUILD)/sg-rootterm.ico
	@$(WINDRES64) -I src/rootterm -I $(BUILD) src/rootterm/sg-rootterm.rc -O coff -o $(BUILD)/sg-rootterm-res64.o
	@$(MINGW64) $(SG_CFLAGS) -municode -mwindows -o $(BUILD)/sg-rootterm64.exe $$(sh tools/sg-verres.sh sg-rootterm64 $(BUILD) $(WINDRES64)) src/rootterm/sg-rootterm.c \
	    $(BUILD)/sg-rootterm-res64.o -luser32 -lshell32 -ladvapi32 && echo "built sg-rootterm (64-bit)"
	@python3 src/charmap/gen-icon.py $(BUILD)/sg-charmap.ico
	@$(WINDRES64) -I src/charmap -I $(BUILD) src/charmap/sg-charmap.rc -O coff -o $(BUILD)/sg-charmap-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-charmap64.exe $$(sh tools/sg-verres.sh sg-charmap64 $(BUILD) $(WINDRES64)) src/charmap/main.c \
	    $(BUILD)/charmap-names.c $(BUILD)/sg-charmap-res64.o $(CHARMAP_LIBS) && echo "built sg-charmap (64-bit)"
	@python3 src/magnify/gen-icon.py $(BUILD)/sg-magnify.ico
	@$(WINDRES64) -I src/magnify -I $(BUILD) src/magnify/magnify.rc -O coff -o $(BUILD)/sg-magnify-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-magnify64.exe $$(sh tools/sg-verres.sh sg-magnify64 $(BUILD) $(WINDRES64)) src/magnify/main.c \
	    $(BUILD)/sg-magnify-res64.o $(MAGNIFY_LIBS) && echo "built sg-magnify (64-bit)"
	@python3 src/osk/gen-icon.py $(BUILD)/sg-osk.ico
	@$(WINDRES64) -I src/osk -I $(BUILD) src/osk/osk.rc -O coff -o $(BUILD)/sg-osk-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-osk64.exe $$(sh tools/sg-verres.sh sg-osk64 $(BUILD) $(WINDRES64)) src/osk/main.c \
	    $(BUILD)/sg-osk-res64.o $(OSK_LIBS) && echo "built sg-osk (64-bit)"
	@python3 src/narrator/gen-icon.py $(BUILD)/sg-narrator.ico
	@$(WINDRES64) -I src/narrator -I $(BUILD) src/narrator/narrator.rc -O coff -o $(BUILD)/sg-narrator-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-narrator64.exe $$(sh tools/sg-verres.sh sg-narrator64 $(BUILD) $(WINDRES64)) src/narrator/main.c \
	    $(BUILD)/sg-narrator-res64.o $(NARRATOR_LIBS) && echo "built sg-narrator (64-bit)"
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-touchkbd64.exe $$(sh tools/sg-verres.sh sg-touchkbd64 $(BUILD) $(WINDRES64)) src/touchkbd/main.c \
	    $(TOUCHKBD_LIBS) && echo "built sg-touchkbd (64-bit)"
	@python3 src/mmc/gen-icons.py $(BUILD)/mmc16.bmp $(BUILD)/mmc32.bmp $(BUILD)/sg-mmc.ico $(BUILD)/sg-eventvwr.ico $(BUILD)/sg-msinfo32.ico \
	    $(BUILD)/sg-resmon.ico $(BUILD)/sg-cleanmgr.ico
	@$(WINDRES64) -I src/mmc -I $(BUILD) src/mmc/sg-mmc.rc -O coff -o $(BUILD)/sg-mmc-res64.o
	@$(WINDRES64) -I src/mmc -I $(BUILD) src/mmc/sg-eventvwr.rc -O coff -o $(BUILD)/sg-eventvwr-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-mmc64.exe $(MMC_SRC) $(BUILD)/sg-mmc-res64.o $(MMC_LIBS) \
	    && echo "built sg-mmc (64-bit)"
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-eventvwr64.exe $(MMC_SRC) $(BUILD)/sg-eventvwr-res64.o $(MMC_LIBS) \
	    && echo "built sg-eventvwr (64-bit)"
	@$(WINDRES64) -I src/mmc -I $(BUILD) src/mmc/sg-msinfo32.rc -O coff -o $(BUILD)/sg-msinfo32-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-msinfo3264.exe $(MMC_SRC) $(BUILD)/sg-msinfo32-res64.o $(MMC_LIBS) \
	    && echo "built sg-msinfo32 (64-bit)"
	@$(WINDRES64) -I src/mmc -I $(BUILD) src/mmc/sg-cleanmgr.rc -O coff -o $(BUILD)/sg-cleanmgr-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-cleanmgr64.exe $(MMC_SRC) $(BUILD)/sg-cleanmgr-res64.o $(MMC_LIBS) \
	    && echo "built sg-cleanmgr (64-bit)"
	@$(WINDRES64) -I src/mmc -I $(BUILD) src/mmc/sg-resmon.rc -O coff -o $(BUILD)/sg-resmon-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-resmon64.exe $(MMC_SRC) $(BUILD)/sg-resmon-res64.o $(MMC_LIBS) \
	    && echo "built sg-resmon (64-bit)"
	@python3 src/terminal/gen-icon.py $(BUILD)/sg-terminal.ico
	@$(WINDRES64) -I src/terminal -I $(BUILD) src/terminal/terminal.rc -O coff -o $(BUILD)/sg-terminal-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-terminal64.exe $$(sh tools/sg-verres.sh sg-terminal64 $(BUILD) $(WINDRES64)) $(TERMINAL_SRC) \
	    $(BUILD)/sg-terminal-res64.o $(TERMINAL_LIBS) && echo "built sg-terminal (64-bit)"
	@python3 src/clock/gen-icon.py $(BUILD)/sg-clock.ico
	@$(WINDRES64) -I src/clock -I $(BUILD) src/clock/clock.rc -O coff -o $(BUILD)/sg-clock-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-clock64.exe $$(sh tools/sg-verres.sh sg-clock64 $(BUILD) $(WINDRES64)) src/clock/main.c \
	    $(BUILD)/sg-clock-res64.o $(CLOCK_LIBS) && echo "built sg-clock (64-bit)"
	@python3 src/wordpad/gen-icon.py $(BUILD)/sg-wordpad.ico
	@$(WINDRES64) -I src/wordpad -I $(BUILD) src/wordpad/wordpad.rc -O coff -o $(BUILD)/sg-wordpad-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-wordpad64.exe $$(sh tools/sg-verres.sh sg-wordpad64 $(BUILD) $(WINDRES64)) $(WORDPAD_SRC) \
	    $(BUILD)/sg-wordpad-res64.o $(WORDPAD_LIBS) && echo "built sg-wordpad (64-bit)"
	@python3 src/pdf/gen-icon.py $(BUILD)/sg-pdf.ico $(BUILD)/pdf-icons
	@$(WINDRES64) -I src/pdf -I $(BUILD) src/pdf/pdf.rc -O coff -o $(BUILD)/sg-pdf-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-pdf64.exe $(PDF_SRC) \
	    $(BUILD)/sg-pdf-res64.o $(PDF_LIBS) && echo "built sg-pdf (64-bit)"
	@# The Compatibility tab of a program's Properties: a shell extension DLL
	@# (src/compat), loaded by the Properties dialog for .exe files and shortcuts.
	@$(WINDRES64) -I src/compat src/compat/sgcompat.rc -O coff -o $(BUILD)/sgcompat-res64.o
	@$(MINGW64) -O2 -municode -shared -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
	    -o $(BUILD)/sgcompat64.dll src/compat/sgcompat.c $(BUILD)/sgcompat-res64.o src/compat/sgcompat.def \
	    -lole32 -luuid -lshell32 -lshlwapi -lcomctl32 -ladvapi32 -luser32 && echo "built sgcompat (64-bit)"
	@# A Linux app's .desktop file shows the app's icon: the icon handler of
	@# its type (src/linuxapps/sglinuxicon.c, wine-sg 0767).
	@$(MINGW64) -O2 -municode -shared -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
	    -o $(BUILD)/sglinuxicon64.dll src/linuxapps/sglinuxicon.c src/linuxapps/sglinuxicon.def \
	    -lole32 -luuid -lshell32 -lshlwapi && echo "built sglinuxicon (64-bit)"
	@python3 src/fontview/gen-icon.py $(BUILD)/sg-fontview.ico $(BUILD)/sg-fonts.ico
	@$(WINDRES64) -I src/fontview -I $(BUILD) src/fontview/fontview.rc -O coff -o $(BUILD)/sg-fontview-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-fontview64.exe $$(sh tools/sg-verres.sh sg-fontview64 $(BUILD) $(WINDRES64)) $(FONTVIEW_SRC) \
	    $(BUILD)/sg-fontview-res64.o $(FONTVIEW_LIBS) && echo "built sg-fontview (64-bit)"
	@python3 src/browser/gen-icon.py $(BUILD)/sg-browser.ico
	@$(WINDRES64) -I src/browser -I $(BUILD) src/browser/browser.rc -O coff -o $(BUILD)/sg-browser-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -o $(BUILD)/sg-browser64.exe $(BROWSER_SRC) \
	    $(BUILD)/sg-browser-res64.o $(BROWSER_LIBS) && echo "built sg-browser (64-bit)"
	@python3 src/store/gen-icon.py $(BUILD)/sg-store.ico
	@$(WINDRES64) -I src/store -I $(BUILD) src/store/store.rc -O coff -o $(BUILD)/sg-store-res64.o
	@$(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -Isrc/browser -Isrc/store -Isrc/zip -o $(BUILD)/sg-store64.exe \
	    $(STORE_SRC) $(BUILD)/sg-store-res64.o $(STORE_LIBS) && echo "built sg-store (64-bit)"
	@$(MAKE) --no-print-directory office
	@for p in $(CONSOLE_TOOLS); do \
	    $(MINGW64) $(SG_CON_CFLAGS) -o $(BUILD)/$$p'64'.exe $$(sh tools/sg-verres.sh $$p'64' $(BUILD) $(WINDRES64)) src/$$p.c $(LIBS) -lcrypt32 -ladvapi32 && echo "built $$p (64-bit, console)"; \
	    $(MINGW32) $(SG_CON_CFLAGS) -o $(BUILD)/$$p'32'.exe $$(sh tools/sg-verres.sh $$p'32' $(BUILD) $(WINDRES32)) src/$$p.c $(LIBS) -lcrypt32 -ladvapi32 && echo "built $$p (32-bit, console)"; \
	done

# SG Office (package sg-office, office/): its three programs (Windows
# programs, each with its icons drawn by office/gen-icons.py) that start SG
# Office's editors, the native program of package sg-office-editors.
OFFICE_KINDS = documents spreadsheets presentations
.PHONY: office test-office
office:
	@mkdir -p $(BUILD)/office
	@python3 office/gen-icons.py $(BUILD)/office/icons
	@for n in $(OFFICE_KINDS); do \
	    t="SG Office $$(echo $$n | sed 's/^./\U&/')"; \
	    $(WINDRES64) -I $(BUILD)/office/icons -DSG_ICON="\\\"sg-$$n.ico\\\"" -DSG_FILE_ICON="\\\"sg-$$n-file.ico\\\"" \
	        -DSG_TITLE_A="\\\"$$t\\\"" office/launcher/launcher.rc -O coff -o $(BUILD)/office/$$n-res64.o && \
	    $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_NATIVE_KIND="L\"$$n\"" -DSG_TITLE="L\"$$t\"" \
	        -o $(BUILD)/sg-$${n}64.exe office/launcher/launcher.c $(BUILD)/office/$$n-res64.o -lshell32 -luser32 \
	        && echo "built sg-$$n (64-bit)"; done

# SG Office's gates: the registrations, the programs, Start and Default apps,
# the Store's entry (test/office-check.sh); the programs starting the editors
# under Wine (test/office-native-check.sh).
test-office: office
	@sh test/office-check.sh
	@sh test/office-native-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc

# SG Office's programs starting SG Office's own editors, under Wine
# (test/office-native-check.sh), and the broken builds it must fail.
# Credential Manager, the sign-in question for a locked keyring, Remote
# Desktop's "Remember me": test/credmgr-check.sh (needs sg-session's source,
# SG_SESSION_SRC), and each mutant must fail it.
.PHONY: test-credmgr
# Settings > Display: the orientation and the rotation lock (test/rotation-check.sh).
.PHONY: test-rotation
test-rotation: build
	sh test/rotation-check.sh

# The Project pane, Win+P (ms-settings-displays-topology:projection; test/project-check.sh).
.PHONY: test-project test-clipboard test-multitask
# Settings > Multitasking: Snap Assist's box (test/multitask-check.sh).
test-multitask: build
	sh test/multitask-check.sh

# Clipboard history, Win+V (sg-clipboard, Settings > System > Clipboard; test/clipboard-check.sh).
test-clipboard: build
	sh test/clipboard-check.sh

# File Explorer's Format... through sg-admind (i0931); mutants must FAIL
test-format:
	sh test/format-check.sh
test-format-mutants:
	! SG_MUTANT_FORMAT_SYSTEM_DISK=1 sh test/format-check.sh >/dev/null
	! SG_MUTANT_FORMAT_FAT32_ANY=1 sh test/format-check.sh >/dev/null

# File Explorer's Rename on a drive through sg-admind's label verb (i1317); the mutant must FAIL
test-label:
	sh test/label-check.sh
	! SG_MUTANT_LABEL_FOLDER=1 sh test/label-check.sh >/dev/null

test-project: build
	sh test/project-check.sh

# Settings > Display: "Keep these display settings?" in a dialog of its own (test/displaykeep-check.sh).
.PHONY: test-displaykeep
test-displaykeep: build
	sh test/displaykeep-check.sh

# The kiosk: sg-kiosk64.exe, Settings > Accounts > Kiosk, Startup's Add an app (test/kiosk-check.sh).
.PHONY: test-kiosk
test-kiosk: build
	@sh test/kiosk-check.sh

# Settings > Proxy saves the connection's settings where WinHTTP's programs read them (net3, i0970);
# "No internet access" in the tray and Settings from the Network List Manager (i0972; wine-sg 9661).
# Both start Xvfb and need a private network namespace: run them under /var/tmp/sgwork/netns-run.sh.
test-proxypage: build
	@sh test/proxy-page-check.sh
test-nointernet: build
	@sh test/nointernet-check.sh

test-credmgr: build
	@sh test/credmgr-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 for m in KEYRING_NOTICE KEYRING_NOTICE_ORDER $$("$${SG_WINE_DIR:-/opt/wine-sg}/bin/wine" --version 2>/dev/null | grep -q "^wine-1[2-9]" && echo HOST_ENV_PLAIN); do \
	   sh test/credmgr-check.sh --mutant $$m >/dev/null 2>&1; rc=$$?; \
	   [ $$rc -eq 1 ] || { echo "credmgr-check: the mutant $$m was not caught ($$rc)"; exit 1; }; \
	   echo "mutant $$m killed"; done

# A flyout from the taskbar closes on a second click of its button (Start,
# Volume, Notifications; src/sg-flyout.h): test/flyout-toggle-check.sh, and
# the mutant build (the guard off) must fail it.
.PHONY: test-flyout-toggle
test-flyout-toggle: build
	@sh test/flyout-toggle-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_FLYOUT_REOPENS -o $(BUILD)/sg-volume-mut.exe src/sg-volume.c \
	     -lshell32 -luser32 -lgdi32 -municode -mwindows || exit 1; \
	 $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_FLYOUT_REOPENS -o $(BUILD)/sg-notify-mut.exe src/sg-notify.c \
	     -lshell32 -luser32 -lgdi32 -ladvapi32 -municode -mwindows || exit 1; \
	 SG_VOLUME_EXE=$(BUILD)/sg-volume-mut.exe SG_NOTIFY_EXE=$(BUILD)/sg-notify-mut.exe sh test/flyout-toggle-check.sh >/dev/null 2>&1; rc=$$?; \
	 [ $$rc -eq 1 ] || { echo "flyout-toggle-check: the mutant FLYOUT_REOPENS was not caught ($$rc)"; exit 1; }; \
	 echo "flyout-toggle-check: mutant FLYOUT_REOPENS caught"; \
	 $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_FLYOUT_STAYS -o $(BUILD)/sg-volume-mut.exe src/sg-volume.c \
	     -lshell32 -luser32 -lgdi32 -municode -mwindows || exit 1; \
	 SG_VOLUME_EXE=$(BUILD)/sg-volume-mut.exe sh test/flyout-toggle-check.sh 2>&1 | grep -q 'FAIL  Volume open, another flyout opens' \
	     || { echo "flyout-toggle-check: the mutant FLYOUT_STAYS was not caught"; exit 1; }; \
	 echo "flyout-toggle-check: mutant FLYOUT_STAYS caught"

# The foreground lock (wine-sg 9930): a second sg-notify / sg-calendar hands the running one the right to
# come forward (test/handoff-check.sh; needs SG_WINE with the lock); the mutant must fail it.
.PHONY: test-handoff
test-handoff: build
	@sh test/handoff-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_HANDOFF_NO_GRANT -o $(BUILD)/sg-notify-mut.exe src/sg-notify.c \
	     -lshell32 -luser32 -lgdi32 -ladvapi32 -municode -mwindows || exit 1; \
	 $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_HANDOFF_NO_GRANT -o $(BUILD)/sg-calendar-mut.exe src/sg-calendar.c \
	     -lshell32 -luser32 -lgdi32 -ladvapi32 || exit 1; \
	 SG_NOTIFY_EXE=$(BUILD)/sg-notify-mut.exe SG_CALENDAR_EXE=$(BUILD)/sg-calendar-mut.exe sh test/handoff-check.sh >/dev/null 2>&1; rc=$$?; \
	 [ $$rc -eq 1 ] || { echo "handoff-check: the mutant HANDOFF_NO_GRANT was not caught ($$rc)"; exit 1; }; \
	 echo "handoff-check: mutant HANDOFF_NO_GRANT caught"

# Settings > Time & Language > Language (the person's keyboards): test/keyboards-check.sh, and each
# mutant build must fail it.
.PHONY: test-keyboards
test-keyboards: build
	@sh test/keyboards-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 for m in KBD_NO_SUBST KBD_DROP_OPTIONS KBD_FIRST_SUBST; do \
	   $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_$$m -o $(BUILD)/sg-settings-$$m.exe \
	       $(CONTROL_SRC) $(BUILD)/sg-settings-res64.o $(CONTROL_LIBS) || exit 1; \
	   SG_SETTINGS_EXE=$(BUILD)/sg-settings-$$m.exe sh test/keyboards-check.sh >/dev/null 2>&1; rc=$$?; \
	   [ $$rc -eq 1 ] || { echo "keyboards-check: the mutant $$m was not caught ($$rc)"; exit 1; }; \
	   echo "keyboards-check: mutant $$m caught"; \
	 done

# The Settings and Control Panel parity walk (settings1): control.exe's applets, Region's data
# formats, the cursor speed, key repeat and touchpad reaching the compositor
# (test/settings-parity-check.sh), and each mutant build must fail it.
.PHONY: test-settings-parity
test-settings-parity: build
	@sh test/settings-parity-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 for m in CONTROL_APPLETS_CATEGORY REGION_KEEP_OLD_VALUES REGION_FORMAT_NOOP SPEED_WINDOWS_ONLY SPEED_ON_RELEASE SPEED_FROM_SPI REPEAT_WINDOWS_ONLY TOUCHPAD_TAP_NOOP SENSE_NOOP SENDER_NOOP BATTERY_AS_AC SWAP_WINDOWS_ONLY SENSE_SIGNIN_ONLY; do \
	   $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_$$m -o $(BUILD)/sg-settings-$$m.exe \
	       $(CONTROL_SRC) $(BUILD)/sg-settings-res64.o $(CONTROL_LIBS) || exit 1; \
	   SG_SETTINGS_EXE=$(BUILD)/sg-settings-$$m.exe sh test/settings-parity-check.sh >/dev/null 2>&1; rc=$$?; \
	   [ $$rc -eq 1 ] || { echo "settings-parity-check: the mutant $$m was not caught ($$rc)"; exit 1; }; \
	   echo "settings-parity-check: mutant $$m caught"; \
	 done

# Settings > System > Remote Desktop (i1428): the switch and the registry's fDenyTSConnections agree
# both ways, the change goes through sg-admind, Group Policy wins (test/remote-desktop-check.sh), and
# each mutant build must fail it.
.PHONY: test-remote-desktop
test-remote-desktop: build
	@sh test/remote-desktop-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 for m in RD_NO_REGISTRY RD_IGNORE_POLICY; do \
	   $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_$$m -o $(BUILD)/sg-settings-$$m.exe \
	       $(CONTROL_SRC) $(BUILD)/sg-settings-res64.o $(CONTROL_LIBS) || exit 1; \
	   SG_SETTINGS_EXE=$(BUILD)/sg-settings-$$m.exe sh test/remote-desktop-check.sh >/dev/null 2>&1; rc=$$?; \
	   [ $$rc -eq 1 ] || { echo "remote-desktop-check: the mutant $$m was not caught ($$rc)"; exit 1; }; \
	   echo "remote-desktop-check: mutant $$m caught"; \
	 done

# Settings > Updates' Install now and Update history (GitHub #25): test/updhist-check.sh, and
# each mutant build must fail it.
.PHONY: test-updhist
test-updhist: build
	@sh test/updhist-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 for m in UPD_NO_INSTALL UPD_NO_RESTART_AFTER UPDHIST_NO_FILTER; do \
	   $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_$$m -o $(BUILD)/sg-settings-$$m.exe \
	       $(CONTROL_SRC) $(BUILD)/sg-settings-res64.o $(CONTROL_LIBS) || exit 1; \
	   SG_SETTINGS_EXE=$(BUILD)/sg-settings-$$m.exe sh test/updhist-check.sh >/dev/null 2>&1; rc=$$?; \
	   rm -f $(BUILD)/sg-settings-$$m.exe; \
	   [ $$rc -eq 1 ] || { echo "updhist-check: the mutant $$m was not caught ($$rc)"; exit 1; }; \
	   echo "updhist-check: mutant $$m caught"; \
	 done

# Settings > Updates while Install now runs (GitHub #43): progress per update, and the page keeps
# still while it refreshes: test/updates-progress-check.sh, and each mutant build must fail it.
.PHONY: test-updprogress
test-updprogress: build
	@sh test/updates-progress-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 for m in UPD_NO_INSTALL_PROGRESS REFRESH_FROM_TOP; do \
	   $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_$$m -o $(BUILD)/sg-settings-$$m.exe \
	       $(CONTROL_SRC) $(BUILD)/sg-settings-res64.o $(CONTROL_LIBS) || exit 1; \
	   SG_SETTINGS_EXE=$(BUILD)/sg-settings-$$m.exe sh test/updates-progress-check.sh >/dev/null 2>&1; rc=$$?; \
	   rm -f $(BUILD)/sg-settings-$$m.exe; \
	   [ $$rc -eq 1 ] || { echo "updates-progress-check: the mutant $$m was not caught ($$rc)"; exit 1; }; \
	   echo "updates-progress-check: mutant $$m caught"; \
	 done

# Windows' classic tabbed applets (settings2): File Explorer Options, Sound (mmsys.cpl), Indexing
# Options (test/classic-check.sh, needs wine-sg 8650 for single-click), and each mutant build must fail it.
.PHONY: test-classic
test-classic: build
	@sh test/classic-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 for m in FOLDEROPTS_NEWWINDOW_NOOP FOLDEROPTS_SINGLECLICK_NOOP FOLDEROPTS_HIDDEN_NOOP MMSYS_SETTINGS SOUNDS_NOOP INDEXING_NOTHING; do \
	   $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_$$m -o $(BUILD)/sg-control-$$m.exe \
	       $(CONTROL_SRC) $(BUILD)/sg-control-res64.o $(CONTROL_LIBS) || exit 1; \
	   SG_CONTROL_EXE=$(BUILD)/sg-control-$$m.exe sh test/classic-check.sh >/dev/null 2>&1; rc=$$?; \
	   [ $$rc -eq 1 ] || { echo "classic-check: the mutant $$m was not caught ($$rc)"; exit 1; }; \
	   echo "classic-check: mutant $$m caught"; \
	 done

# The touch keyboard (sg-touchkbd): test/touchkbd-check.sh, and each mutant
# build must fail it.
.PHONY: test-touchkbd
test-touchkbd: build
	@sh test/touchkbd-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 for m in TOUCHKBD_NO_AUTOSHOW TOUCHKBD_NO_KEYBOARD_CHECK TOUCHKBD_NO_LIVE_KEYBOARD TOUCHKBD_NO_XTYPE TOUCHKBD_SHORT_LOOK; do \
	   $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_$$m -o $(BUILD)/sg-touchkbd-$$m.exe \
	       src/touchkbd/main.c $(TOUCHKBD_LIBS) || exit 1; \
	   SG_TOUCHKBD_EXE=$(BUILD)/sg-touchkbd-$$m.exe sh test/touchkbd-check.sh >/dev/null 2>&1; rc=$$?; \
	   [ $$rc -eq 1 ] || { echo "touchkbd-check: the mutant $$m was not caught ($$rc)"; exit 1; }; \
	   echo "touchkbd-check: mutant $$m caught"; \
	 done

.PHONY: test-pdf-mutants
test-pdf-mutants: build
	@sh test/pdf-present-check.sh --mutants
	@sh test/pdf-pen-check.sh --mutants

.PHONY: test-office-native-mutants test-office-mutants
test-office-native-mutants: office
	@sh test/office-native-mutants.sh

# Both of SG Office's gates against the broken builds and sources they must fail.
# Stained Glass Firewall's pages and question, and their mutants (each must fail)
test-firewall:
	@sh test/firewall-check.sh
test-firewall-mutants:
	@for m in FW_NO_QUESTIONS FW_PROMPT_TICKS_NOTHING; do \
	    if sh test/firewall-check.sh --mutant $$m >/dev/null 2>&1; then echo "mutant $$m survived"; exit 1; fi; \
	    echo "mutant $$m caught"; done

# Network Connections and the firewall's question in dark and light mode, and their mutants
.PHONY: test-darkpanels test-darkpanels-mutants
test-darkpanels:
	@sh test/darkpanels-check.sh
test-darkpanels-mutants:
	@for m in NCPA_LIGHT_ONLY FW_PROMPT_LIGHT_ONLY; do \
	    if sh test/darkpanels-check.sh --mutant $$m >/dev/null 2>&1; then echo "mutant $$m survived"; exit 1; fi; \
	    echo "mutant $$m caught"; done

# Restore points in Settings > Recovery and the Control Panel's Recovery, and the
# mutant it must catch (the conversion offered on a btrfs system drive)
.PHONY: test-restore-points test-restore-points-mutants
test-restore-points: build
	@sh test/restore-points-check.sh
test-restore-points-mutants:
	@for m in RP_CONVERT_ALWAYS RP_STORE_TITLE RP_NO_DAYS RP_PREVIOUS_STORE RP_NO_HINT; do \
	    if sh test/restore-points-check.sh --mutant $$m >/dev/null 2>&1; then echo "mutant $$m survived"; exit 1; fi; \
	    echo "mutant $$m caught"; done

test-office-mutants: office
	@sh test/office-check-mutants.sh
	@sh test/office-native-mutants.sh

# Our apps follow the app mode, live (needs a wine-sg with dark title bars, 0162:
# SG_WINE=<wine> SG_WINESERVER=<wineserver> for a build tree).
test-appmode: build
	@sh test/appmode-check.sh

# No user-visible "Windows" in our own text (Microsoft's trademark; we must
# never present ourselves as Windows): string literals, .reg data, manifests.
# Technical identifiers pass; anything else needs tools/trademark-allow.txt.
# Every test that runs Wine sources test/scratch-home.sh first (a HOME of its
# own: a prefix links its Desktop, Documents... into HOME).
lint:
	@for f in $$(grep -l WINEPREFIX test/*.sh | grep -vx -e test/scratch-home.sh -e test/sg-own.sh); do \
	    sed -n 2p "$$f" | grep -q '^\. "$$(dirname "$$0")/scratch-home.sh"$$' || \
	    { echo "$$f: line 2 must be: . \"\$$(dirname \"\$$0\")/scratch-home.sh\""; exit 1; }; done
	@sh tools/kill-check.sh test    # no kill by name or pattern: the person's desktop has the same names (i1716)
	@python3 tools/trademark-check.py --allow tools/trademark-allow.txt src defaults theme admin office
	@sh test/raw-shapes-check.sh

# The gate renders each panel headlessly and checks it docks and paints.
test: build
	@sh test/icon-sizes-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/smooth-shapes-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/render-check.sh
	@sh test/version-check.sh
	@sh test/start-check.sh
	@sh test/taskbar-pins-check.sh
	@sh test/round-check.sh
	@sh test/mstsc-check.sh
	@sh test/mstsc-span-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/rootterm-check.sh
	@sh test/xterm-copypaste-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/linux-terminal-tabs-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/bugreport-check.sh
	@sh test/settings-teardown-check.sh
	@sh test/recovery-check.sh
	@sh test/admind-check.sh
	@sh test/fileshare-package-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/format-check.sh
	@sh test/shellnew-check.sh
	@sh test/store-catalog-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/updates-page-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/metered-toggle-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/dictate-linux-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/emoji-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/clipboard-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/multitask-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/timezone-auto-test.sh
	@sh test/location-check.sh
	@sh test/control-check.sh
	@sh test/settings-check.sh
	@sh test/keyboards-check.sh; rc=$$?; [ $$rc -eq 77 ] || [ $$rc -eq 0 ]
	@sh test/printers-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/hidpi-check.sh
	@sh test/hidpi-live-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/dispscale-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/defender-page-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/restore-points-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/firewall-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/darkpanels-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/optionalfeatures-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/power-buttons-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/kiosk-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/envreload-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/control-icon-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/defender-notice-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/restart-notice-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/bootspace-notice-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/terminal-check.sh
	@sh test/terminal-handoff-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/terminal-panes-check.sh
	@sh test/terminal-settings-check.sh
	@sh test/clock-check.sh
	@sh test/gpresult-check.sh
	@SG_WINE_DIR=$(SG_WINE_DIR) sh test/calendar-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@SG_WINE_DIR=$(SG_WINE_DIR) sh test/roots-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@SG_WINE_DIR=$(SG_WINE_DIR) sh test/qt-rendering-check.sh; rc=$$?; [ $$rc = 0 ] || [ $$rc = 77 ]
	@sh test/net-ui-check.sh
	@sh test/office-check.sh
	@sh test/office-native-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc

# The taskbar's battery icon (sg-battery). Needs sudo -n (a mount namespace for fake batteries).
.PHONY: test-battery
test-battery: build
	@sh test/battery-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc

# sg-smooth.h's soft-edged shapes against GDI's own (no round or slanted GDI
# shape drawn raw in src/: test/raw-shapes-check.sh, part of make lint).
.PHONY: test-smooth-shapes
test-smooth-shapes:
	@sh test/smooth-shapes-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc

# Every icon the build draws has every frame size (tools/sgicon.py).
.PHONY: test-icon-sizes
test-icon-sizes:
	@sh test/icon-sizes-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc

# The taskbar's volume icon (sg-volume) and its Volume Mixer, against a stand-in sg-settingsctl.
# The shell's icon font (caption buttons of Windows 10/11-era programs).
.PHONY: test-icons-font
test-icons-font:
	@sh test/icons-font-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc

# The fonts Windows programs ask for by name are files of that name in Wine's fonts directory
# (i1134: Chromium's renderer reads the family from the file).
.PHONY: test-winefonts
test-winefonts:
	@sh test/winefonts-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc

# The dialog font names are Liberation Sans, Microsoft Sans Serif's widths (i1477: cut labels).
.PHONY: test-dlgfont
test-dlgfont:
	@sh test/dlgfont-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc

# "Segoe UI Symbol" is Symbola for GDI and GDI+ (WinDirStat's toolbar icons).
.PHONY: test-symbol-font
test-symbol-font:
	@sh test/symbolfont-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc

.PHONY: test-volume
test-volume: build
	@sh test/volume-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_MEDIA_PLAY_ONLY -o $(BUILD)/sg-volume-mut.exe src/sg-volume.c \
	     -lshell32 -luser32 -lgdi32 -municode -mwindows || exit 1; \
	 SG_VOLUME_EXE=$(BUILD)/sg-volume-mut.exe sh test/volume-check.sh 2>&1 | grep -q 'FAIL  media keys' \
	     || { echo "volume-check: the mutant MEDIA_PLAY_ONLY was not caught"; exit 1; }; \
	 echo "volume-check: mutant MEDIA_PLAY_ONLY caught"; \
	 $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_MIXER_KEEPS_MUTE -o $(BUILD)/sg-volume-mut.exe src/sg-volume.c \
	     -lshell32 -luser32 -lgdi32 -municode -mwindows || exit 1; \
	 SG_VOLUME_EXE=$(BUILD)/sg-volume-mut.exe sh test/volume-check.sh 2>&1 | grep -q "FAIL  mixer slider on a muted program" \
	     || { echo "volume-check: the mutant MIXER_KEEPS_MUTE was not caught"; exit 1; }; \
	 echo "volume-check: mutant MIXER_KEEPS_MUTE caught"; \
	 $(MINGW64) $(SG_CFLAGS) -DSG_SNDVOL -Wno-missing-field-initializers -DSG_MUTANT_SNDVOL_ALWAYS_MIXER -o $(BUILD)/sg-sndvol-mut.exe src/sg-volume.c \
	     -lshell32 -luser32 -lgdi32 -municode -mwindows || exit 1; \
	 SG_SNDVOL_EXE=$(BUILD)/sg-sndvol-mut.exe sh test/volume-check.sh 2>&1 | grep -q "FAIL  sndvol -f" \
	     || { echo "volume-check: the mutant SNDVOL_ALWAYS_MIXER was not caught"; exit 1; }; \
	 echo "volume-check: mutant SNDVOL_ALWAYS_MIXER caught"

# Media Player's transport controls (sg-media): the desktop's media controls
# and the media keys, on a session bus of its own; two mutants.
.PHONY: test-media-smtc
test-media-smtc: build
	@sh test/media-smtc-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 for m in MEDIA_NO_SMTC MEDIA_TOGGLE_ONLY; do \
	     $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_$$m -o $(BUILD)/sg-media-mut.exe src/sg-media.c \
	         $(BUILD)/sg-media-res64.o $(MEDIA_LIBS) || exit 1; \
	     ! EXE=$(BUILD)/sg-media-mut.exe sh test/media-smtc-check.sh >/dev/null 2>&1 \
	         || { echo "media-smtc-check: the mutant $$m was not caught"; exit 1; }; \
	     echo "media-smtc-check: mutant $$m caught"; done

# Media Player's picture keeps pace with its sound through a ten-minute H.264
# + AAC film, a seek and a pause (headless weston on the host's GPU, else Xvfb);
# the VMR-7 mutant (the renderer that froze the picture) must fail.
.PHONY: test-media-pace
test-media-pace: build
	@sh test/media-pace-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || [ $$rc -eq 0 ] || exit $$rc; \
	 $(MINGW64) $(SG_CFLAGS) -Wno-missing-field-initializers -DSG_MUTANT_MEDIA_VMR7 -o $(BUILD)/sg-media-mut.exe src/sg-media.c \
	     $(BUILD)/sg-media-res64.o $(MEDIA_LIBS) || exit 1; \
	 ! EXE=$(BUILD)/sg-media-mut.exe PACE_SECS=20 sh test/media-pace-check.sh >/dev/null 2>&1 \
	     || { echo "media-pace-check: the mutant MEDIA_VMR7 was not caught"; exit 1; }; \
	 echo "media-pace-check: mutant MEDIA_VMR7 caught"

# The notification centre (sg-notify): its icon and panel, under Xvfb with the shell.
.PHONY: test-notify
test-notify: build
	@sh test/notify-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc
	@sh test/dictate-check.sh
	@sh test/zip-check.sh
	@sh test/media-check.sh
	@sh test/calc-check.sh
	@sh test/accentshade-check.sh
	@sh test/photos-check.sh
	@sh test/taskmgr-check.sh
	@sh test/taskmgr-lookup-check.sh
	@sh test/paint-check.sh
	@sh test/sticky-check.sh
	@sh test/snip-check.sh
	@sh test/charmap-check.sh
	@sh test/envvars-check.sh
	@sh test/cplfile-check.sh
	@sh test/runas-check.sh
	@sh test/scripts-verbs-check.sh
	@sh test/compat-check.sh
	@sh test/linuxicon-check.sh
	@sh test/wordpad-check.sh
	@sh test/wordpad-keep-check.sh
	@sh test/fontview-check.sh
	@sh test/magnify-check.sh
	@sh test/narrator-check.sh
	@sh test/contrast-check.sh
	@sh test/shellacc-check.sh
	@sh test/eoa-check.sh
	@sh test/access-check.sh
	@sh test/osk-check.sh
	@sh test/osk-layout-check.sh
	@sh test/touchkbd-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc
	@sh test/services-check.sh
	@sh test/eventvwr-check.sh
	@sh test/devmgmt-check.sh
	@sh test/diskmgmt-check.sh
	@sh test/compmgmt-check.sh
	@sh test/msinfo-check.sh
	@sh test/cleanmgr-check.sh
	@sh test/resmon-check.sh
	@sh test/pdf-check.sh
	@sh test/pdf-editor-check.sh
	@sh test/pdf-pro-check.sh
	@sh test/pdf-present-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc
	@sh test/pdf-pen-check.sh; rc=$$?; [ $$rc -eq 77 ] && exit 0 || exit $$rc   # WINE= a wine-sg with pens (10.0-197+)
	@sh test/browser-check.sh
	@sh test/store-check.sh
	@sh test/store-busy-check.sh
	@bash test/store-consent-check.sh || [ $$? -eq 77 ]   # 77: no second account to run it as
	@bash test/store-sweep-check.sh || [ $$? -eq 77 ]     # the cleanup inside the elevated uninstall step
	@bash test/store-machinelink-check.sh                 # a machine-wide app's Start shortcut is everyone's (i1713)
	@bash test/store-detect-check.sh                      # the installed entries are read once per look (i1796)

# SG Store: the catalogue engine (install/verify/update) against a mock winget
# source and a stand-in installer, and the window. test/store-check.sh.
.PHONY: test-store
test-store: build
	@sh test/store-check.sh

# Portable apps from a pinned download (pin: portable-zip / portable): the person's or the machine's
# WinGet Packages folder, entry, Start shortcut, update, uninstall. test/store-portable-check.sh.
# The Store's UX as the Microsoft Store and winget do it: failure reasons, Update all, every category,
# search ranking. test/store-ux-check.sh.
.PHONY: test-store-ux
test-store-ux: build
	@sh test/store-ux-check.sh

# "Install from a file..." opens its dialog and the Store keeps answering (GitHub #33: a WinRT
# lookup at start made the window's thread multithreaded). test/store-filedialog-check.sh.
.PHONY: test-store-filedialog
test-store-filedialog: build
	@sh test/store-filedialog-check.sh

.PHONY: test-store-portable
test-store-portable: build
	@sh test/store-portable-check.sh

# Linux apps in Start: .desktop files -> Programs\Linux apps shortcuts. test/linuxapps-check.sh.
.PHONY: test-linuxapps
test-linuxapps: build
	@sh test/linuxapps-check.sh

# A Linux app is an app to the taskbar (AppUserModelID, window classes, jump list from its .desktop
# actions; wine-sg 9511 reads them). test/linuxapp-identity-check.sh.
.PHONY: test-linuxapp-identity
test-linuxapp-identity: build
	@sh test/linuxapp-identity-check.sh

# Start's and Settings' Uninstall on a Linux app (the package through the store's elevated apt remove,
# a Flatpak, an AppImage); Settings > Apps & features lists Linux apps. test/linuxapp-uninstall-check.sh.
.PHONY: test-linuxapp-uninstall
test-linuxapp-uninstall: build
	@sh test/linuxapp-uninstall-check.sh

# Open with lists a Linux app for every type it opens (mime/globs2 extensions). test/linuxapp-openwith-check.sh.
.PHONY: test-linuxapp-openwith
test-linuxapp-openwith: build
	@sh test/linuxapp-openwith-check.sh

# An app's jump list (recent files, tasks) at the top of its Start menu. test/start-jumplist-check.sh.
.PHONY: test-start-jumplist
test-start-jumplist: build
	@sh test/start-jumplist-check.sh

# A Linux app started from Start comes to the front over another program's window (sg-linuxapp hands
# the shell its right to the foreground). test/linuxapp-foreground-check.sh.
.PHONY: test-linuxapp-foreground
test-linuxapp-foreground: build
	@sh test/linuxapp-foreground-check.sh

# AppImages a person downloaded: install, Start, launch, newer version, uninstall. test/appimage-check.sh.
.PHONY: test-appimage test-appimage-mutants
test-appimage: build
	@sh test/appimage-check.sh
test-appimage-mutants: build
	@sh test/appimage-mutants.sh

clean:
	rm -rf $(BUILD)
	rm -rf debian/sg-shell debian/.debhelper debian/*.substvars debian/files debian/debhelper-build-stamp

deb:
	dpkg-buildpackage -us -uc -b
