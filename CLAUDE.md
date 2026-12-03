# InstallShield3 launcher port

Reverse engineering the 16-bit InstallShield3 `SETUP.EXE` and
reimplementing it as a 32-bit x86 launcher for modern Windows
(XP and newer), built with MinGW-w64, staying faithful to the original.

## Read these first, in order

1. **`HANDOFF.md`** — project state, verified findings, current blocker,
   roadmap, and a corrections log of beliefs that turned out wrong.
2. **`.clauderules`** — conventions, build flags, fidelity rules,
   testing discipline.
3. **`re/FINDINGS.md`** — the authoritative reverse-engineering record
   (~54 KB), with addresses and disassembly.
4. **`src32/README.md`** — build and design notes for the port.

## One task per session

Run `/clear` between tasks to keep context small. Before clearing,
make sure findings are recorded in `HANDOFF.md` / `re/FINDINGS.md`,
because the next task starts by reading those files fresh. At the end
of each task, remind the user to run `/clear`.

## One-line status

The launcher now drives the Rugrats (v3.00.104) engine to a completed
install, by probing the engine and passing switches on the command line
instead of `_INS0432.INI` (field-tested 2026-11-12), with all wizard
bitmaps rendering once the package's `DIALOG.BMP` (wrong Mac fork) was
replaced. The bootstrap dialog now waits for the engine's `LOGO_MSG_LOGOCLOSE_30`
like the original (field-tested 2026-11-12). `-z1` traced (no-op in both
engines, now sent by default like the original). See `HANDOFF.md` §2.
Owner decision steps 3-4 done (2026-11-12): `_ISDEL` is a separate
agent process (`setup32.exe -isdel`, latch quirk included), the launcher
writes `_delis43.ini`, extracts only `sub_1B18`'s gated engine set, and
exits when its dialog closes (`-SMS`: on DELDONE). Field-tested on
Rugrats 2026-11-12: install completes with shortcuts, launcher quits
on dialog close, agent deletes the temp set after the engine exits.
Path A item 4 done 2026-11-12: MIF/SMS is switch forwarding only (the
engine writes the MIF); the port's `[Mif]` reader and `-m`/`-m1` handling
fixed, harness-tested. Path A item 5 done 2026-11-12: `SharedErrors` is
`_iserr31.ini`'s section of four `_SETUP.DLL` error texts the engine uses
before its resources load; the port now writes it (harness-tested).
Path A item 6 done 2026-11-12: the classic `ISBarCls` progress gauge is
ported (`gauge.c`), fed like the original; DIALOG 7500 now matches the
original pixel for pixel (`%P` = `[Startup] AppName`, 16-bit layout
units, System-font gauge text); harness-tested, not field-tested. Path A item 7 done 2026-11-12: Common Controls v6 in the manifest
(themed error boxes; DIALOG 7500 and the gauge unchanged), harness-tested.
2026-11-12: Program Files (x86) default -- `setup32.exe` injects
`is3x86.dll` into the engine to rewrite the wizard's "C:\Program Files"
to the (x86) folder (`setup32x64.exe`, which kept the 64-bit default,
was removed 2026-11-13) (HANDOFF
§2). Field-tested on Rugrats 2026-11-12: wizard defaults to (x86). The
Choose Directory list (a GetOpenFileName folder picker) is redirected
too, via a GetOpenFileNameA hook; field-tested on Rugrats 2026-11-12.
Path A item 8 done 2026-11-12 (owner's redesign): `is3x86.dll`, now
injected on every Windows, answers NT 4.0 to version queries made by
script builtins only, and stands in for `dsetup.dll` (`DirectXSetup`
returns success); Full Tilt! Pinball gets past its OS refusal to the
wizard; field-installed 2026-11-12. v061 also needs NT 4.0 at its
start-up "major == 4" new-shell test, else no shortcuts (fixed). Field-
tested 2026-11-12: Full Tilt and Rugrats both install with shortcuts.
Next: Path A item 9 (owner request 2026-11-12): substitute InstallShield5.51's `IsUninst.Exe` (repo root) for the package's `uninst.exe`
automatically; design notes in HANDOFF item 9. Owner decision
2026-11-12: the port deploys via an `NtVdm64` `INSTALLSHIELD3` mapping
(owner builds the MSI in DevStudio 9 later), `IsUninst.exe` loose beside
the installed `setup32.exe`, and the launcher takes the package path from
the mapped command line. Done 2026-11-12: `uninst.exe` install traced in
both engines (FINDINGS), and the `-is3pkg"%m"` package-path switch
(host- and live-tested, not through a real NtVdm64 mapping). Done
2026-11-12: the `uninst.exe` read hooks in `is3x86.dll` (5 APIs, engine
image only; `IS3_X86_UNINST` from the launcher), harness-tested, not
field-tested (HANDOFF item 9). 2026-11-12 field run: Rugrats went to
the 64-bit Program Files (dialog rewrite is display-only there); fixed by
rewriting script `GetPrivateProfileStringA` values; field-tested
2026-11-12 (Rugrats in Program Files (x86), PROGRA~2 uninstall entry). DX5 prompt
(owner decision 2026-11-12): `is3x86.dll` wraps `EXCUSDLL.DLL`'s DirectX
checks to report "installed" and logs script DLL calls; harness-tested,
field run 2026-11-12: no DX5 offer, real DLL answered installed itself
(HANDOFF §2 Program Files box). Item 9 field-tested 2026-11-12:
both games install with `%WINDIR%\uninst.exe` = IS5 5.51.138 and IS5
uninstalls both cleanly from Apps. Done 2026-11-12: the original's `SETUP.BMP`/`SETUP16.BMP`
background bitmap (traced in FINDINGS; `bgbitmap.c` + `statusdlg.c`:
bitmap centered, dialog bottom right, closed with the dialog), host-
harness-tested 27/27 (`re/bgbmp_test.c`), 8-bpp palette path untested.
Field run 2026-11-12: Full Tilt's 8-bpp `SETUP.BMP` was refused by the
port's bound check; fixed to allow the original's 10-byte slack (HANDOFF
§2), harness-tested; field run 2026-11-12: `setup16.bmp`
shown correctly (owner removed `SETUP.BMP`, so the 8-bpp fix is still
harness-only). Path B started 2026-11-12 (owner: Path B + OTVDM
fallback, offline converter): `is3conv.exe` copies a pure 16-bit
package and adds a `_SETUP32.LIB` with its own `_ISRES.DLL` converted
NE -> PE, plus `_INST32I.EX_`, and converts script-named 16-bit
resource DLLs (`MYWAV.DLL`); `is3x86.dll` stands in for MYWAV's
functions, serves `BWCC.DLL` with the real `bwcc32.dll` (owner choice;
built-in BorBtn fallback) and stubs `BC402RTL.DLL`. Field run 2026-11-12:
Barbie's converted copy runs to "Install has been completed" under the
32-bit engine. Barbie is a run-from-CD title: install it from a drive
root (CD/ISO or `subst`), see HANDOFF §2 top entry. 2026-11-12: a user `-f<name>` is now qualified and rewritten
to the full path like the original (Reading Blaster uninstall shortcut;
field-tested 2026-11-12). Its uninstall leaves the Start menu folder:
a bug in the game's own scripts on NT; owner chose a workaround:
`grpfix.c` in is3x86.dll records created folders and, when a script
deletes a missing one, removes the recorded or shortcut-checked match
(harness 15/15, `re/grpfix_test.c`, not field-tested). `w95dirs.c` maps
`<WINDIR>\Desktop` / `Start Menu` and `C:\My Documents` to the All Users
folders for the engine's file calls (harness 15/15, not field-tested).
2026-11-12: multi-disk packages (Abrams, Fontographer) failed because the
engine starts the 16-bit `LZWSERV.EXE` for members spanning disks; owner
chose a 32-bit replacement: `lzwserv.c` (embedded, written as
`_INZ0432._MP`), protocol in FINDINGS "LZWSERV", harness-tested
(`re/lzw_test.c`); field-tested 2026-11-12: Fontographer and Abrams
install. 2026-11-12 (owner: "stay
faithful"): DIALOG 7500, icon 7001 and STRING 7111 come from the
package's own `_SETUP.DLL` (`setupres.c`); since 2026-11-13 no built-in
DIALOG 7500 / STRING 7111 at all (icon 7001 keeps SETUP.EXE's own);
harness-tested (`re/dlgprobe.exe`), not field-tested. 2026-11-12 (owner
request): shipped `src32/IsUninst.exe` = IS5 original + embedded manifest
(requireAdministrator, comctl v6; `addmanifest.exe`), loads comctl 6.0;
opt-in `-is3theme` themes the engine's windows via is3x86.dll activation
contexts (`re/theme_test.c` 8/8); field run 2026-11-12: Rugrats with
`-is3theme` installs with no visual anomalies, and the manifested
`IsUninst.exe` uninstalls it cleanly; Barbie with the theme installs
and uninstalls too (its BWCC dialog only shows for multi-game packages,
so BWCC + theme is harness-only). Cleanup 2026-11-12 (owner): all
diagnostic logging removed (`/log`, `IS3_DEBUG`, `is3log.c`, `is3x86.log`;
`/log` now forwards to the engine) and the engine theme is always on
(`-is3theme` gone); harness-tested, not field-tested. (The old
`IsUninst.Exe` blocker is gone: ISX 2.12's `UNINST.EXE` replaced it
2026-11-14 and `make win` completes, checked 2026-11-15.)
Full harness sweep 2026-11-15: all pass (hkredir, grpfix too); release gate in HANDOFF section 2 top entry.
2026-11-13: Full Tilt's "%s Wizard" fixed (Launcher SE v2.1's fill,
`statusdlg.c`); last test switch `IS3_X86_NOBWCC32` removed; public-repo
prep: MIT `LICENSE`, `NOTICE`, root `README.md`, allow-list `.gitignore`
(no third-party files), `make icons`, local git repo on `main` (not
pushed). The MSI is owner-led in DevStudio 9 (none built here).
2026-11-13 (owner, licensing): IS5 `IsUninst.exe` is the user's own
unmodified copy; we ship only `IsUninst.exe.manifest` (`make win`);
`addmanifest.c` removed; Common Controls 6.0 and `requireAdministrator`
(error 740 vs `asInvoker` start) confirmed via the external file. The OTVDM
fallback (HANDOFF §2 Path B entry, item 3) is dropped (owner decision
2026-11-14): pure 16-bit packages go through is3conv, not OTVDM. The animated `LgoBitmapCls` icon is ported (2026-11-15, owner: "do that"; `re/lgoicon_test.c` 20/20, not field-tested).
2026-11-13: MSI build spec in `msi/README.md` (owner: Basic MSI, install
to `Program Files (x86)\16-Bit InstallShield3 Support`); the launcher
now skips an unquoted argv[0] with spaces by matching its own path
(`is3_skip_argv0`, harness 16/16, not live-tested through a mapping).
Manual drop-in ZIP: `make zip` (user guide `src32/MANUAL.txt`), built,
Wine untested. Owner 2026-11-13: released builds keep the original
icons (NOTICE), omit `setup32x64.exe`, and ship the pre-manifested
IS5 `IsUninst.exe` (repo root; no external manifest); launcher
ProductName is "16-Bit InstallShield3 Support".
2026-11-13: first MSI built in DevStudio 9 (Template `AMD64;1033`) and
installed; the mapping needed the launcher to elevate itself
(`asInvoker` manifest + "runas" relaunch, `main.c` `elevate_self`) and a
second key for `InstallSHIELD` stubs; details in `msi/README.md`.

2026-11-14: launcher security hardening (System32-only DLL search,
private `_is3XXXXXXXX` extraction folder with an admin-only ACL, member
name checks, no package text as a format string), the stuck "not
responding" box fixed (engine itself no longer a "holder"; box closes
itself), and ISX 2.12's `UNINST.EXE` (+ external `UNINST.EXE.manifest`)
replaces IS5's `IsUninst.exe`, taking over any installed uninst.exe;
harness-tested, not field-tested (HANDOFF �2).
2026-11-14 (owner): visual styles dropped (`theme.manifest`, the
launcher's comctl v6); message boxes (engine, launcher, lzwserv) and the
engine's About box get the Windows 95 look via shared `w95box.c`
(`re/w95box_test.c` 17/17); harness-tested, not field-tested (HANDOFF �2).
2026-11-14: XP SP0 / pre-SSE2 CPUs (`-march=i586`, msvcrt printf);
subclass pointers in a process-local table (security); force-closed
launcher ends the engine (`enginejob.c`, kill-on-close job until the
handoff); seamless page changes under DWM (snapshots, `re/pages_test.c`).
All harness-tested, not field-tested (HANDOFF �2).
2026-11-14: Exit Setup no longer freezes half faded (it shows itself in
its WM_INITDIALOG; `pages_test` 5/5, not field-tested). The engine's
background-bitmap dissolve, the only unpaced transition in all 10 engines
surveyed (2.20.908 .. 5.10.145), is now paced to 25 ms per step
(`fxpace.c`; `re/fxpace_test.c`, not field-tested; HANDOFF �2). The
engines play transitions in script order themselves (before the first
dialog); the wizard-page bitmap dissolve now plays in view, not under
the page-change cover. A dissolve plays once per window: later
repaints (WM_ACTIVATEAPP after Exit Setup's Resume) are drawn
off-screen and land whole (harness case G, not field-tested).
2026-11-14: Finish no longer lingers after the background closes (the
page cover goes when the engine hides its background / quits its loop),
and the engine's top-level windows plus the launcher's SETUP.BMP window
and DIALOG 7500 get no compositor fade (`re/pages_test.c`: HEAD fails,
fixed 5/5; not field-tested; HANDOFF section 2).
2026-11-14: no compositor fade on ANY popup either (Choose Directory,
Explorer pickers, comdlg32's own boxes, BWCC): a thread-wide hook
(`fade_hook_thread`, `re/popfade_test.c` 6/6; not field-tested).
2026-11-14 field round 1: page snapshots now on their own thread (400 ms
wall-clock) and dropped when the status window shows (SimCity directory
page lingered); Barbie's MYWAV loop stops at the engine's quit. Open:
Full Tilt's end-of-setup maxis.exe launch, Reading Blaster fullscreen
flicker, message-box gap (HANDOFF section 2 top entry). Then: engine
background repaints always off-screen (fullscreen flicker, fxpace case H);
ShadowPlay stall fixed: engine broadcasts no longer wait on windows that
do not answer (re/bcast_test.c). The "intermittent fade-in" was the
harnesses sampling a covering window (now reported as skips). Message
boxes take the Windows 95 layout (w95box.c mb_relayout; w95box 27/27),
MS Sans Serif 8, wrapped as on an 800 px screen; disk-meters panel sized
as at 800x600 (re/vbarsize_test.c). Windows 95 message-box icons
built in from the owner's copies (make w95icons; not in the repo; NOTICE).
Windows 95 title bars and frames on message boxes, wizard dialogs,
the old-style picker, captioned backgrounds, DIALOG 7500 (w95box.c
w95_frame_hook; re/frame_test.c), not field-tested.
Full Tilt's autoplay relaunch: confirmed working 2026-11-15 (closed).
2026-11-15: Reading Blaster no longer opens its Start menu folder
(regression, same class as Full Tilt: an engine `WinExec`; HANDOFF
field-round entry). Uninstaller Windows 95 look (owner): `version.dll`
stand-in (`verproxy.c`, theme-only build of x86redir.c) in the private
assembly `IS3.UninstLook` named by `UNINST.EXE.manifest` (comctl v6
dropped); `re/uninstlook_test.c` 9/9 on the real UNINST.EXE, not
field-tested; MSI needs the new component (msi/README).
2026-11-15 owner field checks: Full Tilt autoplay, Reading Blaster's
folder, second install over the hidden manifest all OK (closed);
ShadowPlay still stalls (needs a fresh wait chain). Apps details done
(owner, in 1.0.0): `appsinfo.c` in is3x86.dll fills missing Publisher /
DisplayVersion / DisplayIcon / EstimatedSize at the engine's exit from
the InstallationInfo key, App Paths and the log folder
(`re/appsinfo_test.c` 34/34, `re/appslive_test.c` 7/7 on the real DLL);
not field-tested (HANDOFF section 2).
2026-11-15 docs pass: README splits what is original from what is fixed
or added and extends the engine-only comparison; HANDOFF section 5
deviations table brought up to date. Gate groups 2-6 remain (ShadowPlay,
field round, platforms, MSI, release decisions).
2026-11-15: ShadowPlay stall: engine and UNINST.EXE Program Manager DDE
now go through `ddecli.c` (no waiting on any program's silent window;
cross-process SendMessageA capped at 5 s); `re/ddecli_test.c` 18/18,
regressions pass; Vista+ only (XP keeps stock DDEML, owner); not
field-tested (HANDOFF gate group 2).
2026-11-15: the ShadowPlay stall's real cause: the engine broadcasts to
`(HWND)-1` (16-bit HWND_BROADCAST sign-extended), which the SendMessageA
hook missed, so the 11-14 broadcast fix never applied
(`is_broadcast()`, x86redir.c; found with `re/stallwatch.exe`).
Field-tested by the owner 2026-11-15: no stall while recording, and a
faster handoff to the engine. Gate group 2 closed.
2026-11-15: GDI scaling ("System (Enhanced)", owner DPI request) for the
launcher, UNINST.EXE and the engine (external `_INS0432._MP.manifest`,
Windows 10 1703+); true DPI awareness ruled out (pixel layouts);
`re/gdiscale_test.c` 4/4, not tested at 125 % or on XP. Launcher
FileDescription "32-Bit Setup Launcher (InstallShield3)". Dialog
transitions: nothing to carry over (HANDOFF section 2).
2026-11-15 owner Sandbox round: Windows 95 popup menus (window and
context menus, `w95box.c`), Alt no longer brings back the default close
button, the Windows flag in empty icon slots, 75 x 23 message-box
buttons, and Reader 3.0's "Write.exe" readme opened with Notepad
(`x86redir.c`); `re/menu_test.c` 14/14, `re/write_test.c` 5/5,
regressions pass; not field-tested (HANDOFF section 2).
2026-11-15 owner round 2 (all seven packages install): flag icon now
`w98_windows.ico` and on taskbar buttons; monitor-sized backgrounds
cover the taskbar again (frame regression); shortcut targets quoted /
resolved (Mr. Photo, Abrams); Apps icon from the shortcut's own .ico;
setup32.exe stays until the engine exits (kill-on-close throughout);
Print'n Play's FindAllFiles(WINDIR) 30 s -> 0.5 s (component stores left
out of Windows-folder listings); Windows components' self-registration
reported done (ISX 2 OLEPRO32); focus back after an Explorer folder.
Open: meter icons clipped, 48-bit disk meters, SC2K dialog timing,
Reader's blue bar (HANDOFF section 2).
2026-11-15: engine dissolves in step with the refresh: each step held
the same whole number of frames, the fewest lasting >= 25 ms, on a
wall-clock schedule, waiting by `DwmFlush` (`fxpace.c` `fx_hold`; no
compositor: 1 ms Sleep). Covers, icon, gauge and scroll repeat were left
alone, with the reasons in HANDOFF. `re/fxpace_test.c` case I 16/16 at
240 Hz (HEAD: 6-11 frames a step); XP and 60/144 Hz not tested, not
field-tested.
2026-11-15 round-2 items: the free-space meter shows the real ratio on
big drives (`find_meter`, `re/dmeter_test.c`); LOGOCLOSE holds the engine
until DIALOG 7500 is gone again, as the original's spin did (SC2K;
`logo_broadcast` + `hold_minshow`, `re/logohold_test.c`); Reader's blue
bar is its own `SetColor`; meter icon clipping not reproduced (needs
screenshot). All harness-tested, not field-tested. Middle (transfer) bar:
overall progress as in the original; owner: "stay faithful" (no speed).
Full Tilt's Apps details fixed (3.00.077 creates keys level by level;
`re/appslive_test.c walk`, not field-tested).
2026-11-15: meter-icon "clipping" traced from the owner's screenshot: the
engine's own paint order (third column under the divider; kept, owner);
the panel's border now black (`panel_proc`, `re/hkvbar_test.c` 10/10,
not field-tested). 1.0.0 candidate ZIPs in `dist` for round 3.
2026-11-15 round 3 (Magaya): Windows' own caption buttons over ours while
the caption is held: fixed (`fr_proc` answers WM_NCUAHDRAWCAPTION 0xAE /
0xAF; `re/caphold_test.c` HEAD 2 FAIL, new 12/12), not field-tested;
the faint white line near the background's top went with the Windows 95
frame work (owner screenshot 2026-11-16, closed).
2026-11-15: Windows 95's minimize / maximize caption animation, traced from
the owner's Windows 95 `USER.EXE` (`re/`, not in the repo; 250 ms, HANDOFF
section 2): `w95box.c` `an_fly`, a layered window paced by `DwmFlush`,
compositor only; minimize flies to the taskbar's middle (the button needs
MSAA wide strings: owner decision pending). un-maximize animates too (USER.EXE 0x2AC9). `re/minani_test.c` 75/75, not
field-tested; owner's DWM-animation-after-ours report: harness windows lacked the
no-transition attribute; `w95_frame_hook` now sets it (minani 79/79).
2026-11-15: menus open without today's fade-in (owner): `mw_proc` takes the
menu window's layered style off at user32's WM_PRINT; `re/menufade_test.c`
4/4 (direct and through is3x86.dll; 2 FAIL without the fix), not
field-tested. Slide-open tried and dropped (owner).
2026-11-15: Windows 95 look audited against Windows 95's own `USER.EXE`
(`re/FINDINGS.md` "Windows 95 USER.EXE"; HANDOFF section 2): fixed caption
buttons (BF_SOFT, Marlett glyphs), icon / title placement and the
DLGMODALFRAME icon rule, 18 px hit slices, tool-window caption, push-button
frame / text / focus, message-box template (DLUs), popup-menu metrics, no
window-menu glyphs; kept: child caption 19 + 1, 3DLIGHT #C0C0C0, 800 px
wrap. `re/w95user_test.c` 32/32, regressions pass; not field-tested.
2026-11-15 round 3: `_SETUP.DLL` (Error 103) is checked before the
engine (Error 102), as the original's WinMain; the Windows flag now only
replaces Windows' blank program icon (no flag when the EXE has an icon:
launcher, engine, UNINST.EXE; `re/defico_test.c`), not field-tested.
2026-11-16: 32-bit time audit: no Unix timestamps (`time_t`) in the port;
three `GetTickCount` deadline compares made wrap-safe (logo icon, `_ISDEL`
hold, marker wait; HANDOFF section 2), `lgoicon_test` 20/20; the engines'
ticks too: `is3x86.dll` gives the engine image a clock started an hour
before it (no wrap mid-wait; their one `time()` is write-only), all 16
engine builds surveyed, and UNINST.EXE (same code); `re/tick_test.c`
8/8, look 7/7, ulook 9/9; not field-tested.
2026-11-16 (owner): no fade-out on a clicked menu item: `w95box.c`
`mw_click_by_key` turns a click on a command item into a real Enter on
it (Windows 11 fades only mouse choices, with no window); SysFader
refused for Windows 2000..10 (untested); `re/menufade_test.c` B..D
(HEAD 3 FAIL, now 17/17 linked, 13/13 via DLL); not field-tested.
2026-11-16 round 3: Rugrats passes (no Notepad in Sandbox: not a bug).
Chained scripts (Rugrats' QuickTime 3.0 Error 401, Reader 3.01 unstyled):
the engine starts its own image for an external SETUP.INS (opcode 0xE4);
is3x86.dll now injects itself into that child (`re/chain_test.c` 2/2);
field-tested 2026-11-16 (owner): QuickTime 3.01 and Reader 3 install
with the Windows 95 look, Notepad opens the readme at the end
(HANDOFF section 2 round 3).
2026-11-16 round 3: AT&T WorldNet installs; its Apps icon came from the
"Guest" shortcut's roam_gst.ico: the icon is now that of the main
program's own shortcut (first with no arguments), `re/appsinfo_test.c`
C3 (HEAD 2 FAIL, 39/39); field-tested 2026-11-16 (owner, round 4). Engine message boxes with
their own taskbar button are faithful (Windows 95 keeps a 4.0 program's
NULL owner; FINDINGS "MessageBox"); the caption flash already works
for owned boxes. Owner 2026-11-16: stay faithful (no owner added).
Magaya's reiconed stub: DIALOG 7500's icon now falls back to the
package's own SETUP.EXE (the -is3pkg .exe, else <pkg>\SETUP.EXE) before
ours, as the original's own module (`setupres.c` stub icons,
`re/stubicon_test.c` 14/14); field-tested 2026-11-16 (owner, round 4).
2026-11-16: free space audited in all 12 IS3 engines on disk (every check
saturates at 4 GB and compares unsigned: correct on big drives); the
built-in component dialog's "Space Available" (stuck at 4194303 K) now
shows the real figure (`x86redir.c` `find_space` / `hook_wsprintfA`,
`re/spaceavail_test.c` 3/3 both engine shapes), not field-tested. README:
NE-to-PE resource converter for `_SETUP.DLL`'s DIALOG 7500.
2026-11-16: WorldNet's 16-bit `CD32.EXE` deinstaller: stub swap to
EXE Builder's 32-bit stub works; its removal fails because the script
passes an unquoted `-f` log path with spaces; fixed by quoting it
(`uninst_quote`, `re/uquote_test.c` 8/8; HANDOFF WorldNet item).
Field-tested 2026-11-16 (owner): WorldNet uninstalls with the converted
`CD32.EXE` and the new `setup32.exe` over the MSI's; the stock 16-bit
`cd32.exe` still needs the SFX decision (deferred until after testing).
2026-11-16 round 5: blank message-box / status text after Print Shop: the
session's COLOR_SCROLLBAR was black and the Windows 95 color wrap turned
black static text gray; text colors equal to WINDOWTEXT / BTNTEXT are no
longer mapped (`c95_color`, `re/txtcol_test.c`: HEAD 0 px, fixed 1536 px),
field-tested 2026-11-16 (Full Tilt, same Sandbox). IS332, Reader Rabbit Preschool,
NICKOMATIC, Psrugratsuk, QuickTime, Reader standalone pass (HANDOFF). Same session: edit
edges kept (c95_is_target). File associations: the engine (install) and
UNINST.EXE (uninstall) now send SHCNE_ASSOCCHANGED at exit when they touched
class keys (an_wrap, re/assocnote_test.c 11/11), sent once the changes go
quiet (1.5 s) while the closing box is still up; install and uninstall
field-tested 2026-11-16. Combo boxes in every gray window highlight navy
(drop list and edit, late-created too; ISX 2 field-tested); a prompt closing
over the visible status window gets no page cover (Abrams, field-tested).
2026-11-16: font registrations get the real SysWOW64 path (Fonts key,
WIN.INI [Fonts], script AddFontResource; `x86redir.c` `fr_*`,
`re/fontreg_test.c` 13/13, field-tested 2026-11-16: round 6 C1-C3 PASS). Traced, both the original's:
RDL1's shortcuts page is its AskText DIALOG 10102; "Some elements could
not be removed" is the unInstaller's shared-file pass (missing SharedDLLs
value or failed self-unregister; FINDINGS). Round-6 Sandbox checks in
`dist\sandbox\Checklist.txt`.
2026-11-16 closing round: held caption PASS; Full Tilt's icon blinks (host,
OTVDM; too quick to see in the Sandbox). Leftover private `_is3*` folders
(17 on the host, engine set inside): packages without `_ISDEL.EXE` (Full
Tilt, SC2K demo, Abrams, Mr. Photo) started no deleter; now the agent
starts for any private folder, and the launcher sweeps stale ones at
start (`is3_isdel_sweep_stale`, `re/sweep_test.c` 24/24), not field-tested.
`dist\sandbox\Checklist.txt` now lists open items only.
2026-11-17 Sandbox recheck round: Rugrats Adventure Game, Fontographer,
Full Tilt, Mr. Photo, Abrams (it does have an Apps entry: FINDINGS
corrected), Let's Start Learning pass; disk meter and w95dirs field-
tested. Reading Blaster's blank Apps icon (GUIDE.ICO is a renamed EXE):
DisplayIcon now from the shortcut named like the product, real ICO files
only (`appsinfo_test` 43/43). The deleter is a standalone 32-bit
`_isdel.exe` beside setup32.exe again (owner; the `-isdel` fallback went 2026-11-17,
`re/isdelstart_test.c` 10/10). Both not field-tested (HANDOFF section 2). Status dialog chosen as at 800x600 (the engine's > 900 px test, `find_stat_width`; `vbarsize` 5/5), not field-tested. Windows 95 sounds (CHORD/DING via user32's NtUserMessageBeep slot), "(None)" cursors and no cursor shadow while setup is in front (`w95ui.c`, `re/w95ui_test.c` 16/16), not field-tested. Windows 7+ taskbar progress (yellow / red while a
box waits) and an About thumbnail button for the engine (`tbar.c`,
`re/tbar_test.c` 18/18: colors only while copying, yellow at the next-disk prompt, the launcher's own gauge too; UNINST.EXE's own bar, control 711, through the look DLL; thumbnail Cancel button and a composed preview following what is in front; 35/35), not field-tested; README / MANUAL updated; question boxes play the Chord; flag icon stays `w98_windows.ico`.
2026-11-17: field round (gate group 3) and 125 % closed (owner). Large
setup icon (owner: before the freeze, xBR): `re/iconscale.py` adds 16
(Windows' own shrink, reproduced), 32 (32 bpp), 48, 64, 128, 256 px to
icon 7001 beside the untouched 4-bpp original (`make` rule
`res/SETUP_EXE_7001L.ico`); `re/bigicon_test.c` 18/18 (16 / 32 px loads
pixel-identical to the old build); not field-tested (HANDOFF section 2).
2026-11-17 icon round: no thumbnail buttons / composed thumbnail in the
Sandbox: the elevated engine's window filtered out the taskbar's
thumbnail requests (0x323 / 0x326, UIPI), now let through; a main window
shown again is no longer subclassed twice (stack overflow); `tbar_test`
E / R (Low-integrity sender; HEAD 3 FAIL + crash, now 47/47), not
field-tested. Then (tbarwatch log): from about 3.00.10x the engine's
background (taskbar button) is class `InstallShield_Win`, with
`ISINSTALLSCLASS` a hidden window it owns; the watcher now takes either
class, visible and unowned (`tbar_test` M, 49/49), not field-tested. Field
2026-11-17: progress and buttons work; Cancel now acts as the background's
X (SC_CLOSE) or, with no caption, the page's Cancel (id 9, not IDCANCEL);
the thumbnail is exactly the dialog in front, at its own shape (owner),
read from its own surface (no repaint, no flicker), centered in a bitmap
of exactly the requested size with transparent margins (no stretch);
windows with their own button and About left out; the peek at the
window's own size with a fresh background, renewed every 250 ms while
up (`tbar_test` 67/67), not field-tested.
2026-11-17 (owner screenshot): the About thumbnail button is grayed while
the About box is up; a minimized setup's peek is the full-size scene
taken at SC_MINIMIZE (was a sliver at the top left); the quarter-second
background on restore is the Windows 95 restore animation (kept).
`tbar_test` A / N, 75/75; not field-tested (HANDOFF section 2).
Follow-up: About is matched by its caption beginning with the menu item's
words (the item is _isres.dll's "About...", the box "About InstallShield");
Show Desktop (no SC_MINIMIZE) keeps the page as the thumbnail: the watcher
keeps a picture under a second old (`tbar_test` 79/79, HEAD 5 FAIL), not
field-tested.
2026-11-17 (owner): About grayed under Exit Setup (any unowned dialog of
the engine without the gauge) and both buttons under any message box,
iconless ones too (`about_blocked`, `g_boxes`; `tbar_test` Q, HEAD 5
FAIL, 90/90), not field-tested. Rugrats' readme Notepad "shifted down":
traced, the engine passes no position (zeroed STARTUPINFO / WinExec) and
nothing of ours sets one; Notepad's own or Windows' default cascade;
closed: opens normally (owner).
2026-11-17: Alt+Tab's blank tile: Windows 11's Alt+Tab keeps a tile
answered after ~20 ms black, and the thumbnail composed the whole
background first (24 ms host) under the watcher's lock; now the window
in front is drawn alone, lock-free (1 ms; `tbar_test` J). About also
grayed under Browse (a disabled dialog of ours, and `tbar_modal` around
the engine's file pickers; Q). 97/97 (HEAD 88), not field-tested.
2026-11-17 (owner Sandbox): thumbnail Cancel grayed on the Finish page
(a page in front without a Cancel of its own, though the X still works),
and a thumbnail click grays both buttons at once (hold + watcher woken
by a thread message; About its own); `tbar_test` H / F (HEAD 5 FAIL,
103/103), not field-tested.
2026-11-17 (owner: Alt+Tab still blank; About like Cancel): the watcher
now hands DWM the thumbnail before anyone asks (`push_thumb`, DWM's
size learned or found by trying; no invalidation outside the peek):
Alt+Tab blanks a tile answered 60 ms late, but shows a bitmap already
set without asking. Live host check with the window's thread blocked:
old blank, new shown (scratch `atlive.c`). An About click grays both
buttons at once, Cancel grayed under the About box (`tbar_test` W / Z,
111/111); field-tested 2026-11-17 (owner, Sandbox: "everything works
with the thumbnails") (HANDOFF section 2).
2026-11-17 (owner): large setup icon redone by nearest neighbor from the
original 32 px (xBR images discarded; same size set; `re/bigicon_test.c`
D: exactly the original's pixel blocks, 18/18). Sandbox kit:
`InstallMSI.cmd` replaces and byte-checks every MSI-installed file
(`_isdel.exe` too) and makes Notepad the .txt / .log / .ini handler
(Windows 11's `txtfilelegacy` has no open command); `IS3Sandbox.bat`
menu for this round (C1 build in place, C2 Notepad); host dry runs
only, not field-tested (HANDOFF section 2).
2026-11-17 (owner screenshots): UNINST.EXE's taskbar thumbnails had a
blank header icon; windows with no icon in a process whose EXE has one
now get the EXE's icon at the screen's real sizes, sizes beyond the
EXE's images scaled up by nearest neighbor (`w95box.c`
`di_inject_exe_icon`); the Windows 95 caption is unchanged
(`w95_icon_injected`). `re/defico_test.c` x3, `ulook` 11/11;
field-tested 2026-11-18 (owner, Sandbox: icon round passes, large
icon and uninstaller thumbnail icon both).
2026-11-18: background blank for a moment after Alt+Tab: traced with a
scratch diagnostic build to restores from minimized (SC_RESTORE; the
window back on screen before its repaint), not the taskbar preview;
`tbar.c` `restore_whole` cloaks the main window and its page during
the restore and uncloaks them repainted (`re/peekflash_test.c` D:
HEAD 28-32 black samples, now 0; tbar 111/111). Round A (owner): still
blinked: the page is owned through the hidden ISINSTALLSCLASS window,
so every window whose root owner is the background is now cloaked
(peekflash E: old build 15/15 bad, now 0/30); not field-tested
(HANDOFF section 2).
2026-11-18 (owner): American spelling across docs, comments and harness
text (binaries byte-identical; `.clauderules`), "InstallShield5" as one
word. The minimize animation flies to the program's own taskbar button
(Vista and later under the compositor; MSAA, the third wide-string
exception; a server thread keeps the button list, 62-78 ms a lookup,
150 ms limit, else the taskbar's middle): `re/minbtn_test.c` 6/6,
`minani` updated; host-tested only, not field-tested (HANDOFF section 2).
2026-11-18 (owner): a version joins InstallShield5 with a dot
("InstallShield5.51", as "InstallShield5.5" was written). WINHELP.EXE
launches go to `%WINDIR%\winhlp32.exe` with the same arguments
(`x86redir.c` `winhelp_standin`; reverses 11-16's "no stand-in";
`re/winhelp_test.c` 4/4, old DLL 3 FAIL); not field-tested.
2026-11-18 (owner: "Pentium-safe"): the toolchain's prebuilt runtime put
CMOV into every start and SSE2 into `__matherr`; `rt586.c` / `rt586win.c`
stand in for those members, links use --disable-runtime-pseudo-reloc,
and `make cpucheck` (in `make win`) fails on any post-Pentium
instruction (no SSE of any kind, MMX, CMOV ...): 7/7 shipped binaries
clean, regressions pass; not run on a real Pentium. WinHelp redirect:
64-bit Windows only (32-bit runs WINHELP.EXE itself; untested there).
EXE Builder SFX "bridge" (owner idea): `dist\sfxprobe` asks the Sandbox
whether an all-"*" NtVdm64 key catches a version-less 16-bit SFX.
2026-11-18 RC1 round: Rugrats passes S1 on the 17:29 build (owner).
A page-thumbnail change under Exit Setup / About was tried and withdrawn
(owner: the page stays beside Exit Setup); code back at `dbfa558`,
build byte-identical to the 17:29 ZIPs (HANDOFF section 2).
Then (owner): the thumbnail closes when its About or Cancel is clicked
(`THBF_DISMISSONCLICK`, `tbar.c`; host probe: gone at the click,
stays without; `tbar_test` O, 117/117); not in the 17:29 ZIPs, not
field-tested.
2026-11-19: RC2-RC8 thumbnail About / Cancel focus rounds (HANDOFF).
RC9 (owner bug): the taskbar stayed over a restored background until
the page was clicked (the shell judged it while `restore_whole` had it
cloaked); `tbar.c` redoes the activation after a restore when the
taskbar is over a monitor-sized background (host probe with real
taskbar clicks: HEAD 2/6 stuck, fixed 0/6). RC9 worked in the Sandbox
but late (~160 ms, its first timer tick); RC10 acts at once (0-3 ms on
the host); field-tested 2026-11-19 (owner: restore, thumbnail focus
and Alt+Tab PASS). RC11: the blink after Win+D (a restore with no
SC_RESTORE) gets the same cloak and taskbar look (`peekflash` F: RC10
24-25 bad samples, RC11 0). RC12: no thumbnail picture while a restore
is cloaked or 150 ms after (rapid Win+D kept a half-drawn page; `tbar_test`
RS). Owner 2026-11-19: the restore flicker, Win+D too, is gone (2b closed).
RC13: About chosen from a window menu (the background's, or Shift+right-
click on the taskbar button) gets its OK focused like the thumbnail's
About (`tbar.c` `main_proc` -> `come_forward`; `tbar_test` MA, HEAD 2 FAIL,
134/134), not field-tested.
RC14: the thumbnail header showed Windows' blank icon for a moment while
the window's thread was slow to answer the taskbar (UNINST.EXE, owner);
every framed window's class now carries its icon, which the taskbar reads
without the thread (`w95box.c` `w95_class_icon`; launcher, engine,
UNINST.EXE; caption unchanged). Traced with scratch `dist\icoprobe`;
`defico` x3 and `ulook` 13/13 (HEAD 2 / 1 FAIL), live check with a deaf
thread, not field-tested. RC14 Session 1 all PASS (owner, 2026-11-19).
RC15 (owner request): a right-click on setup's or the uninstaller's
taskbar button brings the window up, restored if minimized, Windows'
jump list kept (`tbar.c` `rc_*`: low-level mouse hook, button looked up
ahead, acted on at the down on the window's thread; after Escape on the
jump list the front goes back to a monitor-sized background);
`re/rclick_test.c` real clicks 17/17 (no watcher: 6 FAIL), tbar 134/134;
not field-tested; RC15 ZIPs of 18:05 = `src32`.
RC16 (owner, Sandbox: RC15's right-click only flashed the button, setup
stayed behind, the taskbar stayed over it): the old harness clicked from
setup's own process, which Windows always lets take the front; now from a
helper process, flashes counted (HEAD 13 FAIL). The right-click never
activates: setup is restored / raised (no activation) once the jump list
is open, and takes the front when it closes by Escape (zero-pixel input
first: no flash), the taskbar dropped only then; `re/rclick_test.c` 36 ok,
0 flashes, tbar 134/134; not field-tested; RC16 ZIPs of 19:12 = `src32`.
RC17 (owner): an activated unowned message box (its thumbnail, button,
Alt+Tab) brings the background up with it, restored, right under the
box, taskbar behind a full-screen one (`w95box.c` mb_proc callback ->
`tbar.c` `ba_tick`; WM_NCACTIVATE too, for a box that opened behind);
`re/boxup_test.c` 15 ok (HEAD 6 FAIL), regressions pass; not field-
tested; RC17 ZIPs of 19:32 = `src32`.
`dist\sandbox\Checklist.txt` is the round (Session 2 starts with the
RC16 / RC17 lines R1-R9).
RC18 (owner, RC17 Session 2: R1-R4 PASS; taskbar late, dialogs flicker):
the right-click puts the taskbar behind a monitor-sized background by
z-order as soon as setup is raised, jump list kept open (`tbar.c`
`rc_drop_tray`; host probe `dist\rclickprobe\trayjl.c`), and no longer
ends with the two activations that blinked the page's caption;
`re/rclick_test.c` (RC17 7 FAIL; new clean 6 of 8, the 2 others the
known front-after-Escape flake), tbar 134/134, boxup PASSED; built
20:21: cpucheck 7/7, make check, peekflash, ulook 13/13; RC18 ZIPs =
`src32` byte for byte (`setup32.exe` a2658146...); not field-tested.
`Checklist.txt` is the RC18 round (Session 2 from the start).
RC19 (owner, RC18 Sandbox: right-click works; "make sure it focuses on the
main dialog every time"): when the jump list closes the wizard page gets
the front, never the background (`tbar.c` `rc_dialog_of`; refused takes
retried, 300 ms settle for a click on the background); `rclick` L / M
(RC18 FAIL), 0 FAIL 6 runs; build 21:15, cpucheck 7/7, tbar 134/134,
boxup, peekflash, ulook 13/13; ZIPs = `src32` (`setup32.exe`
a3cf24e1...); `Checklist.txt` is the RC19 round; not field-tested.
RC20 (owner, RC19 Sandbox: with an unowned box up, such as the directory
question, the right-click left the background down and nothing focused):
the main window is always restored and raised, the unowned box setup
waits on raised over it and given the front (`tbar.c` `rc_main_of`,
`rc_box`, `rc_target`); `rclick` N / O / P (RC19 8 FAIL); build 21:43,
cpucheck 7/7, tbar 134/134, boxup, peekflash, ulook 13/13; ZIPs =
`src32` (`setup32.exe` 03577203...); `Checklist.txt` RC20 round (R5b);
not field-tested.
RC21 (owner, RC20 Sandbox: nothing with Start open or no window active;
the page / box / Browse not navy on coming back): the taskbar found by
class (EnumWindows left it out then), Start no longer taken for the jump
list (closed by Escape / Win key, then the front taken), the desktop or a
minimized front counts as nothing, the background's own front acted on
at once (`tbar.c` `rc_trays`, `core_host`, `rc_nothing`); `rclick` Q-T
(RC20 14 FAIL; 104 ok, 3 runs); tbar 134/134, boxup, peekflash; ulook
12/13 (host, RC20 the same); ZIPs = `src32` (`setup32.exe` 75a57c93...);
`Checklist.txt` RC21 round (R5c, R10, R11); not field-tested.
RC22 (owner, RC21 Sandbox: right-click late, page not navy, Browse sent
behind the page; "Yes, remove it"): the taskbar right-click (RC15-RC21,
`tbar.c` `rc_*` + mouse hook) removed, a right-click opens only the jump
list again; RC17's message box bringing the background kept;
`re/rclick_test.c` deleted; tbar 134/134, boxup, peekflash, ulook 13/13;
not field-tested.
RC23 (owner, RC22 Sandbox: B1-B3 PASS): the disabled background,
brought up by its button / thumbnail / Alt+Tab, raises its ownerless box
and gives it the front (`tbar.c` `bd_tick`; `re/boxup_test.c` E, HEAD 2
FAIL, 18/18; tbar 134/134); not field-tested; RC22 + RC23 committed `fef149f`.
RC24 (owner, RC23 Sandbox): the enabled background, activated other than
by a click on it (button, thumbnail, Alt+Tab, restore), hands the front
to setup's front-most dialog (Confirm Directory's box, else the page;
`tbar.c` `bf_tick`; `boxup` F-I, HEAD 4 FAIL); an ownerless box comes
back with the background on Win+D, cloaked, raised, uncloaked in one
frame (`box_proc`, `rest_boxes`, DwmFlush + 1 ms; `peekflash` U: HEAD
6/6 restores bad, 0/18); tbar 134/134, pages, menufade, logohold, ulook
13/13, cpucheck 7/7; ZIPs 10:49 = `src32` (`setup32.exe` a91d60e3...);
not field-tested, not committed (`Checklist.txt` B5, B6).
RC25 (owner): no Windows 95 caption flight for a window without a minimize
button (message boxes, Exit Setup) going into or out of minimized (Win+D);
`w95box.c` `an_poschanging`; `minani` (HEAD 2 FAIL, PASSED); ZIPs 10:57 =
`src32` (`setup32.exe` b35b6405...); not field-tested; RC24 + RC25
committed `34b6ae5`. RC25 round refreshed 2026-11-20 (Session 2 running
order; HANDOFF gate item 2). Evening: Session 2 in Parts A-C as done;
`IS3Sandbox.bat` C4 (Apps details), W (WorldNet CD32), P (probe key),
D / DR gone, .wsb all read-only; host dry runs only.
RC26 (owner): framed owned dialogs stay up during the background's minimize
flight (`w95box.c` `an_hold_hide`, `re/ownfly_test.c` RC25 5 FAIL, 20/20);
no Exit Setup flicker after the thumbnail's Cancel (taskbar dropped by
z-order, `tbar.c` `tray_drop_z`; `tbar` I3 RC25 FAIL, 136/136); Apps entries
NoModify / NoRepair = 1 (`appsinfo.c`; 55/55, appslive 8/8); regressions
pass; ZIPs not rebuilt, not committed, not field-tested.
RC25 Session 2 Part A all PASS (owner, 2026-11-20 evening: ownerless box both
ways, Win+D, Rugrats pass); RC26 recheck is Session 2R (`Checklist.txt`).
RC26 ZIPs + commit `67ea5d8`. RC27 (owner's RC26 Sandbox): thumbnail Cancel grayed under
a modal dialog without Cancel (Confirm New Directory; `tbar` K5), menu animation
off while setup's menus are open (Sandbox slide; `mn_anim_pause`), the RC26 hold
on Win+D (`ownfly` W real Win+D 25/25), restored pages repainted with erase
(stale Explorer pixels; `TB_REST_REDRAW`); ZIPs built, not field-tested.
RC27 committed `71c8e26`; owner: its fixes work (N4-N6). RC28: no white flash in the
peek (`tbar.c` `push_peek`: the full-size picture set with every thumbnail push);
tbar 142/142, ZIPs built, not field-tested.
RC28 committed `fd3a16c`. RC29 (owner: copy stalls until a click, Rugrats / Abrams): every
DwmFlush wait bounded to 50 ms on a flusher thread (`w95box.c` `w95_frame_wait`;
fxpace, x86redir cover, tbar restore, flight); fxpace / minani PASSED, ZIPs built,
not field-tested (Checklist N9).
RC29 committed `5ff1e02`. RC30 (owner's recording: RC28's pushed peek had a light
background for 3 frames): only a fresh peek (PrintWindow background) is kept and
handed over (`tbar.c` `peek_keep`); tbar 142/142, ZIPs built, not field-tested.
RC30 committed `d764a9d`; still flashed (recording: the fresh peek's PrintWindow(0) background
is a plain fill in the Sandbox). RC31 (owner's `dist\peekprobe` screenshot): the peek's
background by PW_RENDERFULLCONTENT at the real pixel size, scaled (`tbar.c` `print_bg`);
tbar 142/142, peekflash PASSED, ZIPs built, not field-tested.
RC31 committed `ff3ec1c`; owner: flash unchanged (recording: DWM's own stand-in box until
setup's slow first answer; a picture set before DWM asks is ignored). RC32: a new peek is
answered at once with the kept picture (`tbar.c` `peek_answer_kept`), refreshes fresh;
tbar 142/142, peekflash PASSED, ZIPs built, not field-tested.
RC32 committed `233fc3d`; owner: fixed for an open setup, still after Win+D and on the first
hover. RC33: a minimized setup's peek handed over as kept with no copy (`peek_minimized_now`),
the first peek from the surface composition (opaque); tbar 142/142, ZIPs built, not field-tested.
RC33 committed `b1818cc`; owner: fine from the desktop, but quick rehovers on an open setup
flashed again. RC34: only the request after setup's own refresh invalidation is a refresh
(`g_peek_inval_at`), every other is a new peek answered at once; tbar 142/142, ZIPs built.
RC34 committed `d92f646`; owner: quick rehovers still flashed ("the 1.5 sec rule"). RC35:
every request answered at once from the kept picture, the next one composed after on the
engine thread (`IS3TbPeekCompose`); tbar 142/142, peekflash PASSED, ZIPs built.
RC35 committed `6a0cf72`; owner: peek works both ways. RC36: the thumbnail keeps the page
through Show Desktop (`g_cache_front`), no RC24 hand-over during a click / menu on the
background (`main_clicked_or_menu`); tbar 142/142, boxup PASSED, ZIPs built, not field-tested.
RC36 committed `09879bb`; owner: N10 a / b work. RC37: no hand-over when the activation comes
from setup's own window (About closing), the thumbnail cropped in Show Desktop's gap too;
tbar 142/142, boxup PASSED, ZIPs built, not field-tested.
RC37 committed `c8dfba4`; owner: About still flashed, thumbnail still bare sometimes. RC38:
the return from a modal box seen by the main window's reenable (`g_modal_back_at`), the
thumbnail guard remembers the last 8 front dialogs (`fronts_hidden`); ZIPs built.
RC38 committed `ea447f3`; owner: About mostly fixed (Space / Enter still flickered), N10d works.
RC39: the main window's active caption not drawn on the return from its own box (`nc_held`),
a restore's front dialog given the front while still cloaked (`rest_front`); ZIPs built.
RC39 committed `43d5a78`; owner: both work, but a taskbar-click restore was sometimes gray
first. RC40: the restore waits cloaked up to 150 ms for the shell's activation, then gives
the page the front (not for come_forward's own restore); tbar 142/142 x2, ZIPs built.
RC40 committed `03ec391`; owner 2026-11-21: "A full pass" (N10f field-tested; N2-N10 closed).
2026-11-21: RC40 final round written (`dist\sandbox\Checklist.txt`: Sandbox 1 Rugrats RC26 lines
+ Magaya B5 + light passes on Full Tilt / Abrams, Sandbox 2 games 7, 9-11, Sandbox 3 probe, Host
animations; ~3 h 25 min); kit: C1 checks the kit is RC40 (`RC_MD5`), menu R copies C1/C3/C4 for
chat; host dry runs only. Nothing run yet (HANDOFF gate step 2).
2026-11-21: RC40 Sandbox 1 all PASS (owner). RC41: the taskbar dropped by z-order (`tray_drop_z`) is
made topmost again when another program takes the front or setup exits (`tbar.c` `tray_back`;
`re/boxup_test.c` C2 HEAD FAIL, now PASS; tbar 142/142); ZIPs built (15 of 15), not field-tested.
2026-11-21: RC41 round written out (`Checklist.txt` sections 8-14: Sandbox 2 X1-X3 + games 9, 10, 11, 7;
Sandbox 3; Host via new `dist\sandbox\HostChecks.cmd`); `AfterTheRound.txt` steps 1-8 expanded; menu
names each line, R adds the probe key / log; host dry runs only, nothing run on the round yet.
RC42 (owner, RC41 Sandbox 2 X1 PASS with a note): Exit Setup, chosen by its own button / thumbnail /
Alt+Tab, brings the background up under it as RC17's message boxes do (`tbar.c` `box_proc` -> `box_active`;
`re/boxup_test.c` J: RC41 4 FAIL, now PASSED; tbar 142/142, peekflash, ulook 13/13, cpucheck 7/7); ZIPs
built (15 of 15), kit RC42 (X1 c); not field-tested.
RC42 Sandbox 2 all PASS (owner, 11-20), four notes fixed in RC43: the peek composed off the
engine's thread (Abrams' copy stalled until the mouse moved; `tbar.c` `pk_thread`), UNINST.EXE's
taskbar bar held to the closing text, Mr. Photo's SETUP.BMP window takes the stub's icon
(`bgbitmap.c`) and its uninstall shortcut a quoted -f (`w_AddItemEx` + `uninst_quote`), Windows 95
sounds on their own waveOut stream (Barbie's music; `w95ui.c` `wo_play`); tbar 147/147, uquote 13/13,
w95snd PASSED; ZIPs built, kit RC43 (`Checklist.txt` 8b, Y1-Y5); not field-tested.
RC43 committed `dd37fea`. Round rewritten 2026-11-20 evening: Sandbox 2R = Y1-Y6 (Y5 the
peek, whose first answer RC43 moved to the composer; Y6 Rugrats with icon / Ding / C5), new
menu check C5 (setup-made shortcuts: target, quoted -f); host dry runs only, nothing run yet.
Committed `ddfad72`. RC43 Sandbox 2R (owner): Y2, Y3, Y5 PASS; Y1 FAIL (Abrams' copy still
stalls until the mouse moves, 31%). RC44: one Windows 95 sound at a time (`w95ui.c` `g_wo_seq`;
w95snd PASSED), one Explorer window per program folder (WUTL95's FindWindowA / WinExec,
`x86redir.c` `wutl_patch`; uquote 10a-c, stock FAIL), the uninstaller's yellow prompts brought
to the front (`tbar.c` `un_lift`) and the directory picker over its page in the thumbnail
(`pair_bitmap`); tbar 154/154. Stall NOT fixed (not reproducible on the host; RC43's composer
move measured to keep the engine's thread out of PrintWindow's compositor wait): kit menu S runs
the extended `re/stallwatch.c` for Z1. Same evening (owner): the uninstaller also forward on an
error box and at its completed message; setup takes the front back once its Start menu folder
window is up (15 s, WUTL95's Show too; uquote 10d, stock FAIL); tbar 158/158. ZIPs rebuilt
(`setup32.exe` 40c3a85e...), kit RC44 (Checklist
Z1-Z7, CRLF batch files); not field-tested. Committed `08380d7`.
RC44 Z1 capture (owner): the stall is the engine's script chain (a posted 0x432 only its top loop
turns into ISINSTALLSCLASS's WM_TIMER 100) dying after the LZW server exits; how it breaks not
known (FINDINGS "how the engine steps its script"). Owner: capture first: `stallwatch` v2 samples
the script object and engine flags (Abrams 2.20.908) and dumps 3 s into a freeze; host-tested on
a fake engine; kit copy replaced, no build change.
RC45 (2026-11-21): the second capture found the stall: the engine's copy wait (sub_4382F5)
sleeps again when the server's 0x65D / 0x65E is dispatched in the tick its pass began; `lzwserv.c`
`nudge_client` posts three WM_NULLs 20 ms apart (lzw_test LZWT_FAITHFUL/RACE: old stalls 6/6, new
0/6). The uninstaller's empty taskbar button after Yes (owner's recording): `w95box.c`
`w95_serve_icon_asks` answers the taskbar's WM_GETICON right after show (iconask 6/6). Built, kit
RC45 (Checklist Z1 hands-off x2, Z8); ZIPs built (manual 661ac29d...); a third RC44 capture showed both
stall cases (0x65D deadlock with the server waiting, 0x65E); not field-tested.
2026-11-21: RC45 round written out clean (no build change; kit = ZIPs = `src32`):
Sandbox A Z1 x2 + Z2 / Z4 / Z8 on Abrams, new Z9 (Fontographer, IS332 TWO hands-off:
the shared copy helper); Sandbox B Z3 / Z5 / Z7 / Z6; Sandbox 3; Host (Checklist section
12). Menu banner / labels, InstallMSI closing lines, AfterTheRound for RC45 (FAIL ->
RC46); host dry runs only, nothing run on the round yet.
RC45 Sandbox A (owner): Z1 x2, Z2, Z8, Z9 PASS (stall fix field-tested); Z4 FAIL (uninstaller
only flashed). RC46: `tbar.c` `tbar_force_front` (zero-pixel input, attach, SwitchToThisWindow,
retried 3 s) for the uninstaller's prompts; the Start menu folder window keeps the front and
setup's NEXT window takes it (`x86redir.c` `back_*`, RC44 hand-back gone); WINHELP.EXE shortcuts
-> winhlp32.exe on x64 (`w_AddItemEx`); kit C5 fails a WINHELP.EXE target. Host live
foreground-lock timeout is 0 (host harnesses never see a refused front). uquote PASSED (stock
10e / 11a / 11b FAIL), tbar 158/158, cpucheck 7/7; ZIPs not rebuilt; not field-tested.
Then (owner): the folder may open during the copy; only the next `#32770` that is not the copy
dialog (ISBarCls) counts, and setup's background is raised with it (`back_switch`); uquote 10f / 10g;
`setup32.exe` 533f0760.... ZIPs built (manual 8740d8e6..., members = `src32`); kit RC46.
2026-11-21 evening: RC46 round rewritten (no build change): Sandbox B1 = Z4 / Z10 / Z3 / new Z11
(Reading Blaster: the engine's own road to the folder-window rule), B2 = Z5 / Z7 / Z6, then
Sandbox 3 and Host; kit banner / closing lines / comments updated; host dry runs only.
RC46 Sandbox B1 (owner): Z4, Z10, Z3, Z11 PASS. RC47 (the three B1 notes): the uninstaller's
progress dialog forward at its first showing, splash not counted (`tbar.c` `un_lift_tick`;
tbar UF, RC46 3 FAIL, 163/163); the folder hand-back at once when the dialog came first, one
second of `LockSetForegroundWindow` against Explorer's second grab (`back_to_installer`;
uquote 10h); the help file quoted in WinHlp32 shortcuts (`hlp_quote`; 11a/b/d/e); kit C5 fails
an unquoted one. `setup32.exe` 39f912e5...; ZIPs built (manual 21f49e83..., members = `src32`); kit RC47; not field-tested.
2026-11-21 evening: RC47 round rewritten (no build change; kit = ZIPs = `src32`): Sandbox D1 = IS332 TWO Q3 / Q2 a / Q1,
Mr. Photo Q2 b / Q1, new Q2 d (Reading Blaster); D2 = Rugrats Z5 / Z7 + Q1, Barbie Z6; then Sandbox 3 and Host
(Checklist sections 10-13, next steps 15); menu banner / labels, kit comments, AfterTheRound; host dry runs only.
RC47 Sandbox D1 / D2 (owner): all PASS (Q1-Q3, Z5, Z6, Z7). RC48 (owner's Z7 request): a left or right click on setup's
disabled background brings its unowned box (Exit Setup, an engine message box) to the front, the background under it, no
Ding (`tbar.c` `click_box`, main_proc WM_SETCURSOR HTERROR); `re/boxup_test.c` K (RC47 K2 / K3 FAIL; K1 passes on the host
only: lock 0), PASSED x2; tbar 163/163, peekflash, ulook 13/13, cpucheck 7/7; `setup32.exe` dc6b5c09...; ZIPs built
(manual c0b8afdb..., members = `src32`); kit RC48 (Checklist: Sandbox E W1-W4 + Rugrats pass, Sandbox 3, Host). Sandbox E W1-W4 PASS (owner, 2026-11-21):
`click_box` field-tested. Left: Sandbox 3, Host, then the shutdown-reason RC (owner: go, after the round).
2026-11-21 evening: round part 2 written (no build change): `Checklist.txt` = Sandbox 3 S3-1..S3-6 (new S3-5: WorldNet's
Apps entry against the probe key) + Host H1-H5 / N7 / H4; next steps 1-8 to the release (`AfterTheRound.txt`: shutdown
reason RC49 + Sandbox F, freeze, DevStudio, MSI acceptance); kit comments / banners updated; host dry runs only.
Sandbox 3 (owner, 2026-11-21): all PASS, answer (a): the wildcard NtVdm64 key reaches a 32-bit program for CD32.EXE from
Explorer, cmd and WorldNet's Apps entry (args via %c); our keys still win. Left: Host lines.
Owner 2026-11-21, decision 4a: the bridge in RC49 (with the shutdown reason): own program `is3sfx.exe` (asInvoker), key
`ZZIS3SFX` (all "*"), the owner's unmodified `i32stubc.exe` shipped (NOTICE, not in the repo), Windows' own refusal text
for any other 16-bit program; design in HANDOFF gate 4a; not started.
2026-11-21: RC49 round written ahead of the build (`Checklist.txt` begins "RC49 round"): Part 1 Host
H1-H5 / N7 / H4 now on RC48; Part 2 Sandbox F F1-F12 on RC49 (bridge: WorldNet from Apps with the
stock cd32.exe, menu X = UNINWING.EXE refused; shutdown page during copy / uninstall, Abrams once).
Kit ready for RC49: InstallMSI.cmd copies is3sfx.exe / i32stubc.exe and adds ZZIS3SFX; IS3Sandbox.bat
C6 / X; bridge temp folder `_isexesfx__XXXXXXXX`; host dry runs only, no build change.
2026-11-21 RC49 work (owner host recording): thumbnail About / Cancel with Start open now posted once setup
has the front (`tbar.c` `defer_post`; box opened gray, button lit), and Windows' attention flash is stopped for
every setup window but icon message boxes (`tbar_showing`, owner request); `tbar_test` DF (HEAD 0/4, new 4/4),
tbar 163/163, boxup, peekflash, ulook 13/13; not field-tested. Peek with Start open still shows DWM's stand-in: open.
2026-11-21 evening: RC49 round rewritten (no build change): Part 1 Host runs on src32's RC49 work (46ab6463...;
HostChecks names it), H8 note on the peek -> new decision 4f (AfterTheRound 3e: time-boxed try in RC49 or known issue),
F13; the bridge written while Part 1 runs, the shutdown sentence after its form; Sandbox restart route and a probe-
screenshot fallback for F6; host dry runs only, nothing run on the round yet.
2026-11-21 RC49-pre1 (owner's Host: H6 FAIL first try, H4 / H7 PASS, peek flash Start open and closed): Escape for
Start retried every 300 ms (4x), About held up to 1.5 s (`tbar.c`; `tbar_test` DF + TBAR_STARTDEFER_LOSE: old 0/3, new 3/3);
no caption-button tooltips / Snap Layouts (`w95box.c` WM_NCHITTEST -> HTOBJECT, mapped back; `re/captip_test.c` HEAD 2
FAIL, 9/9); scratch diag log (`TB_DIAG`, Desktop\is3diag.log) in the Sandbox G kit (`setup32.exe` 33b6b32e...); not
field-tested, not committed.
2026-11-21 evening: round rewritten (no build change): `Checklist.txt` = Sandbox G G1-G9 + Host
H1-H8 / N7 / H4 on the same RC49-pre1 build (peek counted in both, logs from both), next steps 1-11
to the release, Sandbox F for RC49; `AfterTheRound.txt` the same steps in detail; `HostChecks.cmd`
moves an old log aside and copies form + log; host dry runs only, nothing run on the round yet.
Same evening (owner): setup.cmd runs `InstallMSI.cmd /auto` at logon, which then opens the checklist and
the menu (un-elevated, via explorer.exe); host-tested with stubs, not in a Sandbox.
Sandbox G (owner 2026-11-21): G1-G9 all PASS; every peek answered at once (the flash is Windows'). The uninstaller's
watcher is now woken by its own windows showing (`tbar.c` `un_on_show`; `tbar_test` UW 137 -> 21 ms), not rebuilt
(RC49; F8b); the kit turns Sandbox animations on and opens Programs and Features at logon. Next: Host lines.
RC49-pre2 built (same evening; still with the log): `setup32.exe` a65c2725..., `version.dll` da8d9018...; ZIP built, kit
RC49-pre2 (`Checklist.txt`: Host lines next, optional Sandbox P); not field-tested; committed `5d5783d`.
2026-11-21 night: round rewritten (no build change): `Checklist.txt` = Host lines now (section 4), optional P,
then on RC49 Sandbox F (F1-F13) and new Sandbox S (S1-S10: a light pass on packages 2, 4-8, 10, 11, the last
sweep before the freeze); `AfterTheRound.txt` step 7 = 7a F + 7b S; kit banner / labels / closing lines; host dry runs only.
Host lines + Sandbox P (owner, 11-21 night): ALL PASS (H8: no gray box: 3e closed). Then (owner): Show Desktop
(Win+D / Win+M) has no flight either way, as Windows 95 / 98's shell: `w95box.c` `an_poschanging` (a minimize sent
from another thread outside the window's own WM_SYSCOMMAND; host probe in FINDINGS); `minani` HEAD 7 FAIL, now
PASSED; `ownfly` W 24/24; regressions pass; Sandbox F F14. Then (owner): the taskbar's Show Desktop corner too (same
shape as Win+D), but Win+M / Win+Shift+M KEEP the flight: told apart only by the keys (held: GetAsyncKeyState; a quick
tap: the M's key-up by raw input, `an_keys_thread`; the hotkey's key-down never reaches raw input); restore falls back to
the last button found; `minani` HEAD 9 FAIL, 4/4 PASSED; ulook 13/13 (absolute paths); src32 6844d105..., ZIPs not.
2026-11-21 late night: round rewritten as "RC49 round", steps 1-10 to the release (no build change):
now Host H9-H12 (Show Desktop on src32's build via `HostChecks.cmd`) and decisions 4b-4d; then the
shutdown probe, RC49, Sandbox F (renumbered F1-F12, Show Desktop = F6) and Sandbox S; kit scripts
updated (menu banner / labels, InstallMSI closing lines, setup.cmd check); host dry runs only.
Owner's Host H9-H12 on 6844d105: H9 / H10 / H12 FAIL (Win+D and the corner still flew): setup is elevated,
and Show Desktop reaches an elevated window as WM_SYSCOMMAND sent in from another thread (scratch sdprobe3.c,
FINDINGS table); `an_poschanging` now lets "sent in" decide, command or not; `minani` + elevated shape (HEAD 3
FAIL, PASSED, also run elevated); regressions pass; `setup32.exe` ad19c85c..., ZIPs not; H9-H12 rerun next.
Owner's host rerun: Show Desktop works. The corner with Start open over a full-screen setup minimizes nothing:
Windows' own (plain window does the same). The jump list's Close window left the taskbar over the background
(Start keeps the front, Exit Setup never activated): `tbar.c` main_proc holds an outside SC_CLOSE until setup
has the front (thumbnail Cancel's road); `re/jlclose_test.c` HEAD FAIL, 3/3 + 4/4 elevated; `setup32.exe`
81c16cb3..., not field-tested. Peek flash: DWM's stand-in when the answer is > ~40-100 ms late; the request waits
for the engine's thread (FINDINGS table); options (proxy window / native peek / known issue) for the owner.
Owner: proxy window. `tbar.c` g_pic: a hidden window on a thread of its own, registered as the main window's tab
(ITaskbarList3::RegisterTab), owns the taskbar picture (iconic attributes, DWM calls via pic_of, thumbnail buttons)
and forwards clicks / X / commands to the main window; scratch proxytry.c owner-checked (no flash); `re/picproxy_test.c`
10/10 (requests back in 0 ms with the engine stalled; 1407 ms without), regressions pass; `setup32.exe` dda190fa...;
not field-tested: owner's Host round H13-H19 (Checklist section 3).
Owner's run: the proxy still flashed, broke the thumbnail's right-click menu look and its title; owner: purge every
thumbnail-hover fix. Done: proxy removed (picproxy_test deleted), and RC28 / RC30-RC35 / RC43-composer peek code
removed, the peek back to RC27's (fresh picture per request; Windows' gray stand-in accepted); RC29 and RC36 / RC44
kept; the jump-list fix kept. Regressions pass; `setup32.exe` 8a7ca3b9...; Host round H18 / H20 / H15 / H19 / H4 next.
Owner's host run: corner over full-screen setup and the gray peek = known Windows quirks; jump list (Exit Setup not
forward) and an orange flash on the thumbnail's Cancel seen once; a TB_DIAG logged run: both worked (setup in front
in 31 ms, boxes in front at 94 / 109 ms): intermittent, likely a slow cold Start, for Sandbox F. Log lines kept
(TB_DIAG only); src32 back to the normal build 8a7ca3b9...
Shutdown probe (owner's host): Windows closes at once a program that answers yes, so a reason shows only with no;
owner chose 4e (ii): while files copy (gauge up) or are removed (UNINST bar), every top-level window answers
WM_QUERYENDSESSION FALSE with the sentence (`tbar.c` sd_*, Vista+ only); the script's own ExitWindowsEx lifts it
(`x86redir.c` hook); `re/sdblock_test.c` 13/13, regressions pass; `setup32.exe` 253c363b...; real page: Sandbox F.
Round rewritten (owner, no build change): decisions 4b-4d now, then RC49 = + the bridge (+ an
ExitWindowsEx harness case), Sandbox F F1-F14 (F3 / F4 = the Host's jump-list / thumbnail-Cancel lines on
the Sandbox's cold Start), Sandbox S; no Host lines; kit scripts updated; host dry runs only.
XP VMs (owner, Hyper-V): XP x64 SP2 reads the NtVdm64 keys (a double-click on a 16-bit IS3 stub starts
setup32.exe; test keys `dist/xp/IS3test-add.reg`); with XP's Luna theme its caption showed under ours: fixed for
RC49 (`w95box.c` `w95_untheme_frames`: no compositor -> SetThemeAppProperties without STAP_ALLOW_NONCLIENT +
WM_THEMECHANGED); Windows 11 regressions pass (the path never runs there); XP judges it (Checklist 9, X2 / XS1).
2026-11-22: round rewritten for XP (owner: "x64 XP testing round before DevStudio"; no build change): steps 1-10 =
decisions, XP reference runs XR1-XR6 now on RC49-pre2 (the ORIGINAL 16-bit setups on XP SP0 vs our port: Program
Group route, RRIRJ2's missing shortcuts, Rugrats' System Detection box), then my XP traces + the watcher running
without a taskbar (uninstaller lift / About focus / box bring-ups on XP, Vista) + the bridge = RC49, Sandbox F / S,
the XP round on RC49 (Checklist section 9: XP x64 X1-X13 incl. Full Tilt, Abrams, WorldNet's bridge; XP SP0
XS1-XS5), freeze, DevStudio, MSI acceptance in a Sandbox and on XP x64 (9b); nothing run yet.
Step 3 (owner, 11-22, genuine XP RTM VM): our port starts on XP SP0 and matches the ORIGINAL 16-bit setup there
(Start Menu route, shortcuts, chain, ARP details, UNINST.EXE Windows 95 look); RRIRJ2's missing shortcuts and
Rugrats' System Detection box (its own sound test, no audio in Hyper-V) are the packages' own; the Program Group
route and the all-garbage box text are XP x64 only (step 4 trace); no Luna band on XP RTM (X2 on XP x64 judges
the fix); B confirmed on XP SP0 too. Step 3 complete (HANDOFF gate item 2); next: step 4 traces, RC49.
Step 4 first half (2026-11-22): C / D / E traced statically and KEPT as the packages' own (RRIRJ2's
own "Windows 95" OS test gives NT the Program Group route, as the original on SP0; Rugrats' scripts
have no shell choice; its garbled System Detection box is sysinf.dll's unfilled buffer with no sound
device; FINDINGS "XP x64 traces C, D, E"); B fixed in src32: `tbar.c`'s watcher keeps running with
no ITaskbarList3, only the taskbar calls skipped (`re/notb_test.c` 8/8, HEAD N1-N3 FAIL; tbar 163/163,
boxup, sdblock, jlclose, peekflash, ulook 13/13, cpucheck 7/7); not committed, not field-tested.
Next: the bridge, sdblock S6, README / MANUAL lines for D / E, the .reg files, then RC49.
Decision 4b (owner, 2026-11-22): floor XP SP0; before the freeze XP x64 + XP SP0 (Checklist 9) and a
short platform pass (Checklist 9P, P1-P9) on Vista x64 RTM, 7 x64 RTM, 8.1 x64, 10 x64 22H2, 10 x86 1507; MSI
acceptance on XP x64 + 10 x64. Windows 2000 / 9x not supported (the original runs there; our binaries
import XP-only calls); README / MANUAL line due with D / E's (HANDOFF gate 4b).
2026-11-22: the XP x64 Luna band (fix A) was still there in an early run:
only under inactive captions; XP x64's theme ignores WM_NCACTIVATE's
lParam -1 and paints its taller caption over the client's top.
`w95box.c` `fr_proc` now hides the window for that call where no
compositor runs (probe `dist\xp\lunaprobe`); field-tested on XP x64
2026-11-22 (owner screenshot), not committed (HANDOFF fix A entry).
2026-11-22: round rewritten for the VMs (owner: "detailed next steps and VM testing rounds before DevStudio"; no
build change): new step 3b (owner, now, parallel to my step 4) builds the five platform VMs (rules, Hyper-V table,
expected quirks: no Aero on Vista / 7 in Hyper-V); new step 4 g, a VM kit `dist\vmkit\IS3test` (one copy per VM);
Checklist 9P written out (P1-P9 DO / SEE); test order after RC49: F, XP, platform (oldest first), S; section 10
has an RC50 rerun table by where the fix is; 9c (10 x64 MSI). Nothing run yet.
2026-11-22, after `7926e5f`: round rewritten again (owner: "more elaborate"; no build
change): files reach the VMs on a kit disk (`dist\vmkit\IS3KIT.vhdx`, MBR / NTFS, one VM
at a time; no VM disk opened on the host; screenshots on the host); step 3b click by click
in Hyper-V (Basic session, not Enhanced = RDP); 9P.4 a running order per VM. Nothing run yet.
Owner 2026-11-22: the EXE Builder bridge (4a) saved for later; RC49 and the round test the
base port across platforms (no is3sfx.exe / fourth key; Sandbox F F1-F11, WorldNet in
Sandbox S S9 / XP X10 with the converted CD32.EXE; P5 install only; known issue for 1.0.0).
Owner, same day: XP first: after RC49 the XP round (XP x64, then XP SP0), then the five new
VMs and the platform pass; the kit disk is made now (tried on XP x64).
RC49 built 2026-11-22: binaries as 7926e5f (setup32.exe 5bcdfbd9...), cpucheck 7/7,
`re/sdexit_test.c` 4/4 (the script's ExitWindowsEx lifts the block, through the real DLL,
restart privilege removed first); README / MANUAL Windows versions + the packages' own XP
behavior + WorldNet's uninstall not handled; ZIPs, kit RC49, VM kit `dist\vmkit\IS3test`
(make-vmkit.cmd, 555 MB). Next: the owner's XP round (Checklist section 9).
XP x64 round on RC49 (owner, 2026-11-22): X2, X4-X7, X9-X12 pass; X3b (Exit Setup not
forward) FAIL: XP never activates the disabled background, only WM_ACTIVATEAPP (TB_DIAG log).
RC50: WM_ACTIVATEAPP brings the unowned box too (`tbar.c`; `re/boxup_test.c` X, RC49 FAIL);
setup32.exe 76d6aacf..., ZIPs, kit and kit disk RC50; not field-tested. Open: _is3 leftover,
UNINST.EXE's completion X, WorldNet / QuickTime leftovers (compare on Windows 11). Next: XP SP0.
RC50 on XP x64: X3b works, with a brief flicker (owner). RC51: the page's navy caption and
rise held during the hand-over (`w95_on_nc_hold`, `re/boxup_test.c` X3); setup32.exe
448c1c21..., ZIPs, kit and kit disk RC51; X3b field-tested on XP x64 (owner). Next: XP SP0.
XP SP0 VM damaged (BSOD 0xED, then ERROR_FILE_INVALID; likely host-written NTFS): owner
repairs / rebuilds it. Files now go into VMs on a read-only ISO, `dist\vmkit\IS3KIT.iso`
(make-kitiso.ps1, IMAPI2, no admin; RC51 checked); the kit disk only for a log out.
XP SP0 on RC51 (owner, repaired VM): XS1-XS4 PASS, no _is3 left; XP round done but its
open notes. Next: the owner builds the five platform VMs, then 9P on RC51.
2026-11-22 evening (owner): the bridge (4a) is back for 1.0.0. Round
rewritten as steps 1-13: VMs, platform pass on RC51 + P10 (the wildcard
probe on each x64 VM, in the ISO's SFXPROBE), RC52 = the bridge
(setup32.exe unchanged), Sandbox F + new Sandbox BR, the bridge on the
five x64 VMs (VB1-VB6), Sandbox S, freeze, DevStudio, MSI acceptance.
Same night (owner: "more elaborate"): steps 3, 4b and 8 filled out
(ISOs by build, Setup's answers, a 4b table, VB running order).
Owner: Windows 95 sounds / cursors / highlight "on every Windows": before
win32u.dll (XP .. 10 1507) `stubhook.c` hooks user32's own kernel stubs
(MessageBeep's, SetCursor's, NtUserMessageCall's with a learned FNID),
highlight patched in gdi32 / lpk / usp10, PolyPatBlt stride by WOW64;
`re/stubhook_test.c` 38/38 on eight real user32 builds; for RC52, not
field-tested, not committed (HANDOFF; FINDINGS "user32 before win32u").
Third-party SFX stubs (owner): the launcher now also waits, after the
engine, for programs setup started from the package / private folder
(`pkghold.c`, `re/pkghold_test.c` 8/8), so an SFX does not delete its
folder under them; test SFXes (IExpress, WinRAR) in `dist\sfx`, Checklist
12b. Non-ANSI package paths (owner: fifth wide-API exception):
`ansipath.c` hands them on in 8.3 form (`re/ansipath_test.c` 14/14).
2026-11-23: round rewritten as the "RC52 round" (steps 1-15): RC52 =
src32's batch (no bridge), then Sandbox F + SX, all seven VMs on RC52
(XP SP0 / XP x64 again: the pre-win32u hooks run there; new lines P11,
W1-W3, U1 / U2 with `dist\vmkit\U1-folder.js` / `U2-user.js`), 4b, the
bridge as RC53, Sandbox BR, VB, S, freeze. RC52 built 2026-11-23 (`a79d1bb`;
setup32.exe 09a8764b..., ZIPs, kit, ISO RC52; harnesses pass except
hkofn / explfg, the same on HEAD). Next: Sandbox F (owner).
Round so far: XP SP0 / XP x64 all PASS on RC52 (U1 / U2, P10 (a) from
Explorer and ARP, P11); Vista: Exit Setup vanished behind the background on
a taskbar click (no compositor): fixed in `c5fd316`, RC52b built (setup32.exe
27150631..., ZIPs, kit, ISO); Control Panel there was Vista RTM's own.
Then: setup came up behind / minimized when started by a double-click
on the 16-bit stub (NtVdm64 + UAC; from cmd fine): the launcher claims the
front at start (`19a13b4`, `re/startfront_test.c`); RC52c built (setup32.exe
9127ad53..., ZIPs, kit, ISO), Vista recheck next.
Vista recording: back from minimized the background showed a frame without
Exit Setup (cloaked restore is Windows 8+ only): unowned boxes now come back
with it everywhere (`195db66`, boxup R); RC52d built (setup32.exe 7838e830...,
ZIPs, kit, ISO). Open: Start half-paint on Vista (Notepad control asked).
RC52d on Vista: 2 of 11 restores still bare (its fix keyed to SWP_STATECHANGED,
which Vista does not send) and the taskbar stayed after Win+D: restore told by
the last iconic state (`b357883`, boxup R2) and the taskbar dropped by z-order,
repeated 0.6 s (`5e7f947`, Vista-only); RC52e built (setup32.exe 5ab9a7f4...).
RC52e on Vista: taskbar fix works, Exit Setup still flickered on restores, and
Win+D with Exit Setup up kept the taskbar: the restore now paints the background
before the boxes return (`ee884df`, boxup R4) and the taskbar look runs its 0.6 s
through Show Desktop (`b345a38`); RC52f built (setup32.exe f4277314...).
RC52f on Vista: neither fix ran (TB_DIAG log): without Aero, Show Desktop minimizes
nothing and its way back gives the front to the Start button; a taskbar-button raise
goes under the hidden ISINSTALLSCLASS. Setup takes the front back, and the box goes on
top inside the raise (`78c44ae`); RC52g built (setup32.exe cf5932d7..., kit DIAG copy).
RC52g on Vista passes but for Start: setup drawn over the open / closing Start menu
(caught with the DIAG log): the XP x64 WM_NCACTIVATE hide ran on Vista too; now before
Vista only (`1e3eda2`); RC52h built (setup32.exe 6d3a5941..., kit DIAG copy).
Owner 2026-11-24: 1e3eda2 undone (VM view only; the in-guest sampler read Start on top),
back to RC52g everywhere (setup32.exe cf5932d7...); Start check deferred to a real Vista SP0.
Windows 7 x64 on RC52g (owner, 2026-11-24): installs / uninstalls pass; no-compositor
flashes as on Vista (DIAG run on 7 asked; HANDOFF RC52 entry). Abrams' folder window
opened an empty per-user folder: the user's Start menu now maps to All Users for setup
(engine file calls, explorer.exe launches, WUTL95's own calls; empty per-user copies
removed; UNINST.EXE falls back to All Users; `re/stmenu_test.c` PASSED, stock 11 FAIL),
committed `ff56ea0`; RC52i built (setup32.exe f1b8851c..., ZIPs, kit, ISO with an RC52i DIAG
copy 46252d6c...; Checklist RC52i block, SM1-SM3), not field-tested.
RC52i on Windows 7 (owner): the folder fix works. RC52j: thumbnail Cancel no longer hides the
page (a NOOWNERZORDER move left alone, boxup E4), no "Pin to taskbar" for setup / UNINST.EXE
(PreventPinning, re/nopin_test.c), and on trial (owner: else revert, be faithful) the page
painted at once when Exit Setup closes with no compositor (boxup P). Committed `f583fea`;
RC52j built (setup32.exe c1340007..., ZIPs, kit, ISO, DIAG 7b7f0e25...); Windows 7 recheck
J1-J4 in the Checklist; not field-tested.
RC52j on Windows 7 (owner): J2 / J3 pass; J1's gray patch after Resume
still in the recording (the DIAG log: painted at once in the guest, the
VM viewer lags); owner: "Revert, be faithful": the paint at a box's
close removed (boxup P gone), thumbnail Cancel and no-Pin kept; RC52k
built (setup32.exe 516f7aef..., ZIPs, kit, ISO, DIAG f431d784...);
J3 for setup and J4 left on 7.
Owner: J3 (setup never had Pin) and J4 (All Users only) pass: Windows 7 done.
8.1 x64 on RC52k: P7-P9 pass; the shutdown block never showed (shutdown.exe,
Start screen, Abrams): the DIAG log shows 8.1 asked setup's "MSCTFIME UI"
input-method window first, it said yes and 8.1 ended setup there. RC52l:
"IME" / "MSCTFIME UI" windows answer "not now" too, no reason of their own
(`tbar.c` `sd_ime`, `re/sdblock_test.c` S2b, RC52k FAIL, 15/15); built
(setup32.exe 3b3ae26e..., ZIPs, kit, ISO, DIAG 7e58c9b4...); 8.1 SD1-SD3 next.
RC52l on 8.1: the uninstaller's page shows (SD3), the install still shut down:
the engine's main window never hands WM_CLIENTSHUTDOWN (0x003B) to
DefWindowProc, so no question was asked. RC52m: `sd_proc` answers 0x003B
through DefWindowProcA while blocking (sdblock S2c); the uninstaller's block
ends at a full bar (owner; tbar U); built (setup32.exe bef42779..., ZIPs, kit,
ISO, DIAG 8b6c9cd9...); 8.1 SD1-SD4 next.
RC52m on 8.1: SD1 still FAIL (Start screen and shutdown -s): no end-session
message reached the engine; the windowless launcher was ended first and its
kill-on-close job took the engine. RC52n: the launcher calls
SetProcessShutdownParameters(0x100, 0) (enginejob.c `is3_job_shutdown_last`,
both UAC copies; `re/sdlast_test.c` 2/2) so the engine is asked first; built
(setup32.exe 49719d2e..., ZIPs, kit, ISO, DIAG 9328fd5c...); 8.1 SD1-SD4 next.
RC52n on 8.1: SD1 PASS (the page shows) but setup listed once per window with
the sentence; RC52o: the sentence on the main window only, the rest "not now"
silently (sdblock S2); built (setup32.exe 250a6504..., ZIPs, kit, ISO, DIAG
f7d447fa...). Open: the parent engine's "Setup Complete!" listed during the
chained Reader 3.01 (SD5, DIAG run asked).
SD5 log + static read: the original engine answers every shut down "no"
([0x496934], 1 only for the script's own restart). Owner: "say yes outside
copy": RC52p, the main window answers TRUE outside the copy (tbar.c
main_proc), ARP details written at WM_ENDSESSION (x86redir.c); sdblock 18/18
(RC52o 6 FAIL); built (setup32.exe a7c74e75..., ZIPs, kit, ISO, DIAG
ec29d7fa...); 8.1 SD1 / SD5 / SD6 next.
RC52p on 8.1 (owner): SD1 PASS (one entry), SD5 PASS (Rugrats not listed);
SD6, SD7 (cut-off install's ARP entry: keep or remove), SD3, SD4 left.
SD6 PASS. SD7: "Shut down anyway" mid-copy left an entry whose log the
uninstaller rejects, and it stayed; Exit Setup from a clean folder leaves no
entry (the engine's own). RC52q: that entry is removed at WM_ENDSESSION
during the copy (appsinfo.c `appsinfo_set_aborted`, tbar.c
`tbar_sd_copying`; appsinfo X 58/58); built (setup32.exe 93368d40..., ZIPs,
kit, ISO, DIAG f83d0a54...); 8.1 SD7 again, SD3, SD4 next.
RC52r (owner: Shut down anyway should leave what Exit Setup leaves): the
broken DeIsL<n>.isu is deleted too (or at the next start of Windows), so the
next install's own clean-up still works (appsinfo X 59/59); built
(setup32.exe 0eb25bf9..., ZIPs, kit, ISO, DIAG 8890284e...); 8.1 SD7, SD9,
SD3, SD4 next.
RC52r on 8.1: SD7 no entry, but the partial files stayed (Exit Setup removes
them). RC52s: `rollback.c` notes every file / folder the engine creates
(rd_* wrappers) and removes them at WM_ENDSESSION during the copy, newest
first, held ones at the next start of Windows; nothing pre-existing touched
(`re/rollback_test.c` 7/7); built (setup32.exe 24fcd229..., ZIPs, kit, ISO,
DIAG 4b116a94...); 8.1 SD7, SD9, SD3, SD4 next.
RC52s on 8.1: SD7 PASS but the install folders stayed empty (the engine's
current folder). RC52t: the rollback leaves it first, an empty folder still
held goes at the next start of Windows (rollback R7, RC52s FAIL); built
(setup32.exe 7cecdab2..., ZIPs, kit, ISO, DIAG ed844622...); 8.1 SD7, SD9,
SD3, SD4 next.
RC52u: RC52p's yes had reached the copy on XP (no block there): the yes now
waits for the gauge to go, so XP keeps the engine's own silent refusal during
the copy (sdblock X1 / X2, RC52t FAIL, 20/20); built (setup32.exe 65832195...,
ZIPs, kit, ISO, DIAG 2da78832...). Platform plan: 8.1 full SD lines, Vista / 7
SD1 / SD6 / SD7, XP XD1 / XD2, 10 x64 SD1 / SD7.
RC52v (owner: pause the copy while the shut-down page is up): setup's "not
now" holds the engine's thread (only sent messages handled) until
WM_ENDSESSION: Cancel resumes, shut down cleans up (sdblock P1-P4, RC52u
FAIL, 26/26); built (setup32.exe 4407a6d4..., ZIPs, kit, ISO, DIAG
6a69e99f...); 8.1 SD10, SD7, SD9, SD3 / SD4 next.
RC52w (owner): the taskbar bar yellow while the copy is held (sdblock P5,
RC52v FAIL, 28/28); built (setup32.exe 270ed907..., ZIPs, kit, ISO, DIAG
84f7791d...); the 8.1 round is the Checklist's RC52w block.
RC52w on 8.1: SD10 PASS; SD5 showed the engine at "Setup Complete!" (after its
copy) closed by Windows, its log left corrupt. RC52x: the block, hold and
clean-up run from the copy's start to the engine's end (g_copy_up latched;
any WM_ENDSESSION TRUE but the script's own restart counts as cut off);
sdblock L1 / X2 / X3 (RC52w FAIL, 31/31); built (setup32.exe 5291f369...,
ZIPs, kit, ISO, DIAG 7269da18...); 8.1 round = Checklist RC52x block.
RC52y (owner): the sentence "Setup is installing. Restarting now may leave the
program partly installed."; built (setup32.exe 1af6c380..., ZIPs, kit, ISO,
DIAG bd8d22b6...); 8.1 round (RC52x block) on RC52y next.
RC52y on 8.1: SD10 / SD7 / SD9 / SD6 PASS; SD11 / SD5 listed Rugrats' box bare, SD3's
Cancel lost UNINST.EXE, SD4 ended before the closing text. RC52z: the reason moves to the
window Windows asks (`sd_take_reason`), the uninstaller blocks to its closing text and is
asked first (0x3FF); sdblock 33/33, tbar 166/166; built (setup32.exe cbd63e75..., ZIP, kit,
ISO, DIAG 6eddc081...); 8.1 round = Checklist RC52z block.
RC52z on 8.1: SD10 PASS; SD11 / SD5 still list the box bare (move not seen; DIAG log
asked); SD4 shut down at the closing text. RC52z2 (owner): the uninstaller blocks from
its splash until its dialog closes (tbar UB, 168/168); built (setup32.exe c5c0c1ea...,
ZIP, kit, ISO, DIAG ce7d9f00...); 8.1 round = Checklist RC52z2 block.
RC52z2 DIAG log: Windows asks Rugrats' unowned box, the move-on-ask never ran. RC52z3:
the reason sits on the engine's top unowned window before Windows asks (`sd_front`;
sdblock S2d 33/33); DIAG folder a whole set (UNINST.EXE + logging look DLL; RC52z2's
installs kept Rugrats' own uninst.exe); built (setup32.exe f34b0fda..., ZIP, kit, ISO);
8.1 round = Checklist RC52z3 block.
RC52z3 on 8.1: the box had the sentence but the background was listed bare (Windows lists
every visible unowned window); U1 / SD3: uninstaller gone after Cancel. RC52z4: the
sentence on every visible unowned window; Cancel's WM_ENDSESSION FALSE kept from the
program (sdblock 34/34); built (setup32.exe dcaeb38a..., ZIP, kit, ISO, DIAG set);
8.1 round = Checklist RC52z4 block (U1 through DIAG for the uninstaller's log).
RC52z4 on 8.1: SD11 / SD4 PASS; U1 (DIAG log): UNINST.EXE's thread is busy after its
splash, so nothing answered Windows and it was ended. RC52z5: a hidden holder window on
the uninstaller's watcher thread answers "not now" from the splash on (sentence while
the dialog is not up; tbar UH 170/170); built (setup32.exe fea5d337..., ZIP, kit, ISO,
DIAG set); 8.1 round = Checklist RC52z5 block.
RC52z5 on 8.1: U1 / SD3 / SD11 PASS; U1's page listed the holder and the dialog (the
page only adds). RC52z6 (owner): the uninstaller's block ends at the Ding (closing text);
the holder carries UNINST.EXE's icon; built (setup32.exe f00ef65a..., ZIP, kit, ISO, DIAG
set); 8.1 round = Checklist RC52z6 block.
RC52z6 on 8.1: U1 / SD3 PASS; SD4: the page waits for the uninstaller to close and
covers OK. RC52z7 (owner): with a shut down waiting, the uninstaller's OK is pressed
1.5 s after the Ding (tbar UA 172/172); built (setup32.exe b1862e71..., ZIP, kit, ISO,
DIAG set); 8.1 round = Checklist RC52z7 block.
RC52z7 on 8.1 (owner): SD4, SD3, U1 PASS (two matching entries in U1, accepted);
the 8.1 shut-down round is complete. Next: the shut-down lines on the other VMs.
RC52z7 on Vista: SD1 one entry; after Cancel setup "Not Responding" (hold not
released, DIAG run asked); ending setup32.exe left the engine (no nested jobs
before 8). RC52z8: the engine breaks away from the launcher's job before Windows 8
(`enginejob.c`), DIAG "JOB" lines; built (setup32.exe e6b9b184..., ZIP, kit, ISO,
DIAG 5e129402...); not field-tested; Vista J1 / SD1b next.
Vista DIAG log: no WM_ENDSESSION after Cancel (Vista tells the refusing program
nothing). RC52z9: Windows' page (BlockedShutdownResolver) gone 1.5 s with no
WM_ENDSESSION counts as Cancel (`tbar.c` `sd_page_watch`; sdblock P6 39/39); built
(setup32.exe 048a9aeb..., ZIP, kit, ISO, DIAG 6b64c0aa...); Vista round next.
RC52z9 on Vista: J1 PASS (one setup32.exe ends all, engine too); SD1b went on
but "(Not Responding)" first; SD7 left the folder. RC52z10: the hold's peek
counted as no reading after 5 s (hung, likely ended at "Shut down now" with
no clean-up); a plain PM_NOREMOVE peek (sdblock P7, RC52z9 FAIL, 40/40); built
(setup32.exe 6928b518..., ZIP, kit, ISO, DIAG ed0f2173...); Vista SD1b / SD7 next.
RC52z10 on Vista: SD3, SD4 PASS; SD7 PASS on a clean folder (the first run's
folders were RC52z9's leftovers, never ours to remove). SD6 next on Vista.
SD6 PASS: Vista shut-down round complete. Next: 7, XP (XD1 / XD2), 10 x64.
Windows 7 shut-down round on RC52z10: all PASS (owner). Owner decisions:
no clean-up after a forced end; XP keeps the silent refusal (no restart of
the shut down at Finish, no End Program box). XP x64 on RC52z10: all PASS
but XA4 (Exit Setup flashed behind on ~3 of 20 taskbar clicks; DIAG: XP
raised the page over the box before the hold). RC52z11: the hold armed by
the page's own rise, the background under the page (`tbar.c`
`bd_arm_early`, `g_bd_kept`; boxup X4, RC52z10 FAIL, PASSED x3); built
(setup32.exe e75d5298..., ZIP, kit, ISO, DIAG 8c19cec9...); XA4 on XP x64
XA4 / XA4b / XA5-XA7 PASS on XP x64 (owner): XP x64 done. Next: XP SP0, then 10 x64.
XP SP0 on RC52z11 all PASS (owner); its uninstaller lost the look over
read-only look files in %WINDIR% (CopyFile refuses them). RC52z12:
`ulookcopy.c` copies over read-only ones (`re/rocopy_test.c` 10/10, ulook
13/13); built (setup32.exe 872010b4..., ZIP, kit, ISO, DIAG 4855ae05...);
not field-tested. RC52z13 (owner: "Yes, both XPs"): on XP the uninstaller's
holder refuses a shut down during removal, silently (`tbar.c` `un_holder_set`;
tbar UX 174/174, sdblock 40/40); built (setup32.exe 174b61ab..., ZIP, kit, ISO,
DIAG afdafe40...); field-tested 2026-11-25 (owner): both XPs PASS. Next: 10 x64.
10 x64 22H2 on RC52z13: QuickTime's "Creating Program Group" is its own
stock text (kept); W1 FAIL: Windows 10's user32 has no NtUserMessageBeep
import (Windows 11's has), so no Windows 95 sounds. RC52z14: MessageBeep's
`call [win32u!NtUserCallOneParam]` (routine 39h) hooked instead
(`stubhook.c` `stub_beep_import`, `re/stubhook_test.c` 45/45); built
(setup32.exe 1c60ea08..., ZIP, kit, ISO 602,243,072 B, DIAG 6ab4e53c...);
field-tested 2026-11-25 (owner, 10 x64: W1 a / b PASS, with P1-P4, P7-P9).
Windows 95's USER.EXE / MMSYSTEM.DLL: a new sound stops only the calling
program's own (the cut-off is faithful); Barbie's music playing on through
a Ding stays a deviation (owner: "Keep music playing").
RC52z15: WorldNet's SETUP.BMP window left behind at the start (10 x64 P5):
it is now restored and put right under DIALOG 7500 after the front claim
(`statusdlg.c`; `re/startfront_test.c` B, not reproduced on the host);
built (setup32.exe 7b461b3e..., ZIP, kit, ISO, DIAG a287c821...); not
field-tested.
10 x64 platform pass complete (owner, 2026-11-25: P1-P5, P7-P11, W1-W3,
U1, U2 PASS); P5b PASS (RC52z15 field-tested); shut-down lines SD1, SD10,
SD7, SD3, SD4, U1, SD6 PASS: 10 x64 complete, every VM done. Next: 4b (the
bridge); P10 (a) on XP x64, 8.1, 10 x64, none recorded for Vista / 7.
Decision 4b (owner, 2026-11-25): the EXE Builder bridge stays out of 1.0.0
(its wildcard key catches every 16-bit program); WorldNet's uninstall is a
known issue. Next: Sandbox F, SX, S on RC52z15, then freeze, DevStudio, MSI.
Decision 4d (owner, 2026-11-25): No: the files keep the originals' versions
(setup32.exe 3.0.116.0, _isdel.exe 2.20.900.0); the MSI uses "Always
overwrite" on them and removes the old product first (AfterTheRound Part 2,
msi/README). Decision 4c (owner): public on GitHub and SourceForge only after
all testing and release prep (step 15); commits stay local until then. Owner
ideas for later: the 16-bit icon shell extension as an MSI feature, and an
EXE Builder SFX converter as a separate download (HANDOFF 4b entry).
Left: the DevStudio prep and the owner's own DevStudio changes.
2026-11-25: kit and round text updated for no bridge (Checklist "TODAY"
block, sections 3 / 10-14; AfterTheRound steps 1-15; InstallMSI.cmd,
IS3Sandbox.bat, HostChecks.cmd, Packages.txt, .wsb, setup.cmd); no build
change. Next: DevStudio prep, Sandbox F / SX / S on RC52z15, 11b, freeze.
2026-11-26 (after Sandbox F / FD; no build change): kit and round text name
Sandbox SX now on RC52z15, then 11b, RC52z16 (FD's fixes + ReadMe shortcut),
the Sandbox F rerun (new Checklist 7c, FR1-FR9) and Sandbox S on RC52z16;
TODAY block A-I; HostChecks HOST_MD5 = src32 aab289b0...; host dry runs only.
2026-11-26 Sandbox SX (owner): all PASS but WorldNet's 7-Zip / Inno / IExpress
extractors, which left their temp folder empty: programs the engine starts
(rsxsetup.exe) inherited the package folder as working folder; now started in
their own folder (`x86redir.c` `wd_*`, `re/wdfree_test.c` 11/11, HEAD 6 FAIL);
for RC52z16 (Checklist 7c FR8), not committed, not field-tested.
2026-11-26 step 11b (owner): sentences "Installation in progress..." /
"Uninstallation in progress..." (`tbar.c`, sdblock 40/40); the look DLL's own
version block (`uninstlook.rc`, 1.0.0.0, "unInstallShield Resources & Fixes DLL";
ulook 13/13).
RC52z16 built 2026-11-26 (FD fixes, ReadMe shortcut, SX fix, 11b): setup32.exe
255e792c..., version.dll 32a45dfa..., manual ZIP d295dbe1... (members = src32), kit
RC52z16; harnesses pass.
RC52z17 (owner): lzwserv32.exe renamed lzwserv.exe, a version block modeled on the
original LZWSERV.EXE's (`lzwserv.rc`, 2.0.50.0) and an asInvoker manifest (installer
detection gave error 740); setup32.exe 382fb91f..., manual ZIP 7b4875d2..., kit RC52z17.
Next: Sandbox F rerun (Checklist 7c FR1-FR9), then S.
Kit text brought up to RC52z17 (no build change; FR5 also checks lzwserv.exe).
Owner 2026-11-26: the release is named 1.0.0.0 (tag, ZIPs, MSI Product Version);
binaries keep 4d's versions; ZIPs rebuilt as IS3Support-1.0.0.0-manual.zip (HANDOFF).
Sandbox F (all of section 7, F1-F12) on RC52z17: ALL PASS (owner, 11-26 night; F3's
fix, the renamed lzwserv.exe and 11b's sentences field-tested). Next: what is left
of 7c (FR1, FR2, FR4 c, FR5, FR6, FR7 Details only, FR8, FR9; ~30 min), then Sandbox S.
7c on RC52z17 (owner): all PASS but FR8: the three WorldNet extractors still leave
their temp folder (RC52z16's working-folder fix did not cure it; capture next).
RC52z18 (owner): QuickTime's ReadMe shortcut keeps Write as %SystemRoot%\write.exe
"<readme>" (opens nothing on 24H2+, owner's choice; uquote 12a PASSED); kit C5 notes
a missing Write, fails a .wri target; `re/procwatch.c` (kit procwatch.exe) captures
who holds FR8's empty folder: Checklist 7d, Sandbox PW. setup32.exe cfc44210...;
manual ZIP 366ffdd5... (members = src32), kit RC52z18; not committed, not field-tested.
2026-11-27 kit text (no build change): Sandbox PW on RC52z18 next (Checklist 7d), then the FR8
fix as RC52z19 (or FR8 a known issue), then Sandbox S on that last RC (S0 = FR8 x3 on RC52z19), freeze.
2026-11-27 Sandbox PW: FR8 is the port's: WUTL95's folder-window WinExec (`wutl_WinExec`)
skipped the working-folder move, so a 0.3 s Explorer held the extractor's temp folder;
fixed (`re/wdfree_test.c` 11, HEAD FAIL). Shared look DLL look-only mode for the picker
(host exports `IS3LookOnly`; `re/lookonly_test.c`, ulook 13/13). RC52z19 built (setup32.exe
4f5e085c..., version.dll 18fd8320..., manual ZIP d019e51b...), kit RC52z19; not field-tested.
Next: Sandbox S on RC52z19, S0 first.
Kit text checked 2026-11-27 (no build change): banner / InstallMSI name S1-S11.
Sandbox S on RC52z19 (owner, 2026-11-27): all PASS but S5 (FR8 field-tested);
IS332 TWO's wait after its shortcuts is its own Delay(2) (faithful). S5: Barbie's
`PRINTPLY\UNINSTAL` (a nested 16-bit package) was not converted; `is3conv`
now converts nested packages in place (IS3Conv ZIP 05399af5..., setup32.exe
unchanged). S5 rerun: PASS (owner): Sandbox S complete.
2026-11-27: FROZEN 1.0.0.0, local tag v1.0.0.0 (`dist\FREEZE.txt`; HANDOFF
"Freeze 1.0.0.0": 83 harnesses, ddecli fixed in its harness (bisected to the
chained-script injection; the BWCC border was the harness too). Next:
DevStudio 9 MSI, MSI acceptance, the picker (14b, is3conv offer, item h).
2026-11-27: MSI 1.0.0.0 built (17:26); then the owner's welcome-page notice
(InstallWelcome Copyright text; NOTICE.txt / License.rtf name Revenera, ZIPs
rebuilt, binaries unchanged); MSI rebuild + check, then step 14 (HANDOFF).
2026-11-27 evening: step 14a (Sandbox A, A0-A12) ALL PASS on the 17:56 MSI
(owner; A9 by Reading Blaster with a setup.iss); 14a-U (upgrade from the 11-13 MSI) ALL PASS too; 14b XP x64 ALL PASS; 14c 10 x64: T5 FAIL ("Apps & features" shown as "Apps _features", launch condition text needs "&&"; 19:05 MSI with "&&" checked (677cc224..., same cab and tables), VM kit + ISO rebuilt); on it 10 x64 T1-T5 PASS ("Apps & features" shown right); T6 PASS: step 14 DONE, the 1.0.0.0 MSI accepted. Next: the setup picker (AfterTheRound 14b), then the release.
2026-11-27: step 14b started: `picker\is3pick.exe` (Borland C++ 5 makefile), items a-g
(drop / browse, NE stub check, port found and checked, switches, command line shown); look
DLL loaded at start (look-only export); `re/picker_test.c` 29/29 on the host; stub rule
widened to 2.20.909 for Abrams (owner OK pending); item h, MANUAL, ZIP, Sandbox / XP next.
Then (owner): Borland controls: BWCC template IDD_PICKER_B (plain dialog class, so the look
DLL frames it; BorDlg would keep Windows 11's caption) and an own BWCC message box (IDD_BOX);
standard template when bwcc32.dll is missing; bcc32 5.0 / tlink32 proven; 29/29. Owner: ship
bwcc32.dll in the ZIP? OK / Cancel glyphs or Start / Close text?
Owner: Abrams 2.20.909 accepted; BWCC = BC5's own bwcc32.dll 2.04 (BC5RMV.LOG; SysWOW64,
md5 1fa030ca...), shipped beside the picker in the ZIP. BorBtn cannot take Windows 95 button
sizes (fixed 65 x 41 face, host-tested); owner: keep the BorBtn buttons (Win 3.1-era reminder).
2026-11-27 security review (owner): elevated extraction under %WINDIR%\Temp, no fixed-name
fallback, comctl32 by full path, pinned / identity-checked deletes (sweep, grpfix, rollback,
engine + UNINST.EXE delete guard `sd_begin`), bwcc32 from System32, bounds fixes, picker DLL
search; secfix 11/11, sdguard 7/7, full sweep 84 pass; not Sandbox / XP-tested, not committed;
new freeze + MSI rebuild next (HANDOFF section 2 top).
Then (owner: "Yes, add it"): the uninstaller set is held open (share read) and SHA-256-checked
against `uninsthash.h` (make, from the shipped files) before the engine copies it to %WINDIR%;
mismatch = the package's own uninstaller; `re/uhash_test.c` all pass, hkredir and sdguard
rerun pass; setup32.exe c23f1671..., is3x86.dll 13b27337..., version.dll 6298bd7b....
Sandbox SEC written (kit SEC1): manual ZIP + picker and BC5 bwcc32.dll (78531695...), IS3Conv
(8d00b101...), frozen ZIPs in dist\frozen-1.0.0.0; menu U / C7, C3 lists %WINDIR%\Temp;
Checklist section SEC K1-K14, AfterTheRound SEC-1..SEC-5.  K1-K7 ALL PASS (owner, 11-27);
picker K8-K14 next.  Owner: an IS3 uninstaller removal tool as a separate download (not MSI /
ZIP), after SEC-5: ONE Borland C++ tool, remove / put back, with a "Windows 95 look
(recommended)" box checked by default; unchecked = UNINST.EXE alone, no manifest; the look
toggles at will; launcher / engine look unchanged (HANDOFF).
Owner: picker polish after SEC-2 (VMs) and SEC-4 (MSI rebuild): forced "(None)" Windows 95
cursors, buttons / padding tidied around BorBtn's big fixed size (HANDOFF).
2026-11-27 night: VM kit + ISO rebuilt as SEC1 (picker, bwcc32.dll, new
`dist\vmkit\SECCHECK.cmd`: C7 / C3 / R in pure batch); Checklist section
SEC-VM V1-V9 (10 x64, XP x64, XP SP0) written; nothing run yet.
Owner notes for later (HANDOFF): picker without "Pin to taskbar" after the MSI build
(owner 2026-11-28: keep Pin, no change); after the VM rounds, see whether the
background can take the front the moment the engine takes over from the launcher.
Sandbox SEC K8-K11 PASS (owner); K12: no .txt opened in Notepad; InstallMSI now also
removes the per-user UserChoiceLatest (likely cause, unconfirmed); K12a added, fresh Sandbox next.
Sandbox SEC K1-K14 ALL PASS (owner). Owner: the plain (non-Borland) picker takes the Windows 95
look: with none beside it, the look DLL of the port check_port accepts (the MSI's folder);
picker aaa632c0..., ZIP e44a7ce9..., VM kit / ISO rebuilt; K13b (+ K12a) in a fresh Sandbox next.
OPEN (release blocker): Defender in a VM flagged IS3.UninstLook\version.dll as
Behavior:Win32/DefenseEvasion.A!ml; details asked (HANDOFF section 2 top).
Then Trojan:Win32/Wacatac.C!ml on the engine DLL in C:\Windows\Temp during an install (engine ran
unhooked). Bisect: same code under a new hash passes; the verdict is on SEC1's behavior (elevated
drop into C:\Windows\Temp + injection), and SEC1's hash / setup32.exe are now flagged: new build
needed. sd_begin's pin (FILE_READ_ATTRIBUTES only) does not block renames: fix. Owner decision:
extraction back to %TEMP% with the folder pinned (recommended) or keep C:\Windows\Temp.
Owner: %TEMP%, pinned. SEC1b built: is3_pin_private_dir (tempdir.c; list access, no delete sharing,
owner Administrators), sd_begin pin fixed; re/pindir_test.c 8/8, secfix / sdguard / sweep / uhash pass;
setup32.exe 99884564..., ZIP be941ea1..., kit SEC1b. V1-T 3/3 PASS on 10 x64 (owner): no Defender notice;
the 23:17 alert was SEC1 leftovers touched by SEC1b's sweep. Next: VM round from V2. Not committed.
Owner note for after testing: UNINST.EXE's green taskbar bar lingers briefly after the closing Ding.
SEC-VM on SEC1b: 10 x64 V1-V3, XP x64 V4-V5, XP SP0 V6-V9 ALL PASS (owner, 11-28): SEC-2 done.
Windows 11 Sandbox on SEC1b (K1, K12a, K13b, Rugrats pass) ALL PASS (owner, 11-28). Pin: kept (owner). Next:
SEC-3 re-freeze. Uninstaller bar delay seen on the 10 x64 VM only (Sandbox: at once): likely VM latency. After testing:
XP SP0's maximized folder window: the owner's own Explorer setting (closed). Picker polish item: its
Browse dialog shows XP's Luna caption on XP SP0 (no Windows 95 frame; HANDOFF).
2026-11-28 (owner: "Let's do that"): takeover trace (background in front at the engine's
takeover): scratch `fgtrace.c` (TB_DIAG builds only; release setup32.exe still 99884564...),
DIAG set in `dist\vmkit\IS3test\DIAG`, Checklist section TO (TO1-TO5, Sandbox menu D / D3);
run (owner, Win+D during DIALOG 7500: the background showed under the desktop). Fix:
`tbar.c` `tk_*`, the engine's background takes the front and the top at its first show;
`re/takeover_test.c` (HEAD 3 FAIL per case, now PASSED, real Win+D too); kit SEC1c
(setup32.exe 8880ac66...), Checklist TO1-TO6; before SEC-3. Sandbox TO (owner, 00:54):
both logged runs (Rugrats, Abrams, Win+D) take the front and the top; C1-C7 PASS;
owner: TO1-TO5 all looked right (field-tested). Committed `e60b45b`.
2026-11-28 SEC-3: re-frozen 1.0.0.0 from SEC1c (clean `make win` byte-identical,
cpucheck 7/7, harness sweep 89: all pass but picker C2 (needs the MSI); `dist\FREEZE.txt`
rewritten, ZIPs rebuilt, tag v1.0.0.0 moved). SEC-4 (owner): MSI rebuilt 01:43 (6534c241...); checked: cab = FREEZE, tables = the 19:05 MSI
but sizes / hash / package code. Kit, VM kit and ISO rebuilt for SEC-5
(Checklist top section 5a / 5b). Then SetupError centered (owner, 5d PASS): MSI 01:57
(0858751f...) checked, kit / ISO SEC5b. SEC-5 5a (Sandbox), 5b (10 x64) and 5e (XP x64) ALL PASS (owner): SEC-5 complete,
the 1.0.0.0 MSI (01:57, 0858751f...) accepted. Next: the picker polish, then the release (step 15).
2026-11-28 picker polish: renamed "InstallShield3 32-Bit Setup Tool"; BWCC layout around BorBtn (`layout_bwcc`)
and centered (`center_window`: subsystem 3.10 ignores DS_CENTER, it opened top-left); cursors already Windows 95;
`picker_test` 40/40, not Sandbox / XP-tested. Then (owner): Browse... / Folder... open Windows 95-shaped (template dialog, no Places bar, List view, gray,
Windows 95 buttons and frame, no icon); list / tree contents stay Windows'; `picker_test` 40/40 (a folder glyph on Folder... tried
and reverted, owner); their controls in MS Sans Serif 8 (`w95_fonts`), combo boxes
in Windows 95 colors (`cmb_paint`). Browse...'s toolbar as Windows 95's (Up, New Folder, List,
Details; raised; `tb_swap` / `tb_draw`); list / header / tree classic
in Windows 95 colors (`untheme_controls`, `w95_colors`, `hdr_w95`); version strings fixed (brc32 \0;
`picker_test` 43/43); Details columns Name / Size / Type / Modified
(`cols_w95`), List / Details only (`dv_proc`); every context menu Windows 95 style (`menu_plain` / `menu_relay`
through the look DLL's frame; edit menus Windows 95's six items); Windows 95 scroll bars with the held
look (`sb_track` / `sb_draw`, ported from the look DLL); navy selection process-wide (`w95_highlight`) and
Windows 95's shell icons (`w95_icons`, 13 from the owner's pack, folders closed), programs' own
(16-bit) icons with no shields (`picon_draw`), no slide-open lists; DPI-aware (manifest + `dpi_aware`;
UAC already setup32's own). Engine too: no slide-open drop-downs (`x86redir.c` cmb_proc,
`re/cmbslide_test.c`): setup32.exe 8d6bfc7c... / version.dll b547c2da... -- re-freeze, new MSI and MSI acceptance due.
CHK round written (kit CHK1: manual ZIP 5393c7cb..., Sandbox kit, VM kit + ISO; Checklist "CHK round" CK0-CK8):
the owner's short check on Windows 11, XP SP0, XP x64 and 10 x64 at 150 %, then re-freeze, MSI, brief MSI check. Then (owner): own move loop in the look DLL
(`w95box.c` `fr_move`: "(None)" pointers while moving; `re/moveloop_test.c` 5/5) and no-slide drop-downs by a
clock jump on the dropping thread, nothing session-wide (`x86redir.c` / `picker.c` `drop_hooks`; XP SP0 keeps the
switch; `re/cmbslide_test.c` PASS); setup32.exe 0b96283b..., kit CHK2 (CK9); not field-tested.
2026-11-28: CHK2 round laid out (no build change): Checklist "CHK2 round" = Sandbox S
(tool, moves, Rugrats / Abrams / Full Tilt) + all seven VMs (V1-V4, 10 x64 at 150 %),
then AfterTheRound "CHK steps" CHK-1..CHK-8 (re-freeze, MSI rebuild, MSI check, brief
acceptance, release); nothing run yet. Split (owner): PART A setup / uninstaller (holds up
the MSI), PART B the tool (only the ZIP / release), reported apart.
2026-11-28 (owner): Windows 95's move outline with full-window drag off, traced in USER.EXE
(seg 13 0x4654: halftone PATINVERT frame, 1 px, 4 px for WS_THICKFRAME, desktop locked):
`w95box.c` `fr_outline`; `re/moveloop_test.c` M4-M6, 12/12; setup32.exe bd6363c6...; kit CHK3
not built; not field-tested.
2026-11-28 (owner): CHK3 round = short runs S1 / S2 (Sandbox) + V1-V6 (XP SP0 .. 10 x64 at
150 %), each with the same watch list W1-W7, ~1 h 40; kit scripts say CHK3, new `dist\vmkit\ABRAMS.cmd`;
kit CHK3 built (manual ZIP d4312015..., IS3KIT.iso 607,008,768 B); S1 field run: copy never came back after an
outline drag (a box opened under the lock); fixed: lock let go around handed-on messages
(moveloop M7, 16/16), setup32.exe e5061d89...; kit CHK4 built (manual ZIP decbb750..., ISO 607,010,816 B); not field-tested.
CHK4 S1: Rugrats' copy never came back after moving the progress dialog (either drag): the
move loop dispatched the engine's posted 0x432 script step; now kept back and reposted at the
move's end (`fr_engine_step`, `re/scriptmove_test.c`). Then (owner: "match Windows 95", USER.EXE 13:3D58
traced): the outline move takes only mouse and keys, nothing dispatched (moveloop M7 17/17);
setup32.exe 0eb47b79...; kit CHK5 built (manual ZIP bacdb402..., ISO 607,010,816 B).
CHK3 round S1 on CHK5 (owner, Sandbox): ALL PASS (both drag settings, Rugrats + Abrams copy and
uninstall moves; C1-C7 PASS): the Windows 95 move loop field-tested. Next: S2 (the tool), V1-V6.
Tool S2 notes (owner): drop-down lists' border black (`sb_nc_draw`), Details header gray (`hdr_paint`),
Properties from Browse... back to Windows 11 (`theme_veto`: OpenThemeData* refused on the tool's thread only,
color hooks gated by `UI_THREAD()`), Windows 95 icons in the small system list only (no bleed into
Properties); list items laid out as Windows 95's COMCTL32.DLL 4.00.950 (owner's copy, repo root; traced:
no margins, 112 px List columns, no full-row select; FINDINGS "Windows 95's list view"); no drag box is
faithful (Windows 95 skips it for single-select lists); is3pick.exe 3955beca..., host-probed, not field-tested.
Kit CHK6 built (manual ZIP edcd72b9..., ISO 607,010,816 B; setup32.exe unchanged): redo S2, then V1-V6.
Then: Windows 95's shortcut arrow in the pickers (`w95_link_arrow`, SHELL32.DLL icon 29; host 49/49
pixels) and its header's resize cursors (COMCTL32.DLL 106 / 107, traced; host bit-identical);
Details columns as Windows 95's SHELL32.DLL sets them (120 / 60 / 120 / 120 in MS Sans Serif 8;
user drags now stick: they snapped back before, CHK6 too); is3pick.exe 4c477f12..., not in a kit yet.
Picker committed 8fbb87c; then File name's suggestion list removed (Windows 95 had none; CLSID_AutoComplete
refused on the tool's thread, `my_CoCreate`) and File name a plain edit box as Windows 95's (`fname_plain`:
comdlg32's combo kept hidden, kept in step) and Windows 95's own Open errors (texts, box, sound;
`fname_refused`, traced in COMDLG32 4.00.950); kit CHK7 built (manual ZIP 39ac37d9..., ISO 607,019,008 B;
is3pick.exe d15f0540..., setup32.exe unchanged); Checklist "CHK7 round": Round 1 Sandbox (T, S1b), Round 2
VMs (V1-V6 + VT), Round 3 AfterTheRound. Not committed.
CHK7 round rewritten self-contained (owner; no build change): Checklist top = kit, watch lists, P / D / O and
VT steps, Round 1 Sandbox T + S1b, Round 2 V1-V6 in full, Round 3 a nine-item task list to the MSI and release.
Tool: Browse...'s right-click menus as Windows 95's (owner): `picker.c` `menu_w95` rebuilds today's background
and file menus in Windows 95's order and words (SHELL32 4.00.950 MENU 215 / 220 / 221 / 210 / 222 / 260 traced,
`re/pemenu.py`), today's ids kept; `picker_test` G 17/17, live host check; not in a kit (needs CHK8).
Tool owner round (2026-11-28): Win95 file-type icons (SHELL32 151-156, `re/peico.py`), This PC = EXPLORER.EXE
My Computer, thumb drags move (sb_goto), no Win11 bar over ours, tree unthemed, blank empty folder, switch tooltips,
value boxes gray when off, Send To / New drawn as Win95 SHELL32 (om_*), "InstallShield3" everywhere (setup32.exe
4b87bc6b...); host-tested (uishot), picker_test H; needs kit CHK8.
Faithfulness audit (owner): Details "0KB" / "Folder" / M/d/yy dates as Win95 SHELL32 (dispinfo95), menu
separators #808080 in the tool and the look DLL (w95_menu_sep_above: setup and uninstaller too); setup32.exe
4f5082ba..., version.dll a962cf7f...; menu / menufade / ulook 13/13 pass; needs kit CHK8.
Kit CHK8 built 2026-11-28 21:40 (manual ZIP 0798de92..., IS3Conv ZIP 106e0fe1..., IS3KIT.iso 607,045,632 B,
"IS3 VM kit CHK8"); Checklist "CHK8 round": Round 1 T (T1-T13), S1b, S1c; Round 2 V1-V6 + VT. Not committed.
Owner's evening notes (tool only): New > Shortcut via rundll32 appwiz.cpl,NewLinkHere as Win95 (om_newlink), no
black header bar, no scroll-bar fade, Win95 arrow on comctl32 classes, Inbox icon for Mail recipient; kit CHK9 built
(manual ZIP 3f297ab7..., ISO "IS3 VM kit CHK9"); Checklist "CHK9 round" (T14). Not committed.
CHK9 round reordered (owner): Part A setup (Sandbox S1 / S1b / S1c, V1-V6 setup only), Part B the MSI
(re-freeze of setup's files, DevStudio, check, kit MSI1, brief acceptance), Part C the tool (T, VT on kit MSI1),
Part D tool freeze + ZIPs + release; no build change.
A1 Sandbox (owner, 11-28): S1 PASS, S1b no (nothing to decide), S1c PASS. Next: A2, V1-V6 setup only.
V1 XP SP0 notes: outline Move from the window menu left the page bitmap blank: fixed (`fr_paint_now`,
moveloop M8, CHK9 FAIL / new PASS; not field-tested); Map Network Drive's classic caption over Luna
(`w95_untheme_frames` process-wide): fix proposed, owner's go pending; kit CHK10 after both.
2026-11-29: Map Network Drive fix done (`w95_retheme_foreign` / `rt_cwp`: Windows' own unframed windows get
their frame theme back at first show; `re/retheme_test.c` 12/12, rule only, XP judges); tool: Keep window open
(on), -f "..." browse, -f / -m always quoted (engine 0x402925 strips quotes; -m no "...": <folder>\<name>);
regressions pass; not in a kit (CHK10 next), not field-tested.
Kit CHK10 built 2026-11-29 00:09 (setup32.exe 88d03042..., version.dll 0964b198..., is3pick.exe 03f9c48c...,
manual ZIP 3b42ac1e..., ISO "IS3 VM kit CHK10"); Checklist "CHK10 round": S1R (Sandbox), then V1-V6 on CHK10.
2026-11-29: V1 (XP SP0) written out step by step (Checklist RUN V1, steps 0-10), next; no build change.
2026-11-29 (owner, XP SP0 notes on the tool): toolbar pictures keyed on XP (`tb_keyed_icon`), XP
navy by WM_SYSCOLORCHANGE, drive icons redone at Look in / folder change, "?" popups on the toolbar,
edit menus on WM_INITMENUPOPUP, MessageBoxA (Windows 95 via the look DLL) for every box, new non-XP
text, one "..." (File... / Folder... menu) and 240-unit templates; picker_test 71 ok (+3 C2), host
screenshots; not in a kit, not XP-tested.
2026-11-29: V1 (XP SP0) ALL PASS on CHK10 (owner). Windows' own message boxes (comdlg32's "unable to
read drive a:") now get the whole Windows 95 box (`mb_catch_system`, `re/sysbox_test.c` HEAD 5 FAIL,
PASSED); the tool keeps its BWCC box when bwcc32.dll loads (owner). setup32.exe 8423896b...; kit CHK11
next; not field-tested.
2026-11-29 (owner: Windows 95 icons in every box): Windows' own boxes' kind also told by the picture
(`mb_icon_diff`, sysbox S3), the tool's plain boxes without the look DLL get its own IDI_BOX_* icons
(`plain_box`, picker_test K1); setup32.exe aef7eca9...; not field-tested.
Kit CHK11 built 2026-11-29 09:20 (manual ZIP d8bd867f..., ISO "IS3 VM kit CHK11"); Checklist "CHK11 round":
V1b (XP SP0, the drive a: box), S1R, then V2-V6 on CHK11 with D1 A.
2026-11-29: V1b written out step by step (steps 0-7; no build change).
V1b PASS (owner); its note: Map Network Drive had a Luna-colored classic bar (XP's uxtheme asks the
switch as it paints): `w95box.c` `rt_proc` keeps STAP_ALLOW_NONCLIENT on for each message of Windows'
own window, `rt_off_call` off for ours (`retheme_test` 16/16). Kit CHK12 built (setup32.exe 74e5854c...,
ISO "IS3 VM kit CHK12"); Checklist "CHK12 round". V1c (XP SP0) PASS on CHK12 (owner): the real Luna
caption field-tested. V2's steps on XP SP0 (Abrams) ALL PASS too. V2 (XP x64) written out step by step
(0-8, watch L1: no Luna band on inactive setup windows). Next: V2 on XP x64, V3-V6, S1R on CHK12.
Tool XP SP0 notes (CHK12): toolbar pictures keyed by the picture, not the bit depth (`tb_keyed_icon`),
help popup sized to its text whatever its frame (`help_popup`); picker_test 73 ok; not in a kit, not XP-tested.
Asked: where the edit boxes' XP menus are, and what is off in Map Network Drive's Drive list.
Tool on XP x64 refused itself ("only works on Windows XP or newer": a version lie on GetVersionExA); now
`nt_version` reads the kernel's own version (KUSER_SHARED_DATA); picker_test L (CHK12 FAIL, new PASS), 76 ok;
is3pick.exe f28bd567..., not in a kit, not XP-tested. (The XP x64 refusal was the owner's own Windows 95
compatibility-mode test.) Then: strict check (9x / Me and KernelEx refused, kernel version only) and XP edit-box
menus converted (`ed_cbt` / `edmw_proc` at MN_SIZEWINDOW; XP's edit notifies nothing); picker_test M (HEAD FAIL),
78 ok; is3pick.exe 34ed9c66.... Kit CHK13 (owner: "Yes, add it"): setup32.exe's real Windows check
(`osver.h`: 9x / Me and KernelEx refused, compatibility modes not honored, `__COMPAT_LAYER` kept from the engine;
enginejob / gdi scaling / g_nt6 read the kernel's version; only VERSION layers dropped, others passed on);
`re/osver_test.c` 17/17, `re/verlie_test.c` 6 ok (the NT 4.0 script lie intact); refusal text "The 32-Bit
InstallShield3 launcher only works on Windows XP or newer." (owner); setup32.exe 03f3ff1e...,
ISO "IS3 VM kit CHK13"; Checklist CHK13 (CM1 / CM2, X1-X3, V2 step 9). Next: V2 on XP x64 on CHK13, V3-V6, S1R.
V2 on XP x64 (CHK13): 0-4 PASS, CM1 aborted, setup's edit-box menus XP's.  Kit CHK14: the injection's
LoadLibraryA read from kernel32's export table (`kexport.h`: a shimmed GetProcAddress gave a thunk the
engine lacks; `re/kexport_test.c` 10/10), XP edit-box menus Windows 95's (`w95box.c` MN_SIZEWINDOW);
setup32.exe 3ede4298...; not field-tested.  Next: V2b on XP x64 (Checklist), V3-V6, S1R.
Kit CHK15 (the owner's XP notes on the tool): Windows 95's own toolbar pictures (`tb_w95`, COMCTL32
4.00.950 bitmap 124), the "?" popup grows to fit, navy file-list selection (comctl32 / shell32 GDI
colors), XP's own Send To (its items have no text), Properties' real Luna caption on any thread
(`w95box.c` `rt_show_hook`); setup32.exe 5dbbad96..., is3pick.exe 6bd21835...; not field-tested.
Field-tested 2026-11-29 (owner): V2b and T-XP ALL PASS on XP.  Next: V3-V6, S1R on CHK15, then the MSI.
Tool: View > Large / Small Icons enabled (owner: trace first): Windows 95's SHELL32 / COMDLG32 4.00.950 never
gray or block them in an Open dialog (FINDINGS "Windows 95's Open dialog views"); neither toolbar button pressed,
kept across folders, List at each new dialog; picker_test 82 ok (+3 C2), live host check; kit CHK16 (tool only,
is3pick.exe 1ee0aedd...; setup32.exe still 5dbbad96...), not field-tested (Checklist RUN VI).
Kit CHK17 (owner's XP notes): no program icon on Windows' own dialogs (`w95_default_icon`), the tool's
Send To left to XP's shell (`menu_shell_drawn`), SP0 toolbar drawn without an image list, old-style delay
imports patched (Properties themed, look DLL keeps the frame switch), Windows 95 icons in Large / Small
Icons (`picon_for`); setup32.exe 24d579c1..., is3pick.exe 59db24a1...; not field-tested (RUN XP17).
Kit CHK18 (owner, tool only): every Browse... opens in List; Windows 95 icons scaled up by nearest
neighbor in large views (`icon_nn`, whole multiples of 32: Windows 11 3x); no program-icon code on XP
(`is_xp`); picker_test 85 ok (+3 C2); is3pick.exe 5d6f12eb...; not field-tested (RUN XP17 on CHK18).
2026-11-29: round text for CHK18 (no build change): Checklist RUN XP18 (XP SP0, XP x64: setup S, tool
T 1-9) and RUN SB18 (Sandbox: S1R + the tool's Windows 11 side); kit scripts and ISO text updated.
Kit CHK19 (owner's XP18-SP0 notes): no #32770 class icon without a compositor (Map Network Drive /
Properties had setup's icon), Windows' own windows on any thread taken at creation (`rt_hook_thread`,
retheme R12), the tool's header drawn whole, XP Small Icons via IFolderView (`view_force`); popup not
reproduced (DIAG set on the ISO); setup32.exe 3345cfec..., is3pick.exe de426671...; not field-tested.
Kit CHK20 (owner: Send To on XP "Try Windows 95's"): the tool names XP's text-less Send To items by
pairing the SendTo folder / drives with XP's own measured widths (`omx_pair`; fallback: XP's drawing),
then draws them Windows 95's way; picker_test O; is3pick.exe 0724375f...; not field-tested.
XP20-SP0 (owner): I1 field-tested (no icon on Windows' own dialogs). Kit CHK21 from its DIAG log:
Windows' own windows made with the frame switch on (`rt_cbt`, retheme R14), the tool's header taken
after a view change; setup32.exe 59530ea6..., is3pick.exe af661654...; not field-tested.
Kit CHK22: the tool's "?" popup text runs to its border (XP cut "names."), its Details header taken
as it is made (`hdr_cbt`; no flash of XP's colors); is3pick.exe cd4bc4a5..., setup unchanged; not field-tested.
XP22 (owner): all pass but the tool's Properties caption; SUB40: not the subsystem. Kit CHK23: Windows'
own windows on a thread with none of ours keep XP's frame switch on for their life (`g_rt_live`,
retheme R15); setup32.exe 26168e75...; not field-tested.
XP23-SP0 (owner): the tool's Properties has XP's Luna caption (field-tested). Kit CHK24: the switch at
creation only on threads with none of ours (no Luna flash on Browse...) and whole-life from creation
(Properties' pages match); retheme R14 / R16; setup32.exe fc3422be...; not field-tested.
XP24-SP0 (owner): Properties' General page as Explorer's (field-tested). Kit CHK25: in the tool a
hidden window is framed before it shows (no XP title-bar flash on Browse...); setup32.exe cc748060...;
Summary page's thick fields asked (likely XP's own without a comctl v6 manifest); not field-tested.
Kit CHK26: Common Controls 6 activated on the shell's Properties thread in the tool (`rt_v6_on`, look DLL
resource 101 `comctl6.manifest`): the Summary tab's thin XP fields; retheme R17; setup32.exe fd28ad62...;
not field-tested.
CHK26 ended the tool's Properties at once (thread-wide activation, never let go). Kit CHK27: Common
Controls 6 only while a context-less page is made (`rt_v6_page_begin` / `_end`); retheme R17;
setup32.exe d2942c8e...; not field-tested.
XP27-SP0: Properties opens (CHK27 field-tested); Summary still thick (own context without comctl 6).
Kit CHK28: such a page gets ours while made (Edit redirection checked in its own context); retheme
R18; setup32.exe 05942159...; not field-tested.
Kit CHK29: the setup tool's cursor shadow goes by the pointer (off only over the tool's own windows;
`w95ui_shadow_by_pointer`, IS3LookOnly hosts only; setup keeps the front rule); w95ui H2, retheme R19;
setup32.exe 833635c8...; Summary borders: D28 log pending; not field-tested.
Kit CHK30: the tool's Properties thread keeps the user's cursors (`w95ui_native_cursors_here`, w95ui C N);
Summary's thick fields: RUN SUB40b (subsystem 4.0 DIAG tool) next; setup32.exe 45fe2584...; not field-tested.
SUB40b (owner): subsystem 4.0 fixes Summary's fields (3.10 is the cause; decision asked). Kit CHK31: the
cursor DefWindowProc sets put back as the user's on the Properties thread (w95ui C N), every menu on the
tool's thread Windows 95 incl. the right-drag drop menu; setup32.exe 7ad316e9...; not field-tested.
Kit CHK32 (owner: "Switch to 4.0"): the tool linked as subsystem 4.0 (Properties > Summary thin);
its dialogs laid out in MS Sans Serif 8 bold as at 3.10 (`bold_dialog`, host pixel-identical,
picker_test P); is3pick.exe e5fa5e66..., setup unchanged; not field-tested.
CHK32 field-tested on XP SP0 for Properties (owner). Kit CHK33: the tool's drop menu's items drawn (its
owner attached at WM_INITMENUPOPUP, `mn_cwp`, retheme R20); setup32.exe a1ef7a40...; field-tested (owner, M2).
Kit CHK34: Windows' own dialogs over the tool's Browse... (Confirm File Delete) keep XP's look (tool only;
`W95_FOREIGN_PROP`, retheme R21, w95ui N2, picker Q); the plain tool regular again (CHK32 had made it bold,
its pixel claim was wrong); setup32.exe df62d33f...; Confirm File Delete field-tested on
XP SP0 (owner, DIAG copy); rest of RUN Q, XP x64 not run. Setup recheck due before the MSI.
Kit CHK35: CHK26-CHK28's Common Controls 6 page code removed (never ran on XP SP0; owner); setup32.exe
ff303736...; not field-tested. Next: RUN XP35 + RUN Q (XP SP0, XP x64), SB35, V3-V6, then the MSI.
2026-11-29 evening: CHK35 VM round written (no build change; ISO rebuilt, same binaries): Checklist top =
XP35-SP0, XP35-x64 (setup in full + tool + Q), V3 / V4 (setup + tool look), V5, V6, SB35, each written out;
kit fixes: setup.cmd's checklist check (named CHK18), CRLF, DIAG kept by make-vmkit.  Nothing run yet.
Kit CHK36 (same evening, security check since 11-27): the tool's `ne_icon` size sums wrapped (crafted 16-bit EXE
in a browsed folder; picker_test R, old FAIL), the outline move kept WM_QUIT (scriptmove Q, old FAIL), New >
Shortcut from System32, a handle leak; setup32.exe 07462066..., is3pick.exe 8f825266...; Checklist "CHK36 VM
round" (XP36 / V3-V6 / SB36); not field-tested.
Kit CHK37: the launcher and the tool refuse beta builds of XP (5.1 other than 2600, 5.2 other than 3790, by ntdll's
version resource; osver_test O6, picker L3); setup32.exe 83e9ad22..., is3pick.exe 99074a8b...; Checklist "CHK37 VM
round" (XP37 / V3-V6 / SB37); not field-tested.
Kit CHK38: Whistler Server / .NET Server and x64 betas (3790 before .1830) refused too, wording by product type;
Itanium (XP 64-Bit Edition) allowed for: `is3_on_wow64` without IsWow64Process, no user32 code changes there
(osver_test 56, picker_test 137; no such machine tried); setup32.exe 91c462fc..., is3pick.exe d9521f15...;
Checklist "CHK38 VM round" (XP38 / V3-V6 / SB38); not field-tested.
Kit CHK39: Windows Neptune (5.50, any 5.x but 5.1 / 5.2) refused by both programs; setup32.exe 183b0ee1...,
is3pick.exe 09788992...; Checklist "CHK39 VM round" (XP39 / V3-V6 / SB39); not field-tested.
2026-11-30 (XP39-SP0): deleter keeps waiting while its private folder is held (`isdelagent.c`, isdellatch H, 12/12;
whether that left the owner's two _is3 folders is open: listing asked); tool's checked button dithered while pressed
too (picker_test S); XP's Send To did nothing (the shell notes the item while drawing it; `om_shell`, picker_test
O4); XP's New menu Windows 95's (`omx_drawn`, names read from the shell's own drawing, O5-O7, 148 ok).  Owner: XP39-SP0
otherwise all PASS.  Kit CHK40 (setup32.exe 6bedecc9..., is3pick.exe 101bbcf4...); Checklist "CHK40 VM round"
(XP40-SP0 recheck, XP40-x64, V3-V6, SB40).  XP40-x64 passes but C3: old folders of cut-off setups, each with the
engine's `_ISTMP0.DIR`; now removed (`privtree.c`, sweep and deleter; sweep 32/32, isdellatch 14/14).  Vista: comdlg32's "can't read drive"
is a task dialog (shlwapi #388): `sm_box` makes it the Windows 95 box (`w95box.c`, sysbox S4-S6).  The tool on Vista: no header over
List, no shaded column (`lv_paint95`, picker_test T); Type / Size text there open (DIAG log).  Kit CHK41 (setup32.exe
ab2acdfb..., is3pick.exe b853bbe0...); Checklist "CHK41 VM round", RECHECKS ON CHK41; not field-tested.
V3 (Vista, owner): passes but anomalies (Send To icons only, open: DIAG log asked); rechecks after the other VMs.
V4 (7, CHK41, owner): PASS but the anomalies; C3 / C7 / R PASS.  The tool's tooltips now Windows 95's everywhere (`tip_proc`, COMCTL32 traced, picker_test V, 163 ok);
Send To icons-only on 7 too (shell icon cleared in om_take, U3); CHK42 next, rechecks add tooltips on XP / Vista / 7.
Vista / 7: list icons follow the names (`picon_for`), Properties' pages white (`rt_show_event`, retheme R22); scroll bars in one step (`sb_paint`, setup too), Windows 95 arrow in Large Icons
(`link_icon`); 165 ok; setup's Map Network Drive gets the user's pointers (`w95_window_is_windows_own`, w95ui H3,
retheme R23) and the compositor's effects (`thread_no_fade`, popfade H); not field-tested.  Properties open through Explorer (`prop_explorer`, owner's yes;
picker_test X, 171 ok, driven on the host).
V5 (8.1, CHK41, owner): passes but anomalies (R: the Rugrats folder left, open).  Kit CHK42 (setup32.exe 9e479fd0...,
is3pick.exe 6c8a787b...); Checklist "CHK42 VM round": V6, SB42, RECHECKS ON CHK42; not field-tested.
Kit CHK43 (setup32.exe 531fcee9...): page covers and the move outline in real pixels on scaled displays
(`w95_dpi_enter`; V6, 10 22H2 at 150 %); Checklist "CHK43 VM round", V6b = 10 1507 x86; not field-tested.
V6 (10 22H2 at 150 %, owner, before CHK43): PASS but the page cover and the keyboard-Move pointer (open); R PASS there.
Kit CHK44 (setup32.exe 725834c3...): push buttons' focus dots on scaled displays (`focus_dots`, `re/focusdots_test.c`);
Checklist "CHK44 VM round"; not field-tested.
Sandbox SB44 (owner): PASS but two tool notes.  Kit CHK45 (is3pick.exe b5871472..., setup as CHK44): no column reorder (`hdr_proc`,
picker_test H9), the Desktop's menu Windows 95's (G1d); chained scripts have no DIALOG 7500 (the original's); not field-tested.
Kit CHK46 (setup32.exe 6cecd3f7..., _isdel.exe 6b51b735...): XP's listing refuses a folder pinned with DELETE (inferred): `is3_priv_list`,
grpfix `by_handle` (`re/xpfind_inc.c`: old 22/32 and 9/15, new all pass); security check since CHK36: clean; not field-tested.
Kit CHK47 (setup32.exe 3290d16d..., is3pick.exe 722be1ac...): XP's Desktop menu taken (`g_ctx_desk`, `om_display`; G4d), unowned shell
dialogs (Confirm File Replace) Windows' own (retheme R21b); Send To "can not handle" and Win+R over a menu: controls asked; not field-tested.
Kit CHK48 (setup32.exe 876eaf86..., is3pick.exe 45e18e5b...): XP's Send To said "can not handle" after a done copy (SHSimulateDrop S_FALSE;
`my_SimDrop`, picker_test Y), copy dialogs tied to the tool (`tie_show`, retheme R24); CHK47's Confirm File Replace field-tested; rest not.
FINDINGS.md restored 2026-11-30 (commit cafc362 had cut it); conversion in the tool planned (AfterTheRound 14b h / i; i32stubc.exe ships, owner).
RC-XP0 (XP SP0 on CHK48, owner): ALL PASS (leftover folders, Send To, tied dialogs, Desktop menu field-tested; Win+R over a menu
is Windows' own).  Left: RC-X64, RC-V3 / V4 / V5, V6 at 150 %, V6b, Sandbox T8 / T9.
RC-X64 (XP x64 on CHK48, owner): PASS but Properties (process-wide frame switch raced by two threads).  Kit CHK49 (is3pick.exe c6838655...,
setup as CHK48): Properties shown by the tool's own second process (`prop_apart`, -props), .manifest icon; field-tested on XP x64 (owner): RC-X64 ALL PASS.  Left: RC-V3 / V4 / V5, V6 at 150 %, V6b, Sandbox T8 / T9.
RC-V3 (Vista, owner; the first report was an old kit): Kit CHK50 (setup32.exe 413f91a6..., is3pick.exe 54f5b239...): no scroll bar menu, .manifest icon
drawn (`type95_shared`), every Windows; Vista's Details Type column there but empty: DIAG log asked; not field-tested.
Kit CHK51 (setup32.exe 93c052d3...): setup's Neptune check removed (cannot start there: entry points; KernelEx supplies them all, so its check stays),
security check since CHK46 (tie_* in the tool only); Checklist "CHK51 setup round" (SB-1..3, R1..R7; the tool parked, owner); not field-tested.

Sandbox SB-1 to SB-3 on CHK51 (owner, 2026-12-01): ALL PASS but Browse For Folder's icon (Map Network Drive).  Kit CHK52 (setup32.exe e1fff93f...):
the #32770 class icon off while Windows' own dialog is up (`w95box.c` ci_*, `re/foreignico_test.c` HEAD 4 FAIL, 9/9); Checklist "CHK52 setup round"
(SB-4, R1..R7); not field-tested.  ReactOS (setup and the tool): best effort, AFTER 1.0.0 (owner; HANDOFF).
SB-4 (owner): no icon, field-tested.  Kit CHK53 (setup32.exe 6fda413f...): Browse For Folder (owned by Map Network Drive, a window with its own button) left out
of setup's thumbnail (`tbar.c` `of_own_button`, tbar NB, CHK52 FAIL, 175/175); Checklist "CHK53 setup round"; thumbnail field-tested (owner, Sandbox), SB-5's C1 / C3 / C7 PASS; left: R1..R7.
R1 (XP SP0, CHK53): a second Browse For Folder flat after a path that does not exist (Windows' dialog on its own thread ended the frame switch under setup's).  Kit CHK54
(setup32.exe fe2722a4...): `w95box.c` `g_rt_in`, `rt_owned_by_foreign` (retheme R25 / R26, CHK53 2 FAIL, PASSED); Checklist "CHK54 setup round" (R1..R7); not field-tested.
R3 (Vista): Map Network Drive's selected text navy (every Windows).  Kit CHK55 (setup32.exe 4ed532af...): Windows' own highlight in its dialogs (`x86redir.c`
`hl_windows_own`, `re/hlown_test.c` old 1 FAIL, PASSED); Checklist "CHK55 setup round" (R1..R7, SB-6 optional); highlight field-tested on Vista, CHK54's theme fix on XP SP0 and XP x64 (owner); rest of R1-R3 not reported; R4 (7) ALL PASS on CHK55.
R5 (8.1, CHK55): all PASS but two notes (owner); R6 (10 x64 at 150 %) ALL PASS on CHK55.  Kit CHK56 (setup32.exe f2337162...): Windows' own sounds while one of Windows' own windows is
in front (`w95ui.c` `native_front`; w95ui S W 43/43), setup's icon back on #32770 500 ms after Windows' own dialog goes, not in its close fade
(`w95box.c` `ci_later`; foreignico D / E, CHK55 2 FAIL, 11/11); R's folder an older run's (dated 11/30); keyboard Move: the plain arrow after the first key, as Windows 95 (`USER.EXE` 13:4216 sends WM_SETCURSOR HTNOWHERE; `fr_move`; moveloop M1, old FAIL); Checklist "CHK56 setup round" (R5b); not field-tested.
R7 (10 1507 x86, CHK56): PASS but the list's scroll bar flickered while scrolling; Kit CHK57 (setup32.exe 3f681e54...): the CHK42 bar wraps
also before win32u, on user32's own SetScrollInfo / ShowScrollBar stubs (`stubhook.c` `stub_setscrollinfo`, through the UserApiHook slot's
default; stubhook F 60/60 on the seven builds); Checklist "CHK57 setup round" (R7b, R5c); not field-tested.
ReactOS 0.4.16 x86 experimental run (owner): no program folder ("CreateProgramFolder() failed!"), a BSOD 0xF4 once, looks not Windows 95; owner: ReactOS later, no changes for it in 1.0.0 (the DIAG logging added was reverted); notes in HANDOFF's ReactOS entry.
2026-12-01 late: no new kit (CHK57 stays): Checklist top "WHAT IS LEFT" writes out SB-6 (Sandbox), R7b, R5b / R5c, R3, R1, R2, each with its
own kit steps; security check of CHK52-CHK57 clean (harnesses, Defender); setup's three compatibility texts all reachable, none removed
(Neptune's went in CHK51; HANDOFF section 2 top).
Owner 2026-12-01: order from here: setup (launcher + engine) first, then the MSI (CHK-5 .. CHK-8), then the tool (not in the MSI;
CHK-9 .. CHK-10), then the release (Checklist "THE ORDER FROM HERE").
R7b (10 1507, owner recording 2026-12-02): the scroll bar PASS in every frame (a held thumb is flat: our own pressed look); CHK57 field-tested there; the owner's own Ding: R7b ALL PASS.
R5b + R5c (8.1, CHK57) ALL PASS (R's folders created 11/25: leftovers; owner 2026-12-02).  R3 (Vista) ALL PASS.  R1 (XP SP0) ALL PASS (copy pausing at the next set while its dialog is held: CHK4's design).  R2 (XP x64) ALL PASS (keyboard-Move pointer
not following: Hyper-V's, Notepad the same).  Every VM run passes on CHK57; SB-6 (Sandbox) ALL PASS: the CHK57 setup round is complete.  Refusal texts "cannot be run on pre-release versions" (owner).
Re-freeze 1.0.0.0 (CHK-5, 2026-12-02): setup32.exe b7ff120c... (CHK57 + the texts), version.dll / _isdel.exe / is3x86.dll CHK57's;
clean builds byte-identical, cpucheck 7/7, sweep of 100 all pass but minani (host hotkeys: the old tag fails the same), picker C2, pages;
dist\FREEZE.txt rewritten, tag v1.0.0.0 moved.  Next: CHK-6 MSI in DevStudio 9 (owner: setup.exe, _isdel.exe, version.dll, NOTICE.txt).
CHK-6 / CHK-7: MSI built 2026-12-01 21:03 (ad2f9e4f..., 1,688,576 B); cab = FREEZE byte for byte, tables = the previous MSI's but
sizes / NOTICE hash / package code.  Kit MSI1 (VM kit, ISO, Sandbox menu); Checklist "MSI1 round" = CHK-8 (Sandbox A, 10 x64 T1 / T2 / T6).
CHK-8 ALL PASS (owner 2026-12-02): the 1.0.0.0 MSI ad2f9e4f... is ACCEPTED.  Next: the tool (CHK-9 / CHK-10; rebuild is3pick.exe
for the new refusal wording), then its freeze, the ZIPs, the release (CHK-11 / CHK-12).
2026-12-02: is3pick.exe rebuilt (BC5, 4b7a98e6...; the wording only since CHK50; BC5 builds differ by time stamps), picker_test 182 ok (+3 C2); kit TOOL1 (manual ZIP ec54fc3b..., VM kit, ISO; setup files and MSI the frozen ones); Checklist "TOOL1 round": S (CHK-9), V1-V7 (CHK-10, Vista with the DIAG log for its Type column); not run yet.
2026-12-02 (owner: "Convert"): the tool's Convert... (14b h, `picker/convert.c`): 16-bit-only packages named and offered a
converted copy; dialog with new / reference folder, a progress bar (the copy measured every 300 ms), is3conv's report, Stop
(copy deleted), "Start setup on the copy" and "From drive letter" (the tool re-run elevated as `-is3subst` maps the letter,
runs setup32.exe there, removes it when setup ends); is3conv + reference in the manual ZIP's Tools folder. picker_test 206 ok
(+3 C2; CV converts a 241 MB package through the dialog); SUBST helper not run yet. Kit TOOL2 (is3pick.exe b51577aa...,
manual ZIP 440c8190..., ISO), Checklist "TOOL2 round" (TOOL1 never run). NOTICE.txt (an MSI file) still says the reference
is not in the manual ZIP: owner decision.
2026-12-02 (owner): is3pick.ini (`picker/settings.c`: beside the tool, else APPDATA; Keep, the switches last started with
but -f, a browsed-for is3conv.exe), the converter browsable and checked (`conv_exe_ok`), the tool's LegalCopyright naming the
setup icon (InstallShield), Windows 95 icons / cursors / toolbar picture (Microsoft) and Borland's RTL; picker_test 216 ok
(+3 C2). Kit TOOL3 (is3pick.exe 27c9d16a..., manual ZIP 34ce029d..., ISO), Checklist "TOOL3 round" (+ IN1-IN7). setup32.exe /
lzwserv.exe carry Windows 95 icons and sounds without naming Microsoft: frozen, owner decision with NOTICE.txt.
2026-12-02 (owner): Launcher... in the tool (`settings.c` `launcher_menu`: a folder with setup32.exe / setup.exe and its
whole set, kept in is3pick.ini [Tool] Launcher, or Automatic); the SUBST helper is given that launcher and loads no look DLL;
README.md covers the setup tool, Convert..., is3conv in the manual ZIP, the shut-down hold and Windows' own dialogs; picker_test
224 ok (+3 C2). Kit TOOL4 (is3pick.exe dd6a5173..., manual ZIP a38600a4..., ISO), Checklist "TOOL4 round" (+ LA1-LA4). Not run yet.
CHK-5b (owner: "Yes please", 2026-12-02): MSI reopened. setup32.exe 83e351be... and its lzwserv.exe 9cc6a3d2... name
"Windows 95 icons and sounds (c) Microsoft Corporation." in LegalCopyright (.rsrc only; code sections byte for byte CHK-5's),
NOTICE.txt 25b3934c... (reference files in the manual ZIP's Tools too; the tool's third-party parts); FREEZE.txt rewritten.
NOW: CHK-6b (owner, DevStudio: replace setup.exe and NOTICE.txt), then CHK-7b (my check), kit MSI2, CHK-8b, then the TOOL4
round on kit MSI2. Not committed (the tag moves at the commit).
2026-12-02 (owner: "Yes, in the tool"): the IS3 uninstaller remover is in the tool, not a separate download: Launcher...
became Options... with Launcher and Uninstaller submenus (`picker/uninst.c`: Remove... with the programs still using
%WINDIR%\uninst.exe named, Put Back from the launcher folder, Windows 95 Look on / off; only ISX 2.12's uninst.exe and our
look files touched; an elevated `-is3uninst` helper, one prompt per action). picker_test 239 ok (+3 C2; UN1-UN15 in a
stand-in Windows folder). is3pick.exe 5109f3bd...; Checklist "TOOL5 round" (UN1-UN6), on kit MSI2 after CHK-8b.
README links the earliest known Is3Engine.zip post (ReactOS forum t=10988). Owner 2026-12-02: commit (and move the
v1.0.0.0 tag) only after the MSI (CHK-8b) and the tool (TOOL5 round) are accepted; until then everything stays uncommitted.
2026-12-02 (owner): the setup tool is now is3tool.exe (INI is3tool.ini), before kit MSI2; NOTICE.txt says so too
(10e07634..., the MSI not yet rebuilt). is3tool.exe c9a1e172...; picker_test 242 ok (the MSI is installed on the host now).
Then (owner): Convert... shows its progress on the tool's taskbar button on Windows 7 and later (busy, green, yellow under the
Stop question, red with a failure); is3tool.exe 6a24a144..., picker_test 247 ok, 0 FAIL (TB1-TB4, CV8g).
Security / Y2038 check of the tool (owner, 2026-12-02): no time_t anywhere (Y2038 clean); the elevated helpers now copy / start
only the shipped bytes (SHA-256 against picker/toolhash.h from `make win`; launcher held open), tree_delete never follows a
junction; is3tool.exe c8c12088..., picker_test 263 ok, 0 FAIL (SEC1-SEC5).
CHK-5c (2026-12-02, owner's Let's Start Learning capture): a script DLL's own box (PRG_REQ.DLL) opened under the ended page's
closing snapshot (ours: script DLLs' DialogBox met no cover rule); x86redir.c nd_DialogBox* + under_dlgproc put a cover under
such a box when it shows (re/dllbox_test.c: 5b FAIL, 5c 8/8). Re-frozen: setup32.exe aa1954b5..., version.dll ae2ea75f...;
CHK-6b now replaces setup.exe, both version.dll copies and NOTICE.txt. (sweep: HANDOFF)
CHK-5d (2026-12-02, owner's XP recordings, original vs port): the next Welcome flashed the background's blue as PRG_REQ's
box closed: w95box.c's no-compositor WM_NCACTIVATE repaint (RDW_UPDATENOW) painted the background's whole pending region;
now only with nothing pending (re/xpact_test.c, 5c 2 FAIL); final security check: 5c's dialog-procedure slot per thread
(dllbox R, 5c hung); re-frozen: setup32.exe def09806..., version.dll 97ce7ea5..., is3tool.exe dfbd8368... (263 ok), manual
ZIP 27c01db9...; Defender clean; full sweep: see HANDOFF. Also (owner): a script DLL's own dialog keeps XP's themed caption
(w95_rt_themed, no compositor only; xpact T1-T4; field-tested XP SP0) and the user's pointer / sounds (native_window;
dllbox C1 / C2), the closed box's picture kept until the next page (nd_EndDialog; dllbox W). Its owner's hiding ends no cover;
the old page's picture goes once the box has painted (dllbox P1). Host-tested on LSL (owner: success);
XP SP0 passed earlier. Next: CHK-6b.
CHK-6b / CHK-7b (2026-12-02): the MSI 3770be08... built (owner) and checked: cab = FREEZE (CHK-5d), tables = MSI1's but File /
MsiFileHash; kit MSI2 (VM kit, IS3KIT.iso 610,154,496 B, Sandbox menu MSI2); Checklist "MSI2 round" = CHK-8b next (owner).
CHK-5e (2026-12-02, owner's 10 x64 at 150 % in CHK-8b Part 2; Part 1 passed): Map Network Drive's pointer no longer flips to
Windows 95's (w95ui.c: the user's cursor set directly in Windows' own client areas; re/natcur_test.c) and check boxes / option
buttons get Windows 95 focus dots when scaled (w95box.c w95_chk_hook; re/chkdots_test.c); re-frozen: setup32.exe 7d67ba84...,
version.dll f824b529..., is3tool.exe a36a7868...; next CHK-6c (owner: MSI rebuild), CHK-7c, kit MSI3, CHK-8c.
CHK-6c / CHK-7c (2026-12-02): the MSI 70ca7086... built (owner) and checked (cab = FREEZE CHK-5e; tables = MSI2's but File sizes);
kit MSI3 (IS3KIT.iso 610,177,024 B, Sandbox menu MSI3); Checklist "MSI3 round" = CHK-8c next (owner; P1 / P2 at 150 %).
CHK-8c: Part 1 and P2 (check-box dots) PASS; P1 still flashed Windows 95 arrows.  CHK-5f (2026-12-02): the system classes carry the
user's cursors while one of Windows' own windows is in front (w95ui.c cls_set; natcur N5 / N6); re-frozen: setup32.exe e719f5ad...,
version.dll 9ca3f409..., is3tool.exe f33e17a3...; next CHK-6d (owner: MSI rebuild), CHK-7d, kit MSI4, CHK-8d (P1 again).
CHK-6d / CHK-7d (2026-12-02): the MSI 95b49427... built (owner) and checked (cab = FREEZE CHK-5f; tables = MSI3's but File sizes);
kit MSI4 (IS3KIT.iso 610,179,072 B, Sandbox menu MSI4); Checklist "MSI4 round" = CHK-8d next (owner; P1 / P2 at 150 %).
CHK-8d: Part 1 and P1 PASS (CHK-5f field-tested); Choose Directory behind Map Network Drive showed the user's arrow meanwhile.
CHK-5g (2026-12-02): setup's own windows keep Windows 95's pointer while the classes carry the user's (w95ui.c; natcur N7);
re-frozen: setup32.exe c540073a..., version.dll 48185824..., is3tool.exe 2707b5fd...; next CHK-6e (owner: MSI rebuild), CHK-7e, kit MSI5, CHK-8e.
CHK-6e / CHK-7e (2026-12-02): the MSI 549e790a... built (owner) and checked (cab = FREEZE CHK-5g; tables = MSI4's); kit MSI5
(IS3KIT.iso 610,179,072 B, Sandbox menu MSI5); Checklist "MSI5 round" = CHK-8e next (owner; P1 incl. Choose Directory, P2).
Not field-tested otherwise; CHK-6b names the new files.
CHK-8e (MSI5): Part 1 PASS; at 150 % P1 e PASS, but Windows 95's arrow flashed over Choose Directory's Path box until Map Network
Drive had been opened.  CHK-5h (2026-12-02): w95ui.c's cursor branches act only for the window under the pointer (asked by a child,
nothing set, as Windows) and the front is judged again (`refront_check`; natcur N8 / N9, CHK-5g FAIL); re-frozen: setup32.exe
3ba3ce42..., version.dll 83a78578... (new sizes), is3tool.exe abb09e26...; next CHK-6f (owner: MSI rebuild), CHK-7f, kit MSI6, CHK-8f.
CHK-6f / CHK-7f (2026-12-02): the MSI 593bc5df... built (owner) and checked (cab = FREEZE CHK-5h; tables = MSI5's but File sizes);
kit MSI6 (IS3KIT.iso 610,185,216 B, Sandbox menu MSI6); Checklist "MSI6 round" = CHK-8f next (owner; P1 b: Path box before Map Network Drive).
CHK-8f (MSI6): Part 1 PASS; at 150 % P1 b PASS (CHK-5h field-tested), but the Explorer window behind showed for two frames as
Map Network Drive closed (Windows hands the front on: its thread ends it with the owner still disabled).  CHK-5i (2026-12-03): w95ui.c
front keeper `fk_*` (an invisible owned stand-in under Windows' own modal dialogs; `re/fkeep_test.c`, off: other program in front);
re-frozen: setup32.exe e85a3b18..., version.dll 739f9686... (new sizes), is3tool.exe f2955205...; next CHK-6g (owner: MSI), CHK-7g, MSI7.
CHK-5i WITHDRAWN 2026-12-03 (owner: the white was Choose Directory's right-hand buttons at its first opening, not that): src32 back to
CHK-5h byte for byte (= MSI6 593bc5df...); re/fkeep_test.c deleted.
CHK-5j (2026-12-03, flashcap in the VM: Choose Directory's first picture had Windows' own white title bar): the picker cloaked
as it shows, uncloaked once painted (x86redir.c `ofn_showing`; `re/ofnshow_test.c` S3, CHK-5h FAIL); re-frozen: setup32.exe 75fc25d4...,
version.dll 34a112c3... (new sizes), is3tool.exe d1407552...; next CHK-6j (owner: MSI), CHK-7j, kit MSI7, CHK-8j.
CHK-6j / CHK-7j (2026-12-03): the MSI baf9042f... built (owner) and checked (cab = FREEZE CHK-5j; tables = MSI6's but File sizes);
kit MSI7 (IS3KIT.iso 610,275,328 B, Sandbox menu MSI7); Checklist "MSI7 round" = CHK-8j next (owner; P1 a: Choose Directory's first opening).
CHK-8j ALL PASS (owner 2026-12-03; Choose Directory's first opening whole, CHK-5j field-tested by flashcap): the 1.0.0.0 MSI baf9042f...
is ACCEPTED.  Next: the TOOL5 round, tool freeze (CHK-11), ZIPs, commit + tag move, release (CHK-12).
TOOL5 round prepared 2026-12-03 (Checklist top, kit MSI7: setup32.exe 75fc25d4..., is3tool.exe d1407552...); next: TOOL5 (owner), CHK-11.
CHK-5k (2026-12-03, owner's host runs on build 26300): Map Network Drive's menus keep Windows' fade (w95box.c `mn_for_windows_own`;
`re/mndmenu_test.c`) and Browse For Folder has no icon (build 26300 refuses an in-context WinEvent hook from a DLL: `ci_thread`
fallback; foreignico both ways); both field-tested on the host; a rare drag-select flicker stays open; re-frozen: setup32.exe
0105de3b..., version.dll c97941b8... (new sizes), is3tool.exe 824af81a...; next CHK-6k (owner: MSI), CHK-7k, kit MSI8, CHK-8k.
CHK-6k / CHK-7k (2026-12-03): the MSI a822fd3e... built (owner) and checked (cab = FREEZE CHK-5k; tables = MSI7's but File sizes);
kit MSI8 (IS3KIT.iso 610,279,424 B, Sandbox menu MSI8); Checklist "MSI8 round" = CHK-8k next (owner), then TOOL5 on kit MSI8.
CHK-8k ALL PASS (owner 2026-12-03): the 1.0.0.0 MSI a822fd3e... (CHK-5k) is ACCEPTED.  Next: the TOOL5 round on kit MSI8, CHK-11.
CHK-5l (2026-12-03, owner's Fontographer recording: the background's caption navy for a moment as "Available Disk Space" closed;
DIAG capture `dist\diskdiag`: the box is owned by the background, the page disabled under it, the engine gives the page the front
30-45 ms after Windows activates the owner): `tbar.c` `nc_from_own_box` holds the caption as RC39's (`re/tbar_test.c` DS, CHK-5k
FAIL, 178/178); re-frozen: setup32.exe 9ae8e282..., version.dll 6eb699da..., is3tool.exe 7eccecfd..., manual ZIP ca8692e1...;
not field-tested; next CHK-6l (owner: MSI), CHK-7l, kit MSI9, CHK-8l, then TOOL5 on kit MSI9.
CHK-6l / CHK-7l (2026-12-03): the MSI 88b0fdae... built (owner) and checked (cab = FREEZE CHK-5l; tables = MSI8's but File's setup.exe
size); kit MSI9 (IS3KIT.iso 610,279,424 B, Sandbox menu MSI9); Checklist "MSI9 round" = CHK-8l next (owner; A6: Fontographer's Disk Space).
CHK-8l ALL PASS (owner 2026-12-03; A6 Fontographer's Disk Space: CHK-5l field-tested in the Sandbox): the 1.0.0.0 MSI 88b0fdae... is
ACCEPTED.  Next: the TOOL5 round on kit MSI9, CHK-11.
2026-12-03 (owner): release 1.0.0.0 WITHOUT the setup tool, the tool later as 1.0.0.0a. README / MANUAL /
NOTICE / IS3CONV.txt split (full texts README-1.0.0.0a.md, MANUAL-1.0.0.0a.txt, NOTICE-1.0.0.0a.txt,
IS3CONV-1.0.0.0a.txt in the root, ignored); picker/ and re/picker_test.c out of the commit (still on disk;
do not git add -A them); Makefile TOOL switch (make zip TOOL=); docs: security list, Claude credit ("vibe-coded
with Claude by Anthropic, PBC"); release files in distelease (HANDOFF). Tool fixes pending for 1.0.0.0a:
XP Large Icons scroll bar, -r grayed below engine 3.00.104 (is3tool.exe 96dcb993...).

## Layout

| path | what |
|---|---|
| `*.exe *.dll *.lib *.EX_ *.INS` (root) | **original** binaries, read-only reference |
| `re/` | reverse engineering workspace, tools, extracted artifacts |
| `src32/` | the port (C99 + Win32, MinGW-w64) |

## Do not

- Target x64, or add `-municode` / wide APIs. (Five owner-approved
  exceptions: 2026-11-13, `w95_untheme()` in `src32/w95box.c` (moved there
  from x86redir.c's `untheme()` 2026-11-14, owner) calls
  `SetWindowTheme(h, L"", L"")`, which has no ANSI form; 2026-11-17, the
  About thumbnail button's tooltip in `src32/tbar.c` (THUMBBUTTON.szTip is
  WCHAR only), converted from the menu's ANSI text; 2026-11-18, the
  taskbar button lookup in `src32/w95box.c` (`an_button_rect`: MSAA names
  are BSTRs, converted to ANSI at once; read-only; runs only under the
  compositor, so never on XP); 2026-11-21 (owner, decision 4e (ii)), the
  shutdown reason in `src32/tbar.c` (`ShutdownBlockReasonCreate`, LPCWSTR
  only; two constant sentences; looked up at run time, never on XP);
  2026-11-23 (owner, "Yes, allow it"), `src32/ansipath.c`: the command
  line, the launcher's own path, the working folder and TEMP / TMP read
  wide once and handed on in ANSI (8.3 form when ANSI cannot spell them);
  wide calls in that file only; and, in the setup tool only, 2026-11-30
  (owner, "Yes"), `picker/picker.c`'s Properties-by-Explorer section:
  BSTRs and DragQueryFileW.)
- Modify the original binaries in the repo root.
- Touch `C:\Ports\IS3_x86-64` (out of scope).
- Lower the warning level to make a change compile.
- Claim a Win32 code path has been tested — there is no Wine here.
