@echo off
rem IS3Sandbox.bat -- field-test helper for Windows Sandbox.
rem
rem Place in Desktop\IS3_Setup beside setup32.exe (and _isdel.exe,
rem UNINST.EXE, UNINST.EXE.manifest, the IS3.UninstLook folder).  Runs a
rem package's original setup through setup32.exe -is3pkg"...", as
rem MANUAL.txt "Method 2" describes: either a test from the round menu,
rem or any package's SETUP.EXE (or folder) typed or dragged in.  The
rem menu's checks read back what the round needs in place.
rem No delayed expansion, so paths with ! ( ) & ' work.
rem
rem RC40 / RC41 final round, the last before the freeze and the DevStudio MSI
rem (2026-11-21, Checklist.txt: Sandboxes 1-3 and Host): the eleven packages of the
rem sweep, each started the way a user does (its 16-bit stub through the
rem shell, so the MSI's NtVdm64 mapping runs setup.exe), Barbie converted
rem fresh from its ISO with this kit's is3conv and run from a drive root,
rem setup32.exe alone (Error 103), and the checks: this kit's build is
rem what the MSI folder runs (C1), text files open in Notepad (C2), no
rem temp folder is left (C3), the Apps details of every setup-made entry
rem (C4).  Two admin steps the round used to do in an elevated cmd are
rem menu items now: W (WorldNet's converted CD32.EXE over the installed
rem 16-bit one, line S2-9) and P (Session 3's NtVdm64 wildcard probe key).
rem Package paths are the kit's Sandbox mappings (IS3Sandbox.wsb,
rem Packages.txt).
rem 2026-11-18 evening: packages (1-11) refuse to start until
rem InstallMSI.cmd has run in this Sandbox (:kitready).
rem 2026-11-20: the restore-flicker diagnostic (D / DR) removed: gate item
rem 2b closed 2026-11-19, and the .wsb no longer has the writable log
rem mapping it needed (every host folder is read-only again).
rem 2026-11-21 (RC40 final round): C1 also checks that the kit itself is
rem the build under test (RC_NAME / RC_MD5 below: the md5 of
rem src32\setup32.exe; change both with every new RC), and R copies C1,
rem C3, C4 and the Windows version to the clipboard for chat (the .wsb
rem enables clipboard redirection; every mapping is read-only).
rem 2026-11-21 (RC41 round, Checklist.txt rewritten for Sandbox 2, 3 and
rem Host): the menu names the checklist line of each item and Sandbox 2's
rem order; R also reports Sandbox 3's probe key and Desktop\ntvdmprobe.log
rem (S3-4 is now just menu R).
rem 2026-11-21: RC42 (Exit Setup brings the background up, tbar.c box_proc).
rem 2026-11-21: RC43 (Sandbox 2 notes: Abrams stall, uninstaller bar,
rem Mr. Photo icon and shortcut, Barbie's music); Sandbox 2R = Y1-Y5.
rem 2026-11-20 (RC43 round rewritten: Sandbox 2R = Y1-Y6, Y5 the peek):
rem new check C5, the Start menu shortcuts made in this Sandbox (target
rem there, an uninstaller's -f log path quoted when it has spaces; RC43's
rem shortcut quoting touches every game), also in R.  Menu lines name Y1-Y6.
rem 2026-11-20 evening: RC44 (RC43 Sandbox 2R notes: one Windows 95 sound
rem at a time, one Explorer window per program folder, the uninstaller's
rem yellow prompts brought to the front, the directory picker over its page
rem in the thumbnail); Abrams' copy stall still open: menu S (stall
rem watcher, its log in R).  Menu lines name Z1-Z7.
rem 2026-11-21: RC45 (Abrams' copy stall fixed in lzwserv.c; the
rem uninstaller's taskbar icon answered at once after Yes).  Same menu.
rem 2026-11-21 (RC45 round written out clean): Sandbox A (the copy fix:
rem Abrams twice, Fontographer, IS332 TWO; Z1, Z2, Z4, Z8, Z9) and Sandbox B
rem (Mr. Photo, Rugrats, Barbie; Z2-Z8); the banner and labels name them.
rem 2026-11-21 (RC46): C5 also fails a shortcut whose target is WINHELP.EXE
rem (RC46 points those at winhlp32.exe on 64-bit Windows; line Z10).
rem RC46 kit: Sandbox A done on RC45; Sandbox B = 3 (Z4), 5 (Z10), 11, 1, 7.
rem 2026-11-21 evening (RC46 round rewritten): Sandbox B in two halves,
rem B1 = 3 (Z4), 5 (Z10), 11 (Z3), 6 (Z11: Reading Blaster's folder window,
rem the engine's own road to RC46's rule), B2 = 1 (Z5, Z7), 7 (Z6).  Banner
rem and labels only; no menu item changed.
rem 2026-11-21 (RC47: B1 passed on RC46 with three owner notes, all in RC47):
rem the uninstaller's progress dialog to the front at its first showing,
rem setup's hand-back from the folder window at once (the dialog-first case),
rem the help file quoted in WinHlp32 shortcuts.  C5 now fails a winhlp32.exe
rem shortcut whose .hlp argument is not quoted.  Sandbox D = 5 (Q1-Q3),
rem 11 (Q1, Q2), 1 (Q1 + standard pass), and B2 (1, 7) if not run on RC46.
rem 2026-11-21 evening (RC47 round rewritten, no build change): Sandbox D in
rem two halves, D1 = 5 (Q3, Q2 a, Q1), 11 (Q2 b, Q1), 6 (Q2 d: Reading
rem Blaster's engine road to the folder rule, whose polling RC47 changed),
rem D2 = 1 (Z5, Z7 + Q1), 7 (Z6).  Banner and labels only.
rem 2026-11-21 (RC48: D1 / D2 all PASS on RC47; owner's Z7 note: a left or
rem right click on the disabled background brings setup's unowned dialog,
rem tbar.c click_box): Sandbox E = 1 (W1-W3 + standard pass), 3 (W4: a
rem monitor-sized background).  Banner and labels only.
rem 2026-11-21 evening (RC48 round part 2: Sandbox E passed; left Sandbox 3
rem and Host): the banner names what is left; the menu marks S3-4 (1) and
rem S3-5 (9, WorldNet's Apps entry against the probe key).  No item changed.
rem 2026-11-21 (RC49 round written: Part 1 Host now on RC48, Part 2 Sandbox F
rem once RC49 is built; Sandbox 3 passed): the kit is made ready for RC49's
rem WorldNet bridge ahead of the build.  C1 also compares is3sfx.exe and
rem i32stubc.exe when the kit has them; new C6 (the bridge in place: both
rem files, key ZZIS3SFX in both views, WorldNet's cd32.exe still stock);
rem new X (line F4: a 16-bit program that is not an EXE Builder SFX, started
rem as a double-click does: Windows' own refusal expected); C3 also lists the
rem bridge's %TEMP%\_isexesfx__* folders (a pattern of their own, owner 11-21);
rem R adds C6; W asks first when the bridge key is there (Sandbox F tests the
rem STOCK cd32.exe).  C6 / X refuse while the kit has no is3sfx.exe (RC48).
rem 2026-11-21 evening (round rewritten: Host on src32's RC49 work, H8,
rem decision 3e, F13): the banner names the Sandbox's restart route for
rem F6 / F8 / F9 (Start > Power, else Ctrl+Alt+End).  No item changed.
rem 2026-11-21 (RC49-pre1, Sandbox G: owner's Host H6 FAIL on the first
rem try, caption tooltips removed, a scratch diagnostic build): RC_NAME /
rem RC_MD5 = the RC49-pre1 diag build; the banner names Sandbox G (lines
rem G1-G9) first; R adds the diagnostic log (Desktop\is3diag.log, written by
rem setup and the uninstaller in this build only).
rem 2026-11-21 evening (RC49-pre1 round rewritten: Sandbox G + Host on the
rem same build, then RC49 / Sandbox F, then the freeze and DevStudio): the
rem banner says not to open Start before G2 (the cold Start) and names the
rem Host lines (HostChecks.cmd on the host); item 1 names G2-G7 as well as
rem F5-F8.  No item changed.
rem 2026-11-21 evening (RC49-pre2 = RC49-pre1 + the uninstaller brought
rem forward the moment its windows show, still with the diagnostic log;
rem Sandbox G passed on pre1): RC_NAME / RC_MD5 = RC49-pre2; the banner
rem names the optional Sandbox P (P1-P4).  No item changed.
rem 2026-11-21 night (round rewritten: Host lines now, then RC49 with two
rem Sandboxes, F (what RC49 adds) and the new S (a last light pass on the
rem eight packages F does not run: 2, 4-8, 10, 11, lines S1-S10)): the
rem banner and the package labels name both.  No item changed.
rem 2026-11-21 night (Host lines and Sandbox P passed; Show Desktop without
rem the flight for RC49): item 1 names F14.  No item changed.
rem 2026-11-21 late night (round rewritten: the Host's Show Desktop lines
rem H9-H12 and decisions now; Sandbox F renumbered F1-F12, its Show Desktop
rem line now F6, F8b folded into F10): the banner says no Sandbox of this
rem round runs on the RC49-pre2 kit, and names F / S for RC49; the package
rem labels follow the new F numbers.  No item changed.
rem 2026-11-21 night (round rewritten after the Host round and the shutdown
rem block: decisions now, then RC49 = + the bridge; Sandbox F renumbered
rem F1-F14 with the cold-Start lines F3 / F4 (the Host's jump list and
rem thumbnail Cancel with Start open, moved where Start is always cold)):
rem the banner says no Start before F3; labels and messages follow the new
rem F numbers (WorldNet F6 / F7, X = F8).  No item changed.

rem 2026-11-23 (RC52 round: Sandbox F and SX on RC52, no bridge; BR and S
rem on RC53): RC52 build, banner and report name the round.  No item changed.
rem 2026-11-23 evening: RC52b (the Exit Setup raise fix, c5fd316).
rem 2026-11-23 evening: RC52c (+ the start-up front claim, 19a13b4).
rem 2026-11-23 night: RC52d (+ unowned boxes back with the background, 195db66).
rem 2026-11-23 night: RC52e (+ the restore without STATECHANGED and the taskbar look, b357883 / 5e7f947).
rem 2026-11-24: RC52f (+ the restore paints the background first, ee884df; the taskbar look through Show Desktop, b345a38).
rem 2026-11-24: RC52g (+ Vista's Show Desktop way back and the owned-window raise, 78c44ae).
rem 2026-11-24: RC52h (+ no WM_NCACTIVATE hide on Vista and later, 1e3eda2).
rem 2026-11-24: back to RC52g (owner: 1e3eda2 undone until a real Vista machine judges it).
rem 2026-11-24: RC52i (+ the user's Start menu is the All Users one for setup, ff56ea0).
rem 2026-11-24: RC52j (+ thumbnail Cancel keeps the page, no Pin to taskbar, page painted when a box closes, f583fea).
rem 2026-11-24: RC52k (RC52j without the paint at a box's close: owner, be faithful).
rem 2026-11-24: RC52l (+ the shutdown block on Windows' input-method windows too: 8.1).
rem 2026-11-24: RC52m (+ WM_CLIENTSHUTDOWN answered while blocking; uninstaller block off at a full bar).
rem 2026-11-24: RC52n (+ the launcher ends after the engine at a shut down).
rem 2026-11-24: RC52o (+ the shutdown sentence on the main window only).
rem 2026-11-24: RC52p (+ yes to a shut down outside the copy; ARP details at the session's end).
rem 2026-11-24: RC52q (+ a cut-off copy's uninstall entry removed at a shut down).
rem 2026-11-24: RC52r (+ and its log, as Exit Setup does).
rem 2026-11-24: RC52s (+ the run's copied files and folders removed too, rollback.c).
rem 2026-11-24: RC52t (+ the install folders too: the engine's working folder left first).
rem 2026-11-24: RC52u (+ XP: the engine's own refusal kept during the copy).
rem 2026-11-24: RC52v (+ the copy held while Windows' shut-down page waits).
rem 2026-11-24: RC52w (+ the taskbar bar yellow while the copy is held).
rem 2026-11-24: RC52x (+ the block from the copy's start to the engine's end; clean-up for any unfinished end).
rem 2026-11-24: RC52y (+ the sentence "Setup is installing. ...").
rem 2026-11-25: RC52z (+ the sentence on the window Windows asks; the uninstaller blocks to its closing text and is asked first).
rem 2026-11-25: RC52z2 (+ the uninstaller blocks from its splash until its dialog closes).
rem 2026-11-25: RC52z3 (+ the sentence on the window Windows asks: the engine's top unowned window).
rem 2026-11-25: RC52z4 (+ the sentence on every visible unowned window; Cancel's WM_ENDSESSION kept from the program).
rem 2026-11-25: RC52z5 (+ the uninstaller's shut-down holder window on the watcher thread).
rem 2026-11-25: RC52z6 (+ the uninstaller's block released at the Ding; the holder with the uninstaller's icon).
rem 2026-11-25: RC52z7 (+ the uninstaller's OK pressed after the Ding while a shut down waits).
rem 2026-11-25: RC52z8 (+ the engine breaks away from the launcher's job before Windows 8, so ending setup32.exe ends it).
rem 2026-11-25: RC52z9 (+ Vista: Windows' page closing with no WM_ENDSESSION counts as Cancel).
rem 2026-11-25: RC52z10 (the copy's shut-down hold no longer makes setup "Not Responding").
rem 2026-11-25: RC52z11 (XP: the page kept under Exit Setup when the taskbar button raises setup).
rem 2026-11-25: RC52z12 (the uninstaller look's files copied over read-only ones in %WINDIR%).
rem 2026-11-25: RC52z13 (XP: the uninstaller refuses a shut down during its removal, silently).
rem 2026-11-25: RC52z14 (Windows 10: the Windows 95 sounds through NtUserCallOneParam).
rem 2026-11-25: RC52z15 (WorldNet's SETUP.BMP window restored under DIALOG 7500).
rem 2026-11-25 (4b: no bridge in 1.0.0.0; F, SX, S on RC52z15): X / C6 say "not in
rem 1.0.0.0" (their code stays for a later bridge); the banner names step 11b's
rem RC52z16 recheck.  No item changed.
rem 2026-11-26 (Sandbox F: F3 / F10 FAIL, Win+Shift+M note): D and D3 start
rem the RC52z15 logging set (C:\IS3\vmkit\IS3test\DIAG) on Rugrats / Abrams
rem for Sandbox FD (Checklist 7b); its log goes into R as before.
rem 2026-11-26 (Sandbox FD done; round rewritten): the banner names Sandbox
rem SX now on RC52z15, then the Sandbox F rerun (Checklist 7c) and Sandbox S
rem on RC52z16; D / D3 only on request.  RC_NAME / RC_MD5 stay RC52z15 until
rem RC52z16 is built.  No item changed.
rem 2026-11-26 (Sandbox SX done; three WorldNet extractors fixed for RC52z16):
rem the banner says no Sandbox runs on RC52z15 now; the rerun is FR1-FR9.
rem 2026-11-26: RC52z16 (FD's fixes, the ReadMe shortcut, SX's working-folder
rem fix, 11b's sentences and look DLL version block): RC_NAME / RC_MD5.
rem 2026-11-26: RC52z17 (lzwserv32.exe renamed lzwserv.exe, with a version
rem block modeled on the original's and an asInvoker manifest).
rem 2026-11-26 night: RC52z18 (QuickTime's ReadMe shortcut keeps Write as
rem <Windows>\write.exe, owner; C5 notes a missing Write and fails a .wri
rem target).  Banner: Sandbox PW (procwatch capture for FR8) and Sandbox S.
rem 2026-11-27: RC52z19 (FR8 fixed: WUTL95's folder window no longer started
rem in the package folder; the look DLL's look-only mode for the picker).
rem Banner: Sandbox S, S0 first.
rem 2026-11-27 (Sandbox S: S5 FAIL, Barbie's PRINTPLY\UNINSTAL not converted):
rem the converter now converts nested 16-bit packages; menu 7 checks the
rem uninstaller got its _SETUP32.LIB.  Banner: S5 again, then S10 / S11.
rem Same day: Sandbox S all PASS; banner says no round is open (the freeze next).
rem 2026-11-27 evening: SEC1 = the security build (af4c3c6 + the picker in
rem the manual ZIP): elevated setups extract under %WINDIR%\Temp, the
rem uninstaller set is held and SHA-256-checked, pinned / identity-checked
rem deletes.  Banner: Sandbox SEC (Checklist.txt section SEC).  C1 also
rem compares the two manifests (the launcher's hash check needs them
rem byte-identical); C3 also lists %WINDIR%\Temp\_is3* (one UAC prompt:
rem users cannot list that folder); new U (remove the Windows folder's
rem uninstaller set, so the next install copies it past the hold) and C7
rem (that set equals the kit's).

setlocal EnableExtensions DisableDelayedExpansion
title 16-Bit InstallShield3 Support - Sandbox test
rem 2026-11-27 night: SEC1b = SEC1 with extraction back in %TEMP%, pinned (Defender
rem flagged SEC1's elevated drop into C:\Windows\Temp) and sd_begin's pin fixed.
rem 2026-11-28: SEC1c = SEC1b + the takeover (the engine's background takes the front
rem and the top at its first show; takeover trace TO, Win+D during DIALOG 7500).
rem 2026-11-28 (SEC-3 / SEC-4): re-frozen 1.0.0.0 = SEC1c byte for byte; the MSI rebuilt
rem (01:57, 0858751f...; SetupError centered).  SEC-5: Checklist.txt "SEC-5 MSI ACCEPTANCE round".
rem 2026-11-28: CHK1 = the 1.0.0.0 re-freeze + the engine's no-slide drop-downs (x86redir.c
rem cmb_proc) and the picker polish (Windows 95 file / folder pickers, DPI-aware): the short
rem check round, Checklist.txt "CHK round" (top section), before the next re-freeze and MSI.
rem 2026-11-28: CHK2 = CHK1 + the look DLL's own move loop (Windows 95 pointers while
rem moving, w95box.c fr_move) and the no-slide drop-downs by a clock jump on the dropping
rem thread (x86redir.c / picker.c drop_hooks; Windows' setting no longer switched off).
rem 2026-11-28: CHK3 = CHK2 + Windows 95's move outline with "Show window contents while
rem dragging" off (w95box.c fr_outline): Checklist.txt "CHK3 round", runs S1 / S2 and V1-V6.
rem 2026-11-28: CHK4 = CHK3 + the outline's lock let go around every message the move loop
rem hands on (owner: Abrams / Rugrats copy never came back after an outline drag).
rem 2026-11-28: CHK5 = CHK4 + the engine's script step (posted 0x432) kept back during a move
rem and posted again at its end (owner: Rugrats' copy never came back after a move, either drag);
rem the outline move takes only mouse and keys, as Windows 95's (USER.EXE 13:4073).
rem 2026-11-28: CHK6 = CHK5 + the tool's S2 notes (setup32.exe unchanged): black drop-down list
rem border, gray Details header, Properties in Windows 11's look, Windows 95 list spacing.
rem 2026-11-28: CHK7 = CHK6 + the tool's Windows 95 file picker (setup32.exe unchanged): shortcut
rem arrow, header cursor, Details widths, plain File name box, Windows 95 error boxes.
rem 2026-11-28: CHK8 = CHK7 + the owner's tool notes (icons, scroll thumbs, tree, tooltips,
rem switch boxes, Send To / New icons, Details text) + "InstallShield3" + Windows 95 menu
rem separators in the look DLL (setup32.exe and version.dll changed).
rem 2026-11-28: CHK9 = CHK8 + the tool's next notes (New > Shortcut out of process, no black
rem header bar, no scroll-bar fade, Windows 95 arrow on today's controls, Mail recipient's
rem Inbox icon); setup32.exe and the look DLL unchanged since CHK8.
rem 2026-11-28 night (owner): CHK9 round reordered -- Part A setup (S1 / S1b / S1c, V1-V6), B the MSI,
rem C the tool (T, VT), D final.  Banner, label 1 and the report line only; no item changed.
rem 2026-11-29: CHK10 = CHK9 + the outline Move's paints (fr_paint_now), Windows' own dialogs keep their
rem frame theme with no compositor (w95_retheme_foreign; Map Network Drive), the tool's Keep / -f browse / quotes.
rem 2026-11-29: CHK11 = CHK10 + Windows' own message boxes (comdlg32's "unable to read drive a:")
rem in Windows 95 style, Windows 95 icons in every box, the tool's XP SP0 notes.
rem 2026-11-29: CHK12 = CHK11 + Windows' own windows (Map Network Drive) keep XP's real themed
rem Luna caption: the frame switch on for each of their messages (w95box.c rt_proc), V1b's note.
rem 2026-11-29: CHK13 = CHK12 + the real Windows check (osver.h: Windows 9x / Me and KernelEx
rem refused, compatibility modes not honored, their layer kept from the engine) and the tool's
rem XP notes (toolbar pictures, help popup, edit-box menus, strict check).
rem 2026-11-29: CHK14 = CHK13 + V2's two XP x64 notes: the injection reads LoadLibraryA from
rem kernel32's export table (kexport.h; under the Windows 95 mode a shimmed GetProcAddress gave a
rem thunk the engine lacks: CM1 aborted), XP edit-box menus Windows 95's (w95box.c MN_SIZEWINDOW).
rem 2026-11-29: CHK15 = CHK14 + Windows' own windows on any thread keep XP's real Luna caption
rem (w95box.c rt_show_hook: the tool's Properties) and the tool's XP notes (Windows 95 toolbar
rem pictures, the help popup grown to fit, navy file-list selection, XP's own Send To).
rem 2026-11-29: CHK16 = CHK15 + the tool's View > Large / Small Icons enabled, as Windows 95's
rem SHELL32 / COMDLG32 left them (traced; FINDINGS); setup32.exe unchanged.
rem 2026-11-29: CHK17 = CHK16 + no program icon on Windows' own dialogs (Map Network Drive,
rem Properties: w95box.c w95_default_icon) and the tool's XP fixes (SP0 toolbar, Send To,
rem Properties' theme, Windows 95 icons in Large / Small Icons).
rem 2026-11-29: CHK18 = CHK17 + the tool: List at every new Browse..., Windows 95 icons scaled up
rem in large views (nearest neighbor), programs' icons left to XP's shell; setup unchanged.
rem 2026-11-29: CHK19 = CHK18 + the owner's XP SP0 notes: no class icon without a compositor
rem (Map Network Drive / Properties had setup's icon), Windows' own windows on any thread taken
rem at creation (Properties' caption), the tool's header drawn whole, Small Icons forced on XP.
rem 2026-11-29: CHK20 = CHK19 + the tool: XP's Send To drawn Windows 95's way (named by width).
rem 2026-11-29: CHK21 = CHK20 + XP20-SP0's log: Windows' own windows made with the frame switch on
rem (w95box.c rt_cbt), the tool's Details header taken after a view change, Send To logged.
rem 2026-11-29: CHK22 = CHK21 + the tool: the "?" popup's last word kept, the Details header
rem taken as it is made (no flash of XP's colors); setup unchanged.
rem 2026-11-29: CHK23 = CHK22 + Windows' own windows on a thread with none of ours keep the
rem frame switch on for their whole life (the tool's Properties on XP; w95box.c g_rt_live).
rem 2026-11-29: CHK24 = CHK23 + the switch from Properties' creation (its pages match), and no
rem creation switch on threads with windows of ours (the tool's Browse... Luna flash).
rem 2026-11-29: CHK25 = CHK24 + the tool frames a hidden window before it is shown (look DLL
rem th_ShowWindow, IS3LookOnly only): no XP title bar on Browse... for a moment.
rem 2026-11-29: CHK26 = CHK25 + Common Controls 6 on the shell's Properties thread in the tool
rem (w95box.c rt_v6_on, the look DLL's resource 101): the Summary tab's thin XP fields.
rem 2026-11-29: CHK27 = CHK26 with Common Controls 6 only while a page without a context of its
rem own is made (CHK26's thread-wide activation ended Properties at once).
rem 2026-11-29: CHK28 = CHK27 + a page whose own context lacks Common Controls 6 (Summary's) gets
rem ours while it is made.
rem 2026-11-29: CHK29 = CHK28 + the setup tool's cursor shadow off only while the pointer is over
rem its own windows (w95ui.c by-pointer rule, tool only); setup, engine, UNINST.EXE unchanged.
rem 2026-11-29: CHK30 = CHK29 + the user's own cursors on the thread of Windows' own Properties
rem in the tool (w95ui_native_cursors_here); DIAG: is3pick-sub40.exe for the Summary borders.
rem 2026-11-29: CHK31 = CHK30 + the class cursor DefWindowProc sets put back as the user's there,
rem and every menu on the tool's thread Windows 95 (a right-drag's drop menu).
rem 2026-11-29: CHK32 = CHK31 + the tool linked as a 4.0 program (owner: "Switch to 4.0"), its own
rem dialogs laid out in MS Sans Serif 8 bold as at 3.10 (pixel for pixel on the host); setup unchanged.
rem 2026-11-29: CHK33 = CHK32 + the tool's drop menu's items drawn (its owner attached).
rem 2026-11-29: CHK34 = CHK33 + Windows' own dialogs over the tool's Browse... keep XP's look
rem (Confirm File Delete); the plain (non-Borland) tool back to its 3.10 look.
rem 2026-11-29: CHK35 = CHK34 without the Common Controls 6 page code (never ran on XP; owner).
rem 2026-11-29 evening: Checklist.txt "CHK35 VM round" (SB35 = S 1-11, T 1-7); same build.
rem CRLF line ends again (LF-only once skipped a called label).
rem 2026-11-29 evening: CHK36 = CHK35 + the security check's fixes (picker.c ne_icon / om_newlink,
rem w95box.c fr_move quit, w95ui.c handles): Checklist.txt "CHK36 VM round".
rem 2026-11-29 evening: CHK37 = CHK36 + setup32.exe and the tool refuse beta builds of XP (osver.h).
rem 2026-11-29 evening: CHK38 = CHK37 + Whistler Server / .NET Server / x64 betas refused, Itanium allowed for.
rem 2026-11-29 evening: CHK39 = CHK38 + setup32.exe and the tool refuse Windows Neptune (5.50).
rem 2026-11-30: CHK40 = CHK39 + XP SP0's notes (tool: Send To, New, List button; deleter waits).
rem 2026-11-30: CHK41 = CHK40 + XP x64's and Vista's notes (old _is3 folders, a: box, tool's list).
rem 2026-11-30: CHK42 = CHK41 + the Vista, 7 and 8.1 notes (pointers, effects, scroll bars, the tool).
rem 2026-11-30: CHK43 = CHK42 + page changes and the dotted frame on scaled displays (w95_dpi_enter).
rem 2026-11-30: CHK44 = CHK43 + the focus dots on scaled displays (focus_dots).
rem 2026-11-30: CHK45 = CHK44 + the tool's header and Desktop menu (setup32.exe unchanged).
rem 2026-11-30: CHK46 = CHK45 + XP's leftover folders (is3_priv_list, grpfix by_handle).
rem 2026-11-30: CHK47 = CHK46 + XP's Desktop menu and Confirm File Replace (foreign_dialog, om_display).
rem 2026-11-30: CHK48 = CHK47 + Send To's false message, copy dialogs tied (my_SimDrop, tie_show).
rem 2026-11-30: CHK49 = CHK48 + Properties apart (prop_apart), .manifest icon; setup32.exe unchanged.
rem 2026-11-30: CHK50 = CHK49 + no scroll bar menu, .manifest drawn where Windows has no icon for it; DIAG logs Details.
rem 2026-11-30: CHK51 = CHK50 + no Neptune check (setup32.exe), the tied copy dialogs in the tool only; setup-only round.
rem 2026-12-01: CHK52 = CHK51 + no icon on Browse For Folder (setup32.exe, version.dll).
rem 2026-12-01: CHK53 = CHK52 + Browse For Folder off the thumbnail (setup32.exe, version.dll).
rem 2026-12-01: CHK54 = CHK53 + Browse For Folder themed again (setup32.exe, version.dll).
rem 2026-12-01: CHK55 = CHK54 + Windows' own highlight in its dialogs (setup32.exe, version.dll).
rem 2026-12-01: CHK56 = CHK55 + Windows' own sounds, no icon in fading dialogs, Move arrow (setup32.exe, version.dll).
rem 2026-12-01: CHK57 = CHK56 + Windows 95 scroll bars in one step before 10 1607 (setup32.exe, version.dll).
rem 2026-12-02: MSI1 = the 1.0.0.0 re-freeze (CHK57 + the refusal wording; setup32.exe only).
rem no parentheses in RC_NAME: C1 echoes it inside an if ( ) block (2026-12-02: a ")" there closed cmd).
rem 2026-12-02: TOOL1 = MSI1's setup files and MSI + is3pick.exe rebuilt with the refusal wording (4b7a98e6...).
rem 2026-12-02: TOOL2 = TOOL1 + Convert... (Tools\is3conv.exe, progress bar, SUBST helper; b51577aa...).
rem 2026-12-02: TOOL3 = TOOL2 + is3pick.ini, converter browse, LegalCopyright (27c9d16a...).
rem 2026-12-02: TOOL4 = TOOL3 + Launcher... (launcher folder in is3pick.ini), helper given the launcher (dd6a5173...).
rem 2026-12-03: MSI9 = the CHK-5l freeze: no navy flash on the background as Available Disk Space closes (setup32.exe, version.dll, is3tool.exe).
set "RC_NAME=MSI9 = the CHK-5l freeze: the background stays gray as Available Disk Space closes"
set "RC_MD5=9ae8e282373e6331270cb550e377be46"
set "LAUNCHER=%~dp0setup32.exe"
set "KIT=%~dp0"
set "MSIDIR=%ProgramFiles(x86)%\16-Bit InstallShield3 Support"
set "RUG_STUB=C:\Pkg\RAG\SETUP\IS_SETUP.EXE"
set "PNP_ISO=C:\Pkg\Downloads\PRINTNPLAY.iso"
set "PNP16=%TEMP%\PNP16"
set "PNP32=%USERPROFILE%\Desktop\PNP32"
set "PKEY=HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\NtVdm64\ZZSFXPROBE"
set "PLOG=%USERPROFILE%\Desktop\ntvdmprobe.log"
set "BKEY=HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\NtVdm64\ZZIS3SFX"
set "NONSFX=C:\Pkg\Ports\DINO3D4_port\SUPPORT\UNINWING.EXE"
set "DIAGDIR=C:\IS3\vmkit\IS3test\DIAG"

if not exist "%LAUNCHER%" (
    echo setup32.exe was not found beside this batch file:
    echo   "%~dp0"
    echo Copy setup32.exe into that folder and run this again.
    echo.
    pause
    exit /b 1
)

:menu
echo.
echo ================================================================
echo  MSI9 round (CHK-8l: the CHK-5l MSI), then TOOL5 (CHK-9 here, CHK-10 on VMs).
echo  Checklist.txt top section.  This Sandbox: C1, then Desktop\IS3_Setup\
echo  is3tool.exe ^(md5 7eccecfd...^): T1-T14, K1-K10, CV1-CV9, IN1-IN7, LA1-LA4; menu R.
echo  Setup files and MSI: the frozen, accepted 1.0.0.0 ones ^(no setup steps^).
echo  (The rounds below in Checklist.txt are the record.)
echo  Packages, each by its 16-bit setup stub as a double-click does
echo  (through the MSI's mapping: one UAC prompt):
echo    1  Rugrats                     7  Barbie Print'n Play (S5;
echo    2  Full Tilt! Pinball (S1)        converted fresh from its ISO,
echo    3  Abrams (SB-3)                  run from a drive root)
echo    4  Fontographer 4.1 (S2)       8  Magaya Cargo System (S6)
echo    5  IS332 TWO sample (S3)       9  AT^&T WorldNet (S9 / SX, W)
echo    6  Reading Blaster (SB-2)     10  Psrugratsuk (S7)
echo                                  11  Presto! Mr. Photo 2.0 (S8)
echo    U  remove the Windows folder's uninstaller set (uninst.exe, its
echo       manifest, IS3.UninstLook) so the next setup copies it (K3, K5)
echo    D  Rugrats with the LOGGING setup32.exe (takeover trace TO1-TO3; log on Desktop)
echo    D3 Abrams with the LOGGING setup32.exe (takeover trace TO4)
echo    X  a 16-bit program that is no SFX (bridge only: not in 1.0.0.0)
echo    A  setup32.exe alone in an empty folder (expect Error 103)
echo  Checks:
echo    C1  the MSI folder runs this kit's build, and the kit is %RC_NAME%
echo    C2  text files open in Notepad (opens a test file; leave it open)
echo    C3  setup temp folders left in %%TEMP%% (standard pass step 6)
echo    C4  Apps entries made by setups: publisher, version, size, icon
echo    C5  Start menu shortcuts made here: target, quoted -f (FR6, S3, S8)
echo    C6  the WorldNet bridge in place (bridge only: not in 1.0.0.0)
echo    C7  the Windows folder's uninstaller set equals this kit's (K3, K5)
echo    M   the MSI: product, NtVdm64 keys, folder and Windows files
echo        (installed: test 1; after removal: test 5)
echo    R   report for chat (C1, C3-C6, stall log, probe): to clipboard
echo  Admin steps (one UAC prompt each; W in SX and S9, else not used):
echo    S   stall watcher: logs every setup thread if a copy stalls
echo    W   WorldNet: converted CD32.EXE over the installed one (S9)
echo    P   Sandbox 3's wildcard probe key (done 11-21; fresh Sandbox only)
echo  Or: the path of any package's setup program (16-bit SETUP.EXE,
echo  SETUP32.EXE, IS_SETUP.EXE, SETUP.INS) or of its folder; drag the
echo  file onto this window, then press Enter.  Empty line = quit.
echo ================================================================
set "PKG="
set /p "PKG=Choice or setup path: "
if not defined PKG goto :end
set "PKG=%PKG:"=%"
if not defined PKG goto :end
if "%PKG%"=="1" goto :rugrats
set "STUB="
if "%PKG%"=="2" set "STUB=C:\Pkg\Ports\FULL_TILT_port\WIN95\SETUP32.EXE"
if "%PKG%"=="3" set "STUB=C:\Pkg\Downloads\Abrams\DISK1\SETUP.EXE"
if "%PKG%"=="4" set "STUB=C:\Pkg\Downloads\Macromedia_Fontographer41-WIN-1996\FONTOG41\DISK1\SETUP.EXE"
if "%PKG%"=="5" set "STUB=C:\Pkg\Downloads\IS332\data1\Template_Two_Files\TWO\DISK1\setup.exe"
if "%PKG%"=="6" set "STUB=C:\Pkg\Ports\Reading-Blaster-Ages-9-12_Mac_EN_Disk-Image-WinMac-Hybrid\SETUP.EXE"
if "%PKG%"=="7" goto :barbie
if "%PKG%"=="8" set "STUB=C:\Pkg\Downloads\~EXB0001\~EXB0001\DISK1\SETUP.EXE"
if "%PKG%"=="9" set "STUB=C:\Pkg\Ports\DINO3D4_port\ATT\NSD3245E\SETUP.EXE"
if "%PKG%"=="10" set "STUB=C:\Pkg\Ports\Psrugratsuk\SETUP\IS_SETUP.EXE"
if "%PKG%"=="11" set "STUB=C:\Pkg\Downloads\mrphoto\setup.exe"
if defined STUB goto :stub
if /i "%PKG%"=="A" goto :alone
if /i "%PKG%"=="D" goto :diagrug
if /i "%PKG%"=="D3" goto :diagabr
if /i "%PKG%"=="C1" goto :check1
if /i "%PKG%"=="C2" goto :check2
if /i "%PKG%"=="C3" goto :check3
if /i "%PKG%"=="C4" goto :check4
if /i "%PKG%"=="C5" goto :check5
if /i "%PKG%"=="C6" goto :check6
if /i "%PKG%"=="C7" goto :check7
if /i "%PKG%"=="U" goto :unset
if /i "%PKG%"=="M" goto :msicheck
if /i "%PKG%"=="X" goto :nonsfx
if /i "%PKG%"=="R" goto :report
if /i "%PKG%"=="W" goto :worldnet
if /i "%PKG%"=="P" goto :probe
if /i "%PKG%"=="S" goto :stallw

:resolve
rem Folder or file?  The launcher only uses the folder part.
set "DIR="
if exist "%PKG%\*" (
    set "DIR=%PKG%"
) else if exist "%PKG%" (
    for %%I in ("%PKG%") do set "DIR=%%~dpI"
) else (
    echo.
    echo Not found: "%PKG%"
    goto :menu
)
if not "%DIR:~-1%"=="\" set "DIR=%DIR%\"

if exist "%DIR%SETUP.INS" goto :checkroot
echo.
echo Warning: no SETUP.INS in "%DIR%".
echo This may not be an InstallShield3 package folder.
set "ANS="
set /p "ANS=Run it anyway? [y/N]: "
if /i not "%ANS%"=="y" goto :menu

:checkroot
rem Run-from-CD titles (Barbie) must be installed from a drive root.
if "%DIR:~1%"==":\" goto :switches
echo.
echo Run-from-CD titles (such as Barbie Print'n Play) must be installed
echo from a drive root.  SUBST can map this folder to a drive letter.
set "ANS="
set /p "ANS=Map the package folder to a drive letter with SUBST? [y/N]: "
if /i not "%ANS%"=="y" goto :switches
set "SL="
for %%L in (P Q R S T U V W X Y Z) do (
    if not exist "%%L:\" (
        set "SL=%%L"
        goto :gotletter
    )
)
:gotletter
if not defined SL (
    echo No free drive letter P-Z; running from the folder instead.
    goto :switches
)
subst %SL%: "%DIR:~0,-1%"
if errorlevel 1 (
    echo SUBST failed; running from the folder instead.
    goto :switches
)
echo Mapped %SL%: to "%DIR:~0,-1%" (it stays mapped for the game; the
echo Sandbox discards it when closed, or run: subst %SL%: /d).
set "DIR=%SL%:\"

:switches
echo.
echo Extra switches for the setup (e.g. -r, -s, -SMS, -funiXXX.ins),
set "SW="
set /p "SW=or press Enter for none: "

echo.
echo Running:
echo   "%LAUNCHER%" -is3pkg"%DIR%SETUP.INS" %SW%
echo.
"%LAUNCHER%" -is3pkg"%DIR%SETUP.INS" %SW%
echo setup32.exe returned %ERRORLEVEL%.
echo (The launcher exits when its dialog closes; the setup itself may
echo still be running.)
goto :again

:rugrats
set "STUB=%RUG_STUB%"
:stub
if not exist "%STUB%" (
    echo.
    echo Not found: "%STUB%"
    goto :again
)
call :kitready
if "%BAD%"=="1" goto :again
echo.
echo Starting "%STUB%" through the shell, as Explorer does.
echo Windows runs the MSI's setup.exe for it ^(NtVdm64 INSTALLSHIELD3^).
start "" "%STUB%"
if errorlevel 1 echo   Windows could not start it: is the MSI installed ^(InstallMSI.cmd^)?
goto :again

rem Barbie: the original 16-bit package is only an ISO now.  Windows' own
rem tar unpacks ISO 9660 (no mounting, no elevation); this kit's is3conv
rem (the IS3Conv ZIP, unpacked by setup.cmd into is3conv\) converts that
rem copy to Desktop\PNP32, which then runs from a drive root (SUBST).
:barbie
set "CONV=%KIT%is3conv\is3conv.exe"
set "ANS="
if exist "%PNP32%\SETUP.INS" echo.
if exist "%PNP32%\SETUP.INS" echo "%PNP32%" is already converted.
if exist "%PNP32%\SETUP.INS" set /p "ANS=Convert it again from the ISO? [y/N]: "
if /i "%ANS%"=="y" rd /s /q "%PNP32%"
if exist "%PNP32%\SETUP.INS" goto :barbierun
if not exist "%PNP_ISO%" (
    echo.
    echo Not found: "%PNP_ISO%"
    goto :again
)
if not exist "%CONV%" (
    echo.
    echo Not found: "%CONV%" ^(was the IS3Conv ZIP unpacked?^)
    goto :again
)
echo.
echo Unpacking "%PNP_ISO%" to "%PNP16%" ...
if exist "%PNP16%" rd /s /q "%PNP16%"
mkdir "%PNP16%"
tar -xf "%PNP_ISO%" -C "%PNP16%"
if not exist "%PNP16%\SETUP.INS" (
    echo   FAIL: no SETUP.INS unpacked.
    goto :again
)
echo Converting with "%CONV%" ...
"%CONV%" "%PNP16%" "%PNP32%"
if errorlevel 1 (
    echo   FAIL: is3conv returned an error.
    goto :again
)
echo   PASS: converted ^(the checklist's "is3conv finishes without error"^).
if exist "%PNP32%\PRINTPLY\UNINSTAL\_SETUP32.LIB" (
    echo   PASS: its uninstaller converted too ^(PRINTPLY\UNINSTAL^).
) else (
    echo   FAIL: PRINTPLY\UNINSTAL not converted: the old is3conv ^(old kit^).
)
:barbierun
echo.
echo Next: answer Y to SUBST ^(Barbie runs from a drive root^).
set "PKG=%PNP32%"
goto :resolve

rem Sandbox FD (2026-11-26): the RC52z15 logging set from the VM kit, started
rem directly (it elevates itself), the package given by -is3pkg.  D starts
rem the log afresh (RUN-DIAG.cmd moves an old one aside); D3 adds to it.
:diagrug
if not exist "%DIAGDIR%\RUN-DIAG.cmd" (
    echo.
    echo Not found: "%DIAGDIR%\RUN-DIAG.cmd" ^(is dist\vmkit\IS3test there?^)
    goto :again
)
echo.
echo Starting Rugrats with the logging setup32.exe ^(one UAC prompt^).
echo The log: Desktop\is3diag.log ^(menu R adds it^).
call "%DIAGDIR%\RUN-DIAG.cmd"
goto :again

:diagabr
set "STUB=C:\Pkg\Downloads\Abrams\DISK1\SETUP.EXE"
if not exist "%DIAGDIR%\setup32.exe" (
    echo.
    echo Not found: "%DIAGDIR%\setup32.exe"
    goto :again
)
if not exist "%STUB%" (
    echo.
    echo Not found: "%STUB%"
    goto :again
)
echo.
echo Starting Abrams with the logging setup32.exe ^(one UAC prompt^).
start "" "%DIAGDIR%\setup32.exe" -is3pkg"%STUB%"
goto :again

:alone
set "EMPTY=%TEMP%\IS3Alone"
if exist "%EMPTY%" rd /s /q "%EMPTY%"
mkdir "%EMPTY%"
copy /y "%LAUNCHER%" "%EMPTY%\" >nul
echo.
echo Running "%EMPTY%\setup32.exe" with nothing beside it.
echo Expect the original's Error 103 box ^(_SETUP.DLL missing^), with the
echo setup icon on its taskbar button and in Alt+Tab.
start "" /wait "%EMPTY%\setup32.exe"
echo setup32.exe returned %ERRORLEVEL%.
rd /s /q "%EMPTY%" 2>nul
goto :again

:check1
call :c1
goto :again

rem M (step 14, MSI acceptance): MSICheck.cmd beside this file (the
rem Sandbox kit copies it from dist\sandbox).  It writes Desktop\MSICheck.txt
rem and copies the report to the clipboard.
:msicheck
if not exist "%KIT%MSICheck.cmd" (
    echo.
    echo MSICheck.cmd is not in "%KIT%".
    goto :again
)
call "%KIT%MSICheck.cmd"
goto :again

rem :c1: C1's body (also used by R).  Exit with BAD=1 on any FAIL.
:c1
echo.
echo C1: the MSI folder runs this kit's build
set "BAD=0"
call :same "setup32.exe" "%MSIDIR%\setup.exe"
call :same "_isdel.exe" "%MSIDIR%\_isdel.exe"
call :same "UNINST.EXE" "%MSIDIR%\UNINST.EXE"
call :same "UNINST.EXE.manifest" "%MSIDIR%\UNINST.EXE.manifest"
call :same "IS3.UninstLook\version.dll" "%MSIDIR%\IS3.UninstLook\version.dll"
call :same "IS3.UninstLook\IS3.UninstLook.manifest" "%MSIDIR%\IS3.UninstLook\IS3.UninstLook.manifest"
if exist "%WINDIR%\IS3.UninstLook\version.dll" call :same "IS3.UninstLook\version.dll" "%WINDIR%\IS3.UninstLook\version.dll"
rem RC49 on: the WorldNet bridge's two files (only when the kit has them).
if exist "%KIT%is3sfx.exe" call :same "is3sfx.exe" "%MSIDIR%\is3sfx.exe"
if exist "%KIT%i32stubc.exe" call :same "i32stubc.exe" "%MSIDIR%\i32stubc.exe"
set "BUILDBAD=0"
call :md5 "%LAUNCHER%"
if /i "%MD5%"=="%RC_MD5%" (
    echo   kit build: %RC_NAME% ^(setup32.exe md5 %MD5%^)
) else (
    echo   kit build: NOT %RC_NAME% ^(setup32.exe md5 %MD5%, expected %RC_MD5%^)
    set "BUILDBAD=1"
)
if "%BAD%%BUILDBAD%"=="00" (
    echo   PASS: identical, %RC_NAME%.
) else if "%BAD%"=="1" (
    echo   FAIL: run InstallMSI.cmd again ^(close any setup first^).
) else (
    echo   FAIL: this kit is not %RC_NAME%: the host's ZIPs are older or newer
    echo   than the checklist.  Stop and say so in chat.
)
if "%BUILDBAD%"=="1" set "BAD=1"
exit /b 0

rem :md5 <file>: MD5 = its md5, lowercase hex without spaces (certutil;
rem Windows 7's prints the bytes with spaces), or "unreadable".
:md5
set "MD5="
for /f "skip=1 delims=" %%H in ('certutil -hashfile "%~1" MD5 2^>nul') do if not defined MD5 set "MD5=%%H"
if not defined MD5 set "MD5=unreadable"
set "MD5=%MD5: =%"
exit /b 0

rem :same <file in the kit> <installed file>
:same
if not exist "%~2" (
    echo   missing:   "%~2"
    set "BAD=1"
    exit /b 0
)
fc /b "%KIT%%~1" "%~2" >nul 2>&1
if errorlevel 1 (
    for %%A in ("%~2") do for %%K in ("%KIT%%~1") do echo   DIFFERENT: "%~2" ^(%%~zA B, kit %%~zK B^)
    set "BAD=1"
) else (
    for %%A in ("%~2") do echo   same:      "%~2" ^(%%~zA B^)
)
exit /b 0

:check2
echo.
echo C2: text files open in Notepad
set "BAD=0"
if exist "%WINDIR%\System32\notepad.exe" (
    echo   notepad.exe in System32: yes
) else (
    echo   notepad.exe in System32: NO
    set "BAD=1"
)
for %%E in (.txt .log .ini) do (
    for /f "tokens=2,*" %%A in ('reg query "HKCR\%%E" /ve 2^>nul ^| findstr /i "REG_SZ"') do (
        for /f "tokens=2,*" %%C in ('reg query "HKCR\%%B\shell\open\command" /ve 2^>nul ^| findstr /i "REG_"') do echo   %%E -^> %%B -^> %%D
    )
)
reg query "HKCR\txtfile\shell\open\command" /ve 2>nul | findstr /i "notepad" >nul
if errorlevel 1 (
    echo   txtfile does not open with Notepad: run InstallMSI.cmd.
    set "BAD=1"
)
if "%BAD%"=="1" (
    echo   FAIL: see above.
    goto :again
)
set "T=%TEMP%\IS3 Notepad check.txt"
> "%T%" echo If you can read this in Notepad, .txt files open in Notepad.
echo   Opening "%T%": Notepad should show one line.
start "" "%T%"
goto :again

:check3
call :c3
goto :again

:c3
echo.
echo C3: setup temp folders (%%TEMP%%\_is3XXXXXXXX; from RC49 also the
echo     bridge's _isexesfx__XXXXXXXX), after every setup and add-on has finished
set "LEFT=0"
dir /b /ad "%TEMP%\_is3*" 2>nul && set "LEFT=1"
dir /b /ad "%TEMP%\_isexesfx_*" 2>nul && set "LEFT=1"
rem SEC1 on: elevated setups extract under %WINDIR%\Temp, which users
rem cannot list: one UAC prompt for the listing.
set "WTL=%TEMP%\IS3wintemp.txt"
del "%WTL%" 2>nul
set "PUT=%TEMP%\IS3put.cmd"
> "%PUT%" echo @dir /b /ad "%WINDIR%\Temp\_is3*" ^> "%WTL%" 2^>^&1
call :elev
echo   %%WINDIR%%\Temp:
if not exist "%WTL%" (
    echo     not listed ^(UAC declined?^)
) else (
    findstr /b /c:"_is3" "%WTL%" >nul && (type "%WTL%" & set "LEFT=1") || echo     no _is3 folders
)
if "%LEFT%"=="0" (
    echo   PASS: none left.
) else (
    echo   FAIL if no setup is still running: the folders above remain.
    call :c3why
)
exit /b 0

rem 2026-11-26 (Sandbox F F10: four _is3 folders left): what a leftover
rem holds, when it was made, whether a deleter (_isdel.exe) still runs, and
rem the deleter's list (%WINDIR%\_delis43.ini) -- for the trace.
:c3why
echo   What is left (for the trace):
powershell -NoProfile -Command "Get-ChildItem -LiteralPath $env:TEMP -Directory -Filter '_is3*' | ForEach-Object { '    ' + $_.Name + '  made ' + $_.CreationTime.ToString('HH:mm:ss') + ', changed ' + $_.LastWriteTime.ToString('HH:mm:ss'); Get-ChildItem -LiteralPath $_.FullName -Recurse -Force -ErrorAction SilentlyContinue | ForEach-Object { '      ' + $_.FullName.Substring($env:TEMP.Length + 1) + $(if ($_.PSIsContainer) {'\'} else {'  ' + $_.Length + ' B'}) } }; $p = @(Get-Process -Name _isdel -ErrorAction SilentlyContinue); '    _isdel.exe running: ' + $p.Count; $ini = Join-Path $env:WINDIR '_delis43.ini'; if (Test-Path -LiteralPath $ini) { '    ' + $ini + ':'; Get-Content -LiteralPath $ini | ForEach-Object { '      ' + $_ } } else { '    no _delis43.ini' }"
exit /b 0

rem C4: the standard pass's step 3 (each entry shows an icon, a publisher,
rem a version and a size, and since RC26 is remove only: NoModify and
rem NoRepair, "Uninstall" not "Uninstall/Change") and step 5 (the entry
rem is gone), read from the
rem registry instead of judged from Settings.  "Setup-made" = an
rem UninstallString "uninst.exe -f<log>" (every IS3 engine; other
rem programs' own uninst.exe, such as qBittorrent's, take no -f) or
rem cd32.exe (WorldNet's own deinstaller).  Both registry views.
:check4
call :c4
goto :again

:c4
echo.
echo C4: Apps entries made by setups (uninst.exe / cd32.exe)
powershell -NoProfile -Command "$k='HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*','HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*'; $e=@(Get-ItemProperty $k -ErrorAction SilentlyContinue | Where-Object { $_.DisplayName -and ($_.UninstallString -match 'uninst\.exe.?\s+-f|cd32\.exe') } | Sort-Object DisplayName); if ($e.Count -eq 0) { '  none (right after an uninstall: PASS for step 5)'; exit }; $bad=0; foreach ($a in $e) { ''; '  ' + $a.DisplayName; foreach ($n in 'Publisher','DisplayVersion') { $v=$a.$n; if (-not $v) { $v='MISSING'; $bad=1 }; '     {0,-15} {1}' -f $n, $v }; if ($a.EstimatedSize) { '     {0,-15} {1:N1} MB' -f 'EstimatedSize', ($a.EstimatedSize/1024) } else { '     EstimatedSize   MISSING'; $bad=1 }; if ($a.NoModify -eq 1 -and $a.NoRepair -eq 1) { '     Remove only     yes (NoModify, NoRepair)' } else { '     Remove only     MISSING (NoModify / NoRepair)'; $bad=1 }; $i=$a.DisplayIcon; if (-not $i) { '     DisplayIcon     MISSING'; $bad=1 } else { $p=($i -replace ',\s*-?\d+$','').Trim([char]34); $ok=Test-Path -LiteralPath $p; if (-not $ok) { $bad=1 }; '     {0,-15} {1}  ({2})' -f 'DisplayIcon', $i, $(if ($ok) {'file there'} else {'FILE MISSING'}) } }; ''; if ($bad) { '  FAIL for step 3: a value above is MISSING (name the game).' } else { '  PASS for step 3: every entry has all five.' }"
exit /b 0

rem C5: the Start menu shortcuts setups made (Checklist.txt Y3 / Y6 and
rem standard pass step 2).  "Made" = a .lnk in the all-users or this
rem user's Programs folder created since this Windows started: a Sandbox
rem starts fresh, so that is every shortcut a setup made here.  For each:
rem its target and arguments, the target file there or not, and whether an
rem uninstaller's -f log path with a space is left unquoted (Mr. Photo's
rem RC42 note: such a shortcut fails; RC43 quotes it in w_AddItemEx).
rem A missing target is a note to check by starting the shortcut (a game
rem may point at its CD), an unquoted -f path a FAIL.
:check5
call :c5
goto :again

:c5
echo.
echo C5: Start menu shortcuts made in this Sandbox
powershell -NoProfile -Command "$q=[char]34; $t0=(Get-CimInstance Win32_OperatingSystem).LastBootUpTime; $w=New-Object -ComObject WScript.Shell; $d=@([Environment]::GetFolderPath('CommonPrograms'),[Environment]::GetFolderPath('Programs')); $rx='-f(?!'+$q+')[A-Za-z]:\\[^'+$q+']* [^'+$q+']*\.(isu|log)\b'; $l=@(Get-ChildItem -LiteralPath $d -Recurse -Filter *.lnk -ErrorAction SilentlyContinue | Where-Object { $_.CreationTime -gt $t0 } | Sort-Object FullName); if ($l.Count -eq 0) { '  none (before an install, or after the last uninstall)'; exit }; $bad=0; $miss=0; foreach ($f in $l) { $s=$w.CreateShortcut($f.FullName); $n=$f.FullName; foreach ($r in $d) { if ($n.StartsWith($r)) { $n=$n.Substring($r.Length+1) } }; ''; '  ' + $n; '     Target     ' + $s.TargetPath; if ($s.Arguments) { '     Arguments  ' + $s.Arguments }; if ([Environment]::Is64BitOperatingSystem -and ([IO.Path]::GetFileName($s.TargetPath) -match '^winhelp(\.exe)?$')) { '     FAIL       target is WINHELP.EXE (64-bit Windows: winhlp32.exe)'; $bad=1 }; if (([IO.Path]::GetFileName($s.TargetPath) -match '^winhlp32\.exe$') -and ($s.Arguments -match '\.hlp') -and ($s.Arguments -notmatch ($q+'[^'+$q+']*\.hlp'+$q))) { '     FAIL       help file not quoted (RC47)'; $bad=1 }; $wr=([IO.Path]::GetFileName($s.TargetPath) -match '^write\.exe$'); if ([IO.Path]::GetExtension($s.TargetPath) -match '^\.wri$') { '     FAIL       target is the .wri itself (RC52z16-17); RC52z18 keeps write.exe'; $bad=1 }; if ($wr -and -not (Test-Path -LiteralPath $s.TargetPath)) { '     NOTE       no Write in this Windows (11 24H2 and later): kept as the setup made it, opens nothing (owner, RC52z18)' } elseif ($s.TargetPath -and -not (Test-Path -LiteralPath $s.TargetPath)) { '     NOTE       target not there (start it: a CD path?)'; $miss=1 }; if ($s.Arguments -match $rx) { '     FAIL       -f log path with a space, not quoted'; $bad=1 } }; ''; if ($bad) { '  FAIL: an unquoted -f path, a WINHELP.EXE target, an unquoted help file or a .wri target above (name the game).' } elseif ($miss) { '  PASS for quoting; a NOTE above: start that shortcut once.' } else { '  PASS: every target there, every -f path quoted.' }"
exit /b 0

rem C6 (RC49 round, lines F1 / F3): the WorldNet bridge in place.  The MSI
rem folder's is3sfx.exe and i32stubc.exe are the kit's (and i32stubc.exe the
rem owner's 100,352 B EXE Builder copy), key NtVdm64\ZZIS3SFX is in both
rem registry views with all three version fields "*", MappedExeName the MSI
rem folder's is3sfx.exe and CommandLine -sfx"%m" %c (HANDOFF gate 4a), and
rem WorldNet's %WINDIR%\cd32.exe, once installed, is the STOCK 16-bit file
rem (not menu W's converted copy, which would make F3 test nothing new).
:check6
call :c6
goto :again

:c6
echo.
echo C6: the WorldNet bridge in place (not in 1.0.0.0)
if not exist "%KIT%is3sfx.exe" (
    echo   This kit has no is3sfx.exe: no bridge in 1.0.0.0 ^(decision 4b,
    echo   owner 2026-11-25^); nothing to check.
    exit /b 0
)
powershell -NoProfile -Command "$q=[char]34; $d=$env:MSIDIR; $bad=0; foreach ($f in 'is3sfx.exe','i32stubc.exe') { $p=Join-Path $d $f; $k=Join-Path $env:KIT $f; if (-not (Test-Path -LiteralPath $p)) { '  missing:   ' + $p; $bad=1 } elseif ((Get-FileHash -LiteralPath $p -Algorithm MD5).Hash -ne (Get-FileHash -LiteralPath $k -Algorithm MD5).Hash) { '  DIFFERENT: ' + $p + ' (run InstallMSI.cmd again)'; $bad=1 } else { '  same:      {0} ({1:N0} B)' -f $p, (Get-Item -LiteralPath $p).Length } }; $s=Join-Path $d 'i32stubc.exe'; if ((Test-Path -LiteralPath $s) -and ((Get-Item -LiteralPath $s).Length -ne 100352)) { '  i32stubc.exe is not 100,352 B: not the EXE Builder copy?'; $bad=1 }; $want='-sfx' + $q + '%%m' + $q + ' %%c'; $exe=Join-Path $d 'is3sfx.exe'; foreach ($v in 'Registry64','Registry32') { $n=$(if ($v -eq 'Registry64') {'64-bit view'} else {'32-bit view'}); $r=[Microsoft.Win32.RegistryKey]::OpenBaseKey('LocalMachine',$v).OpenSubKey('SOFTWARE\Microsoft\Windows NT\CurrentVersion\NtVdm64\ZZIS3SFX'); if (-not $r) { '  key ZZIS3SFX, ' + $n + ': MISSING (run InstallMSI.cmd)'; $bad=1; continue }; $m=$r.GetValue('MappedExeName'); $c=$r.GetValue('CommandLine'); $ok=($m -eq $exe) -and ($c -eq $want) -and ($r.GetValue('InternalName') -eq '*') -and ($r.GetValue('ProductName') -eq '*') -and ($r.GetValue('ProductVersion') -eq '*'); if ($ok) { '  key ZZIS3SFX, ' + $n + ': ' + $m + '  ' + $c } else { '  key ZZIS3SFX, ' + $n + ': WRONG: ' + $m + '  ' + $c; $bad=1 } }; $w=Join-Path $env:WINDIR 'cd32.exe'; $cv='C:\IS3\cd32_32\CD32.EXE'; if (-not (Test-Path -LiteralPath $w)) { '  cd32.exe: not installed yet (WorldNet, menu 9, puts it there)' } elseif ((Test-Path -LiteralPath $cv) -and ((Get-FileHash -LiteralPath $w -Algorithm MD5).Hash -eq (Get-FileHash -LiteralPath $cv -Algorithm MD5).Hash)) { '  cd32.exe: CONVERTED copy (menu W was used): F7 needs a fresh Sandbox'; $bad=1 } else { $by=[IO.File]::ReadAllBytes($w); $o=[BitConverter]::ToInt32($by,60); $sig=''; if ($o -gt 0 -and $o -lt $by.Length - 2) { $sig=[Text.Encoding]::ASCII.GetString($by,$o,2) }; if ($sig -eq 'NE') { '  cd32.exe: stock (16-bit), as F7 needs' } else { '  cd32.exe: NOT the stock 16-bit file (' + $sig + ')'; $bad=1 } }; ''; if ($bad) { '  FAIL: see above.' } else { '  PASS: the bridge is in place.' }"
exit /b 0

rem X (RC49 round, line F4): a 16-bit program that is not an EXE Builder SFX,
rem started through the shell as a double-click does.  WorldNet's WinG
rem uninstaller has its own version resource but no InstallShield names, so
rem none of the INSTALLSHIELD3* keys takes it and the bridge key does: the
rem bridge must turn it away with Windows' own "Unsupported 16-Bit
rem Application" box, no UAC prompt.  Without the bridge key Windows shows
rem the same box, so X waits until InstallMSI.cmd has added it.
:nonsfx
echo.
if not exist "%NONSFX%" (
    echo X: not found: "%NONSFX%"
    goto :again
)
reg query "%BKEY%" /v MappedExeName /reg:64 >nul 2>&1
if errorlevel 1 (
    echo X: the bridge key ZZIS3SFX is not there: no bridge in 1.0.0.0
    echo    ^(decision 4b^), so Windows refuses the program itself.  Nothing
    echo    to test in this round.
    goto :again
)
echo X: starting "%NONSFX%" through the shell.
echo    Expect Windows' own "Unsupported 16-Bit Application" box, no UAC
echo    prompt, nothing from us.  OK closes it.
start "" "%NONSFX%"
goto :again

rem R: the end-of-Sandbox report (Checklist.txt "How to mark"): C1, C3-C5
rem and the Windows version into one text file, shown here and copied to
rem the clipboard (clip.exe), so it pastes straight into chat on the host.
:report
set "RPT=%TEMP%\IS3 report.txt"
> "%RPT%" call :rptbody
type "%RPT%"
clip < "%RPT%"
if errorlevel 1 (
    echo.
    echo   Could not copy to the clipboard: open "%RPT%" and copy it by hand.
) else (
    echo.
    echo   Copied to the clipboard: paste it into chat with the form.
)
goto :again

:rptbody
echo IS3 Sandbox report, kit %RC_NAME%, MSI9 round, %DATE% %TIME%
for /f "delims=" %%V in ('ver') do echo %%V
call :c1
call :c3
call :c4
call :c5
call :c7
if exist "%KIT%is3sfx.exe" call :c6
call :stallstat
call :probestat
call :diagstat
exit /b 0

rem RC49-pre1 (Sandbox G): the scratch build's log, setup's and the
rem uninstaller's lines together (tbar.c TB_LOG; never in a release).
:diagstat
set "DIAGLOG=%USERPROFILE%\Desktop\is3diag.log"
echo.
if not exist "%DIAGLOG%" (
    echo Diagnostic log: none ^("%DIAGLOG%" not written: not a diagnostic build ^(RC49-pre1 / pre2^), or no thumbnail click / peek yet^)
    exit /b 0
)
echo Diagnostic log ^(is3diag.log^):
type "%DIAGLOG%"
exit /b 0

rem S (RC44 round, Y1; RC45 round: a safety net in Sandboxes A and B, the
rem stall being fixed in RC45): Abrams' copy stalled until the mouse moved
rem on RC42 to RC44.  re\stallwatch.exe (copied into
rem this folder by setup.cmd, so its log can be written) watches setup32,
rem the engine (_INS0432._MP) and the LZW server (_INZ0432._MP); when the
rem server has not run for 4 s, or on Ctrl+Alt+F12, it logs every thread's
rem wait chain and stack to stallwatch.log here, which R adds to the report.
rem It asks for elevation itself (its manifest): one UAC prompt.
:stallw
echo.
if not exist "%KIT%stallwatch.exe" (
    echo S: "%KIT%stallwatch.exe" is missing ^(setup.cmd copies it from the host's
    echo    dist\sandbox^).  Close the Sandbox and tell me.
    goto :again
)
echo S: starting the stall watcher ^(Yes to UAC^).  Leave its window open
echo    behind setup.  With RC45 it should stay silent.  If a copy stops,
echo    stay hands-off until it beeps ^(4 s^), press Ctrl+Alt+F12, then move
echo    the mouse and go on; menu R carries the log.
start "" "%KIT%stallwatch.exe"
goto :again

:stallstat
if not exist "%KIT%stallwatch.log" exit /b 0
echo.
echo Stall watcher log ^(stallwatch.log^):
type "%KIT%stallwatch.log"
exit /b 0

rem :probestat: Sandbox 3 only (the probe key imported by menu P): the key
rem and the probe's log, so S3-4 is menu R alone.  Nothing elsewhere.
:probestat
reg query "%PKEY%" /v MappedExeName /reg:64 >nul 2>&1
if errorlevel 1 exit /b 0
echo.
echo Sandbox 3: the probe key ZZSFXPROBE is imported ^(C1 fails here until
echo InstallMSI.cmd has run: expected^).
if exist "%PLOG%" goto :probelog
echo   Desktop\ntvdmprobe.log: none.  Answer ^(b^), or CD32.EXE was not
echo   double-clicked yet.
exit /b 0
:probelog
echo   Desktop\ntvdmprobe.log ^(answer a^):
type "%PLOG%"
exit /b 0

rem W: line S2-9's second uninstall.  WorldNet's own deinstaller,
rem %WINDIR%\cd32.exe, is a 16-bit EXE Builder program that 64-bit Windows
rem cannot run (decision 4a); the converted 32-bit copy (dist\cd32_32,
rem field-tested 2026-11-16) goes over it, elevated, then byte-checked.
:worldnet
set "CSRC=C:\IS3\cd32_32\CD32.EXE"
set "CDST=%WINDIR%\cd32.exe"
echo.
echo W: WorldNet's converted CD32.EXE over "%CDST%"
if not exist "%CSRC%" (
    echo   Not found: "%CSRC%" ^(the host's dist\cd32_32^).
    goto :again
)
if not exist "%CDST%" (
    echo   "%CDST%" is not there yet: install WorldNet ^(menu 9^) first.
    goto :again
)
fc /b "%CSRC%" "%CDST%" >nul 2>&1
if not errorlevel 1 (
    echo   Already the converted copy: uninstall WorldNet from Apps.
    goto :again
)
rem RC49 round: with the bridge key in place Sandbox F tests the STOCK
rem cd32.exe (line F7); the hand copy would make that line test nothing.
reg query "%BKEY%" /v MappedExeName /reg:64 >nul 2>&1
if errorlevel 1 goto :worldnet2
echo   The bridge key ZZIS3SFX is here: Sandbox F's F7 tests the STOCK
echo   cd32.exe, which this would replace ^(C6 then fails, F7 needs a fresh
echo   Sandbox^).
set "ANS="
set /p "ANS=  Replace it anyway? [y/N]: "
if /i not "%ANS%"=="y" goto :again
:worldnet2
set "PUT=%TEMP%\IS3put.cmd"
> "%PUT%" echo @copy /y "%CSRC%" "%CDST%"
call :elev
fc /b "%CSRC%" "%CDST%" >nul 2>&1
if errorlevel 1 (
    echo   FAIL: "%CDST%" was not replaced ^(UAC declined?^).
) else (
    for %%A in ("%CDST%") do echo   PASS: replaced ^(%%~zA B^).  Now uninstall WorldNet from Apps again.
)
goto :again

rem P: Session 3's question (decision 4a), dist\sfxprobe\README.txt.  The
rem key catches EVERY version-less 16-bit program, so it belongs only in a
rem fresh Sandbox that is closed afterwards.
:probe
set "PREG=C:\IS3\sfxprobe\probe.reg"
echo.
echo P: the NtVdm64 wildcard probe key ^(Session 3 only^)
echo   It sends every version-less 16-bit program to the probe.  Use it
echo   only in a Sandbox started for Session 3, and close that Sandbox
echo   afterwards ^(to undo in place: reg import C:\IS3\sfxprobe\remove.reg^).
if not exist "%PREG%" (
    echo   Not found: "%PREG%" ^(the host's dist\sfxprobe^).
    goto :again
)
set "ANS="
set /p "ANS=  Import it now? [y/N]: "
if /i not "%ANS%"=="y" goto :again
set "PUT=%TEMP%\IS3put.cmd"
> "%PUT%" echo @reg import "%PREG%"
call :elev
reg query "%PKEY%" /v MappedExeName /reg:64 >nul 2>&1
if errorlevel 1 (
    echo   FAIL: the key is not there ^(UAC declined?^).
) else (
    echo   PASS: imported.  Next: S3-2, double-click in Explorer
    echo     C:\Pkg\Ports\DINO3D4_port\ATT\NSD3245E\CD32.EXE
    echo   then S3-3, the same from a command prompt ^(Checklist.txt section 7^).
)
goto :again

rem :elev: run %PUT% (a one-line script in %TEMP%) through UAC, wait, delete.
:elev
powershell -NoProfile -Command "Start-Process -Verb RunAs -Wait -WindowStyle Hidden -FilePath '%PUT%'"
del "%PUT%" 2>nul
exit /b 0

rem :kitready: InstallMSI.cmd has run in this Sandbox (2026-11-18: a run
rem went ahead on an MSI installed by hand, whose folder held only its own
rem older setup.exe; the packages would have tested that build, and C1
rem only told afterwards).  _isdel.exe is the mark: the first MSI build
rem does not install it, InstallMSI.cmd copies it in with the kit's build.
:kitready
set "BAD=0"
if exist "%MSIDIR%\setup.exe" if exist "%MSIDIR%\_isdel.exe" exit /b 0
set "BAD=1"
echo.
if not exist "%MSIDIR%\setup.exe" (
    echo The MSI is not installed in this Sandbox.
) else (
    echo InstallMSI.cmd has not run in this Sandbox: the MSI folder still
    echo holds the MSI's own files, so a package would test those, not
    echo this kit's build.
)
echo Run Desktop\IS3_Setup\InstallMSI.cmd first ^(C1 then passes^).
exit /b 0

rem U (SEC1, K3 / K5): the Windows folder's uninstaller set removed, so
rem the next setup's engine has to copy it from beside the launcher while
rem the launcher holds and checks it (x86inject.c is3_x86_uninst).  One
rem UAC prompt.  Only between setups (an installed program's uninstall
rem entry needs %WINDIR%\uninst.exe; the next install puts it back).
:unset
echo.
echo U: removing %%WINDIR%%\uninst.exe, uninst.exe.manifest, IS3.UninstLook
set "PUT=%TEMP%\IS3put.cmd"
> "%PUT%" echo @attrib -h -r -s "%WINDIR%\uninst.exe*" ^& attrib -h -r -s "%WINDIR%\IS3.UninstLook" ^& attrib -h -r -s "%WINDIR%\IS3.UninstLook\*.*" ^& del /f /q "%WINDIR%\uninst.exe" "%WINDIR%\uninst.exe.manifest" ^& rd /s /q "%WINDIR%\IS3.UninstLook"
call :elev
set "LEFT=0"
if exist "%WINDIR%\uninst.exe" set "LEFT=1"
if exist "%WINDIR%\uninst.exe.manifest" set "LEFT=1"
if exist "%WINDIR%\IS3.UninstLook\" set "LEFT=1"
if "%LEFT%"=="0" (echo   done: none of the three is there now.) else (echo   FAIL: still there ^(UAC declined, or a setup is running^).)
goto :again

:check7
call :c7
goto :again

rem :c7: the uninstaller set in the Windows folder, byte for byte the kit's.
:c7
echo.
echo C7: the Windows folder's uninstaller set is this kit's
set "BAD=0"
call :same "UNINST.EXE" "%WINDIR%\uninst.exe"
call :same "UNINST.EXE.manifest" "%WINDIR%\uninst.exe.manifest"
call :same "IS3.UninstLook\version.dll" "%WINDIR%\IS3.UninstLook\version.dll"
call :same "IS3.UninstLook\IS3.UninstLook.manifest" "%WINDIR%\IS3.UninstLook\IS3.UninstLook.manifest"
if "%BAD%"=="0" (echo   PASS: all four identical.) else (echo   FAIL: see the lines above.)
exit /b 0

:again
echo.
set "ANS="
set /p "ANS=Back to the menu? [Y/n]: "
if /i not "%ANS%"=="n" goto :menu

:end
endlocal
exit /b 0
