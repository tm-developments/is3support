# 16-Bit InstallShield3 Support

A 32-bit reimplementation of the 16-bit **InstallShield3** `SETUP.EXE`
launcher, so mid-1990s InstallShield3 installers run on modern Windows
(XP and newer, including 64-bit Windows, which cannot run 16-bit code).
One build serves them all, from XP RTM on a Pentium to Windows 11: no
SSE2 is needed, so there is no separate build to choose.

The original launcher was reverse engineered and its behavior is
reproduced faithfully: the same bootstrap dialog, progress gauge,
background bitmap, switches, handoff to the 32-bit setup engine, and
deferred-delete agent. On top of that faithful core, the port fixes what
breaks on today's Windows and adds a few things the original never had.
Each of those is a documented deviation and is listed separately, so the
original's behavior and the port's additions stay easy to tell apart (see
[What is original and what is added](#what-is-original-and-what-is-added)).

The port was vibe-coded with Claude by Anthropic, PBC (Opus 5.5,
Medium effort): the reverse engineering, the code, the test harnesses
and these documents were written by Claude (in Claude Code), directed
and field-tested by the project's author on real Windows installs.

## Why it matters: 32-bit programs locked behind a 16-bit door

Many InstallShield3 packages install perfectly good 32-bit Windows 95 /
NT programs, and they even carry InstallShield3's own 32-bit setup
engine. The only 16-bit part is the small `SETUP.EXE` launcher in front
of it. 64-bit Windows cannot run that launcher, so the setup stops
before it starts ("This app can't run on your PC" / "unsupported 16-bit
application"), although the program it would install runs fine.

The port replaces just that launcher. The package's own 32-bit engine
and script then do the install as their authors intended: the same
wizard, files, registry entries, shortcuts and uninstall entry. There is
no emulator, no repackaging, and no copying files out by hand. With the
MSI installed, double-clicking the package's own `SETUP.EXE` just works.
Packages with no 32-bit engine at all are covered by `is3conv.exe`
(below).

Not affiliated with InstallShield or its successors, nor with Microsoft;
nothing here is endorsed by either. "Windows 95" describes the look and
sound the setups were made for; it is Microsoft's trademark. See
[NOTICE.txt](NOTICE.txt).

## What it does

- **`setup32.exe`** replaces a package's 16-bit `SETUP.EXE` (the MSI
  installs it as `setup.exe`, like Microsoft's IS5 support). It extracts
  the package's own 32-bit engine (`_INST32I.EX_`) and starts it the way
  the original launcher did.
  - **Built-in NE-to-PE resource converter.** The startup dialog
    (DIALOG 7500), its icon and its error texts live in the package's
    `_SETUP.DLL`, a 16-bit (NE) DLL that a 32-bit program cannot load.
    `setup32.exe` reads that file as data and converts its dialog,
    icon and string resources to their 32-bit (PE) form in memory
    (`ne2pe.c`, the same converter `is3conv.exe` uses). So each
    package's own startup dialog appears exactly as its authors built
    it, with the original's dialog units, fonts, texts and icons, and
    no built-in substitute. No 16-bit code is ever run: only the
    resources are converted.
- **`is3x86.dll`** (embedded in `setup32.exe`, injected into the engine)
  fixes what 1990s scripts get wrong on current Windows: the
  `Program Files (x86)` default, OS-version checks, DirectX setup stubs,
  Windows 95 shell folders, and an empty Start-menu folder left by some
  uninstallers.
- **Setups look and sound like Windows 95, from the first box to the
  last uninstall step.** No other way of running these installers today
  gives you the period experience: the port draws the setup as it
  looked, plays the sounds it played, and shows the pointers of the
  time, while your own Windows settings stay as they are. These installers
  were designed on, and for, Windows 95 and NT 4.0: their artists
  painted the wizard bitmaps, icons and billboards onto the gray
  `#C0C0C0` of that era. Run today, the same setup puts that gray art
  in boxes on Windows 11's near-white face, in today's colors. The port draws the setup as it was designed, as it looked
  on the machines these programs were made for:
  - the launcher's "preparing" box with its progress gauge, the wizard
    dialogs, the "Exit Setup" prompt and the progress windows;
  - Windows 95 push buttons (with their pressed states and dotted focus
    rectangle), scroll bars, combo boxes, frames and sunken edges, all
    on `#C0C0C0`, with navy `#000080` selections;
  - the old-style Choose Directory folder picker, its Drives and
    Directories lists included;
  - the disk-meters panel, and the navy title bar on the captioned
    progress window and the engine's MDI-style child windows;
  - Windows 95 title bars and frames (navy caption, square corners) on
    the message boxes, wizard dialogs, the folder picker and the
    launcher's "preparing" box (sizes, glyphs and positions traced
    from Windows 95's own `USER.EXE`), and Windows 95's minimize / maximize
    animation on them (the title bar flies for 250 ms, as traced from
    Windows 95's `USER.EXE`; when minimizing it flies to the program's
    own taskbar button, and Show Desktop (Win+D, the taskbar's corner)
    puts windows down and back without it, as Windows 95 / 98's shell
    did, while Win+M / Win+Shift+M keep it);
  - message boxes (the setup's and the launcher's) as one flat gray
    box, without today's white text panel, and the engine's About box;
  - focus rectangles and shortcut underlines always shown, no fade-in /
    fade-out, and pages that flow into each other without the background
    flashing through between them, as on Windows 95;
  - the engine's progress box in the compact form an 800 x 600 screen
    got (today's screens all got the larger one);
  - Windows 95's sounds for message boxes and beeps (a Ding for a plain
    beep, a Chord for a box with an icon, questions included), in
    setup's own windows only and only where your sound scheme is not
    silent;
  - the classic Windows pointers (arrow, I-beam, hourglass) over setup's
    windows, taken from Windows' own built-in set, and no pointer
    shadow while setup is in front (Windows 95 had none; it comes back
    the moment you switch away, and is never saved).

  So each package's bitmaps and icons blend in again. Nothing is drawn
  with today's visual styles. Message-box icons and fonts are Windows'
  own unless the builder adds the period icons and sounds (see NOTICE);
  Explorer-style file pickers stay as Windows draws them, as do
  Windows' own dialogs that a setup opens (Map Network Drive, Browse For
  Folder): their own frame, icon, selection color, pointers, animation
  and sounds; the bundled
  uninstaller gets the same look, sounds and pointers, and under High
  Contrast (or with an enlarged pointer) the port steps aside for the
  user's own settings.
  Each package's own layout, bitmaps and texts are untouched.
- **Today's taskbar, without breaking the illusion** (Windows 7 and
  later; nothing changes in setup's own windows):
  - progress on the taskbar button while files are copied: the
    "preparing" box during extraction, then the setup itself, then the
    uninstaller following its own progress bar; yellow while a question
    or the next-disk prompt waits, red for an error;
  - the setup's taskbar preview shows what is in front (the wizard page,
    a prompt, the copy progress or the background), as the screen shows
    it, and has two buttons: About (the setup's own "About InstallShield")
    and Cancel (presses setup's own Cancel, so its "Exit Setup?" question
    follows).
- **`_isdel.exe`** beside the launcher is the deferred-delete agent,
  the 32-bit counterpart of the original's 16-bit `_ISDEL.EXE`: it
  removes setup's temporary files once the engine has finished.
- **`lzwserv.exe`** (embedded) replaces the 16-bit server the engine
  starts for multi-disk packages.
- **`is3conv.exe`** converts a purely 16-bit package (16-bit engine and
  resources only) into a copy the 32-bit engine can run. Release 1.0.0.0
  ships no prebuilt copy (not in the MSI or the manual ZIP): build it
  from the source (`make win`); a prebuilt copy follows in 1.0.0.0a. Such
  packages also ship and install a 16-bit `UNINST.EXE`, which 64-bit
  Windows cannot start, so their Apps entry could not uninstall. With
  `UNINST.EXE` beside the launcher (next item; the MSI installs it),
  ISX 2.12's 32-bit unInstaller is installed in its place. That
  substitution is field-tested on 32-bit packages, not yet on a
  converted one.
- With InstallShield Express 2.12's `UNINST.EXE` (unInstaller 2.20.924, 1999)
  and this project's `UNINST.EXE.manifest` placed next to `setup32.exe`,
  packages install it as their uninstaller instead of their own
  `uninst.exe` (optional; you supply that file, see below).

Deployment on 64-bit Windows is meant to go through an `NtVdm64` mapping
(`INSTALLSHIELD3`), so double-clicking a package's original 16-bit
`SETUP.EXE` starts the port; the launcher takes the package path from
`-is3pkg"<path>"`. An installer for that is built separately
([msi/README.md](msi/README.md)); `make zip` builds a manual drop-in ZIP
for those who prefer no install, or Wine
([src32/MANUAL.txt](src32/MANUAL.txt)).

## What is original and what is added

**Reproduced from the original launcher** (traced in
[re/FINDINGS.md](re/FINDINGS.md)):

- the bootstrap dialog (DIALOG 7500) with the package's own text, icon
  and error messages from its `_SETUP.DLL`, laid out to the original's
  size, and the `ISBarCls` progress gauge fed the same way;
- the `SETUP.BMP` / `SETUP16.BMP` background bitmap and the dialog's
  placement over it;
- the command-line switches, translated for the engine as the original
  did (`-s`, `-f` qualified to a full path, `-m` / `[Mif]`, `-z1`,
  `-SMS`);
- the handoff to the package's own engine, in the form that engine
  generation expects (an INI file or the command line);
- the dialog's lifetime (closed by the engine's signal, 2 s minimum,
  120 s fail-safe), the `_iserr31.ini` early error texts, and the
  deferred-delete agent with its protocol, timers and quirks.

**Fixed, because it breaks on today's Windows:**

- every 16-bit piece replaced by a 32-bit one: the launcher, the
  deferred-delete agent (`_isdel.exe`, its own program as the original
  was), the multi-disk `LZWSERV.EXE`, and stand-ins for
  16-bit script DLLs (`MYWAV.DLL`, `BWCC.DLL`); `is3conv` for packages
  that have no 32-bit engine at all;
- the original's 16-bit `SETUP.EXE` starts the port when double-clicked,
  including from uninstall entries that call it (`NtVdm64` mapping);
- installs default to `Program Files (x86)` on 64-bit Windows;
- scripts that refuse newer Windows, or build shortcuts only on version
  4.x, are told NT 4.0; 1995 DirectX setup DLLs, which cannot load
  today, get a stub;
- Windows 95 folder paths (`<WINDIR>\Start Menu`, `C:\My Documents`) go
  to the real folders;
- limits of the 16-bit original lifted: free space past 2 GB, temp paths
  past 128 characters;
- free space on today's large drives (anything with 4 GB or more free,
  past 2 TB included): the engine reads at most 4 GB free, so its disk
  meters always read full
  and its component dialog's "Space Available" stopped at
  "4194303 K"; both now show the drive's real figures. The engine's
  "enough space?" checks were already correct (a full 4 GB is always
  enough for these setups) and are left as they are;
- setup and uninstall do not stall when another program's window stops
  answering (a screen recorder's overlay, for one): the engine's Program
  Manager DDE and its messages to other programs no longer wait on it;
- an uninstall script that removes the wrong Start-menu folder on NT
  (a bug in some games' own scripts) still leaves no empty folder;
- readmes and help files opened at the end of setup still open: a
  readme meant for Windows Write (gone from Windows 11 24H2) opens in
  the program registered for it, and on 64-bit Windows the 16-bit help
  program `WINHELP.EXE` is replaced by `WinHlp32.exe` with the same file
  (on Windows 10 and 11 that is a stub unless the WinHlp32 viewer has
  been put back; 32-bit Windows still runs `WINHELP.EXE` itself);
- shutting down or restarting Windows in the middle of a setup no longer
  leaves a half-installed program behind unasked (Vista and later):
  while files are copied or removed, setup asks Windows to wait
  ("Installation in progress..." / "Uninstallation in progress..." on
  Windows' shut-down page) and pauses the copy; Cancel there carries on,
  and "Shut down anyway" removes the files, folders and Apps entry that
  setup had made so far, as Exit Setup would. The script's own restart
  at the end is not held. (On XP the engine's own quiet refusal stays.);
- the launcher and the uninstaller run elevated, so they are hardened:
  - Windows DLLs only from System32 (by full path), never from the
    package or the current folder;
  - the engine unpacked into a private folder under `%TEMP%` that only
    administrators can open, held open while setup runs so it cannot be
    swapped or redirected, and removed afterwards; folders left by a setup
    that was cut off are removed at the next start;
  - package file names checked, and no package text used as a format
    string;
  - the bundled uninstaller set (`UNINST.EXE`, its manifest, the look
    folder) copied into the Windows folder only when it matches the
    shipped files byte for byte (SHA-256); otherwise the package's own
    uninstaller is used;
  - files and folders removed by setup (its temporary files, the
    clean-up after a cut-off shut down, an empty Start-menu folder) are
    checked to be the ones setup made, through links never followed;
  - ending the launcher early also ends the engine.

**Added, for a better result than the original gave on any Windows:**

- the Windows 95 look the setups were designed for (above), with
  transitions and page changes as they looked on period hardware: no
  fades, no flashes between pages, the bitmap dissolve paced so it can
  be seen;
- an elevated InstallShield3 uninstaller (`UNINST.EXE`, optional, with
  the same look) installed in place of each package's own;
- complete Apps entries: Publisher, Version, icon and size, which IS3
  never wrote (Windows 95 had no such columns); the icon is the one the
  program's own shortcut shows (a renamed program posing as an `.ico`,
  as one package ships, is passed over);
- Windows 95 sounds, pointers and no pointer shadow in setup and
  uninstall, as described above;
- taskbar progress (green, yellow while waiting for you, red on error)
  for the "preparing" box, the setup and the uninstaller, and a taskbar
  preview that follows what is in front, with About and Cancel buttons
  (Windows 7 and later);
- when antivirus or another program holds the freshly extracted engine,
  the launcher waits briefly for it, and if the engine still cannot
  start or hangs, its message names that program (Vista and later); the
  original showed a bare Error 105, or nothing.

Every deviation, with its reason, is in
[src32/README.md](src32/README.md) and HANDOFF.md section 5.

## Why not just run the 32-bit engine?

Every InstallShield3 package that supports Windows 95 or NT carries a
32-bit setup engine (inside `_INST32I.EX_`), and a common workaround is
to start that engine directly. It is often passed around online as
**`Is3Engine.zip`**, whose `setup32.exe` is that engine renamed, not
this project (its earliest known appearance is a
[ReactOS forum thread](https://reactos.org/forum/viewtopic.php?t=10988)). The setup then runs, but the original launcher's work is
missing (field-tested 2026-11-13 with Reading Blaster 9-12 and that
3.00.117 engine):

| | engine started directly | this launcher |
|---|---|---|
| Engine revision | one fixed revision (`Is3Engine.zip`: 3.00.117) for every package | each package's own engine, the revision its script was built for |
| Start-menu group and shortcuts | Reading Blaster 9-12 stops with "Can't Create Program Group", even with the shortcut helper `_WUTL95.DLL` beside the engine (the other packages tried showed no such error) | created |
| Switches (`-s`, `-f<script>`, `[Mif]` / `-m`) | passed raw; the engine expects the launcher's translated form | translated as the original did (`-f` qualified to a full path, and so on) |
| Uninstall entries that call the package's 16-bit `SETUP.EXE` (Reading Blaster: `setup.exe -funiRBM.ins`) | cannot start on 64-bit Windows | reached through the `NtVdm64` mapping, then handled like an install (Reading Blaster's uninstall field-tested) |
| `Program Files (x86)`, OS-version checks, DirectX stubs, Windows 95 folders | not fixed | fixed by `is3x86.dll` |
| Multi-disk packages (16-bit `LZWSERV.EXE`) | fail when a member spans disks | 32-bit `lzwserv.exe` |
| Bootstrap dialog, background bitmap, error texts | none | the package's own, from its `_SETUP.DLL` |
| Look of the setup | classic controls in today's colors: the package's gray-backed bitmaps sit in boxes on a near-white face | the Windows 95 look it was designed for (`#C0C0C0` face, Windows 95 buttons, scroll bars and edges) |
| Transitions | windows fade in and out, the background flashes between wizard pages, the bitmap dissolve is over within one frame | as on Windows 95: no fades, pages replace each other directly, the dissolve paced so it is seen, each step a whole number of refresh frames |
| Packages with only a 16-bit engine | nothing to start | converted by `is3conv` into a copy the 32-bit engine runs |
| Uninstaller | the package's own `uninst.exe` | optionally InstallShield Express 2.12's `UNINST.EXE` (the last IS3 unInstaller), elevated, Windows 95 look |
| Setup packages nested in such a package (Barbie's `PRINTPLY\UNINSTAL` uninstaller, its own 16-bit IS3 package) | the same 16-bit engine, which 64-bit Windows cannot start | converted in place by the same `is3conv` run |
| Uninstaller of a package with only a 16-bit engine | the 16-bit `UNINST.EXE` it ships, which 64-bit Windows cannot start, so its Apps entry cannot uninstall | converted by `is3conv`, then installed with ISX 2.12's 32-bit `UNINST.EXE` in place of the 16-bit one (when `UNINST.EXE` is beside the launcher, as the MSI installs it; not yet field-tested on a converted package) |
| Entry in Apps / Add or Remove Programs | name and uninstall command only | Publisher, Version, icon and size filled in |
| Sounds and pointers | today's sounds and pointers (with shadow) | Windows 95's Ding and Chord, the classic pointers, no shadow while setup is in front; your settings unchanged |
| Taskbar | the background's preview, no progress | progress (yellow / red when waiting / on error), a preview of what is in front, About and Cancel buttons |
| Start-menu folder after an uninstall whose script names the wrong folder (Reading Blaster 9-12 on NT) | left behind | removed |

The rows from "Transitions" down are later work, compared from the
port's design rather than in that field test; the sounds, pointers and
taskbar rows are harness-tested only so far.

The engine itself was revised throughout InstallShield3's life
(1995-97, until InstallShield5 replaced it): the packages tested here
carry launchers from 3.00.077 to 3.00.118, and their engines differ in
behavior (3.00.061 builds shortcuts only when Windows reports version
4.x; 3.00.104 and 3.00.116 take their start-up settings in different
ways; see `re/FINDINGS.md`). Its branding changed along the way: up to
3.00.079 the product is spelled "InstallSHIELD", from 3.00.095
"InstallShield", and from 3.00.098 the publisher is InstallShield
Corporation, Inc. (copyright 1990-1996) instead of Stirling
Technologies, Inc. (1990-1995). A package's compiled script was built
against its own engine, so a single engine revision may not run older
or newer packages correctly. The launcher always starts the engine
that came with the package.

Start packages through this project's `setup32.exe` (or, with the MSI
installed, by double-clicking their 16-bit `SETUP.EXE`), never through
the engine. The two `setup32.exe` files are easy to tell apart in their
file properties:

| | `Is3Engine.zip`'s `setup32.exe` | this project's launcher (`setup32.exe`; `setup.exe` from the MSI) |
|---|---|---|
| File description | InstallShield Engine EXE | 32-Bit Setup Launcher (InstallShield3) |
| Product name | InstallShield | 16-Bit InstallShield3 Support |
| Version | 3.00.117.0 | 3.0.116.0 |
| Size | 677,888 bytes | 1,167,994 bytes |

## Status

Field-tested on several retail titles (installs complete, with shortcuts,
and uninstall cleanly). Details, open items and every decision are in
[HANDOFF.md](HANDOFF.md); the reverse-engineering record is
[re/FINDINGS.md](re/FINDINGS.md).

### Windows versions

Supported: XP (RTM on) to Windows 11, 32-bit and 64-bit. Not Windows
2000 or 9x, where the original setup runs by itself (and the port's
binaries import XP-only calls), and not beta versions of Windows XP
or Server 2003 (Whistler, Whistler Server, .NET Server), which the
launcher refuses; on Windows Neptune the launcher cannot start. Server
2003 itself is not refused
(untested). Windows XP 64-Bit Edition and the other Itanium editions are
allowed for but untested: the manual ZIP only (the MSI is x64), and
Windows' own sounds and pointers stay. The port matters most on 64-bit
Windows, which cannot run the 16-bit `SETUP.EXE`; on 32-bit Windows it is
an alternative. The taskbar extras need Windows 7 and later; the restart
hold during the copy needs Vista and later. Tested for 1.0.0.0 on XP
RTM (32-bit), XP x64 SP2, Vista x64 RTM, 7 x64 RTM, 8.1 x64, 10 x86
1507, 10 x64 22H2 and Windows 11 (Windows Sandbox).

### Known, and not the port's

- Some packages' own scripts give every Windows but 95 the "Program
  Group" route and make no shortcuts there (Reading Journey 2); the
  original does the same on XP.
- Rugrats Adventure Game's sound check shows a garbled "System
  Detection" box on a machine with no sound device (Yes goes on).
- AT&T WorldNet's uninstall entry starts a 16-bit `cd32.exe`, which
  64-bit Windows cannot run; not handled in 1.0.0.0.

## What you need

- Windows, and [w64devkit](https://github.com/skeeto/w64devkit) (MinGW-w64,
  i686 target, GNU make) first on `PATH`.
- Python 3 for the tools in `re/` and for `make icons`.
- **Your own copies of the original files**, none of which are in this
  repository. Put them in the repository root:

  | file | from | used for |
  |---|---|---|
  | `setup.exe`, `_setup.dll` | an InstallShield3 package | `make icons` (the launcher's icons) |
  | `w98_msg_{error,information,question,warning}.ico` | your copies of the Windows 95 message-box icons (optional) | `make w95icons W95ICONS=<folder>` (setup's message boxes; without them Windows' own icons are kept) |
  | `_INST32I.EX_`, `_setup.lib` | an InstallShield3 package | `make check`, `make convzip`, `is3conv` (its reference) |

`is3conv` takes these two as its reference, from your own package:
`is3conv <package> <copy> <folder holding them>`; the launcher never uses
them. `make convzip` packs `is3conv.exe` with them in a `reference\`
folder for your own use. Release 1.0.0.0 distributes no converter ZIP, so
no InstallShield3 engine files are distributed with it.

### Optional: the InstallShield3 uninstaller

Releases (the MSI and the manual ZIP) include InstallShield Express
2.12's `UNINST.EXE` (unInstaller 2.20.924, the last of the IS3 line;
owner decision 2026-11-14, replacing InstallShield5.51's
`IsUninst.exe`), **unmodified**, with this project's
`UNINST.EXE.manifest` and the `IS3.UninstLook` folder beside it
(requireAdministrator; since 2026-11-15 the installer's Windows 95 look,
through a `version.dll` stand-in in that folder). When a setup installs
it as `%WINDIR%\uninst.exe`, `is3x86.dll` puts the folder and the
manifest beside that copy too, and makes the engine install it
even over an `uninst.exe` with a higher version number. `make zip`
takes it from `UNINSTX` (default: the repository root's `UNINST.EXE`)
and refuses any other version. The Windows-folder copy stays when the MSI
is removed (the programs it uninstalls may still be there).

> **Disclaimer.** `UNINST.EXE` is third-party software (InstallShield;
> a registered trademark of Flexera Software LLC). It is not covered by
> this project's MIT license, is not affiliated with or supported by its
> rights holder, is included without a license from them, and is
> provided as-is, without warranty, solely to uninstall InstallShield3
> programs. It is optional: delete it and setups use the package's own
> uninstaller. Once installed as `%WINDIR%\uninst.exe` it uninstalls
> every InstallShield3 program on that computer, including earlier
> ones. Full text in [NOTICE.txt](NOTICE.txt).

| `UNINST.EXE` (ISX 2.12) | |
|---|---|
| version | 2.20.924.0 |
| size | 299,520 bytes |
| MD5 | `72827d5d38d38a46231cb38e1f3fc5e3` |
| SHA-256 | `ca9e0684c9a71fd4a8157418d415ab29a7fdf2a8651799bc9820db7ea9c54384` |

`UNINST.EXE` is not in this repository and is not needed to build the
launcher. To use it with your own build, supply your own copy from
InstallShield Express 2.12 (1999), and put it next to `setup32.exe` together
with the `UNINST.EXE.manifest` and the `IS3.UninstLook` folder that
`make win` writes to `src32/` (all three together: Windows refuses to
start `UNINST.EXE` when its manifest names a missing folder). To
take both out of an `.msi` without installing anything, do an
administrative install:

```
msiexec /a "<package>.msi" /qb TARGETDIR="C:\extract"
```

The manifest (run as administrator, the Windows 95 look) works because the
file has no manifest of its own; Windows uses a manifest inside an exe
in preference to one beside it. Only another package's own uninstaller,
installed later without this launcher, could replace the copy in
`%WINDIR%`.

## Building

```
cd src32
make icons        # once: regenerate res/*.ico from ../setup.exe, ../_setup.dll
make w95icons W95ICONS=<folder>   # optional, once: Windows 95 message-box icons
make check        # portable core: unpack ../_INST32I.EX_ and compare
make win          # setup32.exe, is3x86.dll, is3conv.exe, tools
make zip          # manual drop-in ZIP (the launcher and its files)
make convzip      # converter ZIP (is3conv + reference)
```

`make check` compares against `re/extracted`, which you create once with
the independent Python reference (split the container, then decompress
each member):

```
python re/is3pack.py _INST32I.EX_ re/extracted
for f in re/extracted/*.bin; do python re/blast.py "$f" > "${f%.bin}" && rm "$f"; done
```

Build flags, design notes and every deviation from the original:
[src32/README.md](src32/README.md).

## Testing

The Win32 code is tested natively on Windows with the harnesses in `re/`
(`*_test.c`); each file's header has its build line and usage. There is no
Wine-based test path.

## Layout

| path | contents |
|---|---|
| `src32/` | the port (C99 + Win32 ANSI APIs, MinGW-w64, 32-bit only) |
| `msi/` | how the MSI is built (DevStudio 9; the project itself is not here) |
| `re/` | reverse-engineering tools (Python), harness sources, `FINDINGS.md` |
| `HANDOFF.md` | project state, decisions, test results, corrections log |
| `.clauderules`, `CLAUDE.md` | working conventions for this project (Claude Code reads them) |

## License

MIT, see [LICENSE.txt](LICENSE.txt). Third-party notices: [NOTICE.txt](NOTICE.txt).
