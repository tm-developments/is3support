# InstallShield3 launcher, 32-bit x86 reimplementation.
#
#   make           portable core + harness with the host cc
#   make check     extract the sample container, diff vs ../re/extracted
#   make win       cross-build is3unpack.exe and the Win32 modules
#   make zip       manual drop-in ZIP in ../dist (after make win)
#   make convzip   is3conv + its reference as their own ZIP in ../dist
#   make icons     regenerate res/*.ico from the original setup.exe and
#                  _setup.dll in ORIG (default ..); not in the public repo
#   make w95sounds [W95SOUNDS=<dir>]
#                  copy the owner's Windows 95 CHORD.WAV and DING.WAV
#                  (default: the repo root) to res/; built in with the
#                  message-box icons (w95ui.c)
#   make w95icons W95ICONS=<dir>
#                  copy the owner's Windows 95 message-box icons
#                  (w98_msg_{error,information,question,warning}.ico) and
#                  the Windows flag (w98_windows.ico) and the thumbnail
#                  Cancel icon (w2k_forbidden.ico) to res/; with all five
#                  there, they are built into
#                  setup32.exe, is3x86.dll and lzwserv.exe
#   make clean
#
# Native MinGW-w64 on Windows: put C:\w64devkit\bin first on PATH and keep
# the default CROSS (a bare `CROSS=` picks a 64-bit windres).

CROSS   ?= i686-w64-mingw32-
CC      ?= cc
WINCC    = $(CROSS)gcc
WINDRES  = $(CROSS)windres

# Windows 95 message-box icons and the Windows flag in res/ (make
# w95icons): built in only when all five are there.
W95ICONS ?=
W95COMCTL32 ?= ../COMCTL32.DLL
W95SHELL32 ?= ../SHELL32.DLL
W95EXPLORER ?= ../EXPLORER.EXE
W95EXCHANGE ?= ../EXCHNG32.EXE
W95ICO   := $(wildcard res/MSG_ERROR.ico res/MSG_INFORMATION.ico res/MSG_QUESTION.ico res/MSG_WARNING.ico res/WINLOGO.ico)
W95RES   := $(if $(word 5,$(W95ICO)),w95icons.res,)
# Windows 95 sounds in res/ (make w95sounds): built in, with the icons,
# only when both are there (w95ui.c).
W95SOUNDS ?= ..
W95SND   := $(wildcard res/CHORD.wav res/DING.wav)
W95SDEF  := $(if $(word 2,$(W95SND)),-DIS3_W95SOUNDS,)
# The thumbnail Cancel button's icon (owner's w2k_forbidden.ico, 2026-11-17):
# built in with the icons when res/ has it (tbar.c; else Windows' own).
W95CAN   := $(wildcard res/CANCEL.ico)
W95SDEF  += $(if $(W95CAN),-DIS3_W95CANCEL,)

# -municode is deliberately NOT used.  The original is ANSI throughout
# and the INI handoff it writes to the engine is ANSI; going Unicode
# would change the bytes landing in _INS0432.INI.
WARN     = -Wall -Wextra -Wpedantic -Wshadow -Wconversion

# --- target floor: Windows XP (NT 5.1), 32-bit x86 ---
# _WIN32_WINNT gates the API surface the headers expose, so building
# with it set to 0x0501 makes a post-XP call a compile error rather
# than a runtime "entry point not found" on the target.
#
# The subsystem version in the PE header is the other half: XP refuses
# to load an image whose subsystem version is newer than itself, and
# current MinGW-w64 defaults above 5.01.  It must be set explicitly.
XPDEFS   = -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -D_WIN32_IE=0x0600
XPLINK   = -Wl,--major-subsystem-version,5 -Wl,--minor-subsystem-version,1

# CPU floor (2026-11-14; owner: permanent, the one and only build).
# There is no separate "XP" or "SSE2" build: these flags are used for
# every Windows target, and the same binaries run on XP RTM through
# Windows 11.  IS3 needs no SSE2 for speed, so none is ever enabled.
# XP RTM runs on any Pentium (P5) from 233 MHz, but this GCC defaults to -march=pentium4 and emitted ~470 SSE2
# instructions -- an illegal-instruction crash on a Pentium MMX / II /
# III, K6 or Athlon XP.  i586 code has none.  The mingw C99 printf
# (libmingwex, built for SSE2) is avoided too: msvcrt's printf family
# serves every format used here (no %z / %ll / %hh), and mingw's
# msvcrt-mode snprintf / vsnprintf still null-terminate.  The runtime's
# own prebuilt members brought CMOV (Pentium Pro) into every start and
# SSE2 into __matherr; since 2026-11-18 rt586.c stands in for them and
# `cpucheck` (run by `make win`) fails on any instruction past the
# Pentium in a shipped binary.
CPUFLAGS = -march=i586 -mtune=generic -D__USE_MINGW_ANSI_STDIO=0

CFLAGS   = -std=c99 $(WARN) -O2
# DIAG: scratch diagnostics only, never a release (2026-11-21: `make win
# DIAG=-DTB_DIAG` after touching tbar.c: tbar.c's TB_LOG lines to
# %USERPROFILE%\Desktop\is3diag.log).  Empty by default.
WINFLAGS = $(CFLAGS) -m32 $(CPUFLAGS) $(XPDEFS) $(DIAG)
# --disable-runtime-pseudo-reloc: rt586.c has no pseudo-relocation pass
# (the runtime's needs a Pentium Pro), so the linker must refuse any
# data import that would need one.
WINLDFLAGS = $(XPLINK) -Wl,--disable-runtime-pseudo-reloc
# Pentium-safe runtime stand-ins (rt586.c; owner 2026-11-18), linked into
# every Windows binary; rt586win.c also into the WinMain programs.
RT586   = rt586.c
RT586W  = rt586.c rt586win.c

# Portable: no Windows headers, buildable and testable on the host.
CORE    = blast.c is3pack.c is3util.c is3err.c is3lib.c
# Win32 only.
WINSRC  = isdelmain.c w95ui.c stubhook.c tbar.c tempdir.c platform.c setupini.c handoff.c statusdlg.c gauge.c bgbitmap.c holders.c isdel.c privtree.c isdelagent.c mainwnd.c x86inject.c x86redir.c grpfix.c w95dirs.c w95box.c fxpace.c appsinfo.c rollback.c ddecli.c ulookcopy.c enginejob.c pkghold.c ansipath.c lzwserv.c

SAMPLE  = ../_INST32I.EX_
REF     = ../re/extracted

all: is3unpack is3lslib

is3unpack: $(CORE) is3unpack.c
	$(CC) $(CFLAGS) -o $@ $(CORE) is3unpack.c

is3lslib: $(CORE) is3lslib.c
	$(CC) $(CFLAGS) -o $@ $(CORE) is3lslib.c

# The setup tool (../picker, Borland C++ 5) is released apart from 1.0.0.0
# (owner 2026-12-03: 1.0.0.0 without it, 1.0.0.0a with it).  TOOL is set
# when its sources are here; "make zip TOOL=" builds the setup-only ZIP in
# a tree that has them.
TOOL ?= $(wildcard ../picker/picker.c)

win: lzwserv.exe UNINST.EXE.manifest look setup32.exe _isdel.exe _setup32.dll is3unpack.exe is3lslib.exe is3conv.exe winmodules cpucheck $(if $(TOOL),../picker/toolhash.h)

is3unpack.exe: $(CORE) is3unpack.c
	$(WINCC) $(WINFLAGS) -o $@ $(RT586) $(CORE) is3unpack.c $(WINLDFLAGS)

# Path B offline converter (owner decision 2026-11-12): 16-bit package ->
# copy with a 32-bit _SETUP32.LIB.  Portable parts: CONV.
CONV    = dclimp.c is3libw.c ne2pe.c

is3conv.exe: $(CORE) $(CONV) is3conv.c
	$(WINCC) $(WINFLAGS) -o $@ $(RT586) $(CORE) $(CONV) is3conv.c $(WINLDFLAGS)

is3lslib.exe: $(CORE) is3lslib.c
	$(WINCC) $(WINFLAGS) -o $@ $(RT586) $(CORE) is3lslib.c $(WINLDFLAGS)

# The launcher itself.
LAUNCH  = $(CORE) tempdir.c platform.c setupini.c handoff.c \
          statusdlg.c setupres.c ne2pe.c gauge.c bgbitmap.c holders.c isdel.c privtree.c \
          mainwnd.c x86inject.c w95box.c w95ui.c stubhook.c tbar.c enginejob.c pkghold.c ansipath.c \
          sha256.c $(if $(DIAG),fgtrace.c) main.c

# The engine hook is3x86.dll (x86redir.c), embedded in setup32.exe.  The
# second launcher setup32x64.exe (no hook, 64-bit Program Files default)
# was removed (owner decision 2026-11-13).
# No resources since 2026-11-14 (theme.manifest, the engine's visual
# styles, dropped by the owner: Windows 95 look throughout, w95box.c).
is3x86.dll: x86redir.c grpfix.c grpfix.h w95dirs.c w95dirs.h w95box.c w95box.h w95ui.c stubhook.c w95ui.h stubhook.h tbar.c tbar.h fxpace.c fxpace.h appsinfo.c appsinfo.h rollback.c rollback.h ddecli.c ddecli.h ulookcopy.c ulookcopy.h w95icons.h $(W95RES)
	$(WINCC) $(WINFLAGS) -shared -s -o $@ $(RT586) x86redir.c grpfix.c w95dirs.c w95box.c w95ui.c stubhook.c tbar.c fxpace.c appsinfo.c rollback.c ddecli.c ulookcopy.c $(W95RES) $(WINLDFLAGS) -lgdi32

# External manifest for the unmodified ISX 2.12 UNINST.EXE (owner decision
# 2026-11-14; replaces unInstallShield 5.51's IsUninst.exe):
# requireAdministrator + the IS3.UninstLook assembly (below; Common
# Controls v6 dropped 2026-11-15), used by Windows because the
# original has no manifest of its own.  It ships beside UNINST.EXE, and
# is3x86.dll copies it beside %WINDIR%\uninst.exe when the engine
# installs the uninstaller (x86redir.c uninst_manifest).
UNINST.EXE.manifest: uninst.manifest
	cp uninst.manifest $@

# The uninstaller's Windows 95 look (owner decision 2026-11-15, verproxy.c):
# is3x86.dll's sources built theme-only as a version.dll stand-in, in the
# private assembly IS3.UninstLook that UNINST.EXE.manifest names.  The
# folder ships beside UNINST.EXE; is3x86.dll copies it beside
# %WINDIR%\uninst.exe with the manifest (x86redir.c uninst_look).
LOOK = IS3.UninstLook
# ISX 2.12's UNINST.EXE (see `zip`); set here, before uninsthash.h reads it.
UNINSTX ?= ../UNINST.EXE
look: $(LOOK)/version.dll $(LOOK)/$(LOOK).manifest
$(LOOK)/version.dll: verproxy.c verproxy.def x86redir.c grpfix.c grpfix.h w95dirs.c w95dirs.h w95box.c w95box.h w95ui.c stubhook.c w95ui.h stubhook.h tbar.c tbar.h fxpace.c fxpace.h appsinfo.c appsinfo.h rollback.c rollback.h ddecli.c ddecli.h ulookcopy.c ulookcopy.h w95icons.h $(W95RES) uninstlook.res
	@mkdir -p $(LOOK)
	$(WINCC) $(WINFLAGS) -DIS3_THEME_ONLY -shared -s -o $@ $(RT586) verproxy.c x86redir.c grpfix.c w95dirs.c w95box.c w95ui.c stubhook.c tbar.c fxpace.c appsinfo.c rollback.c ddecli.c ulookcopy.c $(W95RES) uninstlook.res verproxy.def $(WINLDFLAGS) -lgdi32
# Its version block (step 11b, owner 2026-11-26).
uninstlook.res: uninstlook.rc
	$(WINDRES) uninstlook.rc -O coff -o uninstlook.res
$(LOOK)/$(LOOK).manifest: $(LOOK).manifest
	@mkdir -p $(LOOK)
	cp $(LOOK).manifest $@

# The engine's disk-spanning server, 32-bit (the container's LZWSERV.EXE
# is 16-bit).  Embedded in both launchers as RCDATA 7901.
lzwserv.exe: lzwserv.c blast.c blast.h w95box.c w95box.h w95ui.c stubhook.c w95ui.h stubhook.h w95icons.h $(W95RES) lzwserv.res
	$(WINCC) $(WINFLAGS) -mwindows -s -o $@ $(RT586W) lzwserv.c blast.c w95box.c w95ui.c stubhook.c $(W95RES) lzwserv.res $(WINLDFLAGS)
# Its version block, modeled on the original's (owner 2026-11-26).
lzwserv.res: lzwserv.rc lzwserv.manifest $(W95RES)
	$(WINDRES) $(if $(W95RES),-DIS3_W95ICONS $(W95SDEF)) lzwserv.rc -O coff -o lzwserv.res

# SHA-256 of the uninstaller set setup32.exe checks before the elevated
# engine copies it into %WINDIR% (security, owner 2026-11-27;
# x86inject.c is3_x86_uninst): the very files `make zip` and the MSI ship
# -- UNINSTX (ISX 2.12's UNINST.EXE, not in the public repo), the
# manifest, the look DLL and its manifest.  A file missing at build time
# gets "" and that launcher never swaps the uninstaller.
uninsthash.h: $(wildcard $(UNINSTX)) UNINST.EXE.manifest $(LOOK)/version.dll $(LOOK)/$(LOOK).manifest
	@{ echo '/* generated by make: SHA-256 of the shipped uninstaller set */'; \
	   for p in "UH_UNINST:$(UNINSTX)" "UH_UNINST_MANIFEST:UNINST.EXE.manifest" \
	            "UH_LOOK_DLL:$(LOOK)/version.dll" "UH_LOOK_MANIFEST:$(LOOK)/$(LOOK).manifest"; do \
	     n=$${p%%:*}; f=$${p#*:}; h=""; \
	     if [ -f "$$f" ]; then h=$$(sha256sum "$$f" | cut -c1-64); fi; \
	     echo "#define $$n \"$$h\""; done; } > $@
	@cat $@

# The setup tool's elevated helpers (security check 2026-12-02) copy the
# uninstaller set into the Windows folder, or start the launcher, only when
# their bytes are these: the set above and this build's setup32.exe.  Built
# with Borland C++ 5 in ../picker after this (not in the repo: generated).
../picker/toolhash.h: setup32.exe uninsthash.h
	@{ echo '/* generated by src32 make win: SHA-256 of the launcher and the uninstaller set */'; \
	   grep '^#define UH_' uninsthash.h; \
	   echo "#define LH_SETUP32 \"$$(sha256sum setup32.exe | cut -c1-64)\""; } > $@
	@cat $@

setup32.exe: $(LAUNCH) uninsthash.h sha256.h launcher.rc setup32.manifest is3x86.dll lzwserv.exe w95icons.h w95icons.rc $(W95ICO) $(W95SND) $(W95CAN) res/SETUP_EXE_7001L.ico
	$(WINDRES) -DIS3_EMBED_X86HOOK $(if $(W95RES),-DIS3_W95ICONS $(W95SDEF)) launcher.rc -O coff -o launcher.res
	$(WINCC) $(WINFLAGS) -mwindows -o $@ $(RT586) $(LAUNCH) launcher.res $(WINLDFLAGS) -lshell32


# The deferred-delete agent as its own program (owner decision 2026-11-17),
# as the original's 16-bit _ISDEL.EXE was; named in lowercase (owner).
# It ships beside setup32.exe;
# without it no deleter runs (owner 2026-11-17: no "-isdel" fallback).
ISDEL = isdelmain.c isdelagent.c privtree.c is3util.c
_isdel.exe: $(ISDEL) isdel.h isdelpriv.h privtree.h is3util.h isdel.rc setup32.manifest
	$(WINDRES) isdel.rc -O coff -o isdel.res
	$(WINCC) $(WINFLAGS) -mwindows -s -o $@ $(RT586W) $(ISDEL) isdel.res $(WINLDFLAGS)

# A 32-bit replacement for the original 16-bit _setup.dll: resource-only,
# same resource IDs.  Rename to _SETUP.DLL to drop it into a package.
_setup32.dll: setupdll.c launcher.rc
	$(WINDRES) -DIS3_RESOURCE_DLL launcher.rc -O coff -o setupdll.res
	$(WINCC) $(WINFLAGS) -shared -o $@ $(RT586) setupdll.c setupdll.res $(WINLDFLAGS)

# The launcher's icons are the originals' own (third-party, so not in the
# public repo).  Rebuilt byte-identically from the user's copies:
# setup.exe -> icon 7001, _setup.dll -> SETUP_ICON1 / SETUP_ICON2.
ORIG   ?= ..
PYTHON ?= python
icons:
	@mkdir -p res .icons
	$(PYTHON) -B ../re/resextract.py $(ORIG)/setup.exe .icons
	$(PYTHON) -B ../re/resextract.py $(ORIG)/_setup.dll .icons
	cp .icons/icon_7001.ico res/SETUP_EXE_7001.ico
	cp .icons/SETUP_ICON1.ico .icons/SETUP_ICON2.ico res/
	rm -rf .icons

# Large sizes of icon 7001 for Explorer's big views (owner 2026-11-17):
# the original 32 px image byte for byte, plus 48 / 64 / 128 / 256 px
# made from it by nearest-neighbor scaling (re/iconscale.py; owner
# 2026-11-17, replacing the first xBR images).  Derived
# from the original, so not in the public repo either (NOTICE).
res/SETUP_EXE_7001L.ico: res/SETUP_EXE_7001.ico ../re/iconscale.py
	$(PYTHON) -B ../re/iconscale.py $< $@

# Windows 95 message-box icons (owner decision 2026-11-14): Microsoft's,
# so, like the icons above, not in the public repo.  w95box.c swaps them
# into the boxes when they are built in, and keeps Windows' own otherwise.
w95icons:
	@test -n "$(W95ICONS)" || { echo "usage: make w95icons W95ICONS=<folder with w98_msg_*.ico and w98_windows.ico>"; exit 1; }
	@mkdir -p res
	cp "$(W95ICONS)/w98_msg_error.ico"       res/MSG_ERROR.ico
	cp "$(W95ICONS)/w98_msg_information.ico" res/MSG_INFORMATION.ico
	cp "$(W95ICONS)/w98_msg_question.ico"    res/MSG_QUESTION.ico
	cp "$(W95ICONS)/w98_msg_warning.ico"     res/MSG_WARNING.ico
	cp "$(W95ICONS)/w98_windows.ico"         res/WINLOGO.ico
	cp "$(W95ICONS)/w2k_forbidden.ico"       res/CANCEL.ico
	# The setup tool's file pickers: Windows 95's own shell icons (SHELL32.DLL
	# 0, 2, 3, 6, 7, 8, 9, 11, 12, 15, 17, 31, 34 = the pack's w95_<n+1>; 29, the
	# shortcut arrow, = w95_30, byte-identical to the owner's SHELL32.DLL 4.00.950's),
	# put over the system image list's (picker/picker.c w95_icons)
	for p in "1 DOC" "3 APP" "4 FOLDER" "7 FLOPPY" "8 REMOVABLE" "9 HDD" \
	         "10 NETDRIVE" "12 CDROM" "13 RAMDISK" "16 MYCOMP" "18 NETHOOD" "32 RECYCLE" \
	         "35 DESKTOP" "30 LINK"; do set -- $$p; cp "$(W95ICONS)/w95_$$1.ico" res/SHL_$$2.ico; done
	# and the column header's resize cursors, from the owner's Windows 95
	# COMCTL32.DLL 4.00.950 (cursor groups 106 / 107; re/pecur.py)
	python ../re/pecur.py "$(W95COMCTL32)" get 106 res/HDR_DIVIDER.cur
	python ../re/pecur.py "$(W95COMCTL32)" get 107 res/HDR_DIVOPEN.cur
	# and its view toolbar (bitmap 124: Up One Level, Create New Folder, List,
	# Details on #C0C0C0), drawn on Browse...'s buttons (picker.c tb_w95)
	$(PYTHON) -I ../re/peico.py "$(W95COMCTL32)" bmp 124 res/W95_VIEW.bmp
	# and (owner 2026-11-28) the file types Windows 95's registry gave SHELL32's
	# own document icons (groups 151-156: .ini / .inf, text, batch, system file,
	# font, TrueType) and EXPLORER.EXE's My Computer (group 100), from the
	# owner's copies in the repo root (re/peico.py; picker.c w95_icons)
	for p in "151 INI" "152 TXT" "153 BAT" "154 SYS" "155 FON" "156 TTF"; do 	    set -- $$p; $(PYTHON) -I ../re/peico.py "$(W95SHELL32)" get $$1 res/SHL_$$2.ico || exit 1; done
	$(PYTHON) -I ../re/peico.py "$(W95EXPLORER)" get 100 res/SHL_EXPLORER.ico
	$(PYTHON) -I ../re/peico.py "$(W95EXCHANGE)" get 12950 res/SHL_MAIL.ico
# Windows 95 sounds (owner decision 2026-11-16): Microsoft's, like the
# icons, so not in the public repo.  Copied from the owner's CHORD.WAV
# and DING.WAV (default: the repo root); w95ui.c plays them in place of
# Windows' own for the same events when they are built in.
w95sounds:
	cp "$(W95SOUNDS)/CHORD.WAV" res/CHORD.wav
	cp "$(W95SOUNDS)/DING.WAV"  res/DING.wav
w95icons.res: w95icons.rc w95icons.h $(W95ICO) $(W95SND) $(W95CAN)
	$(WINDRES) $(W95SDEF) w95icons.rc -O coff -o $@

# Manual drop-in ZIP (owner request 2026-11-13), the alternative to the MSI
# (../msi/README.md) for users who prefer no install, and for Wine.  Text
# files get CRLF for Notepad.
#
# UNINST.EXE (owner decision 2026-11-14): InstallShield Express 2.12's
# unInstaller 2.20.924, unmodified, from UNINSTX (default: the repo-root
# UNINST.EXE, not in the public repo), with UNINST.EXE.manifest beside it.
# The recipe refuses any other version, so a package's own uninst.exe
# cannot slip in.
UNINSTX ?= ../UNINST.EXE
ZIPVER  ?= 1.0.0.0
ZIPNAME  = ../dist/IS3Support-$(ZIPVER)-manual.zip
ZIPBIN   = setup32.exe _isdel.exe
# The setup picker (AfterTheRound 14b, owner 2026-11-27: manual ZIP only),
# built with Borland C++ 5 in ../picker (C:\BC5\BIN\make.exe there), and
# Borland C++ 5's own bwcc32.dll 2.04 beside it (owner: "from the BC++
# folder"; BC5's installer put it in the system folder, BC5RMV.LOG; on
# its redistributable list, DOC\redist.txt).  Any other bwcc32.dll is
# refused.
PICKER  ?= ../picker/is3tool.exe
BWCC32  ?= C:/Windows/SysWOW64/bwcc32.dll
# Owner 2026-12-02: the tool's Convert... (14b h) runs is3conv from a Tools
# folder of the manual ZIP, with its reference files in Tools/reference
# (the converter ZIP's own layout; the converter ZIP stays as it is).
TOOLREF  = ../_INST32I.EX_ ../_setup.lib
# Without TOOL (1.0.0.0): the launcher, _isdel.exe, the uninstaller set and
# the texts only; is3conv stays the converter ZIP's.
ZIPTOOL  = $(if $(TOOL),$(PICKER) $(BWCC32) is3conv.exe IS3CONV.txt $(TOOLREF))
zip: $(ZIPBIN) $(UNINSTX) UNINST.EXE.manifest look MANUAL.txt ../LICENSE.txt ../NOTICE.txt $(ZIPTOOL)
	@od -An -tx1 -v "$(UNINSTX)" | tr -d ' \n' | grep -q bd04effe000001001400020000009c03 || \
	   { echo "$(UNINSTX): not ISX 2.12's unInstaller 2.20.924"; exit 1; }
	$(if $(TOOL),@md5sum "$(BWCC32)" | grep -q '^1fa030cafd8e409e70f3659dd177d86b' || \
	   { echo "$(BWCC32): not Borland C++ 5's bwcc32.dll 2.04"; exit 1; })
	@rm -rf .zip && mkdir -p .zip/$(LOOK) ../dist
	cp $(ZIPBIN) .zip/
	$(if $(TOOL),mkdir -p .zip/Tools/reference && cp is3conv.exe .zip/Tools/ && cp $(TOOLREF) .zip/Tools/reference/ && \
	   sed 's/\r$$//; s/$$/\r/' IS3CONV.txt > .zip/Tools/IS3CONV.txt && \
	   cp "$(PICKER)" .zip/is3tool.exe && cp "$(BWCC32)" .zip/bwcc32.dll)
	cp "$(UNINSTX)" .zip/UNINST.EXE
	cp UNINST.EXE.manifest .zip/UNINST.EXE.manifest
	cp $(LOOK)/version.dll $(LOOK)/$(LOOK).manifest .zip/$(LOOK)/
	for f in MANUAL.txt ../LICENSE.txt ../NOTICE.txt; do \
	   sed 's/\r$$//; s/$$/\r/' "$$f" > .zip/`basename $$f`; done
	rm -f $(ZIPNAME)
	cd .zip && zip -X -9 ../$(ZIPNAME) $(ZIPBIN) $(if $(TOOL),is3tool.exe bwcc32.dll) UNINST.EXE UNINST.EXE.manifest \
	   $(LOOK)/version.dll $(LOOK)/$(LOOK).manifest MANUAL.txt LICENSE.txt NOTICE.txt \
	   $(if $(TOOL),Tools/is3conv.exe Tools/IS3CONV.txt Tools/reference/_INST32I.EX_ Tools/reference/_setup.lib)
	@rm -rf .zip

# Converter ZIP (owner decision 2026-11-13): is3conv and its reference are a
# separate download, in neither the MSI nor the manual ZIP.  The reference
# is the repo root's unmodified v3.00.116 _INST32I.EX_ and _setup.lib (not
# in the public repo), shipped as files in a reference\ subfolder that
# is3conv searches by default -- never built into is3conv.exe (owner).
CONVNAME = ../dist/IS3Conv-$(ZIPVER).zip
CONVREF  = ../_INST32I.EX_ ../_setup.lib
convzip: is3conv.exe $(CONVREF) IS3CONV.txt ../LICENSE.txt ../NOTICE.txt
	@rm -rf .zip && mkdir -p .zip/reference ../dist
	cp $(CONVREF) .zip/reference/
	cp is3conv.exe .zip/
	for f in IS3CONV.txt ../LICENSE.txt ../NOTICE.txt; do \
	   sed 's/\r$$//; s/$$/\r/' "$$f" > .zip/`basename $$f`; done
	rm -f $(CONVNAME)
	cd .zip && zip -X -9 ../$(CONVNAME) is3conv.exe IS3CONV.txt LICENSE.txt NOTICE.txt \
	   reference/_INST32I.EX_ reference/_setup.lib
	@rm -rf .zip

# Compile the Win32-only modules so `make win` fails loudly if they rot.
winmodules: $(WINSRC)
	$(WINCC) $(WINFLAGS) -c $(WINSRC)

# No rm here: outputs are overwritten in place, so `check` works
# even where the build tree is on a read-only-ish or guarded share.
check: is3unpack is3lslib
	@mkdir -p .check
	@./is3unpack $(SAMPLE) .check
	@echo
	@fail=0; for f in .check/*; do \
	   n=`basename $$f`; \
	   if cmp -s "$$f" "$(REF)/$$n"; then echo "  MATCH    $$n"; \
	   else echo "  MISMATCH $$n"; fail=1; fi; \
	 done; \
	 if [ $$fail -eq 0 ]; then echo; echo "all members byte-identical to reference"; \
	 else echo; echo "FAILURES"; exit 1; fi
	@echo
	@./is3lslib ../_setup.lib | tail -3

clean:
	rm -rf is3unpack is3lslib is3unpack.exe is3lslib.exe is3conv.exe \
	       setup32.exe _isdel.exe is3x86.dll lzwserv.exe \
	       UNINST.EXE.manifest uninsthash.h \
	       $(LOOK) _setup32.dll *.o *.res .check .zip

# Pentium gate (owner 2026-11-18: "Pentium-safe", and no SSE of any
# kind): no shipped binary may hold an instruction past the original
# Pentium -- CMOV / FCMOV / FCOMI (Pentium Pro), SYSENTER and FXSAVE
# (Pentium II), MMX (registers and EMMS), any SSE / AVX register, and
# the SSE instructions that use none (PREFETCH*, the fences, MXCSR,
# CLFLUSH, MOVNT*, MASKMOVQ, PSHUFW).  Our code is built
# for i586; this catches what a toolchain's prebuilt runtime brings in
# (rt586.c).
# The shipped binaries (and those setup32.exe embeds).  Not the dev tools
# is3unpack.exe / is3lslib.exe: `make check` builds host versions of
# them under the same names.
CPUBIN = setup32.exe is3x86.dll lzwserv.exe _isdel.exe $(LOOK)/version.dll \
         _setup32.dll is3conv.exe
cpucheck:
	@bad=0; for f in $(CPUBIN); do \
	  if ! $(CROSS)objdump -f $$f 2>/dev/null | grep -q "file format pei-i386"; then \
	    echo "cpucheck: $$f missing or not a 32-bit x86 binary"; bad=1; continue; fi; \
	  n=$$($(CROSS)objdump -d $$f | grep -cE "[[:space:]](cmov[a-z]+|fcmov[a-z]+|f(u)?comip?|prefetch[a-z0-9]*|[slm]fence|ldmxcsr|stmxcsr|fxsave|fxrstor|clflush|movnt[a-z]*|maskmovq|pshufw|emms|sysenter|sysexit)[[:space:]]|%xmm|%ymm|%zmm|%mm[0-7]"); \
	  if [ "$$n" != "0" ]; then echo "cpucheck: $$f has $$n instructions past the Pentium"; bad=1; fi; \
	done; if [ $$bad = 0 ]; then echo "cpucheck: OK, Pentium-safe ($(words $(CPUBIN)) binaries)"; else exit 1; fi

.PHONY: all win winmodules check clean cpucheck icons w95icons w95sounds zip convzip look
