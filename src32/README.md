# InstallShield3 setup launcher -- 32-bit x86 reimplementation

A clean-room replacement for the 16-bit `SETUP.EXE` of InstallShield3
("InstallShield Launcher SE v2.1", 1996), targeting Windows XP and newer.
It drives the package's original 32-bit engine (`INSTALL.EXE`, extracted
from `_INST32I.EX_`) rather than replacing it.

Reverse-engineering notes for everything below: `../re/FINDINGS.md`.

## Building

MinGW-w64, 32-bit. On Linux with the cross toolchain:

    make win

Natively on Windows with MinGW-w64 on PATH:

    make win CROSS=

Targets: `setup32.exe` (the launcher), `is3unpack.exe`, `is3lslib.exe`
(diagnostics), `make check` (regression test), `make clean`.

### Target floor

Two things set the Windows XP floor, and only one is obvious:

    -D_WIN32_WINNT=0x0501 -DWINVER=0x0501        header API surface
    -Wl,--major-subsystem-version,5
    -Wl,--minor-subsystem-version,1               PE subsystem version

The second matters: **XP refuses to load an image whose subsystem version
is newer than itself, and current MinGW-w64 defaults above 5.01.** Omit
it and the binary will not start on XP no matter how correct the code is.

Built output: PE32 GUI, subsystem 5.1, importing only KERNEL32, USER32
and msvcrt. The newest API used anywhere is `GetDiskFreeSpaceExA`
(Win95 OSR2 / NT4).

**XP RTM (SP0) and its CPUs** (owner request 2026-11-14; reviewed from
the import tables, not run on XP -- none here). A third flag set:

    -march=i586 -mtune=generic -D__USE_MINGW_ANSI_STDIO=0   (CPUFLAGS)

This is the permanent, single build (owner 2026-11-14), not an XP
variant: the same binaries serve XP RTM through Windows 11, and no SSE /
SSE2 build exists or is planned (IS3 is light enough that it would gain
nothing).

w64devkit's GCC defaults to `-march=pentium4`: the binaries carried
~470 SSE2 instructions, an illegal-instruction crash on a Pentium MMX /
II / III, K6 or Athlon XP, all within XP's floor (any Pentium, 233
MHz). With i586 our own code has none; mingw's C99 printf (libmingwex,
SSE2) is replaced by msvcrt's (no `%z` / `%ll` / `%hh` used; mingw's
msvcrt-mode `snprintf` / `vsnprintf` still null-terminate).

The toolchain's prebuilt runtime libraries (libmingw32.a, libmingwex.a,
libmsvcrt.a) are built for the Pentium Pro: the members every program
links put CMOV into code that runs at each start (the pseudo-relocation
pass, the PE section helpers, the `_configthreadlocale` and
`_vscprintf` shims, the `main` -> `WinMain` wrapper) and SSE2 into
`__matherr`, so the 11-14 build still stopped at start on a Pentium or
Pentium MMX (found 2026-11-18; that check had looked for SSE only).
`rt586.c` (every binary) and `rt586win.c` (the WinMain programs) stand in
for them, built for i586; every link uses
`-Wl,--disable-runtime-pseudo-reloc`, so the linker refuses a data import
that would need the relocation pass the stand-in leaves out. `make
cpucheck`, run at the end of `make win`, fails when any shipped binary
holds an instruction past the original Pentium: CMOV / FCMOV / FCOMI,
SYSENTER, FXSAVE, any MMX, SSE or AVX register or instruction (the SSE
ones without an SSE register too: PREFETCH*, fences, MXCSR, MOVNT*), or
is missing. All 7 shipped binaries pass (2026-11-18). Not run on a real
Pentium here.

Static imports (setup32.exe, is3x86.dll, lzwserv.exe, is3conv.exe;
2026-11-14) are all in XP RTM: kernel32 incl. `GetModuleHandleExA`,
`GetLongPathNameA`, `VirtualAllocEx`; user32 incl. `GetComboBoxInfo`,
`GetScrollBarInfo`, `GetAncestor`; gdi32, advapi32
(`GetTokenInformation`), shell32 (`ShellExecuteExA`), comctl32
(`InitCommonControls`), msvcrt (classic exports only). Everything newer
is looked up at run time and skipped when absent: `SetDllDirectoryA`
(SP1), `IsWow64Process` (SP2), `SetDefaultDllDirectories` (KB2533623),
the Restart Manager, DWM, win32u, `TokenElevation`. On SP0 / SP1
`harden_dll_search` therefore does nothing (no `SetDllDirectory`, and
SafeDllSearchMode is off by default before SP2); XP has no UAC
boundary for planting to cross, and the full-path loads (rstrtmgr,
uxtheme, dwmapi, is3x86.dll, `_SETUP.DLL`) are unchanged. TLS: the
binaries have a `.tls` directory (mingw's callbacks), which XP ignores
for the `LoadLibrary`-injected is3x86.dll; no code uses compiler TLS
(`__thread`), and libgcc's / w95box's TLS is `TlsAlloc`. Manifests:
`setup32.manifest` is trustInfo asm.v2 only (the XP-safe form; the
Common Controls v6 dependency is gone), `UNINST.EXE.manifest` names
the private assembly `IS3.UninstLook` (see "verproxy" below; whether
XP redirects `version.dll`, a KnownDLL there, is untested). Not verified on SP0: the asm.v2 trustInfo
parse (believed safe on every XP), and everything at run time.

## Modules

| file | role | portable? |
|---|---|---|
| `blast.c` | PKWare DCL implode decompressor (in-memory and streaming) | yes |
| `is3pack.c` | `_INST32I.EX_` engine container | yes |
| `is3lib.c` | `_SETUP*.LIB` / `DATA.*` Z archive | yes |
| `is3util.c` | path join with the original's separator rules | yes |
| `is3err.c` | error taxonomy 101-112 plus 150 | yes |
| `tempdir.c` | temp-directory search (Error 101) | Win32 |
| `platform.c` | platform classify + engine selection | Win32 |
| `setupini.c` | `setup.ini` reader | Win32 |
| `setupres.c` | package `_SETUP.DLL` resources (dialog 7500, icon, string 7111) | Win32 |
| `handoff.c` | the three files the engine reads | Win32 |
| `statusdlg.c` | bootstrap dialog 7500 | Win32 |
| `gauge.c` | `ISBarCls` progress gauge | Win32 |
| `bgbitmap.c` | `SETUP.BMP` / `SETUP16.BMP` background window | Win32 |
| `isdel.c` | launcher side of `_ISDEL`: `_delis43.ini` writer, starts `_isdel.exe`, stale-folder sweep | Win32 |
| `isdelagent.c` | the `_ISDEL` agent itself, in `_isdel.exe` only (`isdelmain.c`) | Win32 |
| `w95ui.c` | Windows 95 sounds, "(None)" cursors, no cursor shadow in setup's processes (2026-11-17) | Win32 |
| `tbar.c` | Windows 7+ taskbar progress and the About thumbnail button for the engine (2026-11-17) | Win32 |
| `isdelmain.c` | `_isdel.exe`'s WinMain (standalone agent, 2026-11-17) | Win32 |
| `mainwnd.c` | hidden main window, launcher side of the deleter protocol | Win32 |
| `main.c` | orchestration | Win32 |
| `lzwserv.c` | `lzwserv.exe`, 32-bit stand-in for the engine's 16-bit `LZWSERV.EXE` (disk-spanning server), embedded as RCDATA 7901 | Win32 |
| `dclimp.c` | PKWare DCL implode compressor (is3conv) | yes |
| `is3libw.c` | Z archive writer (is3conv) | yes |
| `ne2pe.c` | NE resource DLL -> PE resource DLL (is3conv) | yes |
| `is3conv.c` | Path B offline converter | Win32 |

The portable modules build and are tested with the host compiler, which
is what `make check` exercises.

## The handoff (why this is not a command-line port)

**The engine receives no arguments.** It is started by path alone and
reads its configuration from files:

    <tempdir>\_INS0432.INI    [CommandLine] CmdLine=<switch string>
    %WINDIR%\_iserr31.ini     [DbgAltPath]  AltPath=<path>
    %WINDIR%\_isenv31.ini     raw environment block, NOT an INI file

The `_INS0432` stem pairs with the extracted engine `_INS0432._MP`: the
engine reads its command line from a file named after itself, in its own
directory. A port that builds a correct argv and passes it would start an
engine that sees no configuration at all.

`_isenv31.ini` is raw bytes despite the extension -- a NUL-separated,
double-NUL-terminated environment block. Writing it with
`WritePrivateProfileString` produces something the engine cannot parse.

## Deliberate deviations

- **Animated icon frames: only the package's are destroyed.** The
  original `DestroyIcon`s every frame at `WM_DESTROY`; on Win32 a shared
  `LoadIcon` icon (SETUP.EXE's own 7001) must not be, so only the ones
  built from the package's `_SETUP.DLL` are. Not observable.

- **2-second spin removed.** The original busy-waits on `GetTickCount`
  before showing a launch failure, so the dead child releases its files.
  Replaced with `WaitForSingleObject` on the real process handle.
- **`_setup.dll` is read as data, never loaded.** It is a 16-bit NE DLL;
  a 32-bit process cannot `LoadLibrary` it. Its DIALOG 7500, icon 7001
  and strings are converted in memory instead (`setupres.c`, `ne2pe.c`;
  see "DIALOG 7500 text" below), so the package's own are used, as in the
  original. Error 103 still fires if the file is absent, since a package
  missing it is malformed.
- **Support library checked before exec.** The original lets the engine
  discover a 16-bit `_ISRES.DLL` and raise its own dialog after the UI
  has appeared. This checks first and refuses with Error 150.
- **`GetDiskFreeSpaceEx` replaces INT 21h/36h**, lifting the original's
  silent 2 GB blindness.
- **Error 150 added** for "only a 16-bit engine/library is available",
  outside the original's 101-112 range so logs stay unambiguous.
- **Bootstrap dialog lifetime.** Like the original, DIALOG 7500 stays up
  until the engine broadcasts `LOGO_MSG_LOGOCLOSE_30` (2 s minimum, 120 s
  fail-safe), and `-cx` is passed only when the dialog exists. Two
  deviations: the 2 s minimum is enforced with a timer instead of the
  original's busy-wait inside the broadcast handler (which would stall
  the engine), and the dialog also closes if the engine process exits.
- **`_ISDEL.EXE` is the port's own 32-bit `_isdel.exe`** (`isdel.c` +
  `isdelmain.c`, a standalone program since 2026-11-17, owner), a
  faithful Win32 port of the agent started under the original's gate
  (`<package>\<IsdelName>` exists, no live deleter); the package's own
  is 16-bit and cannot run on 64-bit Windows. The launcher starts it
  from its own folder only, by full path (never the package's or one
  on a search path); when it is missing or will not start, no deleter
  runs, as with no `_ISDEL.EXE` in the original, and the next setup's
  sweep removes the set (`re/isdelstart_test.c`; the `setup32.exe -isdel`
  fallback was removed 2026-11-17, owner: "stay faithful"). No icon, as the original. Kept as in the original: the protocol,
  the 3 s timer, the 90 s DELENABLE hold, and the `[0x2C]` latch quirk.
  Changed: one-instance check by `FindWindow`; Win32 file calls instead
  of `OpenFile` (no 128-char limit); DELDONE via `SendMessageTimeout`;
  started also for a package with no `_ISDEL.EXE` when the set is in a
  private folder (2026-11-16: those folders would pile up otherwise).
- **Broadcasts use `SendMessageTimeout(SMTO_ABORTIFHUNG)`** everywhere,
  so a hung top-level window cannot hang the launcher or the agent.
- **No waiting on other programs' silent windows** (`ddecli.c`,
  `x86redir.c` `send_any`; owner 2026-11-15, ShadowPlay stall: "make
  sure the fix can apply to any other apps"). The engines and
  `UNINST.EXE` reach Program Manager through DDEML, one `DdeConnect` per
  command, which asks every top-level window and waits 15 s or more when
  any window of another process does not answer. A module whose DDEML
  imports are all among the ten every IS3 engine imports gets ddecli's
  client instead: the same DDE messages, sent to one window at a time
  (250 ms, `SMTO_ABORTIFHUNG`), silent windows remembered and skipped,
  a 2 s second chance for them when no server answered; synchronous
  EXECUTE / REQUEST / POKE. The engine's and script DLLs' `SendMessageA`
  to one window of another process waits at most 5 s. Harness
  `re/ddecli_test.c` 18/18 (stock: 30 s first connect, the send stuck).
  Vista and later only (`g_nt6`; owner: XP never stalls): on XP the
  engine keeps Windows' own DDEML and plain `SendMessage`.
  Not field-tested.
- **`Program Files (x86)` default** (owner request, 2026-11-12; first as
  one of two launchers). `setup32.exe` is for packages of 32-bit
  programs: on 64-bit Windows it injects
  `is3x86.dll` (`x86redir.c`, embedded, written to the temp dir) into
  the engine, which rewrites `C:\Program Files` to
  `C:\Program Files (x86)` in the engine's dialog text, so the default
  destination is the (x86) folder. The dialog often only displays the
  default, so it is also rewritten where the script gets it: a
  `SETUP.INI` value read by a script builtin (Rugrats, 2026-11-12) and,
  since 2026-11-13, an `lstrcpyA` copy made by a script builtin whose
  source starts with the 64-bit Program Files (compiled-in literals:
  Reading Blaster, Full Tilt, the AT&T and Acrobat add-ons; harness
  `re/hkcpy_test.c` 11/11; field-tested 2026-11-13 on Reading Blaster). (A second launcher without the hook,
  `setup32x64.exe`, for packages of x64 programs, was removed: owner
  decision 2026-11-13.)
- **Script version lie and DirectX stub** (`x86redir.c`, owner request
  2026-11-12, HANDOFF item 8). `setup32.exe` now injects `is3x86.dll`
  on every Windows, not only WOW64 (the Program Files rewrite still
  switches on only under WOW64). `GetVersion` / `GetVersionExA` report
  NT 4.0 (4.0.1381, platform NT) only when called from a script
  builtin: a caller frame returns to one of the interpreter's
  builtin-dispatch sites, found by byte pattern in the engine image.
  Engine-internal calls and every loaded DLL see the real OS. Any
  `LoadLibrary("dsetup.dll")` gets `is3x86.dll` itself, whose
  `DirectXSetup`/`DirectXSetupA` return success without installing
  anything (1995 DirectX setup DLLs thunk to 16-bit code and cannot
  load on Windows 11).
- **Uninstaller substitution** (`x86redir.c`, owner request 2026-11-12,
  HANDOFF item 9; ISX 2.12's `UNINST.EXE` since 2026-11-14, before that
  IS5's `IsUninst.exe`). If `UNINST.EXE` sits beside `setup32.exe`, the
  launcher names it in `IS3_X86_UNINST`, and the engine's reads of the
  package's own `uninst.exe` (exists test, version compare, copy) get
  that file, so the engine installs it as `%WINDIR%\uninst.exe` with the
  uninstall entry unchanged. Writes, `%WINDIR%\uninst.exe` itself and
  packages without a `uninst.exe` are untouched. ISX's unInstaller is
  2.20.924, older than IS5 5.51 and than some packages' own, and the
  engine keeps an installed copy that is newer: when the stand-in is
  exactly 2.20.924.0, its version reads as 0x7FFF7FFF to the engine's
  compare (the copied file keeps its true version), so it always takes
  over; any other file beside the launcher (Method 1: the package's own)
  reads as itself. When the engine creates `%WINDIR%\unin*.exe`
  (v104 `CreateFileA`, v061 `OpenFile OF_CREATE`), `UNINST.EXE.manifest`
  is copied beside it under the same name + `.manifest`
  (`uninst_manifest`), after the `IS3.UninstLook` folder
  (`uninst_look`); if the folder cannot be copied, the manifest is
  written without its `<dependency>` block (`uninst_manifest_copy`), so
  the uninstaller still starts. `make win` writes `UNINST.EXE.manifest`
  from `uninst.manifest` (requireAdministrator + `IS3.UninstLook`).
  Harness: `re/hkredir_test.c` 15/15 (takeover; Method 1 without); the
  copies write to `%WINDIR%` and are not harness-tested.
- **Quoted unInstaller log** (`x86redir.c` `uninst_quote`, owner
  2026-11-16, AT&T WorldNet). The unInstaller cuts an unquoted `-f` path
  at the first space; engines (their abort rollback) and scripts (CD32)
  start it as `uninst.exe -a -f<log>`. When the engine image starts a
  program named `uninst.exe` (WinExec, CreateProcessA), an unquoted `-f`
  path with blanks that names an existing file, followed by the end or
  another switch, gets quotes; anything else is unchanged. Harness:
  `re/uquote_test.c` 8/8 (stock: 4 FAIL).
- **verproxy** (`verproxy.c`, `verproxy.def`, `IS3.UninstLook.manifest`;
  owner decision 2026-11-15): the uninstaller's Windows 95 look.
  `UNINST.EXE` (unmodified) imports one non-KnownDLL, `VERSION.dll`; its
  manifest names the private assembly `IS3.UninstLook` (folder beside
  the exe: `IS3.UninstLook.manifest` with `<file name="version.dll"/>`,
  and `version.dll`), so activation-context redirection loads our
  `version.dll` in that process only (never a loose `version.dll` in
  `%WINDIR%`). It is `x86redir.c` + `w95box.c` built with
  `IS3_THEME_ONLY`: the engine's window treatment (`theme_wrap`,
  highlight / scroll-bar patches) and none of the engine hooks. All 17
  `version.dll` exports are forwarded by one-jump thunks to the System32
  DLL loaded by full path (system DLLs' imports bind here too). The exe's
  imports are patched again from a user APC (`theme_after_loader`):
  current loaders fill the exe's table after DLL initialisers run.
  Measured on Windows 11: `optional="yes"` on the dependency makes
  Windows skip the assembly, and a missing required one stops the start
  (error 14001), hence the manifest fallback above. Harness:
  `re/uninstlook_test.c` (`ulook.exe`: not named *uninst*, installer
  detection) 9/9 x2: real `UNINST.EXE`, proxy + System32 `version.dll`
  loaded, no comctl v6, its "Confirm File Deletion" box #C0C0C0 with a
  navy caption; without the folder (fallback manifest) it starts
  unstyled. Not field-tested (an actual uninstall, elevated, from Apps).
- **Program-folder fix** (`grpfix.c` in `is3x86.dll`, owner decision
  2026-11-12). Program folders the install creates are recorded in
  `%WINDIR%\_is3grp.ini`; when an uninstall script deletes a folder
  that does not exist (Reading Blaster 9-12 on NT), the recorded folder
  of that name, or else the one Programs subfolder of that name holding
  only this package's shortcuts, is removed instead. The script still
  gets the real result. Harness `re/grpfix_test.c`.
- **Windows 95 shell folders** (`w95dirs.c` in `is3x86.dll`, owner request
  2026-11-12). The engine's file calls on `<WINDIR>\Desktop`,
  `<WINDIR>\Start Menu` and `<drive>\My Documents` go to the All Users
  desktop, Start menu and documents. Harness `re/w95dirs_test.c`.
- **Disk-meters panel gray** (`x86redir.c`, owner request 2026-11-13,
  cosmetic deviation). The engine's panel of three vertical bars (files,
  disk transfer, free space with the "Low" sign) is the engine class
  `FWinWindowNm` (the panel, with separators and icons) holding one
  `VBarClassName` child per bar, both registered with the system
  button-face color; the icons carry the Windows 95 gray `#C0C0C0` as
  background, so on today's near-white face they sat in gray boxes. The
  engine's `RegisterClassA` of either class, with exactly that brush,
  gets a `#C0C0C0` brush instead. Same classes in every engine seen
  (2.20.908-3.00.116). Harness `re/hkvbar_test.c` 7/7; field-tested
  2026-11-13 (Nicktoons Nick Tunes: whole panel gray, icons blend in).
  The panel appears only where the script enables it (Rugrats does not);
  elsewhere the hook never fires.
- **"Setup" status window, Windows 95 look** (`x86redir.c`, owner
  request 2026-11-13, cosmetic deviation). The small captioned progress
  window some scripts show (`_ISRES.DLL` DIALOG 10303 / 10313: a child
  dialog with statics 1400 / 1450, gauge 1500, Cancel) gets a navy
  `#000080` square-cornered title bar with white system-caption-font text
  and a `#C0C0C0` face for the dialog and its statics. The captionless
  variants (10301 / 10302 / 10311 / 10312, `WS_CHILD | DS_SETFONT`) get
  the gray face only. `WM_CTLCOLORBTN` gets the gray too, so the themed
  Cancel button's corners match (it fills them with that brush).
  Recognized after creation in the `CreateDialog*ParamA` theme wrappers
  (WS_CHILD + controls 1400, 1450, 1500) and subclassed
  (`WM_CTLCOLORDLG` / `WM_CTLCOLORSTATIC`; caption repainted after
  `WM_NCPAINT` / `WM_NCACTIVATE` / `WM_SETTEXT`). These dialogs are also
  created outside the visual-styles activation context (owner, same day:
  "ignore the manifest"), recognized beforehand from the template
  (`tmpl_is_status`, DLGTEMPLATE or DLGTEMPLATEEX), so their Cancel button
  and texts are the classic user32 controls; 10302 / 10312 have no
  Cancel. The gauge is left alone. Field-tested 2026-11-13 with the
  themed Cancel (both variants: gray face, clean corners); the unthemed
  build is not field-tested.
- **Wizard dialogs, Windows 95 look** (`x86redir.c`, owner decision
  2026-11-13, cosmetic deviation; reverses the visual styles for these
  dialogs only). Every top-level dialog of the default dialog class
  created through the `CreateDialog*` / `DialogBox*` wrappers -- the
  `_ISRES.DLL` wizard pages, 10300 "Exit Setup", the disk, disk-space,
  read-only and folder prompts, a package's `_ISUSER.DLL` pages -- is
  built outside the visual-styles context (classic user32 controls), and
  its dialog procedure is wrapped (`grey_dlgproc`): when the engine's
  procedure returns no brush for `WM_CTLCOLORDLG` / `STATIC` / `BTN`, it
  gets `#C0C0C0`. Left alone: dialogs from the engine image itself (its
  "About InstallShield", DIALOG 10106), custom-class dialogs (BWCC's
  `BorDlg`, its own runtime), procedures that color themselves,
  `MessageBoxA` and Explorer-style file pickers (still themed), and the DWM title
  bars. Under High Contrast (`SPI_GETHIGHCONTRAST`) none of the gray is
  applied: not the wizard, the status windows or the disk-meters panel.
  First field run (owner, Barbie, 2026-11-13): gray dialog, but the
  classic buttons kept today's near-white face and the bitmap sat in a
  near-white frame. So: push buttons in these dialogs and the status
  windows are subclassed and drawn the Windows 95 way (`btn_proc`:
  `#C0C0C0` face, white / black and `#C0C0C0` / `#808080` raised edge,
  pushed and default frames, dotted focus, embossed disabled text; user32
  still handles input and is redrawn over after its direct state
  paints), and the engine image's `GetSysColor(COLOR_BTNFACE)` answers
  `#C0C0C0` (its bitmap control fills around the bitmap with it, 3.00.117
  `0x4528FD`; other colors and callers untouched). Harness
  `re/hkstat_test.c` 36/36 (with the real `_sys1` `_isres.dll` as second
  argument: 10300 / 10103 / 10205 / 12029 gray with classic buttons, the
  six status dialogs grayed and unthemed; About, custom class and
  self-coloring procedure untouched; modal path; button pixels; engine
  `GetSysColor`). Field-tested 2026-11-13 on Barbie Print'n Play
  (Destination page, Exit Setup, captionless status window: gray faces,
  Windows 95 buttons, bitmap frame gray, title bars unchanged). High
  Contrast path untested.
  Old-style file dialogs too (owner, same day): IS3's "Choose Directory"
  is `GetOpenFileNameA` with `_ISRES.DLL` DIALOG 10500 as an old-style
  template, built by comdlg32 past the dialog wrappers. A non-Explorer
  `GetOpenFileNameA` / `GetSaveFileNameA` (`ofn_call`) runs without the
  visual-styles context, with a hook procedure (`grey_ofnhook`: the
  engine's own hook wrapped, or ours alone) that answers the color
  messages `#C0C0C0` and hands the push buttons to `btn_proc`; the
  caller's hook flag and `lpfnHook` are restored. Harness
  `re/hkofn_test.c` 11/11 with the real `_isres.dll` (with and without
  an engine hook; offscreen render: gray face, Windows 95 buttons, white
  Path box and Directories list). Not field-tested.
  Then (owner, same day): Windows 95 frames, edges, scroll bars and combo
  buttons in all of these. user32 draws them from today's system colors,
  so after it has drawn them they are drawn again: the frame of a
  captionless gray dialog (`dlgw_proc`; 12012 "Setup is checking..." had
  a near-white band) and of the status windows; the sunken edge
  (`WS_EX_CLIENTEDGE`), window scroll bars (`GetScrollBarInfo`: raised
  arrows and thumb, white / `#C0C0C0` dithered track, pressed and
  disabled states) and size box of every control that has them
  (`ctl_proc`, also a combo's drop-down list); a combo's drop button and
  edge (`cmb_proc`). Controls are handed over at `WM_INITDIALOG` and again
  the first time they ask for their colors, which catches comdlg32's
  "Network..." button (added after init). Harnesses `re/hkstat_test.c`
  40/40 (12012 frame pixels, 12029 license scroll bar pixels, 12030 / 12007 text boxes with both bars and the corner) and
  `re/hkofn_test.c` 15/15 (Network..., list and combo); offscreen renders
  of 12012, 12029, 12030, 12007 and 10500 match Windows 95. Not field-tested.
  Then (owner, same day): the navy title bar on every captioned child
  window the engine creates with `CreateWindowExA` (the MDI-style
  `ISTWinCls`: WS_CHILD | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME |
  min/max boxes, 3.00.117 `0x46E958`; any other of that shape). user32
  draws a child's caption itself (top-level windows get DWM's and stay as
  they are), so `cap_proc` draws it again: Windows 95 frame, navy bar,
  small icon, white title, and raised gray caption buttons with black
  glyphs (close, minimize, maximize / restore; pressed and disabled
  states; rectangles from `WM_GETTITLEBARINFOEX`, XP metrics otherwise).
  The status window's caption uses the same painter. Harness
  `re/hkstat_test.c` 44/44 (hooked, navy pixel, frame pixels; uncaptioned
  child and top-level window untouched); offscreen render matches
  Windows 95. Not field-tested.
  Field report (owner, same day): in Browse, the Directories scroll bar
  turned back into the themed one under the mouse -- uxtheme animates the
  hover from its own timers, past any repaint (`re/hkofn_test.c` read the
  fade colors `#E7E7E7` / `#EAEAEA`). Controls with scroll bars, the
  status windows and captioned child windows now have their theme
  switched off (`untheme`: `SetWindowTheme(h, L"", L"")`, loaded from
  uxtheme on demand). This is the port's one wide-string call, by owner
  approval 2026-11-13 (two empty constants, no text handling); CLAUDE.md's
  no-wide-API rule otherwise stands. hkofn 17/17 incl. the hover check.
  Field report (owner, Barbie's Browse, same day): the track turned
  white while scrolling and the arrows had no pressed state. A click on
  a scroll bar runs user32's modal tracking loop, which paints the bar
  classic from today's colors (white / `#F0F0F0` track) and reports no
  pressed part, so no after-message repaint could fix it. `ctl_proc` now
  takes `WM_NCLBUTTONDOWN` / `DBLCLK` on `HTVSCROLL` / `HTHSCROLL` and
  runs the loop itself (`sb_track`): the same `WM_V/HSCROLL` codes
  (line, page, `SB_THUMBTRACK` on moves, `SB_THUMBPOSITION` on release,
  `SB_ENDSCROLL`), 200 ms / 50 ms repeat and the snap-back distance as in
  Wine, page repeat stopping when the thumb reaches the mouse, Esc
  cancels; `sb_draw` draws the pressed arrow, the held track part and
  the dragged thumb from that state. The held track part is the dither
  inverted, black / `#3F3F3F`, as user32's `InvertRect` gave on Windows
  95 (Wine: `NOTPATCOPY`). Not used under High Contrast. Held thumb
  (owner, same day: "the light gray press-down state ... on the
  scrollbar's scroll"): drawn pushed like a held arrow, flat `#C0C0C0`
  with one `#808080` frame, raised again on release; hkofn checks both
  (51/51). Second field
  report (same day): the Drives drop-down still went white, because the
  first version left `ComboLBox` to user32; it now takes the same loop
  (the dropped list hands the click to itself as `WM_NCLBUTTONDOWN`) and
  keeps the capture it already held, so the list stays open. Harnesses:
  hkofn 35/35 (held arrow, track dither while scrolling, held page,
  thumb drag scrolls the list, release; Drives drop-down shortened to
  need a scroll bar: pressed arrow, gray track, scrolled and still open;
  with the old `ComboLBox` exclusion the pressed-arrow checks fail),
  hkstat 46/46 (license edit follows a thumb drag and an arrow click).
  Not field-tested.
- **Windows 95 selection highlight** (`x86redir.c` `hl_*`, owner request
  2026-11-13, "Win95 blue across the board"). In the gray windows the
  selection of list boxes, edits, combo lists and comdlg32's Drives /
  Directories lists is navy `#000080` behind white, not today's
  `#0078D7`. Five routes, all found by harness, none of them a global
  setting:
  - user32's GDI32 imports `SetBkColor` / `SetTextColor` (a list row's
    text cell) and `PatBlt` / `PolyPatBlt` (the rest of the row, filled
    with the system highlight brush): swapped when `WindowFromDC`'s window
    or one above it carries a Windows 95 painter's property;
  - comdlg32's same imports, for its owner-drawn lists;
  - gdi32full's `USER32!GetSysColor` import: edit text and selection are
    drawn by the LPK edit callbacks (`EditDrawText`), now in gdi32full,
    with its internal `SetBkColor`, so no user32 import ever sees them;
    it answers navy / white while `ctl_proc` runs a gray control's own
    procedure (`g_hl_ctl`, same thread);
  - comdlg32's `GetSysColor` import gets the same answer, also for the
    whole gray old-style file dialog call (`g_hl_ofn`): comdlg32 maps its
    folder / drive bitmaps' background to the highlight at set-up;
  - the engine image's `GetSysColor` (already hooked for `COLOR_BTNFACE`)
    answers navy / white for its own painting.
  The focus rectangle stays the XOR dots, so on navy it is Windows 95's
  dotted light yellow. Nothing changes under High Contrast or outside
  the gray windows. Harnesses: hkofn 45/45 (Directories and Drives
  selections navy, no `#0078D7`, also as painted by a click, button
  down and up, and after a double-click opens a folder; selected rows
  hold only navy, white, black, `#FFFF7F` focus dots and the 16-color
  folder's yellow / grays; also the list painted into a memory DC),
  hkstat 50/50 (license edit selection;
  a template list box in a gray dialog navy; the same list box in the
  engine's About box keeps today's highlight). Not field-tested.
  Field report (same day): fast scrolling flashed the highlight
  `#0078D7`. A scrolling list box paints its rows into a memory DC,
  which has no window, so the per-DC gray test said no; `hl_grey_dc` now
  also says yes while a gray control's own procedure is running on this
  thread (`g_hl_ctl`). Harness: `WM_PRINTCLIENT` into a memory DC was all
  `#0078D7` before, navy after (plain list box and comdlg32 list).
- **Windows 95 system colors for user32's own painting in the gray
  windows; no kernel-drawn scroll bars** (`x86redir.c` `c95_map`,
  `sb_Nt*`, `ctl_proc` `WM_NCPAINT`; owner recording 2026-11-13: the
  Directories bar flashed light while scrolling fast). win32k draws a
  window's scroll bar from today's system colors on every scroll, before
  any repaint of ours. For gray controls the kernel is now asked not to
  redraw (user32's win32u imports `NtUserSetScrollInfo` /
  `NtUserShowScrollBar` / `NtUserEnableScrollBar` wrapped; none before
  Windows 10) and their whole non-client area is painted by
  `ctl_nc_draw`; user32's own GDI painting there maps today's 3D colors
  to Windows 95's. Harness: hkofn's screen watcher saw no light frame on
  the bar during fast keyboard scrolling (6 runs). Not field-tested.
- **Focus rectangles and shortcut underlines always shown** (`x86redir.c`
  `cues_hide`, owner decision 2026-11-13). Windows 95 always drew them;
  since Windows 2000 a dialog hides both until a key is pressed. The gray
  dialogs and the old-style file dialog decline the hide requests
  (`WM_CHANGEUISTATE` UIS_INITIALIZE / UIS_SET with UISF_HIDEFOCUS /
  UISF_HIDEACCEL), and the Windows 95 push buttons always draw both.
  Other windows, and everything under High Contrast, keep Windows'
  behavior. Harnesses: hkofn / hkstat check `WM_QUERYUISTATE` (0 in gray
  dialogs, unchanged in the engine-About case). Not field-tested.
- **Security hardening** (`main.c`, `holders.c`, `statusdlg.c`,
  `isdel.c`, `x86redir.c`; owner request 2026-11-14). The launcher runs
  elevated, often from a download or CD folder:
  - DLL search: System32 only, set first thing (`harden_dll_search`:
    `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32)`, else
    `SetDllDirectory("")`); `rstrtmgr.dll`, and in `is3x86.dll`
    `uxtheme.dll` / `dwmapi.dll`, by full system path. Static imports are
    KnownDLLs only: comctl32 (not one) is loaded by full system path
    after the hardening (security review 2026-11-27; a static import was
    looked up beside setup32.exe before `main`).
  - Extraction: into a fresh private folder `_is3XXXXXXXX`
    (`make_private_dir`: CreateDirectory must create it; elevated, a
    protected DACL admits only SYSTEM and Administrators), removed when
    empty (`cleanup_failed`, the deleter agent). Deviation: the original
    writes fixed names straight into %TEMP%. Elevated, the base is
    `%WINDIR%\Temp` and the run stops (Error 101) without a private
    folder (2026-11-27: in the user's own %TEMP% an unelevated program
    could rename the admin-only folder away and plant a junction, or
    force the fixed-name fallback); unelevated (XP, UAC off) the
    original's temp choice. Leftovers (killed runs) are removed at the
    next start (`is3_isdel_sweep_stale`: `_is3` + 8 hex digits, >= 10 min
    old, plain files only, none in use; the folder pinned by a handle,
    no junction followed, elevated only admin-owned ones; elevated, the
    old %TEMP% base is swept too; `re/sweep_test.c`).
  - Package member names must be bare file names (`safe_leaf`).
  - DIALOG 7500's `%P` text is substituted literally, not used as a
    `wsprintf` format (`apply_publisher`).
  - Security review 2026-11-27 (engine, `is3x86.dll`; uninstaller look
    DLL from the same sources): `bwcc32.dll` from the system folder only;
    Start-menu folder removals (`grpfix.c`) pin each folder by handle and
    check its real path (no junction or renamed parent followed); the
    shut-down rollback deletes only the very objects the engine made
    (volume serial + file index, through a handle), delay-deleting at the
    next start only under Windows / Program Files; the engine's and
    UNINST.EXE's own DeleteFileA / RemoveDirectoryA pin the parent folder
    and refuse a path through a junction an unelevated user made (Windows'
    own, admin-owned ones pass; `sd_begin`, `re/sdguard_test.c` 7/7,
    unguarded 3 FAIL); the thumbnail size
    asked through UIPI is capped; the taskbar's MSAA objects only from
    the shell's process; bounds in subtraction form in the `_SETUP.LIB`,
    NE and LZWSERV readers. Picker: DLL search hardened at start.
  - The uninstaller set (owner 2026-11-27): before the elevated engine
    copies UNINST.EXE, its manifest and IS3.UninstLook into %WINDIR%, the
    launcher holds the four files open sharing read only for the whole
    run (no change, rename or replacement of them or a folder above),
    refuses links and junctions, and checks each SHA-256 against
    `uninsthash.h`, which `make` writes from the very files it ships
    (`sha256.c`, `x86inject.c` `is3_x86_uninst`); any mismatch: no swap,
    the package's own uninstaller, as the original. is3x86.dll's
    redirected opens of the set share read (`hook_CreateFileA` /
    `hook_OpenFile`). `re/uhash_test.c` (accepted, held, tampered,
    missing, junction, released, still copied).
  Harnesses `re/sec_test.c` (the ACL check runs only when elevated),
  `re/secfix_test.c` (the 2026-11-27 fixes under attack: 11/11, the
  v1.0.0.0 tag 6 FAIL).
- **No compositor fade on the gray dialogs** (`x86redir.c` `no_fade`,
  2026-11-13). Windows 95 showed and removed dialogs at once; Windows
  11's compositor fades top-level windows in and out over ~130 ms, which
  blends the navy selection toward the background (the owner's "light
  blue flicker" on opening / closing Choose Directory, found in a screen
  recording). Gray top-level dialogs (wizard dialogs, old-style file
  dialogs) get `DWMWA_TRANSITIONS_FORCEDISABLED` at `WM_INITDIALOG`, before
  they are shown: a per-window attribute, not a system setting; dwmapi
  is loaded on demand (absent on XP). Other windows keep their
  animations. Harnesses: hkstat (a selected-row pixel over a white
  backdrop: 2 colors appearing and disappearing, ~20-36 with the fade;
  the engine-About dialog keeps its fade), hkofn (Choose Folder closes
  in one step). Not field-tested.
- **Launcher DIALOG 7500, Windows 95 face** (`statusdlg.c`, `gauge.c`,
  owner request 2026-11-13, cosmetic deviation). The bootstrap dialog
  answers `WM_CTLCOLORDLG` / `STATIC` / `BTN` with `#C0C0C0`, and the
  gauge's sunken edge uses face `#C0C0C0` and shadow `#808080`
  (`is3_w95_face` / `is3_w95_shadow`) instead of today's system colors;
  the title bar is DWM's and stays; High Contrast keeps the system colors.
  The launcher's error boxes (`MessageBoxA`) kept the visual styles
  (owner, same day) until 2026-11-14 (next entry).
  Harness `re/bootw95_test.c` 5/5 (shown from the repo-root original
  `_setup.dll`; render checked). Not field-tested.
- **The Windows 95 look, traced from Windows 95's own `USER.EXE`**
  (2026-11-15; `re/FINDINGS.md` "Windows 95 USER.EXE"; harness
  `re/w95user_test.c` 32/32): caption buttons BF_SOFT with Marlett glyphs,
  the caption icon / title positions and USER.EXE's icon rule, 18 px
  hit-test slices, tool-window captions, push-button frames / text /
  focus, the message-box template in dialog units, popup-menu metrics,
  and no window-menu glyphs. Kept apart from USER.EXE, deliberately: the
  captioned child's 19 + 1 caption rows (owner's screenshot), 3DLIGHT
  #C0C0C0 (USER.EXE's built-in default is #DFDFDF), message boxes wrapped
  for an 800 px screen (owner) and placed where user32 puts them.
- **Message boxes and About, Windows 95 look; no visual styles at all**
  (`w95box.c`, `x86redir.c`, `main.c`, `lzwserv.c`; owner decision
  2026-11-14, cosmetic deviation). Since later that day also the
  Windows 95 layout (`mb_relayout`; since 2026-11-15 USER.EXE's own:
  icon at 7, 7 DLU, text 10 DLU after it, buttons 14 DLU high, 7 DLU
  from the bottom, the box 38 DLU taller than the text), MS Sans Serif 8,
  the Windows 95 icons when built in (`make w95icons`), and the Windows
  95 title bar and frame.
- **Windows 95 title bars and frames on top-level windows** (`w95box.c`
  `w95_frame_hook`, owner decision 2026-11-14, cosmetic deviation):
  message boxes, the gray wizard dialogs and prompts, the old-style
  picker, the engine's captioned top-level windows (a windowed setup
  background) and the launcher's DIALOG 7500. DWM's non-client
  rendering is turned off for the window, which is unthemed (the
  project's one wide call, `w95_untheme`, lives here now) and gets
  square corners; its client size is kept; the border, the navy
  (inactive gray) caption, the bold MS Sans Serif 8 title and the
  caption buttons are painted after every non-client update. Since the
  second version the non-client area is the port's own: Windows 95
  sizes (WM_NCCALCSIZE: 3 px border, 18 px caption, 16x14 buttons), its
  own hit-testing, one off-screen blit per paint (no flicker; user32
  is kept from painting the caption first), and the held caption
  button tracked here. `re/frame_test.c`. Replaces the engine visual styles of
  2026-11-12 (`theme.manifest` as RT_MANIFEST 7902 in is3x86.dll: a
  Common Controls v6 activation context around the engine's
  window-creating calls; first opt-in as `-is3theme`), which are gone
  with `theme.manifest`, `x86redir.rc` and `re/theme_test.c`, and the
  Common Controls v6 dependency in `setup32.manifest`. Now:
  - **Message boxes.** user32 builds a message box itself, past every
    dialog wrapper, and since Vista paints its text on a white panel
    above a gray button strip, with or without visual styles (owner:
    Windows 7's classic theme too; only High Contrast drops it; the
    harness read `#FFFFFF` in all four client corners unhooked).
    `w95_message_box` sets a thread-local `WH_CBT` hook for the length
    of the call, catches the top-level `#32770` with the caller's
    caption (any, for a NULL caption) at `HCBT_CREATEWND`, unhooks at
    once and subclasses it: background and `WM_PAINT` filled
    `#C0C0C0` (the panel), `WM_CTLCOLORDLG` / `STATIC` / `BTN` gray
    (text and icon statics), push buttons Windows 95 (`w95_btn_hook`),
    focus cues declined as in the wizard, no compositor fade. Icons and
    font stay Windows' own (owner: the font does not matter). Under High
    Contrast, or without the hook, the box is unchanged. Used by
    is3x86.dll's `th_MessageBoxA` for every module it patches (the engine
    image and the non-system DLLs it loads), by the launcher's three
    boxes (error box, Error 105, the "not responding" box) and by
    `lzwserv.exe`'s #601. No implicit TLS (XP and `LoadLibrary`):
    `TlsAlloc`, nested boxes keep the outer state.
  - **The engine's About box** (DIALOG 10106, the engine image's only
    dialog) is gray like every other default-class dialog (`dlg_kind`
    no longer exempts the engine image).
  - **Push buttons** (`btn_draw` / `btn_proc`) and `no_fade` moved from
    `x86redir.c` to `w95box.c`, shared; the property names are
    unchanged (`IS3X86_BtnProc`).
  - Left as Windows draws them, now classic in today's colors:
    Explorer-style file pickers (the engine's Choose Directory is the
    old style, grayed), custom-class (BWCC) dialogs, top-level title
    bars. `untheme` stays: uxtheme themes every window's non-client
    scroll bars and captions, manifest or not. The uninstaller gets the
    same look since 2026-11-15 (verproxy, below; its Common Controls v6
    dependency is gone).
  Harnesses: `re/w95box_test.c` 17/17 (launcher path and engine path:
  subclassed, corners / text / icon on `#C0C0C0`, icon drawn, Windows 95
  default button, cues shown, IDOK passed through; engine button
  classic user32), 25 runs, one early miss before the caption match;
  hkstat 57/57 (About gray with a Windows 95 button; Cancel and every
  other button classic; the non-gray highlight case is now a
  custom-class dialog), hkofn 77/77, hkvbar, bootw95 5/5, `make check`.
  NULL-caption boxes, High Contrast and XP untested. Not field-tested.
- **Per-window pointers kept in the process** (`w95box.c`
  `w95_prop_*`; owner decision 2026-11-14, security). Every subclass
  (push buttons, message boxes, wizard and status dialogs, scroll-bar
  controls, combo boxes, frames, captions) used to keep the previous
  window procedure -- and the scroll-bar cache -- in a window property
  and call it. Any program on the desktop can set a window property, so
  a planted pointer could have run its code in the elevated launcher or
  engine. They now live in a process-local hash table (open addressing,
  spin lock); the property is still set, to 1, as a marker for tools and
  harnesses, and never read. Harness `re/w95box_test.c` 21/21 (5000
  entries with growth and deletion; a planted `0x41414140` in a hooked
  button's property is ignored: still drawn, no crash).
- **The launcher waits for setup's programs in the package folder**
  (`pkghold.c`; owner 2026-11-22, third-party SFX stubs, deviation).
  After the engine exits, the launcher stays while any process started
  since the engine, whose program file is in the package folder or the
  private folder, or which is another `setup32.exe`, still runs (the
  deleter agent never counts). A self-extractor (IExpress, WinRAR,
  7-Zip, WinZip) waits for setup32.exe and then deletes its folder; a
  chained setup or the game's autoplay from it would lose its files.
  The original quit at the handoff. Harness `re/pkghold_test.c` 8/8.
- **Paths ANSI cannot spell, in 8.3 form** (`ansipath.c`; owner
  2026-11-23, the fifth wide-API exception). The command line's path
  arguments (`-is3pkg`, `-f`), the launcher's own path, the working
  folder and TEMP / TMP (which the engine inherits) are read wide once
  and handed on in ANSI: unchanged when every character has an exact
  ANSI form, else in their 8.3 short form. Needs 8.3 names on the
  volume (on by default for the system drive). Harness
  `re/ansipath_test.c` 14/14 (a folder named in Chinese).
- **Force-closed launcher ends the engine** (`enginejob.c`; owner field
  report 2026-11-14, deviation). Ending the launcher during warm-up left
  the engine running into the wizard; with the original and with IS5 a
  forced close took the engine down (how the original did it is not
  traced). The engine is now always created suspended and put in a job
  with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` (plus silent breakaway, so
  nothing the engine starts is in the job) before it runs; the job is
  disarmed when the bootstrap dialog closes (`is3_status_hide`), so a
  normal launcher exit, or a `-SMS` launcher ended later, leaves the
  engine running. With UAC the elevated copy also watches the unelevated
  copy waiting for it (parent with our own image path, started before
  us) and ends the job if it disappears before the handoff. No job where
  one cannot be assigned (Windows 7 and older inside another job): as
  before. A normal close of the bootstrap dialog (WM_CLOSE / Cancel after
  the engine started) still only dismisses it, as `sub_43FE` does.
  Harness `re/job_test.c` 7/7. Not field-tested.
- **Seamless page changes** (`x86redir.c`; owner request 2026-11-14,
  cosmetic deviation). The engine's wizard pages are modal dialogs
  (`DialogBoxParamA` / `EndDialog`, a script step, the next one). On
  Windows 95 the old page stayed on screen until painted over (the
  background's repaint is a low-priority WM_PAINT the next page beat);
  under DWM it vanishes at once and the setup background shows for the
  gap, and a new dialog can be composed before its buttons paint. Now,
  with desktop composition only: the engine's `EndDialog` /
  `DestroyWindow` of a gray top-level dialog leave a snapshot of it in
  place (topmost, click-through, non-activating layered window, composed
  with `DwmFlush` before the dialog goes) unless another gray dialog
  stays visible (a prompt closing over its page); every gray top-level
  dialog is revealed whole: a snapshot of its spot at `WM_INITDIALOG`,
  removed after the dialog is shown (`WM_WINDOWPOSCHANGED` +
  `SWP_SHOWWINDOW`), painted (`RedrawWindow` UPDATENOW, children) and
  composed. A cover lasts at most 400 ms of the engine's pumping; message
  boxes and file pickers drop it first. Push buttons are now drawn
  off-screen and copied in one step, and `BM_SETSTYLE` repaints once
  (user32's own repaint off). Harness `re/pages_test.c` (6 pages, a 40 ms
  script step, a red prompt over a page; one atomic screen copy per
  sample): HEAD-before-this DLL 74-76 backdrop samples and 1 missing-
  buttons frame per run, this DLL 0 / 0 / no lingering prompt, 22/22
  runs. XP and non-composed desktops unchanged. Not field-tested.
  Fix 2026-11-14 (owner: Exit Setup "frozen mid-animation" for a moment
  after Cancel): the engine's Exit Setup procedure shows the prompt
  itself at the end of its `WM_INITDIALOG` (3.00.117 `0x4644EC`
  `ShowWindow(SW_SHOW)`), so it started the compositor fade before
  `no_fade` ran and the reveal snapshot froze it half faded until the
  cover's timer. Now `no_fade` runs before the engine's procedure, and a
  dialog already visible after `WM_INITDIALOG` is painted at once with no
  cover. `pages_test.c` prompt shows itself like the engine's; HEAD DLL
  fails the new check (cover still up at 100 ms), fixed DLL 5/5.
  Fix 2026-11-14 (owner: Finish stayed nearly a second after the
  background closed): the engine hides its background and posts its
  quit message, then pumps nothing, so the cover's timer never fired.
  The engine's `ShowWindow(SW_HIDE)` / `DestroyWindow` of a visible
  top-level non-gray window, and its `PostQuitMessage`, now drop the
  cover (`cover_backdrop_gone`). `pages_test.c` Finish case: HEAD DLL
  fails, fixed DLL 5/5. Not field-tested.
- **No compositor fade on background windows** (owner 2026-11-14,
  cosmetic): every top-level window the engine creates with
  `CreateWindowExA` (the background and the rest) gets `no_fade`; one
  created `WS_VISIBLE` gets it at its first `WM_SHOWWINDOW` through a
  one-call `WH_CALLWNDPROC` hook (earlier is refused or ignored by DWM;
  FINDINGS "Which windows the compositor fades"). The launcher's
  `SETUP.BMP` window and DIALOG 7500 too (both link `w95box.c` now; the
  harness build lines say so). Windows 11 fades only captioned windows,
  so a caption-less background looked the same before. Not field-tested.
  Since 2026-11-14 (owner: Choose Directory and related popups still
  animated) this is thread-wide: a thread-local `WH_CALLWNDPROC` hook
  (`fade_hook_thread`, put on each thread making a wrapped engine window
  call) sets `no_fade` on every top-level window of the thread as it is
  shown (`WM_WINDOWPOSCHANGING` + `SWP_SHOWWINDOW`, `WM_SHOWWINDOW`,
  `WM_INITDIALOG`), so the Explorer-style picker, comdlg32's own boxes,
  BWCC and script-DLL windows are covered with the rest. Harness
  `re/popfade_test.c` (six popup kinds; b0fbb3b's DLL lets the Explorer
  picker fade, this one 6/6). Not field-tested.
- **Paced bitmap transitions** (`fxpace.c`, owner decision 2026-11-14,
  cosmetic deviation). Every engine (2.20.908 .. 5.10.145, FINDINGS
  "Transitions in every engine found") has one random-pixel dissolve:
  the 3.x background-bitmap fade (Enable option 17) and the 5.x
  `SetDisplayEffect` dissolve. It never waits between its 18-24 steps,
  so on period hardware it lasted as long as the machine took, and today
  it finishes within one composed frame. The engine image's GDI32
  `CreatePatternBrush` (only the dissolve calls it) marks a step. The
  next `BitBlt` onto a display DC ends it: flushed, composed
  (`DwmFlush`), and held 25 ms (IS5's own per-step wait for its stripe
  effects). Since 2026-11-15 (owner: smooth, in step with the refresh)
  the hold is a whole number of refresh frames, the fewest lasting at
  least 25 ms (60 Hz: 2 = 33.3 ms; 120 / 240 Hz: 25.0; 144 Hz: 27.8).
  It runs on a wall-clock schedule and waits by `DwmFlush` frame by
  frame. With no compositor it uses `Sleep` at 1 ms timer resolution.
  A step the engine draws late restarts the schedule, with no catch-up
  burst (`fx_hold`; `fxpace_test.c` case I, at 240 Hz: every step
  6 frames, HEAD's 6-11). Other engine blits onto
  display DCs are flushed at once, so the 5.x timed transitions, which
  busy-wait without pumping, show each step as it is drawn. Same pixels,
  same steps. Harness `re/fxpace_test.c` (3.x and 5.x dissolves and a
  5.x timed stripe reveal, drawn without pumping; a watcher thread samples
  the screen): no DLL, 0 ms and 1-3 visible states per dissolve; with
  the DLL, about 531 ms with 18 states (3.x) and about 594 ms with 20
  states (5.x); the stripe reveal is unchanged (about 440 ms, 7 states).
  10/10 runs. XP: same pacing, no DWM. Not field-tested.
  Order (owner 2026-11-14: "transitions play before the first dialog"):
  the engines play them in script order themselves (the background
  bitmap inside PlaceBitmap, before any later Dialog call; the 3.x page
  bitmap control in its WM_PAINT; a 5.x effect where the bitmap is first
  drawn), and the pacing waits inside that call, so nothing comes
  first. Steps onto a hidden window or a fully clipped DC are not paced.
  Before each paced step the page-change cover is dropped
  (`fxpace_on_step(cover_drop)`), so a wizard page's bitmap dissolves in
  view as on Windows 95. `fxpace_test.c` cases D (hidden: about 15 ms),
  E (background dissolve seen whole before the next dialog's
  WM_INITDIALOG) and F (page bitmap: about 531 ms, 18 states, never under
  a cover; 0 states with the cover left up) pass, 6/6 runs.
  Repaints (owner 2026-11-14: the background flickered after Cancel,
  then Resume): the 3.x background repaints itself whole on
  `WM_ACTIVATEAPP` (a black fill, then the dissolve again). A
  transition now plays once per window, the first time it is shown
  there, as the 5.x engines do. A window that showed a dissolve is
  marked (property `IS3X86_FxShown`, a marker only). Its later engine
  `WM_PAINT`s draw into an off-screen copy that `EndPaint` puts on the
  screen in one blit, so a repaint lands whole with the same pixels. If
  the copy cannot be made, in-between steps are skipped and nothing is
  flushed. This deviates from Windows 95, where the repaint redissolved
  visibly. `fxpace_test.c` case G: 0 samples short of the whole picture
  (no DLL 4, the earlier pacing 258), 12 checks, 6/6 runs.
- **No diagnostic log.** The launcher, the deleter agent and
  `is3x86.dll` write no log files (owner decision 2026-11-12); `/log` is
  an ordinary switch, forwarded to the engine.
- **`-is3pkg"<setup program>"`: package directory from the command line**
  (`is3util.c` `is3_take_pkg_switch`, owner decision 2026-11-12, NtVdm64
  deployment, HANDOFF item 9). The original takes the package directory
  from its own location. Installed once in Program Files, the port is
  reached through an `NtVdm64` mapping whose `CommandLine` is
  `-is3pkg"%m" %c`, so the package's 16-bit SETUP.EXE (`%m`) names the
  directory. The token is recognized only as the first argument, is taken
  out, and is never forwarded to the engine. If
  it is unusable, the launcher falls back to its own directory. Without
  the switch, behavior is unchanged. Since 2026-11-13 an unquoted
  program name is first matched against the launcher's own full and
  short paths (`is3_skip_argv0`), so an unquoted
  `C:\Program Files (x86)\...\setup32.exe -is3pkg"..."` still leaves the
  switch first; otherwise argv[0] still ends at the first blank.
  Harness `re/argv0_test.c` (16/16).
- **Embedded manifest: `asInvoker` and self-elevation** (Common
  Controls v6 removed 2026-11-14) (`setup32.manifest`, RT_MANIFEST 1; not in
  `_setup32.dll`). The original, a 16-bit program, had none. Until
  2026-11-13 the manifest said `requireAdministrator`; Windows' 16-bit
  redirect (`NtVdm64`) starts `MappedExeName` with a plain
  `CreateProcess`, which cannot prompt, so the mapping failed with error
  740 ("Windows cannot access the specified device, path, or file";
  Windows' own IS5 target has no execution level). Now (owner decision
  2026-11-13) `main.c` `elevate_self` relaunches the launcher with
  `ShellExecuteEx` "runas" and the same arguments when the process is not
  elevated, waits and returns the child's exit code: still one UAC
  prompt. Skipped on XP (no `TokenElevation`), when already elevated,
  and with UAC off (`EnableLUA` 0, where "runas" would loop); a
  canceled prompt exits with 1223; another failure runs unelevated. The
  explicit `asInvoker` also keeps installer detection off, so the
  relaunch is the only elevation. The `_isdel.exe` agent inherits the
  elevated token. Tested 2026-11-13 from a medium-integrity shell: plain
  `CreateProcess` starts it (the old build: error 740), UAC prompt, the
  elevated copy runs; cancel path not tried. Common Controls v6 (owner request,
  2026-11-12) themed the launcher's own windows, chiefly the error
  message boxes, until 2026-11-14, when the owner chose the Windows 95
  look for them instead (`w95box.c`, above); `main.c` still calls
  `InitCommonControls` and links comctl32 (harmless with 5.x). DIALOG
  7500 renders identically with or without it (its buttons are
  off-client, the gauge paints itself). No `supportedOS`, no
  `dpiAware`; trustInfo in the XP-safe asm.v2 form. GDI scaling
  since 2026-11-15, see "DPI" below.
- **Progress gauge** (`gauge.c`): the original's own `ISBarCls` class,
  laid over the `SS_BLACKFRAME` control 7250 at `WM_INITDIALOG`. Total
  `2 * size(_SETUP*.LIB) + sum of member compressed sizes`; the launcher
  credits each extracted member's compressed size (one step per member,
  not per decompressor chunk: the one deviation), the engine's
  `LOGO_MSG_LOGOSTATUS_30` broadcasts the rest. No status text, as in
  the original.
- **Animated icon** (`bgbitmap.c` `is3_lgoicon_*`, `statusdlg.c`
  `create_icon`; `sub_3DC4`/`sub_4250`/`sub_42E0`/`sub_4B4E`, ported
  2026-11-15): icons 7001.. (up to 20, the package's `_SETUP.DLL` first,
  else SETUP.EXE's own 7001) in an `LgoBitmapCls` child 7201 over the
  hidden icon 7001; each progress step more than 90 ms after the last
  frame shows the next, redrawing only the (22,20)-(30,25) patch. Full
  Tilt's and RDL1's copies have 7001 + 7002 (a light blinking at
  (23..25, 21)); copies naming their icons `SETUP_ICON1/2` (Rugrats, the
  repo's) show one frame. Kept quirk: if that window cannot be created,
  no gauge either. Harness: `re/lgoicon_test.c`.
- **Background bitmap** (`bgbitmap.c`, `sub_4458`/`sub_5586`/`sub_475C`):
  `setup.bmp` or `setup16.bmp` from the launcher's directory (order by
  display depth), shown centered in an `LgoBitmapCls` popup before the
  dialog, which then moves to the bottom-right corner (taskbar-aware
  under Explorer); closed with the dialog. With `EnableStatusDlg=N` the
  dialog is still created, hidden, as in the original. Deviations: the
  loader refuses a truncated file instead of reading past it, and the
  existence test is `GetFileAttributesA` instead of `OpenFile(OF_EXIST)`.
- **DIALOG 7500 text**: `%P` becomes `[Startup] AppName` + " " as in
  the original (`sub_4BA2`). Laid out with 16-bit dialog units
  (horizontal = System font average width) so it matches the original's
  size. The template, icon 7001 and STRING 7111 come from the package's
  own `_SETUP.DLL` (`setupres.c`, NE converted in memory by `ne2pe.c`).
  Icon 7001 falls back to `SETUP.EXE`'s own, as in the original. Since
  2026-11-13 (owner decision; the original `SETUP.EXE` has no DIALOG
  7500 and builds it from `_SETUP.DLL` alone, checked in eXeScope) the
  launchers carry no built-in DIALOG 7500 or STRING 7111: an unparsable
  `_SETUP.DLL` gives no dialog (a missing one is Error 103). Only
  `_setup32.dll` keeps them. dlgprobe: Rugrats and Full Tilt show their
  own text; missing and corrupt `_SETUP.DLL` show none. The error-box
  texts (7061..7068 but 7067) and caption 7110, and `_iserr31.ini`'s
  `[SharedErrors]`, come from the package's `_SETUP.DLL` too, as in the
  original; `is3err.c`'s texts only when it is not usable. Error 103's
  text 7067 and caption 7112 are the launcher's own strings, the only
  two it carries, as `SETUP.EXE` does; the gauge's "%d %%" (11146) comes
  from the package too, else the original's built-in "%d %%". Harness: Rugrats and Full Tilt return all
  eight package strings (their 7065 texts differ); no DLL: built-in.
- **DIALOG 7500** uses the original's style bits: no system menu (no X),
  left-aligned `SS_NOPREFIX` text.
- **Lifetime as in the original.** The launcher exits once its dialog
  closes; with `-SMS` it stays until `ISDEL_MSG_DELDONE`. It no longer
  deletes the extracted engine after a successful start: that is the
  agent's job, from the `_delis43.ini` list the launcher writes. One
  deviation: `-SMS` with no deleter in play waits for the engine process
  instead of for a DELDONE nobody would send. `-s` (no dialog) and `-z`
  (no ` -z1`) are honored as in the original.

## DPI (GDI scaling, 2026-11-15)

Owner request: DPI awareness for the launcher, the engine, all dialogs
and the uninstaller. Done as Windows' "System (Enhanced)" mode, GDI
scaling, not as true DPI awareness:

- **Why not true awareness.** Every window here is a 16-bit-era pixel
  layout: the engine's wizard bitmaps and background, `_ISRES.DLL`
  dialogs in dialog units but with pixel-placed bitmaps, the Windows 95
  frames and message-box layout (`w95box.c`), the page covers and paced
  dissolves (`x86redir.c`, `fxpace.c`), DIALOG 7500 and its gauge and
  icon patch. A DPI-aware process gets real pixels: fonts and dialog
  units grow, none of those pixel parts do, and they stop fitting (what
  Windows 95's own Large Fonts did to them). The engine is third-party
  code and cannot be taught to scale.
- **What GDI scaling does.** The process stays DPI-unaware, so every
  window keeps its 96-dpi layout and Windows still scales it up, but
  GDI text, lines and fills are drawn at the display's real resolution
  instead of a stretched 96-dpi bitmap: sharp text, same layout.
  Bitmaps are still scaled. Windows 10 1703 (build 15063) and later; no
  effect at 100 %, none on older Windows (the element is ignored).
- **Where.** `setup32.manifest` (the launcher, `_isdel.exe` and
  DIALOG 7500), `uninst.manifest` -> `UNINST.EXE.manifest` (copied to
  `%WINDIR%` by `x86redir.c` as before), and for the engine and the
  port's own LZWSERV an external `<name>.manifest` written beside them
  in the private folder (`main.c` `write_gdi_manifest`, only on 1703+,
  registered with `_ISDEL` and deleted with the engine set). Neither the
  engine nor `UNINST.EXE` has an embedded manifest, so the external one
  applies. Every engine dialog, picker and message box is in one of
  those processes.
- **Tested here (100 %):** `re/gdiscale_test.c`: Windows reads an
  external manifest for a `_INS0432._MP` name (a Common Controls 6
  marker loads v6), the port's engine manifest starts a process, and
  the launcher's embedded and `UNINST.EXE`'s manifests build activation
  contexts. **Not tested:** the look at 125 % (owner's Windows Sandbox),
  and XP (the `asm.v3` `<application>` element should be ignored there;
  check on XP SP0 with the ZIP).

## Stuck-engine diagnosis (`holders.c`)

A freshly written executable in a temp directory attracts antivirus and
vendor background services, and a held handle makes the engine fail to
start or hang before it paints. NVIDIA's `nvcontainer.exe` is a
well-known offender. The original launcher has no concept of this: it
reports a bare Error 105 if the exec fails, and nothing at all if the
engine starts and then wedges.

This port does three things instead:

1. **Waits briefly** (`is3_wait_for_file`, 5 s) for the extracted engine
   to become openable, retrying only on `ERROR_SHARING_VIOLATION` /
   `ERROR_LOCK_VIOLATION`. A scanner usually releases it in under a
   second, so most cases resolve invisibly.
2. **Names the holders** via the Restart Manager -- the same machinery
   behind "the file is open in another program" and Resource Monitor's
   wait-chain view -- and puts the process names and PIDs in the error
   dialog.
3. **Detects a startup hang** with `WaitForInputIdle` (30 s). If the
   engine never becomes responsive, the holder list is shown as
   information and the launcher keeps waiting rather than killing it.

`rstrtmgr.dll` is loaded dynamically because Restart Manager is Vista and
later. On XP the calls are skipped and the launcher reports less detail;
nothing else changes.

## Manual drop-in ZIP: `make zip`

The no-install alternative to the MSI (`../msi/README.md`), for users
who prefer manual mode and for Wine (owner request 2026-11-13). After
`make win`, `make zip` writes `../dist/IS3Support-<ZIPVER>-manual.zip`
(default `ZIPVER=1.0.0.0`): `setup32.exe`, ISX 2.12's unmodified
`UNINST.EXE` (from `UNINSTX`, default `../UNINST.EXE`; refused unless
its version block is 2.20.924.0) with `UNINST.EXE.manifest`, and
`MANUAL.txt`, `LICENSE.txt`, `NOTICE.txt` with CRLF line ends. Owner
decision 2026-11-14 (was IS5's pre-manifested `IsUninst.exe`), also for
the MSI. `UNINST.EXE` is third-party
(InstallShield / Flexera), outside the MIT license and shipped as-is;
the disclaimer is in `NOTICE` (shipped as `NOTICE.txt`) and, short
form, in `MANUAL.txt`.
`MANUAL.txt` is the user guide: drop `setup32.exe` into the package
folder, or run it from anywhere with `-is3pkg"<package>\SETUP.EXE"`.
Wine is untested.

## Converter ZIP: `make convzip`

Owner decision 2026-11-13: `is3conv` is its own download, in neither
the MSI nor the manual ZIP. `make convzip` writes
`../dist/IS3Conv-<ZIPVER>.zip`: `is3conv.exe`, `IS3CONV.txt` (its user
guide), `LICENSE.txt`, `NOTICE.txt` (CRLF), and `reference/_INST32I.EX_`
+ `reference/_setup.lib`, the repo root's unmodified v3.00.116 engine
and library. They stay separate files (owner: never built into
`is3conv.exe`); `is3conv` searches `<exe>\reference` by default. The
engine disclaimer is `NOTICE.txt` "InstallShield3 engine" and, short form,
`IS3CONV.txt`.

## `_setup32.dll`

`make win` also builds `_setup32.dll`: a 32-bit, resource-only
replacement for the original 16-bit `_setup.dll`, carrying the same
resource IDs (icons 7001/7002, dialog 7500, strings 7110/7111/7112 and
11146). Rename it to `_SETUP.DLL` to drop it into a package.

It is also the proof of method for Path B: `_ISRES.DLL` needs exactly
this treatment, just at a larger scale -- 50 dialogs and 23 bitmaps
rather than one dialog.

## Packages of x64 programs

There is one launcher, `setup32.exe`. The second build `setup32x64.exe`
(the same launcher without the Program Files (x86) hook, for an IS3
package that installs an **x64 program**) was removed (owner decision
2026-11-13): such a package defaults to `Program Files (x86)` like any
other; pick another folder in its wizard if needed.

The launcher does not change the registry or the system folder (owner decision
2026-11-12, see HANDOFF.md). The engine is 32-bit, so on 64-bit Windows:

- its `HKLM\SOFTWARE\...` keys land in `WOW6432Node`;
- files for `WINSYSDIR` land in `SysWOW64`.

If you build an x64 program with IS3:

- read the program's HKLM settings from the 32-bit view, e.g.
  `RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Company\\Product", 0,
  KEY_READ | KEY_WOW64_32KEY, &key)`;
- install 64-bit DLLs beside the program, not into the system folder.

Hooking the engine into the 64-bit views was rejected: IS3's 32-bit
`UNINST.EXE` would then miss those keys and files at uninstall.

## Not implemented

- MIF/SMS: done. The launcher only forwards `-m` / `-m1` from `[Mif]`
  (Type=SMS) or the user's switches; the engine writes the MIF.
- `BOOT16.EXE`/`BOOT32.EXE` reboot agents -- intentionally dropped; use
  `ExitWindowsEx` if a restart is ever needed.

## Pure 16-bit packages: `is3conv.exe`

The launcher still refuses them as they come (Error 150). A 16-bit
package's `_SETUP.LIB` carries a 16-bit `_ISRES.DLL`, and that DLL holds
the installer's own 50 dialogs and 23 bitmaps -- its entire UI.
Supplying a 32-bit library from elsewhere would deliver another
product's wizard, so `is3conv` (Path B) converts the package's own:

    is3conv <16-bit package dir> <new package dir> [<reference dir>]

It copies the package and adds `_SETUP32.LIB` (the package's
`_ISRES.DLL` converted NE -> PE with the same IDs, its other members,
32-bit `CTL3D32*.DLL`) and `_INST32I.EX_` from the reference: a 32-bit
IS3 package's engine and support library, by default the repo root's
originals (the exe's folder, its `reference\` subfolder as shipped in
the ZIP and MSI, then its parent). Run `setup32.exe` in the
copy. Its deviations:

- Borland BWCC `BorShade` controls become etched `STATIC`s (Win32 will
  not create a dialog with an unregistered class).
- Resources the reference `_isres.dll` has and the package's lacks are
  filled from the reference (the 32-bit engine's own messages).
- 16-bit images other than `_ISRES.DLL`/`_ISUSER.DLL` are left out.
- Compressed bytes differ from PKWare's (`dclimp.c` is its own encoder).

Programs the script launches, and programs it installs, may still be
16-bit (Barbie's are): those need OTVDM/winevdm, NTVDM on 32-bit
Windows, or a VM.
