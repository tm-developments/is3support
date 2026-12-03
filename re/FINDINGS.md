# InstallShield 3 launcher - reverse engineering notes

Subject: C:\Ports\IS3_Setup  (IS3 runtime set, Stirling Technologies 1990-1995)

## File inventory

| file | format | role |
|---|---|---|
| setup.exe | NE 16-bit, 45,568 | bootstrapper; only module importing GDI+KEYBOARD, so it owns the init UI |
| _setup.dll | NE 16-bit DLL, 6,128 | helper, imports KERNEL only |
| _ISDEL.EXE | NE 16-bit, 8,192 | uninstaller stub |
| _setup.lib | IS3 Z archive, 64,074 | support files; `unshieldv3` reads it |
| SETUP.INS | compiled InstallScript, 72,050 | magic 0x1234 @ off 6; isDcc range |
| _INST32I.EX_ | container, 320,704 | 32-bit engine handoff payload (see below) |

Absent: SETUP.INI, SETUP.PKG, SETUP.LID, DATA.Z. This is the runtime, not a
packaged application. A 16-bit path would ship _INST16I.EX_ alongside.

## _INST32I.EX_ container format

Magic `2A AB 79 D8` (LE 0xD879AB2A), version 0x0100.

```
0x00 u32  magic
0x04 u16  version
0x06 u16  reserved
0x08 char copyright, NOT length-prefixed, NOT NUL-terminated;
          runs to first non-printable byte (69 bytes here)
+0   u16  member count
+2   u16  reserved
     count x record:
       u32 offset (absolute)      <-- geometry comes BEFORE the names
       u32 compressed size
       u32 uncompressed size
       u32 reserved (0)
       u32 reserved (0)
       u16 len, char[len]  source name
       u16 len, char[len]  extracted-as name
     member data, back-to-back, no padding
```

Parsing names-first desynchronizes on record 2. Integrity check:
`rec[n].offset + rec[n].csize == rec[n+1].offset`, last member ends at EOF.

Members are **PKWare DCL implode** (header `00 06` = raw literals, 4 KB
dictionary) -- same codec as the .Z archives, despite the LZWSERV name.

| member | extracts as | offset | csize | usize | format |
|---|---|---|---|---|---|
| INSTALL.EXE | _INS0432._MP | 268 | 290,138 | 675,840 | PE32 GUI |
| LZWSERV.EXE | _INZ0432._MP | 290,406 | 11,534 | 20,656 | NE 16-bit |
| WUTL95i.DLL | _WUTL95.DLL | 301,940 | 16,147 | 36,864 | PE32 DLL |
| BOOT16.EXE | _INJ0432._MP | 318,087 | 2,617 | 7,168 | NE 16-bit |

INSTALL.EXE imports USER32, GDI32, KERNEL32, VERSION, WINSPOOL, comdlg32,
ADVAPI32 -- all still present on current Windows, nothing deprecated.
WUTL95i.DLL imports USER32, KERNEL32, ole32, SHELL32.

## BOOT16.EXE - solved

NE, 2 segments, CS:IP 1:01F8, exports BOOT16@0 and WNDPROC@1. Built with
Microsoft C (R6xxx runtime strings, `_C_FILE_INFO=` handle inheritance).

Data segment strings: `FBT16ISCLS`, `ISMSG16_REBOOT`, `ISMSG16_TERMINATE`.

Imports (33 fixups): RegisterClass, CreateWindow, GetMessage,
TranslateMessage, DispatchMessage, DefWindowProc, PostQuitMessage,
DestroyWindow, RegisterWindowMessage, LoadCursor, LoadIcon,
GetSystemMetrics, InitApp, **ExitWindows**; InitTask, GetVersion,
WaitEvent, GetModuleFileName, GetDOSEnvironment, lstrcpy, **DOS3Call**,
Local/Global memory calls, FatalExit, FatalAppExit, __WINFLAGS.

Notably ABSENT: WinExec, LoadModule, and every file-I/O call.

Conclusion: BOOT16 is not a launcher. It registers window class
`FBT16ISCLS`, creates a window, registers the two `ISMSG16_*` messages and
runs a message loop. The 32-bit engine posts `ISMSG16_REBOOT` to make it
call `ExitWindows()`, or `ISMSG16_TERMINATE` to make it quit. It exists
because restarting Windows is a 16-bit USER call with no Win32s equivalent
-- a reboot agent for the 32-bit engine, nothing more.

## Port implications

Five NE modules, ~88 KB total, but two are already eliminated:

- LZWSERV.EXE  -> delete. Out-of-process DCL decompression existed to dodge
  the 16-bit 64 KB segment limit. `blast.py` does it in-process.
- BOOT16.EXE   -> delete. Replace with `ExitWindowsEx()` in the launcher,
  or omit; modern installers do not restart the OS.
- setup.exe    -> the real port target.
- _setup.dll   -> unexamined.
- _ISDEL.EXE   -> unexamined (uninstaller).

## Tools in this folder

- `is3pack.py`  parse/split _INST32I.EX_ (`is3pack.py <file> [outdir]`)
- `blast.py`    PKWare DCL implode decompressor
- `ne.py`       NE header/segment/relocation reader (`ne.py <file>`)
- `ordmap.py`   KERNEL/USER ordinal -> name tables (from Wine .spec files)
- `members/`    raw compressed members
- `extracted/`  decompressed members

## _setup.dll - solved (resource-only)

NE DLL, module `_SETUP`, nonresident name "InstallSHIELD Resource DLL (c)
Stirling Technologies Inc., 1990-1995". Imports KERNEL only -- no USER, no
GDI, so it cannot draw anything itself.

Exports are **ordinal 1 = WEP** and **ordinal 2 = ___EXPORTEDSTUB**. Both
are Microsoft C boilerplate; there is no functional API. Its 1,512-byte
code segment is CRT startup. Everything of value is in its resources, and
setup.exe (the only GDI/KEYBOARD importer) is what renders them.

### Resources

- GROUP_ICON `SETUP_ICON1`, `SETUP_ICON2`; ICON 1, ICON 2
- VERSION 1
- DIALOG 7500 -- the "preparing the wizard" bootstrap dialog
- STRING 442 (ids 7056-7071) -- bootstrap error text, with error numbers
- STRING 445 (ids 7104-7119) -- "Setup Initialization Error", "2000"
- STRING 697 (id 11146) -- `%d %%` progress format

### DIALOG 7500

```
style 0x80C000C0  rect (72,53,198,66)  caption "Setup"  font 8pt Helv
  STATIC id=101   (39, 9,150,33)  "%PSetup is preparing the InstallShield(r)
                                   Wizard which will guide you through the
                                   rest of the setup process.  Please wait."
  STATIC id=7001  ( 8,10, 21,20)  SS_ICON, text "#7001"   <- the setup icon
  BUTTON id=1     (62,127,46,20)  "OK"      <- y beyond the 66-unit height
  BUTTON id=2     (126,126,40,20) "Cancel"  <- likewise: parked off-dialog
  STATIC id=7250  (38,45,146,13)  SS_LEFTNOWORDWRAP, empty  <- status line
```

IDOK/IDCANCEL are positioned outside the client area so they exist for
message handling but never appear. Control 7250 is the status line that
STRING 11146 (`%d %%`) formats into.

### setup.exe's failure taxonomy, from STRING 442

This is effectively setup.exe's behavioral spec, obtained without
disassembling anything:

| error | string id | meaning -> implies setup.exe does |
|---|---|---|
| 101 | 7063 | no temp location; needs %dKB -> probes disks for temp space |
| 102 | 7065 | wrong Windows version/platform -> version + platform gate |
| 105 | 7062 | "unable to run a program needed to proceed" -> engine launch |
| 107 | 7061 | script file `<%s>` not found -> locates SETUP.INS |
| 110 | 7066 | incomplete parameter quote `'%s'` -> quoted cmdline parser |
| 111 | 7068 | insufficient memory -> memory check |
| 112 | 7064 | cannot decompress and copy program files -> DCL extraction |

Plus id 7060: warns if SHARE is not loaded (obsolete on modern Windows).

## _ISDEL.EXE - solved

NE, module `_DELIS`, exports `_DELIS@0` and `WNDPROC@1`, nonresident name
"Deleter Process (c) Stirling Technologies, 1990-1995". STRING 1 id 1 =
"Delete". Microsoft C build.

Data segment strings:

```
isdelete              _delis43.ini          _INS33IS._MP
_iserr31.ini          main                  exeostype
file%d                alt%d                 NOT_POSSIBLE_VALUE
ISDEL_MSG_DELDONE     ISDEL_MSG_DELENABLE   ISDEL_MSG_DELEXISTS
InstallSHIELD Delete  c:\stopthis.now
```

Imports of note: RegisterWindowMessage, SetTimer, GetTickCount, **IsWindow**,
SendMessage, CreateWindow + full message loop, OpenFile, _lclose,
GetPrivateProfileInt, GetPrivateProfileString, GetWindowsDirectory,
**DOS3Call**, lstrcmpi, AnsiNext, wsprintf.

Role: the self-delete agent. It creates window "InstallSHIELD Delete",
registers the three `ISDEL_MSG_*` messages, and reads its worklist from
`_delis43.ini` -- section `[main]`, key `exeostype`, and the enumerated
keys `file0..fileN` with `alt0..altN` alternates, using
`NOT_POSSIBLE_VALUE` as the GetPrivateProfileString default sentinel. It
then polls on SetTimer/GetTickCount/IsWindow until the engine's window is
gone and deletes the listed files via INT 21h, because a running
executable cannot delete itself or its own temp copies.

`c:\stopthis.now` is a hardcoded sentinel path, almost certainly a
development kill-switch.

### Correction to the earlier working assumption

_setup.dll and _ISDEL.EXE do **not** cooperate with each other. _setup.dll
exports no callable API and imports no USER, so it cannot participate in a
protocol; _ISDEL imports no LoadLibrary/FindResource and carries its own
STRING resource, so it never loads _setup.dll. Both are subordinate to
setup.exe and the engine, on separate paths:

- setup.exe --(renders resources from)--> _setup.dll
- engine   --(ISDEL_MSG_* window messages)--> _ISDEL.EXE

_ISDEL is the one that stays live for as long as the engine runs; it is
polling for the engine's window to disappear.

## Port surface, revised

| module | disposition |
|---|---|
| LZWSERV.EXE | delete; blast.py replaces it |
| BOOT16.EXE | delete; ExitWindowsEx() or omit |
| _setup.dll | no code to port -- extract the resources (icons, dialog 7500, strings) |
| _ISDEL.EXE | reimplement: ~40 lines using a process handle wait + DeleteFile |
| setup.exe | the only real port target |

## setup.exe - the launcher

NE, module `ISSET_SE`, nonresident name **"InstallShield Launcher SE v2.1
(C) InstallShield Corporation, Inc. 1990-1996"**. Note this is a *later*
component than the rest of the set: the engine and helpers are Stirling
Technologies 1990-1995, this is InstallShield Corporation 1996. A newer
launcher shipped over an older engine.

Exports: `ISSET_SE@0`, `LOGODLGPROC@1`, `BARWNDPROC@2`, `SETUPWNDPROC@3`,
`LOGOBWNDPROC@4`. seg1 CODE 33,964 / seg2 DATA 4,940. 138 distinct imports
across KERNEL, GDI, USER, KEYBOARD -- the only module touching GDI.

Own resources: GROUP_ICON 7001 + ICON 1, DIALOG 7501, STRING 442 (id 7067),
STRING 445 (id 7112), VERSION. Error 103 lives here:
"Setup is unable to find _SETUP.DLL, which is needed to complete the
installation." -- confirming from the other side that setup.exe
LoadLibrary's _setup.dll purely for resources.

### setup.ini schema

```
[Startup]
EnableStatusDlg=     show/hide the status dialog
16on16=              force the 16-bit engine on a 16-bit OS
IsdelName=           deleter executable name (default _ISDEL.EXE)
AppName=
FreeDiskSpace=       minimum KB; drives error 101
CmdLine=             extra arguments appended to the engine command line
[Mif]
Type=                "SMS" (lstrcmpi) enables -m / -m1; anything else: off
FileName=            MIF name for -m; read only when Type=SMS; default AppName
SerialNo=            serial for -m1; read only when Type=SMS
```

(Corrected 2026-11-12: `Type` is in `[Mif]`, not `[Startup]`. See
"MIF/SMS: the launcher only forwards switches".)

Also referenced: `CommandLine`, `AltPath`, `DbgAltPath`, `SharedErrors`,
and the INI files `_INS0432.INI`, `_isenv31.ini`, `_iserr31.ini`,
`_delis43.ini`.

### Platform detection

Three independent probes:

1. `PROCESSOR_ARCHITECTURE` environment variable -> `x86`, `MIPS`,
   `ALPHA`, `PPC`
2. `W32SYS.DLL` + `GetProcAddress("GETWIN32SINFO")` -> Win32s presence
   and version
3. `system.ini` -> `[Boot] Shell` -> `ProgMan.exe` vs `EXPLORER.EXE`, plus
   a `Shell_TrayWnd` window lookup, to separate Win3.1 from Win95

`[intl] sLanguage` is read in exactly one place, and that read is
**unreachable**; the launcher has no language handling (traced
2026-11-12, see "_SETUP.DLL language branch: stubbed, dead" below).

### `_SETUP.DLL` language branch: stubbed, dead (traced 2026-11-12)

`sub_0BDE` joins the source dir with `_SETUP.DLL` (DS:0281), fails with
string 7067 (Error 103) if it is missing, then calls
`sub_4D5A(<_SETUP.DLL path>, "" (DS:028C), 1, 0, [0x132A], 0)` and
**discards the result** (0C30 `mov ax,1`).

`sub_4D5A` (seg1:4D5A) loads each non-empty name with `sub_54CA`
(SetErrorMode(0x8001) + LoadLibrary, handle >= 32) into 0x1342 / 0x131E,
then `sub_5234` asks `FindResource(h_SETUP.DLL, MAKEINTRESOURCE(100),
MAKEINTRESOURCE(1001))` -- a custom resource type 1001, id 100.
- **absent** (every real `_SETUP.DLL`): 4E47 sets flag DS:0EF0 = 1,
  copies the names, returns 1. This is the path every package takes.
- **present**: 4E76 calls `sub_533C`, which is a stub (`xor ax,ax; cwd;
  retf 0Ch`, returns NULL), so `je 4E42` returns 0 with DS:0EF0 still 0.
  The code after it -- 4EA8 `sub_5124` = `GetProfileString("intl",
  "sLanguage", "enu", buf, 50)` handed to `sub_545A`, then `sub_53C0` /
  `sub_5402` -- **never runs**. Even if it did, `sub_545A` and `sub_53C0`
  are stubs too (return 0, ignore their arguments).

seg1:533C-546F is a block of such stubs (each `xor ax,ax` or `mov
ax,-1` then `retf n`): a multi-language resource layer compiled out of
this build. Only `sub_5234`'s FindResource and the profile read are real.

Checked 2026-11-12: all 28 `_SETUP.DLL` files on the test machine
(Rugrats, Full Tilt, Barbie + its uninstaller, Acrobat 3, Fontographer
4.1, the IS3 3.32 SDK samples, others) have resource types
{3, 5, 6, 14, 16} (one adds 255), **none has type 1001**. Port: nothing
to do; it neither reads `sLanguage` nor checks type 1001, which matches
the original's observable behavior. Only the repo's `setup.exe` was
disassembled; other launcher builds were not checked for a live version
of this layer.

### Architecture dispatch table

| arch | 32-bit container | 16-bit fallback | support library |
|---|---|---|---|
| x86 | `_INST32I.EX_` | `_INST16.EX_` | `_SETUP3I.LIB` |
| ALPHA | `_INST32A.EX_` | `_INST16.EX_` | `_SETUP3A.LIB` |
| MIPS | `_INST32M.EX_` | `_INST16.EX_` | `_SETUP3M.LIB` |
| PPC | `_INST32P.EX_` | `_INST16.EX_` | `_SETUP3P.LIB` |

Generic libraries `_SETUP.LIB` and `_SETUP32.LIB` also appear. The 16-bit
fallback is spelled **`_INST16.EX_`**, with no architecture letter.

Expected container members: `INSTALL.EXE`, `LZWSERV.EXE`, `WUTL95I.DLL`,
`BOOT32.EXE`, `BOOT16.EXE`. Our x86 container carries four of these --
there is no BOOT32.EXE in it.

### Engine handoff

`WinExec` is present (BOOT16 has no such import, which is why BOOT16 was
never the launcher). Temp names: `TEMP` env var, `_INS0566._MP` for the
launcher's own extraction, `_INS33IS._MP`, `_INS0432._MP` from the
container directory, script extension `.INS`, default script `SETUP.INS`.

Command-line fragments handed to the engine: `-f<script>`, `-z1`, `-cx`,
`-c`, `-x`, `-m`, `-m1`.

### Registered window messages (full set)

| message | peer | purpose |
|---|---|---|
| `LZW_IS_CLIENT_ALIVE_SE` | LZWSERV.EXE | decompression-server liveness |
| `ISDEL_MSG_DELEXISTS` | _ISDEL.EXE | is a deleter already running |
| `ISDEL_MSG_DELENABLE` | _ISDEL.EXE | arm the deleter |
| `ISDEL_MSG_DELDONE` | _ISDEL.EXE | deletion finished |
| `ISMSG16_TERMINATE` | BOOT16.EXE | shut down the 16-bit agent |
| `ISMSG32_TERMINATE` | BOOT32.EXE | shut down the 32-bit agent |
| `LOGO_MSG_LOGOCLOSE_30` | own splash | close the logo window |
| `LOGO_MSG_LOGOSTATUS_30` | own splash | update the status line |

### Window classes and UI

`InstallShieldSetup30` (main), `LgoBitmapCls` / `LgoBitmapWin` (splash
bitmap), `LgoStatusWin` (status text), `ISBarCls` (progress bar),
`Shell_TrayWnd` (taskbar probe). Splash bitmaps are external files:
`setup.bmp` and `setup16.bmp`. Progress format `%d %%` matches
_setup.dll STRING 11146.

Uninstaller names: `UNINST.EXE`, `UNINST16.EXE`.

### Complete error taxonomy

| error | source | condition |
|---|---|---|
| 101 | _setup.dll 7063 | no temp location with FreeDiskSpace KB free |
| 102 | _setup.dll 7065 | wrong Windows version / platform |
| 103 | setup.exe 7067 | `_SETUP.DLL` not found |
| 105 | _setup.dll 7062 | engine failed to launch |
| 107 | _setup.dll 7061 | script file not found |
| 110 | _setup.dll 7066 | unterminated quote in command line |
| 111 | _setup.dll 7068 | insufficient memory |
| 112 | _setup.dll 7064 | decompress/copy failure |

## Extracted resources

`resextract.py <ne-file> <outdir>` writes .ico files and an .rc script.

- `resources/SETUP_ICON1.ico`, `SETUP_ICON2.ico` (32x32 4bpp)
- `resources/_setup_dll.rc` -- DIALOG 7500 + STRINGTABLEs 442/445/697
- `resources_setupexe/icon_7001.ico`, `setup_exe.rc`

## setup.exe disassembly - the engine handoff

### Relocation chains

NE relocation records are **chain heads**, not individual fixups: the word
stored at a fixup site holds the offset of the next site needing the same
symbol, terminating at 0xFFFF. setup.exe seg1 has 138 records covering
**566 actual call sites**. Any tool that reports the record count (including
the earlier pass in this file) understates usage by ~4x. `xref.py` walks
the chains; `dis.py` annotates a disassembly with the result.

### The error routine

`sub_1630(stringId, argLo, argHi)` -> LoadString (0x1655, 0x166A) +
wsprintf + MessageBox (0x16D2). Callers push a raw string id, so each
error site is identifiable by its immediate:

| error | string id | call site(s) | guards |
|---|---|---|---|
| 107 | 7061 (0x1b95) | 0x0733 | script file; passes far ptr [0x1338] as %s |
| 112 | 7064 (0x1b98) | 0x07AC, 0x1CA8 | decompress / copy |
| 102 | 7065 (0x1b99) | 0x09FB | Windows version / platform |
| 103 | 7067 (0x1b9b) | 0x0C0A | _SETUP.DLL not found |
| 111 | 7068 (0x1b9c) | 0x123F | WinExec returned 0 |
| 105 | 7062 (0x1b96) | 0x124C | WinExec returned 1..31 |
| 101 | 7063 (0x1b97) | 0x140D | temp space; passes dx:ax as %dKB |
| 110 | 7066 (0x1b9a) | 0x161E | unterminated quote |

Error 111 vs 105 is decided purely by the WinExec return value, which is
the documented Win16 convention (0 = out of memory, 1-31 = other failure,
>31 = success).

### sub_1046 - LaunchEngine, the only caller is 0x1A16

Switch strings live at DS 0x2B7-0x2E3, each with a **leading space**:
`" -f"`, `" "`, `" -z1"`, `" -cx"`, `" -c"`, `" -x"`, `" -m"`, `" -m1"`.
Nearby: `"INSTALL.EXE"` (0x2BB), `"EXE"` (0x2C7), `"TEMP"` (0x2E8),
`"_INS0566._MP"` (0x2EE), and the arch names `"x86"/"MIPS"/"ALPHA"/"PPC"`
(0x2A4-0x2B3).

Reconstructed:

```c
int LaunchEngine(FARSTR extraArgs /*bp+4*/, int wantMifStatus /*bp+8*/)
{
    PathJoin(buf538, "INSTALL.EXE", g_engineDir);     // sub_2f3c
    if (g_flag_14) { lstrcpy(buf2e2, buf4a7); ForceExt(buf2e2, "EXE"); }
    else           { ...; lstrcpy(buf4a7, ...); }
    sub_5c26(buf2e2, extraArgs, buf1be);

    lstrcpy(cmd, g_engineExePath);                    // far ptr [0x1322]
    lstrcat(cmd, " ");
    if (g_flag_1c)    lstrcat(cmd, " -z1");
    lstrcat(cmd, g_flag_12f0 ? " -cx" : " -c");
    lstrcat(cmd, " -x");

    lstrcpy(tmp250, extraArgs);
    sub_590a(tmp250);                                 // quote / normalize
    lstrcat(cmd, tmp250);

    if (g_mifEnabled) {                               // [0x2a]
        if (!g_flag_2c) {                             // [0x2c]; " -m" even
            lstrcat(cmd, " -m");                      //   with an empty name
            if (*g_mifFileName) lstrcat(cmd, g_mifFileName);  // [0x132c]
        }
        if (!g_flag_2e && *g_mifSerialNo)             // [0x2e], [0x1326]
            { lstrcat(cmd, " -m1"); lstrcat(cmd, g_mifSerialNo); }
    }

    sub_1f44(cmd); sub_2810(cmd);                     // final fixups
    ret = WinExec(cmd, SW_SHOWNORMAL);

    if (ret < 32) {                                   // ---- failure ----
        DWORD t0 = GetTickCount();
        while (GetTickCount() - t0 < 2000) ;          // deliberate 2s pause
        ShowError(ret == 0 ? 7068 : 7062, 0, 0);      // Error 111 / 105
        OpenFile(tempA, buf, OF_DELETE);              // 0x200
        OpenFile(tempB, buf, OF_DELETE);
        // (an earlier draft had a WriteMifStatus here: there is none;
        //  sub_2104 is the failure cleanup, called from sub_196C)
        return 0;
    }
    if (!g_flag_131c) {                               // ---- success ----
        sub_5c26(cmd, [0x12f6], [0x1346]);
        if (sub_589a(cmd))      WinExec(cmd, SW_SHOWNORMAL);   // second exec
        else if (g_flag_28)     OpenFile(tempC, buf, OF_DELETE);
    }
    return 1;
}
```

Two points a port must not lose:

1. **The 2-second spin before the error dialog.** A deliberate
   GetTickCount busy-wait, not a Sleep. It exists so the failed child
   process has time to die before setup.exe deletes its temp files.
   Replace it with a real process wait rather than copying the delay.
2. **Cleanup is `OpenFile(..., OF_DELETE)`**, not DeleteFile. Three
   separate temp paths are removed across the failure and success paths.

There is a **second WinExec** on the success path, gated by `sub_589a`.
Whatever it launches is built by the same `sub_5c26` from globals
[0x12f6]/[0x1346], distinct from the first command line.

## CORRECTION: the handoff is INI-based, not command-line based

The pseudocode in the previous section was wrong on its central point.
Tracing the helpers settles it:

- `sub_589a(path)` = **FileExists**: `OpenFile(path, buf, OF_EXIST /*0x4000*/)`,
  returns 1 unless the result is -1.
- `sub_5c26(dest, dir, name)` = **PathJoin**: `lstrcpy(dest, dir)` ->
  `sub_5a58(dest, 1)` (ensure trailing separator) -> `lstrcat(dest, name)`.
  `lret $0xC`, so Pascal convention: first pushed is `dest`.
- `sub_2aec(srcdir, cmdbuf)` = **writes the command line to an INI file**.

That last one is the key. Its body is:

```c
PathJoin(iniPath, srcdir, "_INS0432.INI");                 // ds:0x581
WritePrivateProfileString("CommandLine",                   // ds:0x596
                          "CmdLine",                       // ds:0x58E
                          cmdbuf,                          // the switch string
                          iniPath);
```

So the switch string assembled into `buf_774` -- `-z1`, `-cx`/`-c`, `-x`,
`-m`, `-m1` and the rest -- is **never passed to WinExec**. It is written
into `<srcdir>\_INS0432.INI` under `[CommandLine] CmdLine=`. What WinExec
actually receives is `buf_1be`, which is just
`PathJoin(srcdir, "INSTALL.EXE")` built back at 0x109B -- the engine path,
no arguments.

Two sibling writers run immediately after, in the same pattern:

| helper | file | section | key | value |
|---|---|---|---|---|
| `sub_2aec` | `<srcdir>\_INS0432.INI` | `CommandLine` | `CmdLine` | the switch string |
| `sub_234e` | `%WINDIR%\_iserr31.ini` | `DbgAltPath` | `AltPath` | far ptr [0x12EC] |
| `sub_24cc` | `%WINDIR%\_isenv31.ini` | (raw env block; `SharedErrors` belongs to `sub_234e`, see 2026-11-12 CORRECTION) | | |

`sub_24cc` also calls `sub_4c6e(0x4000, 1)` first and reads a global
structure at [0xFA2], so it writes more than a single key.

On the failure path, the two INI paths built into `buf_374` and `buf_406`
are exactly what `OpenFile(..., OF_DELETE)` removes at 0x1255 and 0x1269 --
setup.exe cleans up the handoff files it just wrote.

### Why this matters

This is the mechanism behind launcher/engine version-swapping. The
contract between `setup.exe` and `INSTALL.EXE` is **a set of INI files
with a stable schema**, not an argv format. A newer launcher can drive an
older engine because it only has to write the same keys; nothing about
the process invocation encodes a version. Any reimplementation must
reproduce the INI writes faithfully -- getting the command line "right"
as arguments would launch an engine that sees no configuration at all.

### Corrected flow of sub_1046

```c
buf1be = PathJoin(srcdir, "INSTALL.EXE");        // the thing we exec
buf774 = <engine path> + " " + switches + ...;   // the thing we persist

sub_1f44(buf774);                                 // final fixups
sub_2aec(srcdir, buf774);                         // -> _INS0432.INI
sub_234e(buf374);                                 // -> %WINDIR%\_iserr31.ini
sub_24cc(buf406);                                 // -> %WINDIR%\_isenv31.ini

ret = WinExec(buf1be, SW_SHOWNORMAL);             // engine path, no args
if (ret < 32) { spin 2s; ShowError(ret?7062:7068); delete buf374, buf406; }
else if (!g_flag_131c) {
    PathJoin(buf1be, [0x12F6], [0x1346]);
    if (FileExists(buf1be)) WinExec(buf1be, SW_SHOWNORMAL);   // second exec
}
```

### Caller: sub_196C (the only caller of sub_1046, itself called from 0x0102)

```c
srcdir = sub_3032(buf8, g_something);             // source directory
SetErrorMode(0x8000);                             // SEM_NOOPENFILEERRORBOX
if (!sub_12FC(srcdir, buf9a)) { SetErrorMode(0); return 0; }
SetErrorMode(0);
sub_5a58(buf9a, 1);                               // ensure trailing sep
sub_1EBC(buf9a);
r = sub_0B42(buf9a);
if (r == 0 && sub_1B18(buf9a) == 0) { sub_2104(buf9a, [0x14]); return 0; }  // failure cleanup, not MIF
if (!LaunchEngine(buf9a, r == 0)) { ... }
```

`buf9a` is the source directory, and it is what `sub_1046` receives as its
first parameter -- so the "extraArgs" name in the earlier pseudocode was
also wrong; it is `srcdir`.

## sub_12FC and friends - the temp-directory search (Error 101 path)

`sub_12FC(requiredBytes, outBuf)` is the function sub_196C calls before
anything else, and it is where Error 101 is raised (0x140D). It owns both
"find a temp directory" and "check there is room", which is why those were
one item, not two.

```c
int FindTempDir(DWORD required, char *out /* 0x91 bytes */)
{
    required += g_freeDiskSpaceKB * 1024;        // global [0x3E] <- setup.ini

    if ((p = GetEnvValue("TEMP")) != NULL) {     // sub_174A, string ds:0x2E8
        lstrcpy(out, p);
        SetErrorMode(0x8003);
        if (HasFreeSpace(out, required) && IsWritable(out)) return 1;
    }
    if (GetWindowsDirectory(out, 0x91) > 0)
        if (HasFreeSpace(out, required) && IsWritable(out)) return 1;

    lstrcpy(out, "");                            // ds:0x2ED, empty string
    if (ScanDrives(3 /*DRIVE_FIXED*/,  required, out) >= 0) return 1;
    if (ScanDrives(4 /*DRIVE_REMOTE*/, required, out) >= 0) return 1;

    ShowError(7063 /*Error 101*/, required >> 10);   // formatted as %dKB
    return 0;
}
```

`SetErrorMode(0x8003)` is SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX |
SEM_NOOPENFILEERRORBOX -- an empty floppy must not raise a system dialog
while A..Z is walked. sub_196C wraps the whole call in SetErrorMode(0x8000)
and restores afterwards.

### sub_1418 - ScanDrives(type, required, outBuf)

Writes `"?:\"` into outBuf, then for i in 0..25 calls GetDriveType(i) and
substitutes `'a'+i` on a type match, accepting the first drive that passes
both checks. Returns 0 on success, -1 (0xFFFF) when none qualifies.

The compared constants are **3 and 4**, i.e. the Win32 DRIVE_FIXED and
DRIVE_REMOTE values, not the older Win16 encoding -- consistent with this
being the 1996 launcher targeting Win95. Fixed disks are preferred, network
drives are the fallback, removable media is never considered.

### sub_1486 - IsWritable(dir)

```c
PathJoin(probe, dir, "_INS0566._MP");            // ds:0x2EE
h = OpenFile(probe, &ofs, OF_CREATE|OF_READWRITE /*0x1002*/);
if (h < 0) return 0;
_lclose(h);
OpenFile(probe, &ofs, OF_DELETE /*0x200*/);
return 1;
```

**Correction to the earlier setup.exe section:** `_INS0566._MP` is the
*writability probe file*, created and immediately deleted. It is not the
launcher's extraction target, as previously recorded here.

### sub_14E2 - HasFreeSpace(path, required)

Derives the drive number from path[0] (handling upper and lower case),
calls DOS INT 21h/36h via sub_6FEA, and multiplies
freeClusters * sectorsPerCluster * bytesPerSector into 32 bits via
sub_1D34. The comparison requires **strictly more** than `required`, not
greater-or-equal. Being a 32-bit DOS call it also cannot see past 2GB;
GetDiskFreeSpaceEx is the correct modern substitute and removes that cap.

## The engine selection: sub_0C70 (classify) + jump table at 0x09DC (dispatch)

### sub_0C70 -- sets the platform selector, global [0x134A]

```c
void ClassifyPlatform(void)
{
    g_sel = 6;                                   // default: 16-bit
    v = GetVersion();                            // AL = major, AH = minor
    if (AL >= 3 && AH >= 0x5F) { g_sel = 1; return; }   // >= 3.95 == Win95+

    if (!(GetWinFlags() & WF_WINNT /*0x4000*/)) goto win16;

    /* ---- Windows NT ---- */
    g_isNT = 1;
    p = getenv("PROCESSOR_ARCHITECTURE");        // ds:0x28D
    g_sel = 2;                                   // default if unrecognized
    if (!lstrcmp(p, "x86"))   { g_sel = 2; return; }
    if (!lstrcmp(p, "MIPS"))  { g_sel = 4; return; }
    if (!lstrcmp(p, "ALPHA")) { g_sel = 3; return; }
    if (!lstrcmp(p, "PPC"))   { g_sel = 5; return; }
    return;

win16:                                           /* ---- Windows 3.1x ---- */
    ok = ProbeWin32s(&major, &minor);            // sub_1D94
    if (minor < 10) minor *= 10;                 // 1.2 -> 1.20
    if (ok && major >= 1 && minor >= 25 && g_16on16 == 0)
        g_sel = 7;                               // Win32s >= 1.25: 32-bit engine
    else
        g_sel = 6;                               // true 16-bit
}
```

`sub_1D94` is the Win32s probe: GetSystemDirectory, SetErrorMode(0x8000),
`LoadLibrary("W32SYS.DLL")` (ds:0x3C6), and if the handle is >= 32,
`GetProcAddress("GETWIN32SINFO")` (ds:0x3D1) called with a buffer.

`g_16on16` is global [0x26], loaded from `[Startup] 16on16` in setup.ini
at 0x0530. The parse is a first-character test: a value beginning with
`'N'` or `'n'` clears the flag (0x0559). So `16on16=No` permits the
32-bit engine under Win32s; anything else forces 16-bit.

### Jump table at 0x09DC -- 7 entries, indexed by selector-1

| selector | meaning | engine tried | fallback |
|---|---|---|---|
| 1 | Windows 95 or later | `_INST32I.EX_` | `_INST16.EX_` |
| 2 | Windows NT, x86 | `_INST32I.EX_` | `_INST16.EX_` |
| 3 | Windows NT, Alpha | `_INST32A.EX_` | `_INST16.EX_` |
| 4 | Windows NT, MIPS | `_INST32M.EX_` | `_INST16.EX_` |
| 5 | Windows NT, PowerPC | `_INST32P.EX_` | `_INST16.EX_` |
| 6 | Windows 3.1x, no usable Win32s | `_INST16.EX_` only | -- |
| 7 | Windows 3.1x + Win32s >= 1.25 | `_INST32I.EX_` | `_INST16.EX_` |

Each 32-bit branch does `PathJoin(buf, srcdir, "_INST32x.EX_")` then
`FileExists`; on failure it rebuilds the path with `_INST16.EX_`. After
the dispatch, 0x09EA tests the chosen path one final time and raises
**Error 102** ("Setup requires a different version of Windows") if it is
still missing, then zeroes the engine-type global [0x1312].

So Error 102 does not really mean "wrong Windows version" -- it means
"the engine for the platform I detected is not present in this package".

### Consequences

1. **Win32s selects the 32-bit engine, not the 16-bit one** (selector 7).
   Win32s is the mechanism by which a 16-bit OS runs `_INST32I.EX_`; it
   is the opposite of a reason to keep the 16-bit path.
2. The engine choice is **OS-driven plus a packaging fallback**, never
   payload-driven. Nothing inspects the application being installed. A
   package whose payload is a 32-bit application will still run the
   16-bit engine on Win 3.1 without Win32s, and a package that simply
   omits `_INST32I.EX_` runs 16-bit everywhere.
3. On any OS a modern port can run on, the NT branch is taken and
   `PROCESSOR_ARCHITECTURE` is `x86` under WOW64, giving selector 2 ->
   `_INST32I.EX_`. Selectors 3-7 are unreachable; 6 doubly so.

## sub_26D0 -- support-library selection (mirrors the engine selector)

Driven by the engine-type global [0x1312] through a second jump table at
0x27CC, with the same 7-entry shape as the engine table:

| [0x1312] | library tried |
|---|---|
| 1, 2, 7 | `_SETUP3I.LIB` |
| 3 | `_SETUP3A.LIB` |
| 4 | `_SETUP3M.LIB` |
| 5 | `_SETUP3P.LIB` |
| 6 | `_SETUP.LIB` directly |

Every 32-bit branch falls through a three-deep chain:

```
_SETUP3<arch>.LIB   ->   _SETUP32.LIB   ->   _SETUP.LIB
```

`_SETUP.LIB` and `_SETUP32.LIB` are both path-joined and probed up front
(0x26D4-0x2718) so the fallbacks are free. This is why the sample package
works while shipping only the generic `_setup.lib`: a 32-bit engine falls
all the way back to it.

### Answer: dropping a 32-bit engine into a 16-bit-only package

Yes, the launcher would prefer it. The dispatch tries the architecture's
32-bit container **first** and only reaches `_INST16.EX_` when that probe
fails, and the probe is `sub_589A` -- a bare `OpenFile(..., OF_EXIST)`.
There is no version stamp, no checksum, and no compatibility check of any
kind on either the engine or the library. Placing `_INST32I.EX_` beside an
existing `_INST16.EX_` is sufficient to make the launcher ignore the
16-bit one entirely, and the library chain will hand the 32-bit engine the
package's existing `_SETUP.LIB`.

Whether the result *works* is a separate question the launcher never asks:
it depends on the 32-bit engine accepting that package's `SETUP.INS` and
`_SETUP.LIB`. The launcher provides no safety net either way.

## sub_24CC -- `_isenv31.ini` is not an INI file

Despite the extension it is a raw environment block, written with
`_lwrite` rather than through the profile API:

```c
buf = sub_4C6E(0x4000, 1);                  // allocate 16K
GetWindowsDirectory(path, 0x91);
EnsureSep(path); lstrcat(path, "_isenv31.ini");

tbl = *(WORD **)[0xFA2];                    // array of string pointers
for (i = 0; (s = tbl[i]) != NULL; i++) {    // from GetDOSEnvironment
    lstrcpy(p, s);
    p += lstrlen(p) + 1;                    // NUL-separated
}
p++;                                        // double-NUL terminator
h = OpenFile(path, &ofs, OF_CREATE|OF_WRITE /*0x1001*/);
if (h == -1) return 0;
_lwrite(h, buf, p - buf);
_lclose(h);
sub_4CF0(buf, 1);                           // free
```

So the launcher **snapshots the DOS environment** to
`%WINDIR%\_isenv31.ini` as a classic NUL-separated, double-NUL-terminated
block. The reason is structural: a Win32 engine running under Win32s or
NT cannot see the 16-bit task's DOS environment, so the 16-bit launcher
persists it to disk for the engine to pick up. "env31" = environment, 3.1.

A port must write this file byte-compatibly -- a trailing-NUL mistake
makes it unparseable -- but on modern Windows the environment it should
contain is simply the process environment block, which has the same
shape.

## _setup.lib contents (and what they imply for engine swapping)

Header fields confirmed against the sample (64,074 bytes):

| offset | value | meaning |
|---|---|---|
| 0x00 | `13 5D 65 8C 3A 01 02 00` | IS3 Z archive magic |
| 0x0C | 6 | file count |
| 0x12 | 64074 | total archive length, equals the file size |
| 0x29 | 63742 | directory offset (names begin just after, at 0xF927) |

The six members are:

```
LICENSE.TXT   _ISUSER.DLL   CTL3D32S.DLL   CTL3D32.DLL   TEST.BMP   _isres.dll
```

`CTL3D32.DLL` / `CTL3D32S.DLL` are the **32-bit** 3D-controls libraries
(the 16-bit equivalent is `CTL3D.DLL`), and `_isres.dll` is the engine's
resource DLL -- distinct from `_setup.dll`, which is the *launcher's*
16-bit resource DLL.

So `_SETUP.LIB` is not a "16-bit library" despite being the generic name
in the fallback chain. It is the per-package support library, and its
**contents** are bitness-specific even though its name is not. This
sample ships 32-bit payloads under the generic name, which is exactly why
the `_SETUP3I.LIB -> _SETUP32.LIB -> _SETUP.LIB` fallback resolves
correctly here.

### Consequence for dropping a 32-bit engine into a 16-bit-only package

The launcher will prefer the 32-bit engine (bare FileExists, 32-bit
probed first) and the library chain will hand it that package's
`_SETUP.LIB`. If the package was genuinely authored 16-bit, that archive
contains `CTL3D.DLL` and a 16-bit `_isres.dll`. The 32-bit engine would
then try to load 16-bit DLLs into a 32-bit process and fail -- not at the
launcher level, which never checks, but inside the engine, after the UI
has already appeared.

The failure is therefore late and unhelpful, and no amount of launcher
configuration prevents it: the mismatch is in the support library, not in
the engine selection.

## Field test: 32-bit engine in a pure 16-bit package (Barbie Print'n Play, OTVDM)

Observed dialog:

```
Setup Initialization Error
Setup requires _SETUP.DLL and _ISRES.DLL (located in _SETUP.LIB) in order
to operate properly.  Please ensure these files are located with SETUP.EXE.
```

That text is **not** in setup.exe or _setup.dll. It lives in the 32-bit
engine, as UTF-16LE in INSTALL.EXE's resource section at offset 0x9C670,
with its title "Setup Initialization Error" at 0x9C7C8. So the failure is
the engine's own, raised after the launcher had already exec'd it
successfully -- which is why the launcher reports nothing.

This confirms the predicted mechanism: engine selection succeeds (bare
FileExists, 32-bit probed first) and the mismatch surfaces one level down,
in the support library.

### What the engine requires

ASCII strings at INSTALL.EXE+0x93A9C show the engine resolves the support
library **itself**, with the same chain the launcher uses:

```
_SETUP.LIB  _SETUP32.LIB  _SETUP3I.LIB  _SETUP3A.LIB  _SETUP3M.LIB  _SETUP3P.LIB
```

and then requires two members from it:

```
_ISUSER.DLL     _ISRES.DLL
```

Also visible nearby: `%s_ISTMP%d.DIR` (its temp directories),
`unin%.4x.exe` and `uninst.exe` (uninstaller naming), `_delis43.ini`
(shared with _ISDEL.EXE), and a version stamp `3.00.000.0`.

So the library resolution happens **twice**, independently: once in the
launcher (sub_26D0) and once in the engine. A port must keep the chain
order identical in both places or the two will disagree about which
library is in play.

### Consequence: a pure 16-bit package cannot simply be upgraded

A 16-bit-authored package's `_SETUP.LIB` carries 16-bit `_ISRES.DLL` and
`_ISUSER.DLL` (and `CTL3D.DLL` rather than `CTL3D32.DLL`). Dropping in
`_INST32I.EX_` gets the 32-bit engine selected and started, and it then
refuses on the library. No launcher change can fix this; the mismatch is
in the package payload.

### Untested hypothesis worth trying

Because the engine's chain prefers `_SETUP32.LIB` over `_SETUP.LIB`, a
32-bit support library can be supplied **without overwriting anything**:
copy a known-32-bit `_setup.lib` into the package as `_SETUP32.LIB`,
leaving the original `_SETUP.LIB` untouched. The engine should then load
32-bit `_ISRES.DLL`/`_ISUSER.DLL` and get past initialization. Whether it
then runs the package's `SETUP.INS` correctly is a separate question --
the script is p-code and largely portable, but untested here.

## Pre-flight check, made definitive

`is3lib_member_bitness()` replaces the earlier CTL3D heuristic. It finds a
member by name, decompresses only the first 4 KB of it (via
`dcl_explode_partial`, since DCL is a sequential stream with no seeking),
and classifies the image: `NE` at e_lfanew is 16-bit, `PE\0\0` is 32-bit.
Names are identical between 16- and 32-bit packages, so the image type is
the only reliable signal.

`is3lib_engine_compat()` applies it to `_ISRES.DLL` and returns OK /
16BIT / MISSING / UNKNOWN. Verified against the sample: `_isres.dll`
decompresses to `MZ`, e_lfanew 0x80, `PE\0\0` -> OK.

## Target floor: Windows XP (NT 5.1), 32-bit x86

Two separate things have to be set, and only one of them is obvious:

- `-D_WIN32_WINNT=0x0501 -DWINVER=0x0501` gates the header API surface,
  so calling something newer than XP becomes a compile error instead of a
  runtime "entry point not found" on the target machine.
- `-Wl,--major-subsystem-version,5 -Wl,--minor-subsystem-version,1` sets
  the PE subsystem version. **XP refuses to load an image whose subsystem
  version is newer than itself, and current MinGW-w64 defaults above
  5.01.** Without this the binary fails to start on XP with no useful
  message, however correct the code is.

Verified on the built binaries: PE32, subsystem 5.1, importing only
KERNEL32.dll and msvcrt.dll. Full import list is XP-safe; the newest API
in use is `GetDiskFreeSpaceExA` (Win95 OSR2 / NT4).

On XP x64 the launcher runs under WOW64, where `GetSystemInfo` reports
PROCESSOR_ARCHITECTURE_INTEL -- selector 2, `_INST32I.EX_`, which is what
is wanted. `GetNativeSystemInfo` would report AMD64 and pick the wrong
engine, so `GetSystemInfo` is deliberate.

### Barbie Print'n Play `_SETUP.LIB` contents (field sample, 16-bit package)

```
files 4, archive length 64327, directory at 0xFA69

name                offset     csize     usize
BCWDEF.OBR             255       211       247
_ISRES.DLL             466     29894    129024
CTL3D.DLL            30360     10455     20976
_ISRES.~DL           40815     23290    129024
```

Notes:

- `CTL3D.DLL` present with no `CTL3D32.DLL` -- the earlier heuristic was
  right about this package, though the image-type test is still the
  correct general check.
- **No `_ISUSER.DLL`.** This is not the fault: the engine decompresses
  `_isuser.dll` only "if present" (it holds user-defined resources), so
  its absence is legal. The engine's complaint is about `_ISRES.DLL`.
- `_ISRES.DLL` is present, so the engine's message ("requires ...
  _ISRES.DLL") means present-but-unusable, not absent.
- **`_ISRES.~DL` is a second copy at the identical uncompressed size**
  (129,024 = exactly 126 KB) but a very different compressed size
  (23,290 vs 29,894). Two distinct builds of the same resource DLL. If
  one of them is a PE, this package already ships what a 32-bit engine
  needs under a non-standard name, and the fix would be a rename rather
  than a substitution. Untested -- `is3lslib` now classifies every
  member's image type to settle it.

`is3lslib` prints an `image` column per member (PE 32-bit / NE 16-BIT /
not an image) rather than classifying only `_ISRES.DLL`, because in a
16-bit package a usable 32-bit DLL may sit under an unexpected name --
exactly the `_ISRES.~DL` case.

## `_ISRES.DLL` carries the PROGRAM's UI, not the engine's

Field test: substituting a `_SETUP.LIB` from a different IS3 installer got
the 32-bit engine running, but produced **a different wizard layout and
lost the title music**. Resource inventory of the 32-bit `_isres.dll`
from our own sample explains exactly why:

```
DIALOG       50 entries      <-- the wizard pages
BITMAP       23 entries      <-- the artwork
STRING       19 entries
ICON          1    GROUP_ICON 1    VERSION 1
```

Fifty dialogs and twenty-three bitmaps. `_ISRES.DLL` is the installer's
entire visual identity, not a generic engine runtime. Swapping the
library therefore swaps the whole UI -- the engine starts, but the user
sees another product's installer.

Barbie's library also contained `BCWDEF.OBR`, a program-specific member
with no counterpart in our sample. Replacing the whole `_SETUP.LIB`
discards it, which is the likely cause of the lost audio: the script
references package-specific members that no longer exist.

### What this means for 16-bit packages

The three failure layers, now fully separated:

1. **Engine selection** -- succeeds. Bare FileExists, 32-bit first.
2. **Engine initialization** -- fails on a 16-bit `_ISRES.DLL` (NE image
   in a 32-bit process). Fixable by substitution.
3. **Fidelity** -- substitution destroys the package's UI and any
   program-specific library members.

So a pure 16-bit package cannot be upgraded by swapping files. Layer 2 is
satisfiable, layer 3 is not. The only faithful route is to **transplant
the resources**: read the 50 dialogs, 23 bitmaps and string tables out of
the package's own 16-bit `_ISRES.DLL`, rebuild them as a 32-bit resource
DLL with identical resource IDs, and repackage that into a `_SETUP32.LIB`
alongside the package's own extra members and a 32-bit `CTL3D32.DLL`.

That is a separate tool from the launcher, and a larger one. The Win16
dialog template differs from the Win32 one, so dialogs need genuine
conversion rather than a byte copy; `resextract.py` in ../re already
parses Win16 DIALOG/STRING/ICON resources and emits .rc, which `windres`
compiles to Win32 format, so the path exists.

### Launcher policy, settled

The launcher cannot fix any of this, so it should not try. It detects the
condition before exec (`is3lib_engine_compat` on the resolved library)
and refuses with Error 150, naming the real problem, rather than letting
the engine raise its own dialog after startup. Running a pure 16-bit
package remains a job for a 16-bit environment: OTVDM/winevdm, NTVDM on
32-bit Windows, or a VM.

## CORRECTION: `buf_9a` is the TEMP directory, not the source directory

Earlier notes in this file called sub_1046's first parameter `srcdir`.
It is the **temp directory**. The chain in sub_196C is:

```c
required = sub_3032(...);          // sums a table, stride 0x1C, -> dx:ax
if (!FindTempDir(required, buf9a)) return 0;   // sub_12FC fills buf9a
...
LaunchEngine(buf9a, r == 0);       // sub_1046(tempdir, flag); flag is not MIF
```

so every PathJoin inside sub_1046 is relative to the temp directory:

- `buf1be = PathJoin(tempdir, "INSTALL.EXE")` -- the **extracted** engine
- `_INS0432.INI = PathJoin(tempdir, "_INS0432.INI")` -- its command line

This is self-consistent in a way the earlier reading was not: a package on
read-only media could never have files written beside SETUP.EXE. It also
explains the naming -- `_INS0432._MP` (the extracted engine) and
`_INS0432.INI` (its command line) share the `_INS0432` stem. The engine
reads its own command line from a file named after itself, in its own
directory. That is the whole handoff.

`%WINDIR%\_iserr31.ini` and `%WINDIR%\_isenv31.ini` remain in the Windows
directory; only the `_INS0432.*` pair is temp-relative.

## The `-f` switch is how the engine finds the package

Field test with a 32-bit package: the launcher reached the engine, and
the engine then raised its own dialog about `_SETUP.DLL`/`_ISRES.DLL`.
Cause found at 0x0FE2, in the function that builds the command buffer
before sub_1046 copies it:

```c
if (g_flag_20 == 0) {
    lstrcat(g_cmdbuf /*[0x1322]*/, " -f");       // ds:0x2B7
    lstrcpy(buf94, g_scriptPath /*[0x1338]*/);   // full path to SETUP.INS
    sub_590A(buf94);                             // quote if it has a space
    lstrcat(g_cmdbuf, buf94);
} else {
    sub_185E(g_cmdbuf, g_scriptPath);            // alternate form
}
```

So the command string is assembled across two functions, and the full
order is:

```
<engine path> -f<script> " " [-z1] (-cx|-c) -x [extra] [-m<mif>] [-m1<serial>]
```

**`-f` carries the full path to `SETUP.INS`, and that is the only thing
telling the engine where the package is.** The engine resolves
`_SETUP.LIB` (and its whole fallback chain) alongside the script. Omit
`-f` and the engine has no package location, so it cannot find its
support library -- and the message it prints blames the package rather
than the missing switch, which is thoroughly misleading.

An earlier note in this file called [0x1322] `g_engineExePath`. It is the
**command buffer under construction**, which already holds the engine
path and the `-f` part by the time sub_1046 copies it at 0x10C0.

### sub_590A -- QuoteIfNeeded

```c
int QuoteIfNeeded(char *s)       /* in place */
{
    if (s[0] == '"') return 1;               /* already quoted */
    walk s with AnsiNext, noting whether any ' ' appears;
    if (no space) return 0;                  /* nothing to do */
    shift right by one, s[0] = '"', append '"', NUL;
    return ...;
}
```

This matters far more today than in 1996. The original ran from 8.3
paths; `C:\Program Files\...` is now the norm, and an unquoted space
truncates the `-f` argument at the space. Error 110 ("incomplete
parameter quote '%s'") is the complementary check for a string that
opens a quote without closing it.

### Working directory

The original's `WinExec` inherits setup.exe's own current directory,
which when launched normally is the package directory. The engine's error
text -- "Please ensure these files are located with SETUP.EXE" -- says
the same thing. A port must therefore start the engine with the
**package** directory as its working directory, not the temp directory
the engine was extracted into.

## Additions beyond the original: stuck-engine diagnosis

The original has no handling for a held file. `WinExec` fails, it shows
Error 105 ("unable to run a program needed to proceed"), and that is the
whole story -- which in 1996 was reasonable, because nothing else was
watching the filesystem.

Today a newly written executable in a temp directory is scanned on close
by antivirus and by vendor background services, and a retained handle
produces either a failed exec or an engine that starts and never paints.
This is the `nvcontainer.exe` class of problem.

Three mitigations, in `holders.c`:

1. `is3_wait_for_file()` retries for 5 s, but only on
   ERROR_SHARING_VIOLATION / ERROR_LOCK_VIOLATION so a genuine
   permissions or path error still fails immediately.
2. `is3_describe_holders()` uses the Restart Manager
   (RmStartSession / RmRegisterResources / RmGetList) to name the
   processes holding the file, with PIDs, in the error text. This is the
   API behind Explorer's "file is open in another program" and Resource
   Monitor's wait-chain display.
3. `WaitForInputIdle(engine, 30000)` after a successful CreateProcess
   detects a process that started but never became responsive. The
   launcher reports the holder list and keeps waiting rather than
   killing the engine -- a slow install on optical media is not a hang.

Restart Manager is Vista+, so rstrtmgr.dll is loaded dynamically with
GetProcAddress and its absence is silent. On XP the launcher degrades to
reporting less detail. Note that the function-pointer casts must go
directly from FARPROC and not through `void *`, which ISO C does not
define and `-Wpedantic` rightly flags.

## Engine side of the handoff, confirmed by disassembly

`INSTALL.EXE` is a PE32 at ImageBase 0x400000; .text is VA 0x1000 / raw
0x400, and the strings live in .data (VA 0x96000 / raw 0x93800), so a
file offset converts with `VA = 0x400000 + 0x96000 + (off - 0x93800)`.

### Reading the command line -- 0x00401F8E

```
push $0x105                      ; 261-byte buffer
lea  -0x6C0(%ebp); push          ; path buffer
push 0x49DD50                    ; own module handle
call *0x4A1724                   ; GetModuleFileNameA
lea  buf; push; lea buf; push
call *0x4A1A64                   ; strip to directory
push $0x4961A8                   ; "_INS0432.INI"
lea  buf; push
call 0x468E00                    ; append
push buf                         ; the INI path
push $0x30F                      ; 783-byte result buffer
lea  -0x5B0(%ebp); push          ; result
push 0x8(%ebp)                   ; default = its real command line
push $0x4961B8                   ; "CmdLine"
push $0x4961C0                   ; "CommandLine"
call *0x4A1728                   ; GetPrivateProfileStringA
; if the result is non-empty, it REPLACES the command line with it
; and calls 0x4430D7 on the INI path (deletes it after reading)
; if the command line is then empty -> jmp 0x40267B (the failure path)
```

So the engine reads `_INS0432.INI` **from its own directory**, which is
the temp directory it was extracted into. The result buffer is 783
bytes, which caps the useful command-line length. It deletes the INI
after a successful read, so an `_INS0432.INI` still present after a
failed run means the engine never got that far.

### Resolving the support library -- 0x0040303A

```
push $0x49629C                   ; "_SETUP.LIB"
push 0xC(%ebp)                   ; a directory, from the caller
lea  -0x10C(%ebp); push
call 0x468EF5                    ; PathJoin
push $0x4962A8                   ; "_SETUP32.LIB"
push 0xC(%ebp)
lea  -0x218(%ebp); push
call 0x468EF5
```

The engine joins the library names onto a directory handed to it, which
derives from the command line it just read. **An empty or missing
CmdLine therefore leaves it with no package directory, and the dialog it
then shows blames the package for missing `_SETUP.LIB`.** The message is
a symptom of a missing command line, not of a missing library.

### The profile-cache trap

`WritePrivateProfileString` maintains an in-memory cache per file, and a
value written by one process is not guaranteed to be on disk when a
*different* process reads it. The documented flush is a call with all
three string arguments NULL. Without it the engine can read an absent
CmdLine and report the `_SETUP.LIB` error even though the launcher did
everything else correctly.

`is3_write_cmdline_ini` now flushes, reads the value back through
`GetPrivateProfileStringA` to confirm it is visible, and falls back to
writing the file by hand if it is not.

## CORRECTION: the CmdLine string contains no program name

Diagnostic log from a failing run (Rugrats Adventure Game) showed every
stage succeeding -- `_SETUP32.LIB` resolved and verified 32-bit, all four
container members extracted, `_INS0432.INI` written AND read back
intact -- and the engine still refusing. So the handoff plumbing was
right and the string's *content* was wrong.

Tracing the command buffer global settles it:

| address | operation |
|---|---|
| 0x0242 | `sub_4C6E(0x1B5, ...)` allocates a 437-byte buffer -> [0x1322] |
| 0x0329 | `[0x1322][0] = 0` -- initialized to the **empty string** |
| 0x0D92 | `lstrcpy([0x1322], param)` -- SETUP.EXE's own command-line ARGUMENTS |
| 0x0FD6 | if that string is empty... |
| 0x0FE9 | ...`lstrcat([0x1322], " -f")` + the script path |
| 0x10C0 | sub_1046 copies the buffer and appends the remaining switches |

So the format is:

```
<user args> -f<script> " " [-z1] (-cx|-c) -x [extra] [-m<mif>] [-m1<serial>]
```

with **no argv[0]**. The natural assumption -- that a saved command line
starts with the program path -- is wrong here, and it is wrong in a way
that produces the `_SETUP.LIB` dialog: the engine reads the leading path
as a positional argument, fails to establish a package directory, and
reports the library as missing.

That dialog has now been traced to three distinct causes:

1. no `-f` at all (the package directory is unknown)
2. a `CmdLine` that never reached the engine (profile-cache staleness)
3. a `CmdLine` carrying a leading program path (this one)

In every case the engine's message names `_SETUP.LIB`, and in none of
them is `_SETUP.LIB` actually the problem. Treat it as "the engine could
not work out where the package is".

Note also 0x0FD6: `-f` is appended **only when the user supplied no
arguments of their own**, which is how the documented override
`setup -ftest.ins` takes effect. A port must not append its own `-f`
over a user-supplied one.

## Independent confirmation of the codec, from LZWSERV.EXE

The extracted `_INZ0432._MP` (LZWSERV.EXE) contains verbatim:

```
PKWARE Data Compression Library(tm)
Copyright 1990-92 PKWARE Inc.  All Rights Reserved.
Patent No. 5,051,745    Version 1.03
```

So the decompression server statically links PKWARE's DCL 1.03. This is
direct confirmation that the codec used by both the `.Z` archives and the
`_INST32I.EX_` members is PKWare implode, and that `blast.c` targets the
right algorithm. It also finally explains the module's misleading name:
"LZWSERV" is a product name from an era when the vendor shipped LZW, not
a description of what the 1993 build actually does.

Other strings of interest in that module:

```
LZW_IS_CLIENT_ALIVE_SE   LZW_SERVER_ACK_SE   %s-%ld
NTSendData               NTHandleDataMsg
601-Unable to launch isser.ex$. It might not have been copied.
InstallSHIELD V 2.0      FileVersion 2.0.050.0
```

`LZW_SERVER_ACK_SE` is the reply to `LZW_IS_CLIENT_ALIVE_SE`, completing
that message pair. The module self-identifies as **InstallSHIELD V 2.0,
1993** -- older than the 1995 engine and the 1996 launcher, so this file
set spans three distinct vendor releases.

`BOOT16.EXE`'s extracted copy likewise shows only `FBT16ISCLS`,
`ISMSG16_REBOOT`, `ISMSG16_TERMINATE` and CRT boilerplate, confirming the
earlier conclusion that it is nothing but a reboot agent.

## Dialog position

The original does NOT rely on DIALOG 7500's own 72,53 origin, and its
style word (0x80C000C0 = WS_POPUP | WS_CAPTION | DS_MODALFRAME |
DS_SETFONT) contains no DS_CENTER. It repositions in code at 0x4565:

```
GetSystemMetrics(SM_CXSCREEN /*0*/)
GetSystemMetrics(SM_CYSCREEN /*1*/)
...
SetWindowPos(..., 0x5 /* SWP_NOSIZE | SWP_NOZORDER */)
```

The template origin is a 1996 absolute position for a 640x480 screen, so
a port that honors it lands the dialog near the top-left of a modern
display. `centre_on_screen()` in statusdlg.c reproduces the original
computation.

## 2026-11-12: two handoff protocol generations (v3.00.104 vs v3.00.116)

The INI handoff documented above is specific to launcher **v3.00.116**
(repo `setup.exe`). The Rugrats package ships `IS_SETUP.EXE` **v3.00.104**
(44928 B, "InstallShield Launcher SE v2.1"), whose `INSTALL.EXE` (678400 B)
contains **no** `_INS0432.INI` or `CmdLine` string.

String diff, v116-only: `CmdLine` x2, `Startup` x2, `CommandLine`,
`_INS0432.INI`. `WritePrivateProfileString` fixup sites: v104 8, v116 9
(extra at seg1:0x2B1A = `sub_2aec`). `WinExec` sites: v104 0x1165/0x123C,
v116 0x11FA/0x12D1.

v104 `IS_SETUP.EXE` seg1:0x0FB4 onward, buffer bp-0x1BE:

```
0x101D  call 0x59E2   PathJoin(bp-0x1BE, tempdir=[bp+4], <engine name>)
0x102A  lstrcat " "                    ds:0x2A7
0x103D  lstrcat [0x12DE]               user args, or " -f<script>" (ds:0x294)
0x104C  lstrcat " "                    ds:0x2A9
0x1051  if [0x1C]   lstrcat " -z1"     ds:0x2AB
0x1067  [0x12B0] ? " -cx" : " -c"      ds:0x2B0 / ds:0x2B5
0x1093  lstrcat " -x"                  ds:0x2B9
0x10A4  extra args (via 0x56C6), -m / -m1 as in v116
0x1132  call 0x1EB0, 0x277C            fixups
0x114A  call 0x22BA, 0x2438            _iserr31.ini, _isenv31.ini writers
0x1164  WinExec(bp-0x1BE, SW_SHOWNORMAL)   <-- switches ON THE COMMAND LINE
```

The switch string is byte-for-byte the same as v116's `CmdLine`; only the
delivery differs. The port probes the engine image for `_INS0432.INI` to
choose (`is3_engine_reads_ini`, handoff.c).

## 2026-11-12: bootstrap dialog lifetime -- the LOGO_MSG protocol

Field report: the port's dialog vanished as soon as the engine started;
the original keeps it up until the engine's wizard is on screen.

**Launcher side (v116 `setup.exe` seg1; v104 has the same strings).**

- `sub_389A` (called at 0x0AD7, result stored to `[0x12F0]` at 0x0ADA)
  creates DIALOG 7500 and registers `LOGO_MSG_LOGOCLOSE_30` -> `[0xDC0]`
  (0x38E5) and `LOGO_MSG_LOGOSTATUS_30` -> `[0xDC2]` (0x38F8). It is
  skipped when `[0x18]` is set (0x0AAB).
- `sub_3B4E` sets deadlines from `GetTickCount`: `[0xDC6]` = now +
  min(atol(STRING 7111 = "2000"), 30000); `[0xDCA]` = now + 0x1D4C0
  (120 s); `[0xDCE]` = now + 0x7530 (30 s). `SetTimer(hDlg, 1001, 1000)`
  at 0x3BCC.
- Dialog proc 0x3BD6 (via MakeProcInstance at 0x3910):
  - `[0xDC0]` LOGOCLOSE: `[0xDD8]=1`, `sub_43FE(h,0,1)` = busy-wait on
    GetTickCount until `[0xDC6]`, then `DestroyWindow` (0x4450).
  - `[0xDC2]` LOGOSTATUS: `sub_42E0` accumulates lParam into `[0xDE8]`,
    scales by `[0xDE4]` to a percent, sends 0x491 to control 7301 and
    updates ISBarCls control 7201. **Neither control exists in DIALOG
    7500**, so for this dialog it does nothing.
  - WM_TIMER: past `[0xDCA]` -> destroy; `[0xDD8]` and past `[0xDC6]` ->
    destroy.
  - IDCANCEL (WM_COMMAND id 2) / SC_CLOSE: `sub_43FE(h,1,0)` -> destroy
    only if past `[0xDCE]` or `[0xDDC]` is set.
  - WM_DESTROY (0x3D12): if `[0xDDA]==0`, PostQuitMessage.
- Main window proc 0x00B5: WM_CREATE posts itself 0x428 with lParam
  `0xFA3387CD`; the 0x428 handler runs `sub_196C` (all the work, incl.
  WinExec), then `sub_3A46(1)` -> `[0xDDC]=1`, and quits if the dialog is
  already gone and `[0x1A]==0`. WinMain then sits in the GetMessage loop
  `sub_1A2E(1)` (IsDialogMessage on `[0x12F0]`) until the dialog's
  WM_DESTROY quits it. Registered `ISDEL_MSG_DELEXISTS` (`[0x36]`, lParam
  `0x0832FBC3` -> `[0x131C]=1`) and `ISDEL_MSG_DELDONE` (`[0x38]`, quits
  when `[0x1A]`) are handled there too.

**Engine side (`INSTALL.EXE`, repo v116).** Registers both names at
0x404AD4/0x404AE4 (`[0x49DBD4]`, `[0x49DCD8]`). Sends
`SendMessageA((HWND)-1, LOGOCLOSE, 0, 0)` -- `6A FF`, i.e. a broadcast
-- at 0x4019A9, 0x4049C3 and 0x420E2E; LOGOSTATUS with byte deltas at
0x40171C, 0x402FAB, 0x40439F.

**`-cx` vs `-c` is the dialog handle.** 0x10EA tests `[0x12F0]` (v104:
`[0x12B0]` at 0x1067, set at 0x0A48): `-cx` iff the dialog exists. It is
not a compression switch.

**Launcher switch parser** (0x0DA8-0x0FD6, after `-` or `/`,
case-insensitive): `z` -> `[0x1C]=0` (0x0EE2); `s` -> `[0x18]=1` (no
dialog), `sms` -> `[0x1A]=1` (stay until ISDEL_MSG_DELDONE); `d` ->
`[0x22]` + `[0x12EC]`; `e` -> `[0x14]` + `[0x1330]`; `f` (`f1`/`f2`/...)
-> `[0x20]`; `m` -> MIF (`m1` serial). `[0x1C]` is initialized to **1**
at 0x0D7E (v104 0x0CEC), so the original appends **` -z1` by default**.

### CORRECTION

HANDOFF listed `[0x12F0]` as an untraced global behind `-cx`. It is the
dialog HWND. And `-z1` is not "off by default": `[0x1C]` starts at 1.
The port still passes no `-z1` (field-tested working on Rugrats v104);
what `-z1` means to the engine is not yet traced.

## 2026-11-12: `-z1` is a no-op in both 32-bit engines

Engine command-line parser, v116 `INSTALL.EXE` 0x401F8E-0x402676 (v104
Rugrats engine: same code, dispatch at 0x402491). After `-` or `/` at a
token start, the letter goes through `sub $0x44` + byte index table
0x4025AB + jump table 0x40255B (v104: 0x402509 / 0x4024B9). Cases
(case-insensitive): `c` 0x40208F, `d` 0x40210D, `f` 0x402156,
`m` 0x402245, `q` 0x4022E4, `r` 0x402326, `s` 0x40234C, `t` 0x4023B2,
`x` 0x4023FA, `z` 0x40243D (v104 0x40239B).

The `z` case, identical in both engines:

```
advance past 'z'
if next == '1': advance               -- and nothing else
elif next == 'i': [0x496048] = 1; advance
```

So `-z1` is consumed and discarded; only `-zi` sets anything.
Pass-through: the local flag at `-0x5B4` (v116) controls whether
characters are copied into the buffer at `[0x49DC90]` (the text passed
on to the script). Every recognized switch except `z` clears it; `z` leaves
it unchanged, and because the launcher always puts `-f` before `-z1`, the
flag is already 0 by then. `-z1` does not reach the script either.

`-z1` is presumably a leftover for the 16-bit engine `_INST16.EX_`, which
is not in any package we have. The port now sends ` -z1` by default
like the original (harmless, faithful), drops it on `setup -z`, and
parses the launcher's own `-s` (no dialog -> `-c`) and `-SMS` the way
0x0DA8-0x0FD6 does.

## 2026-11-12: `_ISDEL.EXE` and the deferred-delete protocol, traced

### CORRECTION

The earlier `_ISDEL.EXE` section says it "polls ... IsWindow until the
engine's window is gone" and that the engine talks to it with
`ISDEL_MSG_*`. Both wrong. `_ISDEL` never watches the engine's window
(`IsWindow` only validates a DELEXISTS sender), and **neither 32-bit
engine contains any `ISDEL_MSG_*` string**. The protocol is between
launchers and the agent.

### Launcher (v116 `setup.exe` seg1)

- 0x041E: `[0x12F2]` = `%WINDIR%\_delis43.ini`; 0x0449: `[0x28]` = 1 if
  it does **not** exist at startup.
- 0x044C-0x0491: registers `LZW_IS_CLIENT_ALIVE_SE` `[0x32]`,
  `ISDEL_MSG_DELENABLE` `[0x34]`, `DELEXISTS` `[0x36]`, `DELDONE` `[0x38]`,
  `ISMSG16_TERMINATE` `[0x3A]`, `ISMSG32_TERMINATE` `[0x3C]`; broadcasts
  `[0x32]`, `[0x3A]`, `[0x3C]` (shut down stale agents).
- 0x0B27: after creating its main window `[0x12EA]`,
  `SendMessage(-1, DELEXISTS, hMain, 0xA4D23F78)`. A live deleter answers
  `SendMessage(hMain, DELEXISTS, 0, 0x0832FBC3)` -> wndproc 0x00D5 sets
  `[0x131C]` = 1.
- `sub_1EBC(dir)` 0x1EBC: waits up to 10 s (pumping) while
  `<dir>\_INS33IS._MP` (the deleter's busy marker) exists.
- `[0x1346]` = setup.ini `[Startup] IsdelName` (default `_ISDEL.EXE`).
- Success path 0x1297: `if (![0x131C]) { p = <srcdir>\<IsdelName>;
  if FileExists(p) WinExec(p, 1); else if [0x28] OpenFile(_delis43.ini,
  OF_DELETE); }`.

### `_ISDEL.EXE` (NE, seg1)

- 0x0010 WinMain: GetWindowsDirectory -> `_delis43.ini` `[0x1E]`,
  `_INS33IS._MP` `[0x22]`, `_iserr31.ini` `[0x1A]`; deletes the marker;
  registers DELDONE `[0x2A]`, DELENABLE `[0x26]`, DELEXISTS `[0x28]`;
  class `isdelete`, invisible window "InstallSHIELD Delete"; message loop;
  on exit deletes marker, `_delis43.ini`, `_iserr31.ini` and
  `SendMessage(-1, DELDONE, 0, 0)` (0x023F).
- wndproc 0x025C: WM_CREATE -> `SetTimer(1400, 3000 ms)`;
  WM_QUERYENDSESSION -> 1; WM_ENDSESSION -> delete everything now;
  WM_TIMER -> `sub_3DA` (guarded by `[0x18]`); DELENABLE -> `[0x10]` =
  wParam, `[0x14]` = now + 0x15F90 (90 s hold); DELEXISTS with lParam
  `0xA4D23F78` -> reply as above unless already quitting.
- `sub_3DA`: `c:\stopthis.now` -> quit; hold active -> return;
  `_delis43.ini` absent -> quit; create marker (OF_CREATE); `sub_4B8(i)`
  for i < 20; all gone -> quit; delete marker.
- `sub_4B8(i, &all)`: `[main] file<i>`, sentinel `NOT_POSSIBLE_VALUE`
  ends the list; `[file<i>] exeostype` (default 0xEA -> 6). `sub_636`
  in-use test: type 6 -> `GetModuleHandle`, else
  `OpenFile(OF_WRITE|OF_SHARE_EXCLUSIVE)`. Free -> `sub_57C` deletes the
  file and `[file<i>] alt0..alt99`. **Quirk:** the read is guarded by
  latch `[0x2C]`, set on the first read and cleared only by the
  sentinel, so entries after `file0` retest `file0`'s path; their own
  main files are never deleted (their alts are).
- Run directly (checked 2026-11-17, owner asked whether it starts
  SETUP.EXE): it cannot start any program. Its imports (relocations of
  Reading Blaster's 8,192-byte copy) are KERNEL and USER by ordinal
  only, none of them WinExec (KERNEL.166) or LoadModule (KERNEL.45), and
  no SHELL module. With no `_delis43.ini` it quits silently on its
  first tick (3 s); `_isdel.exe` does the same. Owner 2026-11-17: keep
  it that way (no setup start added; the owner recalls that from IS5,
  not checked here).

### Engine side

Both engines **read** `_delis43.ini` (`INSTALL.EXE` v116 0x412BF0 /
0x412C71 / 0x412D09: up to 20 `file%d`, 100 `alt%d`, sentinel
`NOWAYVALUEXX`) and delete what is listed. That is a startup sweep of a
previous run's leftovers. 0x401A63 points the same module at
`%WINDIR%\_delis43.ini` on the way out. The writer itself was not traced
(WritePrivateProfileString sites at 0x45F85F ff.). The Rugrats run of
2026-11-12 left no `_delis43.ini` in `C:\Windows` or the VirtualStore.

### Port

`src32/isdel.c` does `_ISDEL`'s job in-process after the engine exits,
when `<package>\<IsdelName>` exists. Otherwise it deletes `_delis43.ini`
if it was absent at startup. The deviations are listed in the header of
`isdel.c`. Native harness test (scratch `%WINDIR%`): 3 files plus an alt
deleted, an unlisted file kept; a file held for 4 s is deleted once
released; held past the budget, the entry is kept with `_delis43.ini`.

## 2026-11-12: the `_delis43.ini` writer is the LAUNCHER, not the engine

### CORRECTION

Three earlier beliefs, all wrong:

1. "The writer is in the engine (WPPS sites from v116 0x45F85F)." The
   0x45F85F cluster (0x45F85F-0x460850) writes `[0x498864]`, which is the
   silent-mode response file (`setup.iss`: `DlgOrder`, `ResponseResult`,
   `InstallShield Silent`). The other engine WPPS sites (0x473B38,
   0x474506, 0x4754B1, 0x475542) are the script's generic profile
   builtins. **No engine code writes `_delis43.ini`.** Same in v104
   (WPPS 0x45EF76-0x45FF72 = setup.iss, 0x472ED8-0x4748E2 = builtins).
2. "The engine's read is a startup sweep." It runs on the **reboot path**
   only (below).
3. FINDINGS' `_ISDEL` notation "`[main] file<i>`". Both the writer and
   `_ISDEL` use **section `file<i>`, key `main`**. `_ISDEL` sub_4B8 at
   0x04E4: `GetPrivateProfileString("file<i>", "main", "NOT_POSSIBLE_VALUE",
   ds:0x31C, 0x91, [0x1E])`. `src32/isdel.c:130` copied the wrong
   notation (`GetPrivateProfileStringA("main", "file<i>", …)`), so the
   port would find nothing in a file the original wrote. Its native
   harness passed only because the harness wrote the same wrong layout.
   **Fixed 2026-11-12** (`sweep()` now reads section `file<i>`, key
   `main`); reverified with a harness writing the launcher's layout.

### Writer: `setup.exe` v116 seg1 (v104 `IS_SETUP.EXE` in brackets)

Globals: `[0x12F2]` = `%WINDIR%\_delis43.ini` [v104 `[0x12B2]`],
`[0x1312]` = engine OS type [`[0x12CE]`], `[0x134A]` = platform selector
[`[0x1306]`], `[0x12E0]` = shell-is-Explorer [`[0x12A0]`], `[0x42A]` = alt
counter [`[0x408]`], ds:0x11C0 = current section name [ds:0x117E].

- **`sub_21E2(dir, member, owner, flags)`** [0x214E] -- RegisterTempFile.
  Returns 0 at once if `[0x14]` (launcher `-e`) is set. `sub_2F3C` looks
  `member` up in the container and yields its extracted-as name;
  `sub_5C26` joins `dir\<extracted name>`. `flags & 1` -> `sub_225A`, then
  `[0x42A] = 0`; else `sub_2310(section, [0x42A], path)`, `[0x42A]++`.
  `owner` (bp+0xC) is never read; it documents which main the alt
  belongs to (always `INSTALL.EXE`).
- **`sub_225A(section, path)`** [0x21C6] -- new main entry. For i = 0..19:
  `wsprintf(section, "file%d", i)`; stop at the first `[file<i>] main`
  that reads back as `NOT_POSSIBLE_VALUE`. Then
  `WPPS(section, "main", path)` (0x22D2) and
  `WPPS(section, "exeostype", "%d" [0x1312])` (0x2305).
  **Quirk:** if file0..file19 are all taken the loop leaves i = 20 and
  writes `file20`, which neither `_ISDEL` nor the engine reads (both
  stop at 20).
- **`sub_2310(section, n, path)`** [0x227C] --
  `WPPS(section, "alt<n>", path)` (0x2343).
- **Caller `sub_1B18(tempdir)`** [0x1A84] -- extract the engine set,
  registering each extracted file:

  | member | extracted as | entry | condition |
  |---|---|---|---|
  | INSTALL.EXE | `_INS0432._MP` | `main` + `exeostype` | always |
  | LZWSERV.EXE | `_INZ0432._MP` | `alt0` | always |
  | WUTL95I.DLL | `_WUTL95.DLL` | next alt | `[0x1312]==1` or `[0x12E0]` |
  | BOOT32.EXE | (per container) | next alt | `[0x1312]==6` and selector 2-5 |
  | BOOT16.EXE | `_INJ0432._MP` | next alt | `[0x1312]==7` and selector 6/7 |

  Each `sub_1C80` (extract) failure returns 0 before the registration.
  With `-e` (`[0x14]`) it only checks `INSTALL.EXE` and registers nothing.
- **`[0x1312]` exeostype** is set by the engine selector (0x089C-0x0A06):
  initialized to 6, then = selector `[0x134A]` when a 32-bit engine is
  found (0x08F0), left at 6 for `_INST16.EX_`. So it is the selector
  number (1 Win95, 2 NT x86, 3-5 NT RISC, 7 Win32s) or 6 for the 16-bit
  engine. That is why `_ISDEL` treats 6 as "test with GetModuleHandle"
  and defaults a missing value to 6.
- **`[0x12E0]`** (`sub_28F2`, from WinMain 0x008A unless `[0x1312]` is 6
  or 7): 1 iff `system.ini [Boot] Shell` contains `EXPLORER.EXE` (default
  `ProgMan.exe`).
- **When:** `sub_196C` (0x196C) per temp-dir candidate:
  `sub_1EBC(tempdir)` 10 s marker wait (0x19CA) -> `sub_0B42(tempdir)`
  -> if 0, `sub_1B18` extract **and write `_delis43.ini`** (0x19EA) ->
  `sub_1046` builds the command and `WinExec`s the engine (0x1A16).
  v104: `sub_1A84` at 0x1956, then the launch routine `0xFB4` at 0x1982.
  **The file exists before the engine starts**, so `_ISDEL` (WinExec'd
  on the success path 0x1297) always finds it on its first 3 s tick.
- **Failure cleanup `sub_2104(dir, flag)`** (0x19FE, `flag` = `[0x14]`):
  `sub_217C` `OF_DELETE`s the extracted names of `INSTALL.EXE` (with
  `flag`, the pair ds:0x3F5 `EXE` / ds:0x3F9 `INSTALL.EXE` instead),
  `LZWSERV.EXE`, `WUTL95I.DLL`, then deletes `_delis43.ini` if `[0x28]`
  (it was absent at startup).

So on a modern host (selector 2, 32-bit engine), one run writes:

```
[file0]                      ; or the first free file<i>
main=<tempdir>\_INS0432._MP
exeostype=2
alt0=<tempdir>\_INZ0432._MP
```

plus `alt1=<tempdir>\_WUTL95.DLL` only when `[0x12E0]` is 1. (On NT,
`system.ini [boot]` is mapped by IniFileMapping; whether `shell` reads as
Explorer there was not checked.)

**Consequence for `_ISDEL`'s `[0x2C]` latch:** one run writes exactly one
`file<i>` with the rest as alts, so the latch is harmless in the normal
case: i = 1..19 retest file0's path (already deleted) and find no alts.
It only bites when entries from an earlier, unfinished run are still
there, and then the later entry's `main` is never deleted. The owner's
working hypothesis is confirmed.

**2026-11-26: the latch and the port's private folders.** In the original
every run's `main` is the same `%TEMP%\_INS0432._MP`, so when a second
setup starts while the first one's deleter still runs (its entry is
`[file1]`, no second agent started), `[file1]`'s `main` IS the latched
path and goes with it. The port's private folders give each run its own
path, so the latch kept `[file1]`'s engine for good: the agent deleted
`[file1]`'s alts by `[file0]`'s path (while that engine still ran), quit
once `[file0]` was gone and removed the list. That is exactly the owner's
Sandbox C3 (2026-11-26): `_is38B722EFB` holding only Abrams' 646,144 B
`_ins0432._mp`, no agent, no `_delis43.ini`; the start-up sweep leaves a
folder alone for its first 10 minutes. Port deviation (`isdelagent.c`
`do_entry`): an entry whose own `main` is a different file in an
`_is3XXXXXXXX` folder is tested and deleted by that file; everything else
(fixed names outside a private folder) keeps the latch exactly.
`re/isdellatch_test.c`: HEAD 4 FAIL (L3, L4, L6, L7: the Sandbox state),
new 9/9.

**Note on `sub_1EBC`:** it waits on `<tempdir>\_INS33IS._MP`, while
`_ISDEL` creates its marker in `%WINDIR%`. The wait only matches when the
temp dir is the Windows directory. Recorded as found; not resolved.

### Engine side: reader only, on the reboot path

Module v116 0x412333-0x413980 (v104 the same code, 0x140 lower: `file%d`
pushed at 0x412B40 vs 0x412C80). Context struct `[0x496954]`, `+0x8` OS
type (same numbering as `exeostype`), `+0x226` the `_delis43.ini` path.

- 0x412333 init (from 0x401A5E); 0x412927 stores the path (0x401A63
  passes `[0x49DD74]` = `[0x49DD54]` + `_delis43.ini`, built at 0x402858
  or 0x402900).
- **0x412966 = reboot**, called only from 0x422CBC / 0x422CE2 (script
  reboot builtins): `0x412BCA` reads the file (if it exists, once per
  process via `[0x496968]`): for i < 20, `[file<i>] main` (sentinel
  `NOWAYVALUEXX`) and `alt0..alt99`, each passed to `0x412689` =
  schedule-delete-at-reboot: type 1 `NUL=<path>` into `wininit.ini
  [rename]`, types 2-5 `MoveFileExA(path, NULL,
  MOVEFILE_DELAY_UNTIL_REBOOT)` (0x413941), types 6-7 `if exist .. del ..`
  lines in `%WINDIR%\tmpcpyis.bat`. Then `[0x496964] = 1` and
  `0x4129DB` calls `ExitWindowsEx`.
- The engine never reads `exeostype` and never writes the file.

Meaning: `_ISDEL` deletes the launcher's temp files after the engine
exits; if the script reboots instead, `_ISDEL` will not survive the
reboot, so the engine converts the same list into reboot-time deletes.

## 2026-11-12: `_ISDEL` agent and launcher lifetime, traced in full (steps 3-4)

Disassembled `_ISDEL.EXE` seg1 end to end and the launcher's remaining
protocol sites. Port: `src32/isdel.c` (agent + writer), `src32/mainwnd.c`
(launcher side), `src32/main.c` (lifetime).

### CORRECTION

- The earlier note "DELENABLE hold (wParam=0) active" had the polarity
  right but not the state: `_ISDEL`'s `[0x10]` is **initialized to 1**
  (data seg `01 00` at 0x10), so a fresh agent deletes at once. DELENABLE
  sets `[0x10] = wParam` and `[0x14] = now + 90 s`; a held agent
  (`[0x10] == 0`) reenables itself once the 90 s lapse.
- **Who sends DELENABLE** (never traced before): the launcher, twice.
  `sub_768` ends with `SendMessage(-1, DELENABLE, 0, 0)` at 0x0886 (hold a
  live agent while this run sets up; `sub_768` first checks the container
  holds the engine set), and the exit routine `sub_196` sends
  `SendMessage(-1, DELENABLE, 1, 0)` at 0x01D3 on every WinMain exit
  path after init.
- The in-use test `sub_636` **deletes the file itself** when it can open
  it exclusively (OF_WRITE|OF_SHARE_EXCLUSIVE, close, OF_DELETE); it
  reports "in use" if the open or the delete fails.

### `_ISDEL.EXE` seg1, complete

- WinMain 0x0010: `hPrevInstance != 0` -> return 0. GlobalAlloc three
  0x93 buffers, `%WINDIR%` + `_delis43.ini` [0x1E] / `_INS33IS._MP` [0x22]
  / `_iserr31.ini` [0x1A]. OF_DELETE marker. Registers DELDONE [0x2A],
  DELENABLE [0x26], DELEXISTS [0x28]. RegisterClass style 3, icon
  `LoadIcon(hInst, "isdelete")`, IDC_ARROW, brush 6, class `isdelete`.
  `CreateWindow("isdelete", "InstallSHIELD Delete", 0x80C00000 =
  WS_POPUP|WS_CAPTION, cx/8, cy/4, cx*3/4, cy/2)`; never shown. GetMessage
  loop. Exit 0x01FD: OF_DELETE marker, list, `_iserr31.ini`;
  `SendMessage(-1, DELDONE, 0, 0)`.
- wndproc 0x025C: WM_CREATE `SetTimer(h, 0x578, 0xBB8)` (failure ->
  PostQuitMessage); WM_QUERYENDSESSION -> 1; WM_ENDSESSION (wParam) ->
  if the list exists, `sub_4B8(i)` for i < 20, then delete marker, list,
  `_iserr31.ini`; WM_TIMER -> `sub_3DA` unless `[0x18]`; DELENABLE as
  above; DELEXISTS with lParam 0xA4D23F78 -> if `IsWindow(wParam)` and not
  `[0x12]` (quitting), `SendMessage(wParam, DELEXISTS, 0, 0x0832FBC3)`.
- `sub_3DA`: SetErrorMode(0x8001); `c:\stopthis.now` -> PostQuitMessage,
  return (error mode left set); SetErrorMode(0). Held and
  `GetTickCount() <= [0x14]` -> return; else `[0x10] = 1`. List absent ->
  quit, `[0x12] = 1`. OF_CREATE marker; `all = 1`; `sub_4B8(i, &all)` for
  i < 20 while it returns non-zero; `all` -> quit, `[0x12] = 1`; OF_DELETE
  marker.
- `sub_4B8(i, &all)`: `wsprintf("file%d")`. Only if latch `[0x2C]` is 0:
  set it; `GPPS(file<i>, "main", NOT_POSSIBLE_VALUE, ds:0x31C, 0x91)`;
  sentinel -> `[0x2C] = 0`, return 0; `[0x2E] = GPPI(file<i>,
  "exeostype", 0xEA)`, 0xEA -> 6. Then: ds:0x31C absent -> `sub_57C`,
  return 1; `sub_636(ds:0x31C, [0x2E])` in use -> `*all = 0`, return 1;
  else `sub_57C`, return 1. The latch lives across ticks.
- `sub_57C(section, path)`: SetErrorMode(0x8000); OF_DELETE path if it
  exists; for j < 100 `alt<j>` up to the sentinel, OF_DELETE if it
  exists; SetErrorMode(0).
- `sub_636(path, type)`: absent -> 0; type 6 -> `GetModuleHandle(path)
  != 0`; else as in the CORRECTION above.

### Launcher (v116 `setup.exe` seg1)

- WinMain 0x0010: `sub_1EA` (init: registers the six messages at
  0x044C-0x0491 and broadcasts `LZW_IS_CLIENT_ALIVE_SE`,
  `ISMSG16_TERMINATE`, `ISMSG32_TERMINATE` with 0, 0) -> `sub_BDE` ->
  `sub_D74` (switches) -> `sub_716` -> `sub_768` (container check +
  DELENABLE(0)) -> `[0x12E0]` via `sub_28F2` unless `[0x1312]` is 6/7 ->
  `sub_25EC` -> `sub_A12` -> message loop `sub_1A2E(1)` -> `sub_196`.
- `sub_A12`: RegisterClass `InstallShieldSetup30` (ds:0x24B; style 3,
  icon by that name, IDC_ARROW, `GetStockObject(BLACK_BRUSH)`); dialog
  via `sub_389A` unless `-s`; `CreateWindow(class, "InstallShieldSetup30"
  (ds:0x260), WS_POPUP, 0,0,0,0)` -> `[0x12EA]`, never shown;
  `SendMessage(-1, DELEXISTS, hMain, 0xA4D23F78)`.
- `sub_389A` stores its `[0x1A]` argument in `[0xDDA]`: the dialog's
  WM_DESTROY (0x3D12) quits the loop only when `-SMS` is off. With
  `-SMS`, only DELDONE (wndproc 0x0170, `[0x1A]` set) quits it.
- `sub_28F2` (shell test): `GetPrivateProfileString("Boot", "Shell",
  "ProgMan.exe", buf, 0x91, "system.ini")`; empty -> 0; `sub_295A` keeps
  the part after the last `\` or `:`; `AnsiUpper` (USER.431); contains
  `EXPLORER.EXE` -> `[0x12E0] = 1`.
- `sub_1EBC(tempdir)` (called from `sub_196C` at 0x19CA, per temp-dir
  candidate, before `sub_0B42`/`sub_1B18`): `<tempdir>\_INS33IS._MP`;
  deadline now + 10 s; while it exists, `sub_1A2E(0)` (500 ms
  PeekMessage pump; WM_QUIT -> return 0). If it existed at the start,
  `[0x131C] = !exists` -- a deleter that finished counts as alive, so
  this run starts none.
- `sub_1B18` extraction order and gates (0x1B18-0x1C7E): INSTALL.EXE
  (main), LZWSERV.EXE (alt), WUTL95I.DLL if `[0x1312]==1 || [0x12E0]`,
  BOOT32.EXE if `[0x1312]==6` and selector 2-5, BOOT16.EXE if
  `[0x1312]==7` and selector 6/7. Any failed extraction returns 0.

### Port (2026-11-12)

`setup32.exe -isdel` is the agent, started by the launcher (same gate as
0x1297) right after the engine. As in the original, the agent is live
**while the engine runs and alongside the launcher** (until the dialog
closes, or until DELDONE with `-SMS`): it is not a post-engine step. Its
ticks find the running engine in use (an image-mapped exe cannot be
opened for exclusive write) and it deletes only after the engine exits. The `[0x2C]` latch is reproduced. The
launcher writes `_delis43.ini` (sub_225A/sub_2310), extracts only the
gated engine set, runs `sub_1EBC`, sends the DELENABLE/DELEXISTS/terminate
broadcasts, and exits when the dialog closes (or on DELDONE with
`-SMS`); it no longer deletes temp files after the engine. Deviations are
in the headers of `isdel.c`, `mainwnd.c`, `main.c`.

Native harness (unelevated, `GetWindowsDirectoryA` redirected to a
scratch dir): writer layout `[file0] main/exeostype/alt0/alt1`; second
writer run takes `file1`; agent answers DELEXISTS, logs DELENABLE(0)/(1),
retries a main file held open with share-none until it is released (~8 s),
then deletes main + alts, keeps an unlisted file, removes the list and
broadcasts DELDONE, which the launcher side receives; with a leftover
`file0` the agent deletes `file1`'s alt but **not** `file1`'s main (the
latch quirk).

**Field test 2026-11-12, Rugrats (v104 engine), elevated, under Revo
logged install: works.** The launcher wrote `[file0]` with main +
`alt0` (`_INZ0432._MP`) + `alt1` (`_WUTL95.DLL`, Explorer shell read as
1 through IniFileMapping on Windows 11), started the agent, closed the
dialog on LOGOCLOSE and exited with the engine still running. The agent
received the launcher's exit DELENABLE(1) while running alongside the
engine, deleted all three temp files after the engine exited, removed
the list and broadcast DELDONE. Owner observation: this run created the
program's Start-menu shortcuts; running the extracted engine alone does
not. Cause not traced.

Second field run (13:55, Revo-logged, logging via `IS3_DEBUG=1`): clean,
nothing left in `%TEMP%` or `%WINDIR%`. Because the agent keeps
`_iserr31.ini` when logging, its disappearance shows the **engine**
deletes `_iserr31.ini` and `_isenv31.ini` on a normal exit (inferred from
the file state; the engine references both names, v104 `_iserr31.ini`
pushed at 0x404660; delete site not traced). An unlogged run at 13:44
left the engine set and `_isenv31.ini`; unexplained, not reproduced.

## 2026-11-12: MIF/SMS: the launcher only forwards switches

### CORRECTION

Earlier notes had a launcher-side `WriteMifStatus` and listed `Type`
under `[Startup]`. Neither launcher (v116 `setup.exe`, v104 Rugrats
`IS_SETUP.EXE`) writes a MIF: their data segments have no `.MIF`, no
template and no status text, and `[0x132C]` / `[0x1326]` are only
allocated (0x0300 / 0x0311), cleared (0x0381 / 0x0389), filled (INI or
command line) and appended to the switch string (0x1165 / 0x1183).
**The engine writes the MIF.**

### Launcher, v116 (v104 identical: same strings, `lstrcmpi` at 0x05BE)

`sub_01EA` (WinMain 0x0023, **before** the switch parser `sub_0D74` at
0x005E, so the command line wins):

```c
GetPrivateProfileString("Startup","AppName","", [0x130A], 0x91, ini); // 0x0581
...
GetPrivateProfileString("Mif","Type","", type, 0x91, ini);            // 0x05BB
if (lstrcmpi(type, "SMS") == 0) {                                     // 0x05E5
    [0x2A] = 1;
    GetPrivateProfileString("Mif","FileName", [0x130A] /*AppName*/,
                            [0x132C], 0x91, ini);                     // 0x0615
    GetPrivateProfileString("Mif","SerialNo","", [0x1326], 0x91, ini);// 0x0637
}
```

Data strings (ds 0x154-0x17D): `"" "Type" "Mif" "SMS" "FileName" "Mif"
"" "SerialNo" "Mif"`. Every `nSize` in `sub_01EA` is 0x91 (145).

Switch parser, `m`/`M` case 0x0F56 (dispatch 0x0E01 / 0x0E28):

```c
p = AnsiNext(p);                       // past 'm'
if (*p == '1') { [0x2E] = 1; p = AnsiNext(p); p = sub_154A([0x1326], p); }
else { [0x2A] = [0x2C] = 1;
       if (*p != ' ' && *p) p = sub_154A([0x132C], p); }
```

`sub_154A(dst, src)` copies one token: a leading `"` or `'` runs to the
matching quote (consumed), otherwise to a space or NUL.

Append in `sub_1046` (0x1148), after the extra args:

```c
if ([0x2A]) {
    if (![0x2C]) { lstrcat(cmd," -m"); if (*[0x132C]) lstrcat(cmd,[0x132C]); }
    if (![0x2E] && *[0x1326]) { lstrcat(cmd," -m1"); lstrcat(cmd,[0x1326]); }
}
```

So `[Mif] Type=SMS` gives ` -m<FileName or AppName>` (` -m` alone when
both are empty) and ` -m1<SerialNo>` when non-empty. A user `-m` / `-m1`
on SETUP.EXE's own command line is already in the forwarded user args,
so the launcher drops its own copy of that switch. A user `-m` also sets
`[0x2A]`, which lets an INI SerialNo through (only possible with
Type=SMS, since SerialNo is not read otherwise).

### Engine (v116 `INSTALL.EXE`)

`m` case 0x402245: `-m1<serial>` -> `[0x496070]` (copy 0x402925);
otherwise `[0x49DD28] = 1` (MIF on) and the name is the token, or
`status.mif` (0x4961CC) when the token is empty. The generator template
is in the engine (`_INSMIF.TMP`, `_BEGIN_INSTMIF` / `_END_INSTMIF`,
"InstallShield MIF Generator, Version 1.0"). Where and when the engine
writes the file is not traced; it is the engine's job, not the port's.

### Port

`setupini.c` reads `[Mif] Type` and gates on `lstrcmpiA(.., "SMS")`;
FileName defaults to AppName; `IS3_INI_STR` is 0x91. `main.c` parses
`-m` / `-m1` (with `sub_154A`'s quote rule for skipping the argument);
`is3_build_cmdline` appends as above. Native harness (8 cases: no
`[Mif]`, `[Startup] Type` ignored, AppName default, empty name, Type not
SMS, user `-m` with a quoted name containing ` -z`, user `/M1`, user `-m`
without SMS): all pass. The launcher path is not field-tested with an
SMS package. Rugrats has no `[Mif]` section, so its command line is
unchanged.

## 2026-11-12: `SharedErrors` -- the engine's pre-resource error texts

### CORRECTION

The `sub_24cc` row in "CORRECTION: the handoff is INI-based" pointed
`SharedErrors` (ds:0x499-0x4C9) at `_isenv31.ini`. Wrong: all four
references are in **`sub_234E`**, the `_iserr31.ini` writer.
`_isenv31.ini` holds only the raw environment block.

### Launcher: `sub_234E` (v116 `setup.exe` seg1 0x234E-0x24CB)

```c
GetWindowsDirectory(path, 0x91); sub_5A58(path, 1);  /* ensure sep  */
lstrcat(path, "_iserr31.ini");                       /* ds:0x476    */
WritePrivateProfileString("DbgAltPath", "AltPath",   /* 0x48B/0x483 */
                          far [0x12EC], path);
for id in 0x1B9C, 0x1B97, 0x1B98, 0x1BC6:            /* this order  */
    sub_0C36(id, val, 0x122);                        /* LoadString  */
    wsprintf(key, "%d", id);                         /* ds:0x496... */
    sub_25BE(val);                                   /* '\n' -> '`' */
    WritePrivateProfileString("SharedErrors", key,   /* ds:0x499... */
                              val, path);
return 1;
```

| key | `_setup.dll` STRING |
|---|---|
| 7068 (0x1B9C) | insufficient memory, Error 111 |
| 7063 (0x1B97) | no temp location, Error 101 (`%dKB` left unformatted) |
| 7064 (0x1B98) | decompress/copy failure, Error 112 |
| 7110 (0x1BC6) | "Setup Initialization Error" (caption) |

`sub_25BE` walks the string with `AnsiNext`, replacing 0x0A with 0x60
(`` ` ``), because a profile value cannot hold a newline. `sub_0C36`
loads from the resource module selected via `[0xEF4]` (the package's
`_SETUP.DLL`), so a localized `_SETUP.DLL` localizes these too. v104
`IS_SETUP.EXE` carries the same `SharedErrors` string (not traced
further).

### Engine: reader at v116 0x404E38 (v104 0x404CF3)

`GetWindowsDirectoryA` + `_iserr31.ini`; if the file is absent
(0x417C3C) return 0. Read `[DbgAltPath] AltPath` into `[0x49DC60]`
(0x105). Then each value into a `LocalAlloc(0x42, 0x20A)` buffer,
`GetPrivateProfileStringA("SharedErrors", "%d", "", buf, 0x20A)` and
0x4050E5 turns `` ` `` back into `\n` (`CharNextA` walk):

| id | global | used by `0x4032CF` (error box) |
|---|---|---|
| 7068 | `[0x496060]` | message for 0x1B9C |
| 7110 | `[0x49605C]` | caption for all three |
| 7063 | `[0x496068]` | `wsprintfA(msg, text, KB)` for 0x1B97 |
| 7064 | `[0x496064]` | message for 0x1B98 |

7068 and 7110 are read even when the engine's heap could not be created
(`[0x496058] == -1`, caller 0x404B59, which then shows 7068); 7063 and
7064 only when it could (caller 0x404B9C). Finally 0x4165B9 ->
0x4430D7 = **`DeleteFileA(_iserr31.ini)`**. This settles the earlier
inference that the engine deletes `_iserr31.ini` on a normal start.
Without the file, 0x4027C5 fills the globals with `"InstallError
(IUO)"`, `"low memory (IUO)"`, `"not enough space (IUO)"`, `"BOOT process
error (IUO)"`.

So these are the engine's texts for failures before it has loaded
`_ISRES.DLL`; the launcher supplies them from its `_SETUP.DLL`.

### Port

`handoff.c` `is3_write_err_ini` now writes the four keys in the
original's order, texts from `is3err.c` (the built-in copy of
`_SETUP.DLL`'s table; the package's 16-bit DLL is never loaded, the
existing deviation), truncated at 0x122, newlines -> `` ` `` via
`CharNextA`, then a profile flush. While checking the texts against the
raw `_setup.dll` bytes, three port strings were found to differ and are
fixed: 7061 and 7066 lacked the space before `\n\n`, and 7068 was
reworded ("Setup is unable to run because there is not enough
memory...") instead of "Insufficient memory available to run Setup...".
Native harness (`GetWindowsDirectoryA` redirected to a scratch dir,
read back with the engine's 0x20A buffer and `` ` `` -> `\n`): AltPath
and all four texts round-trip exactly, 5/5; 7068 is 142 chars, matching
its NE length prefix 0x8E. Not field-tested (no observable change on a
successful install: the engine deletes the file at start).

## 2026-11-12: the bootstrap dialog's progress gauge (ISBarCls), traced and ported

### CORRECTION

`statusdlg.c` said `LOGO_MSG_LOGOSTATUS_30` was a no-op because "gauge
7301 / ISBarCls 7201 do not exist in DIALOG 7500". Both are created at
run time at `WM_INITDIALOG`. (7201 is the animated `LgoBitmapCls` icon;
7301 is the `ISBarCls` gauge.)

### Creation: `sub_3DC4` (from dlgproc 0x3BD6, `WM_INITDIALOG`)

`[0x133C]` is only ever written 0 (0x0014), so the `sub_4BA2` branch is
always taken (control 101 text handling), then:

- Icon: `GetDlgItem(7001)` rect -> `CreateWindow("LgoBitmapCls",
  "LgoBitmapWin", WS_CHILD, x, y, SM_CXICON, SM_CYICON, hDlg, 7201)` if
  `sub_4250` loaded at least one icon (ids 7001.. while `LoadIcon`
  succeeds; `_setup.dll` has 7001 and 7002). 7001 is hidden and the new
  window shown. `sub_42E0` advances the frame on progress messages once
  more than 90 ms (0x5A) have passed. **Ported 2026-11-15**, see "the animated icon" below.
- Gauge (0x3EB6): `GetDlgItem(7250)` (`SS_BLACKFRAME`, 0x50000007) rect
  -> `CreateWindow("ISBarCls", "LgoStatusWin", WS_CHILD, x, y, w, h,
  hDlg, 7301)`; `WM_SETFONT(WM_GETFONT(7250), 0)`; 0x495 lParam 1 (text
  on); 0x493 lParam `0x00800000` (navy); 0x494 lParam `0x00FFFFFF`
  (white); hide 7250, show and update the gauge.

`sub_6046` registers `ISBarCls` (ds:0x0F1E) once (`[0xF1C]`,
`GetClassInfo` first), called by `sub_389A` at 0x392E before
`CreateDialogParam`: style 3, wndproc 0x60FC, cbWndExtra 0x14, IDC_ARROW,
no icon, no background brush.

### `ISBarCls` window proc 0x60FC

Window words: 0 text flag, 4 bar color, 8 percent, 0xC font, 0x10 text
color. `WM_CREATE` sets 0 / navy / 0 / 0 / white.

| msg | action |
|---|---|
| `WM_PAINT` | `paint(h, dc, edge=1, old=10000)` then DefWindowProc |
| 0x491 | percent = wParam clamped 0..100 (signed 16-bit); if changed, store and `paint(h, GetDC, edge=0, old)`; return 0 |
| 0x492 | return percent |
| 0x493 / 0x494 / 0x495 | store lParam at 4 / 0x10 / 0; `InvalidateRect(h, NULL, TRUE)` |
| `WM_SETFONT` | store at 0xC; invalidate if lParam |
| `WM_GETFONT` | return word 0xC |

`paint` (0x62A4): `GetClientRect`; if edge, 0x63AA draws a 2-pixel
sunken edge with four pens (top/left: `COLOR_BTNSHADOW` outside, black
inside; bottom/right: white outside, `COLOR_BTNFACE` inside; the
outermost white lines fall one pixel outside the client area);
`InflateRect(-2,-2)`; bold copy of the font (`GetObject`, lfWeight 700,
`CreateFontIndirect`) inside SaveDC/RestoreDC; then the fill 0x6598:

```c
split = left + (right-left)*pct/100;            /* long math */
if (pct)       FillRect([left,split), brush(bar color));
if (pct!=100 && old > pct)
               FillRect([split,right), brush(0x00FFFFFF));  /* hard-coded */
if (flag) {
    fmt = LoadString(11146, 0x32) or ds:0x0F27 "%d %%";
    wsprintf(txt, fmt, pct); GetTextExtentPoint -> cx, cy;
    x = left + (w-cx)/2; y = top + (h-cy)/2;
    SetTextColor(text); SetBkColor(bar);
    ExtTextOut(x, y, ETO_OPAQUE|ETO_CLIPPED, &barpart, txt);
    SetTextColor(bar);  SetBkColor(text);
    ExtTextOut(x, y, ETO_OPAQUE|ETO_CLIPPED, &rest, txt);
}
```

### Feeding it

- **Total** `sub_3A62` -> `[0xDE4]`, set once by `sub_25EC` (0x008D):
  `2 * size(support library)` (`sub_26D0` chain + `sub_27DA` findfirst
  size) `+` the second result of `sub_3032`, the sum of every container
  member's **compressed** size (`+0x2B4`; `+0x2B0` offset, `+0x2B8`
  usize, whose sum is the free-space requirement). `sub_25EC` also looks
  up `UNINST.EXE` / `UNINST16.EXE` sizes into a local that is never
  read.
- **Launcher steps**: `sub_768` opens the container (`sub_2C26`) with
  far callback 0x1E44. The callback pumps (`sub_1A2E(0)`; -1 aborts),
  turns the decompressor's cumulative count (bytes, reset per member)
  into a delta and calls `sub_3A86(delta)` -> `sub_42E0(hDlg, 0, delta)`.
- **Engine steps**: dlgproc routes `LOGO_MSG_LOGOSTATUS_30` to
  `sub_42E0(hDlg, wParam, lParam)`. Both engines broadcast it with
  `SendMessageA(HWND_BROADCAST, msg, 0, delta)` (v116 0x40439A from a
  decompression callback, 0x402FA6 a computed share, 0x401715 a final
  1000000).
- `sub_42E0`: only if gauge 7301 exists: `[0xDE8] += delta`; if total,
  `pct = (WORD)(done*100/total)` (long signed `0x7028`/`0x7066`); send
  0x491. Quirk kept: with a total under ~1 MB, `done*100/total` can
  exceed 32767 after the final 1000000 and the gauge, reading wParam as
  signed, shows 0 %. Real packages (Rugrats: 969196) end at 100 %.

### Port

`src32/gauge.c` is `ISBarCls` line for line (MoveToEx,
GetTextExtentPoint32A, window longs at the same offsets; the unused
`GetTextMetrics` is dropped). `statusdlg.c` registers it before the
dialog, creates it over 7250 at `WM_INITDIALOG`, routes LOGOSTATUS, and
exposes `is3_status_set_total` / `is3_status_step` (`sub_3A62` /
`sub_3A86`). `main.c` sets the total after the library check and credits
each extracted member's compressed size (deviation: per member, not per
decompressor chunk). The port's invented "Initializing..." / "Starting
setup..." / per-member "%d %%" status text is gone; `launcher.rc` 7250
is `SS_BLACKFRAME` again.

Native harness (real Windows 11, dialog on screen, pixels read back):
gauge exactly covers 7250, 7250 hidden; edge colors (btnshadow, black,
white, btnface) and fill colors at 0/25/50/99/100 %; Rugrats sequence
30 -> 31 -> 33 % from the three launcher members, 64 % after an engine
delta of 300000, 100 % after 1000000; the small-total quirk gives 0 %.
The frame's `WM_GETFONT` returns NULL on Windows 11, so the text uses
the DC's default (bold system) font, as the same call would give the
original. Not field-tested in a full Rugrats run.

## 2026-11-12: DIALOG 7500 text, `%P` = `[Startup] AppName`, and the 16-bit layout

### `sub_4BA2` (from `sub_3DC4`, `WM_INITDIALOG`)

```c
t = GetDlgItem(hDlg, 101); if (!t) return 1;
GetWindowText(t, buf, 0x200);
for (p = buf; *p; p = AnsiNext(p))          /* first %P / %p only      */
    if (*p == '%' && (*++p == 'P' || *p == 'p')) { *p = 's'; found = 1; break; }
if (!found) return 1;
if (block[0xA]) lstrcat(block + 0xA, " ");  /* ds:0x0EE6                */
wsprintf(out, buf, block + 0xA);            /* out 0x200                */
SetWindowText(t, out);
```

(After a `%` not followed by P/p the scan resumes from the character
after the `%`.) `block` is the dialog's parameter block allocated by
`sub_389A` (0x9E bytes); 0x38D6 `lstrcpy(block + 0xA, far [0x130A])`, and
`[0x130A]` is `[Startup] AppName` (0x059E, buffer 0x91, default empty).
Both `_setup.dll` copies seen start control 101 with `%P`
(`"%PSetup is preparing the InstallShield(r) Wizard ... Please wait. "`).
Field: Rugrats (`AppName=Brøderbund Software`) shows "Brøderbund
Software Setup is preparing ...".

### Package `_SETUP.DLL` copies differ

Rugrats' `_SETUP.DLL` (1996-08-26, same size 6128) is not the repo's:
"InstallShield®" (0xAE) instead of "(r)", control 101 at 38,11,157,30
(repo 39,9,150,33), icon at 8,12,18,20. The original takes DIALOG 7500
from the package's copy. ~~Owner decision 2026-11-12: the port keeps the
built-in (repo `_setup.dll`) template~~ **Superseded the same day (owner:
"stay faithful"): the port reads DIALOG 7500, icon 7001 and STRING 7111
from the package's `_SETUP.DLL` (`setupres.c` + `ne2pe.c`).**

### Resource lookup order: `_SETUP.DLL`, then `SETUP.EXE` (traced 2026-11-12)

`sub_4F90` / `sub_4FC4` (module / name for a resource) call `sub_5158`.
With DS:0EF0 = 1 (every real package, see the language-branch section)
and DS:0EF2 = 0, `sub_525E` tries the module at `[0x131E]` (the second
name, always "", so 0), then `[0x1342]` (`_SETUP.DLL`), each with
`FindResource`; otherwise it uses `[0xEF4]`, which `sub_4D5A` (0x4D6D)
sets from its argument `[0x132A]`, the launcher's own instance.
`sub_4250` loads icons 7001.. (up to 20, while `LoadIcon` succeeds)
through this. Copies that name their icon groups `SETUP_ICON1` /
`SETUP_ICON2` (the repo's, NICKTOONS') have no 7001, so the icon shown
is `SETUP.EXE`'s own GROUP_ICON 7001; Full Tilt's copy has 7001 + 7002.

### `%s` in control 101: dead in v116, live in Launcher SE v2.1

`sub_3DC4` takes `sub_3FAE` instead of `sub_4BA2` when `[0x133C]` is
set (never). `sub_3FAE` builds "InstallShield®" (bytes stored minus 2,
0x3FC2..0x4002), checks control 101 is a `static`, `wsprintf`s its text
with that string and `SetWindowText`s it when it changed. The 1995
"InstallSHIELD Launcher SE v2.1" (`RDL1_Port\INST_32\SETUP_32.EXE`,
0x3760) has the same routine live, with "InstallShield" (no ®). Its
`_SETUP.DLL` copies say `"Setup is preparing the %s Wizard ..."` (Full
Tilt, RDL1). Under v116 that `%s` stays literal.

Port (2026-11-13, owner field report on Full Tilt): `statusdlg.c`
`fill_product_name` does SE v2.1's fill when there is no `%P`: a
control-101 text whose only `%` directive is a single `%s` gets
"InstallShield" (SE v2.1's string, no ®). `sub_3FAE` itself wsprintfs
any text; the port refuses texts with other directives so a stray `%`
cannot read a missing argument. Let's Start's `_SETUP.DLL` is the same
`%s` copy.

### Layout units of the 16-bit dialog (OTVDM reference)

Owner screenshots of the original under OTVDM (Marble Blast package,
repo `_setup.dll`): window 353x137, gauge frame at x 70..325 (256 px),
same glyphs as Win32. Win32 lays the same template out at 303x136,
frame 219 px. Every measurement fits: horizontal unit = System font
`tmAveCharWidth` (7 at 96 dpi), vertical unit = dialog font `tmHeight`
(13); Win32 uses the dialog font's alphabet average (6.21 -> 6) for the
horizontal unit. Empirical; not traced in Win16 USER.

### Gauge font

The original's gauge text ("72 %") is pixel-identical to `SYSTEM_FONT`
(16 px, digits 10 px), not a bold dialog font: in the original, too,
`WM_GETFONT` on the `SS_BLACKFRAME` 7250 returns NULL, so `paint` makes
no bold copy and draws in the DC's default font.

### Port

`statusdlg.c`: `apply_publisher` (= `sub_4BA2`, AppName passed through
`is3_status_show`), `win16_layout` (re-lays-out the dialog and controls
from the template's DLUs with the 16-bit units, before centering). The
template text is `%P...wait. ` as in the original. Pixel diff against the
owner's OTVDM screenshot: identical client area except the bottom window
border (Windows 11 frame vs OTVDM's) and 3 stray pixels.

## 2026-11-12: script OS checks and `DSETUP.DLL` (Full Tilt! Pinball, v3.00.061)

Field sample: Full Tilt! Pinball (Maxis, 1996), `C:\Ports\FULL_TILT_port\WIN95`,
engine v3.00.061 (`_INST32I.EX_` install.exe, PE timestamp `0x301F2906`).
Owner report: the port, and the original under OTVDM, both stop at the
script's own refusal ("Setup detected that your operating system is not
capable of running Full Tilt!"). Running the port with the Windows 95
compatibility layer gets past it but then fails "DirectX Setup Failed! /
Bad Windows Version".

### Where the engine asks for the version (v061)

`GetVersion` is the only static version import (IAT `0x495674`);
`GetVersionExA` is fetched with `GetProcAddress("Kernel32")` at
`0x404993`. Call sites by return address (all from the disassembly;
the font and minor-version ones were not hit in the live runs):

| return | function | role |
|---|---|---|
| `0x461CB3` | CRT start-up | `_osver` / `_winmajor` globals |
| `0x404025` | `0x403FF0` init | `0x48B724` = major >= 4 (new shell); major 3: Win32s vs NT 3.x flags `0x48B6F0` / `0x48B778` |
| `0x40494E` | `0x40492A` | returns 1 only for high bit set and major < 4 (Win32s), with major/minor from `GetVersionExA`; called by `0x4012FF` |
| `0x410CC3` | `0x410BEF` | engine-internal |
| `0x4682B8` | font choice | minor 0 -> "Helv", else "Arial" |
| `0x47C44B` | `0x47C43C` | `GetSystemInfo` WINMAJOR case: "%d.%d" string, returns major |
| `0x47C4A2` | `0x47C493` | sibling case (minor) |

The script interpreter calls builtins indirectly at `0x46B120`
(`push [ebp+0Ch] / mov eax,[ebp+8] / push [eax+8] / call [ebp-0Ch]`,
bytes `FF 75 0C 8B 45 08 FF 70 08 FF 55 F4`); the same 12 bytes occur 3
times in every engine checked: v061 returns `0x46AFE7 / 0x46B002 /
0x46B123`, repo sample `0x420F93 / 0x420FAE / 0x4210DB`, Rugrats v104
`0x420755 / 0x420770 / 0x42089D`. A version call whose caller-frame chain
reaches one of these return addresses within a few frames is a script
query. Full Tilt makes two: `0x40494E` via the Win32s builtin `0x47D0C2`
(`0x401315` -> `0x47D0C7` -> `0x46B123`) and WINMAJOR (`0x47C44B` ->
`0x47B2C3` -> `0x46B123`). Live tests with only those two answered:
**NT 4.0 (`0x05650004`) passes the check** (Windows 11 without a manifest
reports 6.2). Rugrats v104 makes three: `0x40500D` twice and
`GetVersionExA` at `0x457537`.

### `DSETUP.DLL` (DirectX 1, 1995-09-26)

Exports `DirectXDeviceDriverSetup` (`ret 14h`), `DirectXSetup`
(`ret 0Ch`), `DllMain`, `thk3216_ThunkData32`. `DirectXSetup` at
`0x10002970`: `GetVersionExA`; platform 2 (NT) -> its own message
(string `0x2329`) and `-1` (`DSETUPERR_BADWINDOWSVERSION`); 4.0 below
build 950 -> `0x232A`; then it needs the Win95 platform and thunks to
16-bit `DSETUP16.DLL`. It imports `SMapLS_IP_EBP_*`, `SUnMapLS_IP_EBP_*`
and `ThunkConnect32` from kernel32, which Windows 11's SysWOW64
kernel32 does not export, so **`LoadLibrary` fails outright** and the
script says "Couldn't find ...\dsetup.dll!!". The script loads it from
the engine's temp support dir (`_ISTMPn.DIR\DSETUP.DLL`) and calls
`DirectXSetup(hwnd, path, 2)`. No version lie can make it work on NT.

### Port (owner decisions 2026-11-12)

`x86redir.c` (`is3x86.dll`), now injected by `setup32.exe` on every
Windows: the version lie applies only to script queries (owner: "intercept
if the underlying script runs a version check; NT also passes, as with any
NT-based Windows"), answering NT 4.0 with the platform still NT; and
`LoadLibrary("dsetup.dll")` returns `is3x86.dll` itself, whose
`DirectXSetup`/`DirectXSetupA` return 0 (success) and
`DirectXSetupGetVersion` reports 4.09.00.0904. Live test (unelevated
scratch copy, `__COMPAT_LAYER=RunAsInvoker` on the test process only):
Full Tilt reaches Welcome and "Choose Installation Option"; Rugrats
reaches Welcome. Not tested elevated or to a completed install.

### Shortcuts: v3.00.061's "major == 4" new-shell test (2026-11-12)

Field report: Full Tilt installs, but `Start Menu\Programs\Maxis` (per
user, Roaming) is created empty. Cause, `0x40401F` (start-up, function
`0x403FF0`):

```
call [GetVersion] ; mov [ebp-4],eax ; mov [ebp-8],ax
movzx eax, byte [ebp-8] ; cmp eax,4 ; jne 0x40404B   ; major == 4 only
mov [0x48B724],1                                     ; "new shell"
```

`0x48B724` picks the shortcut back end in `0x44746C` (called from WinMain
`0x4015A9`): set -> `<engine dir>\_WUTL95.DLL` (`FindFirstFile` check
`0x406B4B`, `LoadLibrary`, `Wgrp95*` pointers into `0x48B698`...);
clear -> the Program Manager DDE table (`0x447620`: `0x45AA78`
CreateGroup, `0x45AB3A` AddItem, ...). Windows 11 reports 6.2, so the
engine used DDE: Explorer still executes `[CreateGroup(Maxis)]` (the
empty per-user folder) but not `[AddItem(...)]`. The v3.00.104 and sample
engines lack this byte sequence (they do not have the bug). `_WUTL95.DLL`
(v061) creates links with `CoCreateInstance(CLSID_ShellLink,
IID_IShellLinkA)`, `SetPath`, `IPersistFile::Save`; it has no registry
imports and does its file and registry work through engine callbacks
handed over in `Wgrp95Setup(struct)` (`0x44947D`).

Port: `is3x86.dll` finds the call by its bytes (`FF 15 ...` followed by
`89 45 FC 8B 45 FC 66 89 45 F8 0F B6 45 F8 83 F8 04 0F 85`) and answers
NT 4.0 there too. Verified with a full unelevated Full Tilt install from a
scratch copy: `_WUTL95.DLL` loads and all four `.lnk` files are saved
(HRESULT 0). Side effect of that test: it rewrote the owner's
`HKCU\Software\Cinematronics\Pinball` paths to the scratch copy; they were
restored to the real install's paths (high-score slots reset to the
script's defaults).

## 2026-11-12: how the engines install `uninst.exe` (HANDOFF item 9 trace)

Engines unpacked with `src32/is3unpack.exe` from Full Tilt
(`C:\Ports\FULL_TILT_port\WIN95\_INST32I.EX_`, v3.00.061, `install.exe`
617984 B) and Rugrats (`C:\RAG\SETUP\_INST32I.EX_`, v3.00.104,
`INSTALL.EXE` 678400 B); disassembled with w64devkit `objdump` (REA has no
backend configured here). Addresses are VAs in those images.

**One routine, called twice at engine start-up** (before the script runs,
so the injected DLL's hooks are already live):

| | v061 | v104 |
|---|---|---|
| routine | 0x403A03 | 0x403F1E |
| call sites | 0x401505, 0x401564 | 0x40158A (arg 1), 0x40164D (arg 0) |
| source dir (arg != 0 / == 0) | `[0x48B770]` / `[0x48B6D0]` | `[0x49E258]` / `[0x49E1E8]` |
| exists test | 0x406B4B: `FindFirstFileA` | 0x417AFC: `FindFirstFileA` |
| version read | 0x40677B -> 0x435C92 | 0x41772C -> 0x44B32C |
| copy | 0x406EA8: `OpenFile`, `_lread`/`_lwrite`, `SetFileTime` | 0x417E6B: `CreateFileA`, `ReadFile`/`WriteFile`, `SetFileTime` |
| on copy failure | returns 0 | "Failed to move uninstaller. May be in use." (0x4015A0 / 0x40166D) |

Logic (both): `src = <source dir>\uninst.exe`; absent -> skip.
`dst = %WINDIR%\uninst.exe` (v104: `%WINDIR%\unin%.4x.exe` when
0x405134 reports a source language other than 0x409; v104 keeps the
chosen `dst` in `[0x49E180]` for the uninstall entry). If `dst` exists
and **both** versions read, keep `dst` when `src < dst` (MS dword, then
LS dword); otherwise copy. So: equal versions copy, and an unreadable
version on either side copies. v104 also clears read-only (0x80) on
`dst` first and restores its attributes afterwards.

Version read = `GetFileVersionInfoSizeA` / `GetFileVersionInfoA` /
`VerQueryValueA("\")` on the path (VERSION.dll calls go through jmp
thunks at v061 0x467F32/2C/26, v104 0x4081CC/C6/C0, so the engine IAT is
what to patch). Only when there is no version resource does it open the
file (v061 `OpenFile`, v104 `CreateFileA`) to tell -8 "no version" from
-2 "missing".

Other `uninst.exe` uses:
- v061 0x46BEEB: builds `UninstallString = %WINDIR%\uninst.exe -f<log>`.
- v061 0x42C4F8 (v104 has the same `" -a -f"` string): if
  `<[0x48B7B4]>\uninst.exe` exists and a log path is set, it builds
  `uninst.exe -a -f<log>`, the rollback that runs the **installed**
  uninstaller when setup is aborted. After substitution IS5 gets `-a`;
  whether IS5 accepts `-a` is unverified.

Consequences for the substitution:
- Redirecting reads of `<source dir>\uninst.exe` to IS5 takes four
  calls: `FindFirstFileA`, `GetFileVersionInfoSizeA`,
  `GetFileVersionInfoA`, and the copy's open (v061 `OpenFile` read mode,
  v104 `CreateFileA` read access). The `%WINDIR%` destination must
  **not** be redirected, so its real version is compared.
- IS5 is 5.51.138.0, newer than any IS3 `uninst.exe`, so it always
  replaces. Once `%WINDIR%\uninst.exe` is IS5, later IS3 installs
  keep it even without the hook, because their own copy is older.
- IS5's language is 0x409, so v104 names it `uninst.exe` even for a
  localized package that would otherwise install `unin%.4x.exe`.

Retrace 2026-11-12 (writing the hooks):
- Strings: 0x4901BC/C8/D4 are all `uninst.exe` (dst leaf, src leaf for
  arg != 0 and == 0); 0x4901E0 is `NOCTL3D.TXT` (next routine).
- v061 copy 0x406EA8(src, dst, ...): `0x43599B(src, 2)` -> `OpenFile`
  style 0 (OF_READ); `0x43599B(dst, 1)` -> 0x1000 (OF_CREATE). After the
  copy, 0x407153(src, dst) reads src's time with `FindFirstFileA`, then
  `OpenFile(dst, OF_WRITE)` + `SetFileTime`.
- v104 copy 0x417E6B: `0x44AE4C(src, 2)` -> `CreateFileA` GENERIC_READ,
  FILE_SHARE_READ, OPEN_EXISTING; `(dst, 1)` -> GENERIC_READ|WRITE,
  CREATE_ALWAYS; 0x41815B -> 0x416F86 reads src's time through
  `0x44AE4C(src, 2)` again (`CreateFileA`, `GetFileTime`).
- v061 rollback 0x42C4F8 builds `<[0x48B7B4]>\uninst.exe`; [0x48B7B4] is
  filled by `GetWindowsDirectoryA` at 0x4039E3, so it is the installed
  copy, never the source.
- The exists test (0x406B4B) uses only the handle, not `cFileName`.

## 2026-11-17: Error 432, "unInstallShield is in use" (engine, not launcher)

STRING 11147 in the engine's `_isres.dll` (`_sys1` copy): "Setup has
detected that unInstallShield is in use.  Please close unInstallShield and
restart setup.  Error 432." (an earlier answer that no IS3 binary has it
searched the launcher, `_setup.dll` and the engines, not `_isres.dll`).
Repo engine (`re/extracted/INSTALL.EXE`) 0x404120..0x40419F, in the
start-up uninstaller step: `GetWindowsDirectoryA` + `\` + the
uninstaller's leaf, kept in `[0x49DC94]` (the installed path the
UninstallString uses); `0x417C3C` exists? -> `0x417CC3` in use? ->
`push 0x2B8B` (11147) to the error routine `0x4032CF`, return 0 (setup
ends). So the engine refuses to go on while `%WINDIR%\uninst.exe` is in
use, before copying over it. Engines that push 11147 (14 unpacked): the
repo's, WorldNet, Acrobat 4.0, Arthur, Incoming, EAW, DINO3D4 and others;
not Rugrats / NICKOMATIC 3.00.104 (they report "Failed to move
uninstaller. May be in use." when the copy itself fails), Nicktoons, RDL1
3.00.078, the SC2K demo. Port: the test reads the real `%WINDIR%` file
(the uninstaller hooks redirect only source reads outside `%WINDIR%`), so
each engine keeps its own behavior. STRING 11624 "A version of %s is
currently in use." is pushed by no engine (script-level text); the
read-only prompt is DIALOG 10400 "Read Only File Detected" (Yes / No /
Cancel, "Don't display this message again").

## 2026-11-12: the background bitmap (`SETUP.BMP` / `SETUP16.BMP`), traced

v116 `setup.exe` seg1. Strings: ds:0x0E85 `setup16.bmp`, 0x0E91
`setup.bmp`, 0x0E9B `setup.bmp`, 0x0EA5 `setup16.bmp`, 0x0EB1
`Shell_TrayWnd`, 0x0EBF `LgoBitmapWin`, 0x0ECC / 0x0ED9 `LgoBitmapCls`.
(The stock `dis.py` import annotations follow the relocation chains and
name the wrong API at many sites; the calls below were relabeled from
`xref.py`'s site map, `site = lcall address + 1`.)

### Where: `sub_389A`, before the dialog

`sub_A12` 0x0A98 copies `[0x12F6]` (the launcher's own directory:
`GetModuleFileName` 0x03B6 -> directory part 0x03D8 -> `[0x1338]` ->
`[0x12F6]` 0x03FA) to a local and calls `sub_389A` (skipped with `-s`,
`[0x18]`) with, in Pascal order: hInstance, `[0x40]`, **`[0x24]`**,
`[0x1A]` (-SMS), the directory, `[0x130A]` AppName, the dlgproc-instance
out pointer. `[0x24]` is `[Startup] EnableStatusDlg` (default 1; 0x0525
clears it when the value starts with `N`/`n`).

```c
[0xDD2] = (EnableStatusDlg != 0);              /* bit 0: dialog visible   */
sub_6046(); sub_483E();                        /* ISBarCls, LgoBitmapCls  */
if (sub_4458(dir, &bm /* {hbm, hpal, w, h} */, &[0xDDE]) == 0 && bm.hbm)
    [0xDD2] |= 2;                              /* bit 1: bitmap           */
if (![0xDD2]) return 0;                        /* neither: no dialog      */
hDlg = CreateDialogParam(_setup.dll, 7500, NULL, proc, block);
[0xDE2] = hDlg;
if ([0xDD2] & 2) sub_475C(&bm);                /* bitmap window           */
sub_3AB8(hDlg);                                /* placement               */
sub_3B4E(hDlg);                                /* deadlines, SetTimer     */
sub_3AEC(hDlg);                                /* show                    */
return hDlg;                                   /* -> [0x12F0]             */
```

So with `EnableStatusDlg=N` and a bitmap present, DIALOG 7500 is still
created, hidden: `[0x12F0]` is set, the engine gets `-cx`, and the
bitmap stays up until `LOGO_MSG_LOGOCLOSE_30` as the dialog would.
`-s` suppresses both.

### Which file: `sub_4458(dir, out, &lowcolor)`

```c
dc = GetDC(NULL);
bits = GetDeviceCaps(dc, BITSPIXEL); planes = GetDeviceCaps(dc, PLANES);
*lowcolor = (planes * bits <= 4);             /* 16 colors or fewer */
ReleaseDC(NULL, dc);
if ([0x133C]) return -2;                       /* always 0 */
order = *lowcolor ? {"setup16.bmp", "setup.bmp"}
                   : {"setup.bmp", "setup16.bmp"};
for each name: path = sub_5C26(dir, name);     /* dir + "\" + name */
               if (sub_589A(path))             /* OpenFile OF_EXIST */
                   return sub_5586(path, out);
return -2;
```

There is no 16- vs 32-bit platform test: only the display depth decides
the order, and the other file is taken if the preferred one is absent.
Only the first existing file is tried; if it fails to load, the other is
not. The names are lower case; the file system is case-insensitive.

### Loading: `sub_5586(path, out)` (far, Pascal)

1. `OpenFile(path, &of, OF_READ)`; error -> -2.
2. size = `sub_71BC` (file length); `GlobalAlloc(GHND, size + 10)`
   (fail: -1); `_hread` the whole file (KERNEL.349); `_lclose`.
3. Not `BM` -> -8. `bih = buf + 14`. `biCompression` (dword) != 0 ->
   -16: **RLE bitmaps are refused**.
4. `out->w = biWidth`, `out->h = biHeight`, `out->hpal = 0`.
5. Color-table size from `biBitCount` alone: 1 -> 8, 4 -> 0x40,
   8 -> 0x400, 24 -> 0, anything else (16, 32) -> -8. **`biClrUsed` is
   ignored**: bits = `bih + biSize + table`.
6. `palettized = (GetDeviceCaps(screen, BITSPIXEL) == 8)`.
7. If 8 bpp and palettized: `hpal = sub_57A0(bih)`, stored in `out`;
   `SelectPalette(screen, hpal, FALSE)` + `RealizePalette`.
8. `out->hbm = CreateDIBitmap(screen, bih, CBM_INIT, bits, bih,
   DIB_RGB_COLORS)`; reselect the old palette if one was selected;
   free; return 0 (also when `CreateDIBitmap` failed -- the caller then
   sees `hbm == 0`).

`sub_57A0` (palette): `GlobalAlloc(GHND, 0x418)` LOGPALETTE, version
0x300, 256 entries. Entries 10..245 = bitmap colors 0..235 (read at
`bih + 0x28`, i.e. assuming a 40-byte header), flags `PC_NOCOLLAPSE`
(4); entries 0..9 and 246..255 = `GetSystemPaletteEntries(screen, 0,
10)` and `(246, 10)` (GDI.375). `CreatePalette`.

### The window: `sub_483E` (class) and `sub_475C` (create)

Class `LgoBitmapCls` (ds:0x0ED9), registered unconditionally at 0x3931
(GetClassInfo first, USER.404): style 3 (`CS_HREDRAW|CS_VREDRAW`),
wndproc 0x48C0 (`LOGOBWNDPROC`), cbClsExtra 4, cbWndExtra 4, IDC_ARROW,
**no icon, no background brush**. The same class serves the dialog's
animated icon (7201).

`sub_475C`: a 0x9E-byte block shared with the icon animation: +0
current handle (hbm), +2 kind (1 = bitmap, 0 = icon), +4 hpal, +6 count
(1), +8 index (0), +0x6E handle array ([0] = hbm). `GetObject(hbm)` for
the size, then

```c
x = (GetSystemMetrics(SM_CXSCREEN) - bmWidth)  / 2;   /* signed, toward 0 */
y = (GetSystemMetrics(SM_CYSCREEN) - bmHeight) / 2;
h = CreateWindow("LgoBitmapCls", "LgoBitmapWin",
                 WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, /* 0x86000000 */
                 x, y, bmWidth, bmHeight, NULL, NULL, hInst, block);
if (!h) { [0xDD2] ^= 2; return 0; }
SetWindowLong(h, 0, block); [0xDE0] = h;
```

No border, no caption, no owner, not topmost, not shown here.

### Window proc 0x48C0

| msg | action |
|---|---|
| `WM_PAINT` | BeginPaint; `sub_4A0E(h, ps.hdc, hbm, hpal, kind)`; EndPaint; 0 |
| `WM_DESTROY` | `sub_4AB6(h)`: DeleteObject every handle (DestroyIcon for kind 0), DeleteObject hpal, SetWindowLong(h,0,0); 0 |
| `WM_KEYUP` VK_ESCAPE | `PostMessage([0xDE2], WM_COMMAND, IDCANCEL, 0)`, then DefWindowProc |
| `WM_QUERYNEWPALETTE` | if hpal: GetDC; `SelectPalette(dc, hpal, FALSE)`; n = RealizePalette; ReleaseDC; if n, repaint through a fresh GetDC; return 0 (the old palette is never reselected) |
| `WM_PALETTECHANGED` | wParam == h -> 0; else as `WM_QUERYNEWPALETTE` |
| other | DefWindowProc (so `WM_ERASEBKGND` erases nothing: no brush) |

`sub_4A0E` (bitmap kind): if hpal, select (FALSE) + realize; memory DC,
`BitBlt(dc, 0, 0, bmWidth, bmHeight, mem, 0, 0, SRCCOPY)`, DeleteDC,
reselect the old palette. (Icon kind: `DrawIcon(dc, 0, 0, h)`.)

### Placement: `sub_3AB8(hDlg)`, before anything is shown

```c
if ([0xDD2] & 2) {                     /* bitmap */
    sub_4554([0xDE0]);                 /* center the bitmap window */
    if ([0xDD2] & 1) sub_45A6(hDlg);   /* dialog -> bottom right   */
} else if ([0xDD2] & 1)
    sub_4554(hDlg);                    /* plain center             */
```

`sub_4554` (center): `GetWindowRect`; `x = (SM_CXSCREEN - (right -
left)) / 2`, `y` likewise (signed, toward 0); `SetWindowPos(h, 0, x, y,
0, 0, SWP_NOSIZE|SWP_NOZORDER)`.

`sub_45A6` (bottom right):

```c
GetWindowRect(hDlg, &r); w = r.right - r.left; h = r.bottom - r.top;
SetRect(&s, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
div = 30;
if ([0x134A] == 1 /* Win95 */ || [0x12E0] /* shell is EXPLORER.EXE */) {
    tray = FindWindow("Shell_TrayWnd", NULL);
    if (IsWindow(tray)) {
        div = 70;
        GetWindowRect(tray, &t);
        IntersectRect(&i, &t, &s);
        tmp = s; SubtractRect(&s, &tmp, &i);  /* screen minus the taskbar */
    }
}
sw = s.right - s.left; sh = s.bottom - s.top;
x = sw - sw / div - w + s.left;
y = sh - sh / div - h + s.top;
SetWindowPos(hDlg, 0, x, y, 0, 0, SWP_NOSIZE|SWP_NOZORDER);
```

The margin is 1/30 of the screen, or 1/70 of the taskbar-free area when
a taskbar is found (`idiv`, signed). `sub_A12` runs after `sub_0C70`
(`[0x134A]`) and `sub_28F2` (`[0x12E0]`), so both are known here.

### Showing: `sub_3AEC(hDlg)`

Bitmap first: `ShowWindow([0xDE0], SW_SHOW)`, `UpdateWindow`; then the
dialog `SW_SHOW` + `UpdateWindow` if bit 0, else `SW_HIDE`. Shown last,
the dialog is active and above the bitmap.

### Teardown

The dialog's `WM_DESTROY` (0x3D12) first does `ShowWindow([0xDE0],
SW_HIDE)`, `DestroyWindow([0xDE0])`, `[0xDE0] = 0`. So the bitmap goes
with the dialog: on `LOGO_MSG_LOGOCLOSE_30` (after the 2 s minimum), the
120 s fail-safe, or Esc/close once the engine has started. `sub_39F2`
(called on exit from `sub_196` 0x019B) only frees the GDI objects of
icon window 7201 and of `[0xDE0]` (`sub_4AB6`, no DestroyWindow);
`sub_60E8` is an empty stub.

## 2026-11-12: v104 `GetProfString` builtin (Rugrats destination default)

Field result: Rugrats installed to the 64-bit Program Files although its
wizard text was rewritten to (x86), so its destination dialog never
feeds TARGETDIR back. The default is `SETUP.INI [Startup]
Default_DestinationDirectory=Program Files\Broderbund Software\Rugrats
Adventure Game` (relative; the script joins it to the target disk).

v104 0x472B5C..0x472C31 is the script's GetProfString builtin: the
arguments come from the script's argument block `[ebp+8]` (+0 file, +4
section, +8 key, +0xC result variable, copied out through 0x469C6F).
If the file is `WIN.INI` (`lstrcmpiA` against 0x498F5C) it calls
`GetProfileStringA` (0x472BF8), otherwise `GetPrivateProfileStringA(
section, key or NULL when empty, "", buf[0x400], 0x3FF, file)` at
0x472C2B, then copies `buf` into the variable (0x46952C). Other
`GetPrivateProfileStringA` call sites in v104 (0x404D6D-0x404F71,
0x412B7D, 0x458076-0x4584C6, ...) are engine-internal. The port's fix
(is3x86.dll) works on calls whose frame walk reaches a builtin-dispatch
return, so it covers this site without hard-coding the address.
`[Components] Item1=Program Files` in the same file is a component name
that is also a section name, so the relative rewrite requires a folder
separator after "Program Files".

## 2026-11-12: Rugrats' DirectX helper `EXCUSDLL.DLL`

From `C:\RAG\SETUP\_SETUP32.LIB` (10 members: `_isuser.dll CTL3D32.DLL
CTL3D32S.DLL eregtest.dll uninst.exe _isres.dll sysinf.dll excusdll.dll
InsUtl.dll DSS.dll`). SETUP.INS declares the EXCUSDLL prototypes
(strings at 0x1E85..0x1F88) and loads `excusdll.dll` (0x112F8).
`INSUTL_GetDXDefaultValue` is declared under INSUTL but InsUtl.dll does
not export it (its exports: GetCmdLineArg ... XlateBkgndColor).

EXCUSDLL (image base 0x10000000), exports, all stdcall:
- `SetExCusData` 0x1000256F (`ret 0xC`): `(a, ini, name)`; clears the
  0x13A8-byte state at 0x1001F730, parses `[name]` of `ini`
  (0x10001BF0). The order was confirmed by calling the real DLL: with
  `(0, "DirectX", ini)` Detect returns 0, with `(0, ini, "DirectX")` it
  returns 1 on Windows 11.
- `DetectUtilWithFeedBack` 0x100027F8 (`ret 4`): if the name is
  "DirectX" (0x1000C350): 0x1000190A, `GetVersionExA`: Win9x 4.1+ or
  major > 4 -> 1; NT major >= 4 -> 1, so it returns 1 without file checks.
  Otherwise, by version variant at state+0xD78 ("5", "3A"), it runs a
  file table through 0x10003100 (feedback dialog 0x6B) -> 0x10003640:
  every entry (0x144 bytes: `$WINSYSDIR$\file`, minimum version at
  +0x104) must exist with version >= minimum -> 1, else 0. DirectX 5
  table: D3DHALF/D3DIM/D3DRAMPF/D3DRG*/D3DRM*/D3DXOF/DDHELP.EXE/
  DDRAW.DLL/DDRAW16.DLL/DINPUT.DLL/DINPUT.VXD... at 4.05.00.0155
  (several of these files don't exist on modern Windows). QuickTime
  ("32_212"/"32_211"/"16_212"/"16_211" variants) uses its own tables.
- `VerifyUtilityInstall` 0x100029F6 (`ret 4`): DirectX: 0x100019C0
  reads `[DXInstall] Result` (default "-999") from the result file
  (SETUP.INI `Result File=$Install_SupportDirectory$\dxerrs.ini`), stores
  it in `*r` and returns `*r >= 0`.

So on NT 4+ the DLL itself never asks for DirectX 5. The offer seen after
the NT 4.0 answer has to come from the script's own branch.

## 2026-11-12: v061 abort rollback 0x42C4F8 in detail

`0x42C4F8(arg)`: returns 1 at once if the latch `[0x490F84]` is set;
otherwise calls 0x4230CD(0) (closes the uninstall log), builds
`<[0x48B7B4] = GetWindowsDirectoryA>\uninst.exe` (0x491004) and tests it
(0x406B4B, FindFirstFileA), gets the log path (0x42317E) and tests that,
then `WinExec("<windir>\uninst.exe -a -f<log>", SW_SHOWNORMAL)` (0x491010
is the " -a -f" string, call at 0x42C5DC), sets the latch and returns 1.
Missing uninst.exe or log -> returns 0 without launching anything.

Callers:
- 0x44679F, in the routine at 0x446741, which runs only when `[0x4915A0] == 2`;
  preceded by 0x46BB23 (empty) and followed by 0x42BA82.
- 0x44A64A, in the engine's shutdown sequence, only when the local
  `[ebp-0xC] == 1`, after `IsWindow`/`DestroyWindow` of `[0x48B768]`;
  followed by 0x42D9B5 / 0x42C44B.
- 0x46BB41, the wrapper at 0x46BB30 (0x46BB23 then 0x42C4F8).
Which of these a user Cancel reaches is not traced. Field cancel of Full
Tilt during the copy (2026-11-12, pre-logging build) left the folder, the
log and the Uninstall entry, with no visible uninstaller, so this cancel
path probably does not reach the rollback. Since the rollback is the
engine's own decision and the uninstaller is only started by it, the
same would happen with the original 2.20 uninst.exe. To confirm, look for
`WinExec from` lines in is3x86.log with the 18:22+ build.

## 2026-11-12: Path B -- 16- vs 32-bit `_ISRES.DLL`, and the Z directory

### CORRECTION: the Z archive directory has a folder record and per-entry offsets

`is3lib.h` said there is no per-entry data offset. Wrong. Decoded on
three originals (Barbie `_SETUP.LIB`, repo `_setup.lib`, Rugrats
`_SETUP32.LIB`), all consistent:

```
header  0x0C u16 file count   0x0E u16 DOS date  0x10 u16 DOS time
        0x12 u32 archive length
        0x16 u32 sum of member usizes (Rugrats: 0xC9800 exact;
                 Barbie/repo: junk)
        0x1A u8 FF   0x21 u8 FF
        0x29 u32 folder table offset   0x2D u32 folder table size (11)
        0x31 u16 folder count (1)
        0x33 u32 file table offset (= 0x29 value + 11)
        0x37 u32 file table size
folder  u16 file count, u16 record size 11, u16 name length 0, 5 x 00
file    +00 u8 0  +01 u16 folder  +03 u32 usize  +07 u32 csize
        +0B u32 DATA OFFSET  +0F u16 date  +11 u16 time  +13 u32 attrib
        +17 u16 record size (= 0x1E + name + 13)  +19 u32 0
        +1D u8 name length  +1E name
        tail 13: u8 0, u32 file version MS, u32 file version LS, u32 0
```

Version tails seen: Barbie `_ISRES.DLL` 3.0.81.0, repo `_isres.dll`
3.0.93.0, Rugrats `_isres.dll` 3.0.90.0, `CTL3D32.DLL` 2.31.0.0.
`is3lib_parse` starts at 0x29 (the folder record), so it reads every file
record 11 bytes early; +0x0E/+0x12/+0x22/+0x28 in its shifted view are the
real +0x03/+0x07/+0x17/+0x1D, which is why it always worked.

### Engine library order, confirmed (INSTALL.EXE 0x40303A)

Joins `_SETUP.LIB` (-0x10C) and `_SETUP32.LIB` (-0x218), FileExists both
(0x417C3C, results -4 / -0x110), then per architecture (jump at 0x4030A6):
join `_SETUP3<arch>.LIB` (0x4962B8 / C8 / D8 / E8) into the output and
return 1 if it exists; else `lstrcpy` the `_SETUP32.LIB` path and return 1
if it existed (0x4030E5); else `lstrcpy` `_SETUP.LIB`. Same order as the
launcher: `_SETUP3I.LIB -> _SETUP32.LIB -> _SETUP.LIB`. So a
`_SETUP32.LIB` added beside an untouched `_SETUP.LIB` wins in both.

### The 16-bit and 32-bit `_ISRES.DLL` are the same resource set

Barbie's NE `_ISRES.DLL` (3.00.081) against Stirling's PE `_isres.dll`
(repo 3.00.093, Rugrats 3.00.090):

- identical type/ID sets -- 50 DIALOG, 23 BITMAP, ICON 1, GROUP_ICON
  10000, VERSION 1, STRING blocks -- except STRING block **727**
  (ids 11616-11631), present only in the 32-bit builds: generic engine
  messages ("Choose the installation language.", "The Installation
  program failed to load file %s.", ...).
- dialogs: **same dialog units and same fonts** (MS Sans Serif 8 in 37,
  Helv 8 in 9, MS Sans Serif 10 in 3; 10500 has none in the 32-bit
  build). Stirling did not re-lay-out for Win32, so the faithful
  conversion is format-only. 42 of 50 differ in item order / tab-stop
  bits / text -- Barbie's are customized (12026 game selection, 12014
  language selection, 12027 welcome).
- `_ISRES.~DL` is also NE (3.00.081 resources, different bytes); it is
  not a hidden 32-bit copy.
- NE resource lengths are rounded up to 512 bytes; bitmap/icon sizes must
  be recomputed from the DIB header / group entry.
- Dialog 12026 uses Borland's BWCC class `BorShade` (style 2 = BSS_HDIP,
  a 100x2 dip line at x=342, outside the 278-wide dialog). Neither engine
  references BWCC; under Win32 the dialog would fail to create.
- No dialog item carries creation data (all extra counts 0).

The original 32-bit `_isres.dll`'s PE shape: e_lfanew 0x80 with the MS
DOS stub, linker 4.20, 2 sections (.rsrc at 0x1000, .reloc with one empty
8-byte block), image base 0x10000000, entry point 0, characteristics
0x210E, OS/subsystem 4.0 GUI, stack/heap 1 MB/4 KB, resource language
1033. `ne2pe.c` writes the same shape.

### Barbie's script and 16-bit helpers

`SETUP.INS` ("Stirling Technologies, Inc. (c) 1990-1994") names
`MYWAV.DLL` with `StartWav` / `EndWav` and `MYWAV.WAV`, `fnt.exe`,
`VFW\Vfwsetup.exe`, `printply\prshop.exe`, `UNINSTAL\UNINSTAL.EXE`.
`MYWAV.DLL`, `FNT.EXE`, `SETUPTST.EXE`, `BC402RTL.DLL`, `BWCC.DLL` and
`_SETUP.DLL` are all NE. The title music therefore needs a 32-bit
stand-in for `MYWAV.DLL`; the installed game itself is 16-bit.

### `MYWAV.DLL` (Barbie), traced 2026-11-12

NE, Borland C++ 1993, imports KERNEL / MMSYSTEM / USER. Entry table:
WEP ord 1 (seg1:00A6), STARTWAV 2 (0x29D), ENDWAV 3 (0x2C1), LOADCLOCK
4 (0x2E1), ENDCLOCK 5 (0x308). All Pascal far, DS from AX prologue.

```
StartWav(LPSTR f)  push f; push 9; call MMSYSTEM.2 (sndPlaySound)  ret 4
                   9 = SND_ASYNC | SND_LOOP
EndWav()           push 0:0; push 1; call MMSYSTEM.2               ret
LoadClock()        LoadCursor(NULL, 0x7F02 IDC_WAIT) -> SetCursor  ret
EndClock()         LoadCursor(NULL, 0x7F00 IDC_ARROW) -> SetCursor ret
```

Each returns the AX of its last call. The script declares all four
(`MYWAV LoadClock / EndClock / StartWav / EndWav`, SETUP.INS 0xB78).
The "clock" is only the hourglass cursor. `is3x86.dll` stands in for it.

### `MYWAV.DLL` is also the script's dialog source (field run 4, 2026-11-12)

Resources (NE): BITMAP 1101, 1102, 3101, 3102 (64x60, 8 bpp) and DIALOG
10104 "Destination", 12004 "Question", 12026 "Select Components". The
script pushes "MyDialog" then `SRCDIR ^ "MYWAV.DLL"` (SETUP.INS 0x1156 /
0x1169) -- a dialog defined from that DLL -- so the engine needs a
loadable module holding these resources, not only the four functions.
MYWAV's 12026 differs from `_ISRES.DLL`'s: controls 101 / 102 are BWCC
**`BorBtn`** (style 0x50010000, no text) at 37x36 DLU, and its BWCC
bitmaps follow the control-ID convention (1000+id normal, 3000+id
pressed; no 5000+id focused). `BorShade` 65535 as in `_ISRES`. With the
stand-in handle the dialog definition failed and the script showed msg
5, "Install has been aborted!" (main window disabled, "Information"
`#32770`, ~2 s after the BWCC/BC402RTL loads).

### BWCC32 (`bwcc32.dll` 2.0, 1995-02-28, from Borland C++ 5), probed 2026-11-12

- Loading it registers no class. `BWCCRegister(hinst)` (stdcall, export
  of bwcc32.dll) registers `BorBtn BorRadio BorCheck BorStatic BorShade
  BorDlg` as classes **local to hinst** (no "32" suffix, despite the
  comment in `bwcc.h`); returns an atom-like nonzero (50508). A dialog
  only finds them when created with that same module.
- Real `BorBtn` with bitmaps 1000+id / 3000+id in the dialog's module:
  window keeps the template's top-left and is resized to bitmap + 2
  (66x62 for 64x60); face drawn at (1,1); 1-px border = COLOR_BTNFACE in
  normal, pressed and focused states; focused with no 5000+id bitmap
  uses the normal face, no focus rectangle; pressed uses 3000+id.
- `C:\BC5\INCLUDE\bwcc.h`: BSS_GROUP 1, HDIP 2, VDIP 3, HBUMP 4, VBUMP 5,
  RGROUP 6; BBS_BITMAP 0x8000, BBS_PARENTNOTIFY 0x2000, BBS_OWNERDRAW
  0x1000; class names as above.

## 2026-11-12: Barbie's script, decoded (v3.00.071 compiler, run by the v3.00.116 engine)

### The interpreter's handler table

Engine (repo `_INST32I.EX_`) dispatch at 0x420F54: index in `[ebp-18h]`,
`mov eax,[0x496FE9 + 5*idx]` -> `[ebp-0Ch]`, flags byte at 0x496FE8 +
5*idx; called as `push [ebp+0Ch]; push [[ebp+8]+8]; call [ebp-0Ch]`
(0x420F87 / 0x420FA2 / 0x4210CF). 365 entries. **Every** p-code
operation -- assignment, goto, compare, builtin -- is one entry, and
the opcode in the script is the table index. EAX on return is always
0 (results go elsewhere). Found generically by the bytes
`6B C0 05 8B 80 <table+1> 89 45 F4`.

### P-code encoding (as far as read)

Opcode = u16 LE, then operands: `61 <u16 len> <text>` string literal,
`41 <i32>` number, `62 <u16>` / `52 <u16>` string variable read /
write, `42 <u16>` / `32 <u16>` numeric variable read / write,
`70 <u16>` label, `95` / `96` comparison-operand markers. Opcodes seen:
19 string assign, 33 numeric assign, 292 / 293 string concat (to var),
281 add, 296 compare (`dst, a, op, b`; op 5 equality, 6 a relational),
34 conditional jump, 44 goto, 67 call, 68 return, 36 open file, 55
read line, 31 close file, 38 GetProfString, 42 MessageBox, 51 launch
program, 178 UseDll, 180 call DLL function, 204 query program item
(via `_WUTL95.DLL` / IShellLink), 275 EzDefineDialog-like (name, DLL,
"", resource id), 140 / 141 / 142 wait / end / release dialog, 145
control set text, 13 path prompt.

### Flow

Start: PlaceBitmap BMP\OPTIMUM.BMP; UseDll MYWAV.DLL; StartWav
MYWAV.WAV; UseDll BWCC.DLL, BC402RTL.DLL; counters n45 n46 n47 **n4F**
n4E = 0; s1B = "MyDialog", s1C = SRCDIR\MYWAV.DLL; MESSAGE.INF
(optional; else built-in VFW text); SETUP.INF: line 1 = game count
(n49); the game-selection dialog (call LA9, MyDialog 12026) only when
n49 > 1. For each BEGIN..END record: fields YES / folder / exe / icon
base / title / size / SUB_NO / required DLL (AVIFILE.DLL checked in
WINSYSDIR); per-game routine: **opcode 204 "program item exists?"**
on group s3E ("BARBIE"), item s2C ("Print'n Play") -> if it exists the
game is skipped; else (one-by-one mode: "Do you want to install X?",
MYWAV 12004) "X will now be installed in:" path prompt (MYWAV 10104,
default `C:\` + folder), copy, n4F += 1 (0x2AF4). Then the font step
(font.ini; WIN.INI [fonts] "<name> (TrueType)"; else copy TTF/FOT to
WINDIR\SYSTEM and run fnt.exe). Then `if n4F == 0` -> MessageBox(msg 5
"Install has been aborted!", INFORMATION) at 0x1D56.

So on a machine where the BARBIE\Print'n Play shortcut exists (left by
an earlier run), the script installs nothing and reports "aborted" --
the script's own logic, same as under the 16-bit original.

### Barbie installs to run from CD (install routine, SETUP.INS ~0x2400-0x2800)

`s33 = OP14(SRCDIR)` (the root of SETUP's drive) `+ s2B` (record field
"PRINTPLY"); `s28` = chosen target. Writes `WINDIR\PRINTPLY.INI`:
`SOURCEDIR=<s33>`, `TEMPDIR=<s28>` (OP259 Sprintf "%s%s", OP18 write
line). Copies only `<s33>\EXAMPLE\*.*` -> `<s28>\` (OP250, XCopyFile-like,
flags 0x01000000). Shortcut command `<s33>\<s2D>` = the CD's
`PRSHOP.EXE`; uninstaller `<s33>\UNINSTAL\UNINSTAL.EXE`. Disk space
asked for: 5,000,000 bytes. So the package must be at a drive root (the
CD layout `X:\SETUP.EXE`, `X:\PRINTPLY\`); from a subfolder the script
derives `C:\PRINTPLY` and copies nothing. Also: a previous
`WINDIR\PRINTPLY.INI` skips the destination dialog; the script creates
`WINDIR\Desktop` and searches for `Print'~1.lnk` -- corrected
2026-11-15: not the whole drive and not opcode 217 (ParsePath-like,
handler 0x478AAB), but opcode 64 at SETUP.INS 0x1D84,
`FindAllFiles(WINDIR, "Print'~1.lnk", s0, 1)` (operands `62 04 00`,
`61 0c 00 <text>`, `52 00 00`, `41 01 00 00 00`; v116 handler
0x4255AE, search worker 0x4201BE): a recursive search of the Windows
folder, 30 s on Windows 11 (213,091 files, mostly WinSxS). Port:
`is3x86.dll` leaves today's component stores out of the engine's
listings of the Windows folder (HANDOFF 2026-11-15, round 2).

## 2026-11-12: the launcher rewrites a user `-f` to a full path

Field failure 2026-11-12: Reading Blaster 9-12's uninstall shortcut
(`setup32.exe -funiRBM.ins`, Start in = the package folder) got the
engine's "Setup requires _SETUP.DLL and _ISRES.DLL (located in
_SETUP.LIB)" box; `is3x86.log` shows it probing `%TEMP%\_SETUP.LIB`.
The port forwarded the user's arguments verbatim.

**Engine side** (Reading Blaster `INSTALL.EXE`, md5 53c1387b...): the
`-f` handler at 0x402139 copies the name to the script buffer
`[0x49E0E0]`, then `sub_466402(script, srcdir [0x49E258])`, a pure
string dirname (cut at the last `\` or `:`). If that is empty it takes
the dirname of its **own** module path `[0x49E1F0]` -- the temp dir. So a
bare `-f<name>` always points the engine at `%TEMP%`; the current
directory plays no part.

**Launcher side** -- the same three helpers in all three launcher builds
(the `.INS`, ` -f`, ` ` string triple is in each data segment):

| step | v116 `setup.exe` | RB `SETUP.EXE` (44,064 B, Apr 1996) |
|---|---|---|
| parser `-f` case: `[flag]` = 1, copy name (quote-aware token) to the script buffer | 0x0E4F, flag `[0x20]`, buffer `[0x1338]` | 0x0C8B, `[0x1264]`, `[0x12AC]` |
| qualify: if `sub_5552` (dirname) is empty, PathJoin(SETUP.EXE's dir, name) | `sub_1782` | `sub_14F4` (dir `[0x126A]`, from GetModuleFileName) |
| default ext: if `OpenFile(OF_EXIST)` fails and the last component has no extension, drop a trailing `.` and append `.INS` | `sub_17D0` | `sub_1542` (`sub_532E`, ds:0x289) |
| end of parse: flag clear -> append ` -f` + quoted default script; flag set -> rewrite | 0x0FE2 / 0x103D `sub_185E` | 0x0DBE / 0x0E19 `sub_15D0` |

Rewrite (`sub_15D0`): find the first `-` or `/` followed by `f`/`F`
**anywhere** in the command buffer (not token-anchored; a `-` not
followed by f also skips the next character), skip the name with the
token rule (`sub_12BC`: leading `"` or `'` runs to the matching quote and
past it, else to a space; an unterminated quote is an error box,
`sub_13A2`), and rebuild as

```
<text before the switch> " -f" <script, quoted if spaces (sub_539E)> " " <rest after the name>
```

So `setup -funiRBM.ins` reaches the engine as
` -fC:\<pkg>\uniRBM.ins ` + ` ` + ` -z1 -cx -x`. The script buffer is the
last `-f` the parser saw; the rewrite replaces the first one in the
string. This corrects the earlier note that `-f` is appended "only when
the arguments are empty": the test is the parser's `-f` flag.

Port: `is3_qualify_script` + `is3_rewrite_f_switch` (handoff.c), the
parser's `-f` case and `user_f` to `is3_build_cmdline` (main.c).
Harness `re/fswitch_test.c`, 18/18. The original's unterminated-quote
box is not ported (the name runs to the end of the string).

## 2026-11-12: Reading Blaster 9-12 leaves its Start menu folder (script bug on NT)

Field run 2026-11-12, after the `-f` fix: `uniRBM.ins` ran to "Uninstall
is complete." (files and registry keys gone), but
`Start Menu\Programs\Davidson\Reading Blaster Ages 9-12` (All Users)
stayed. The scripts disagree on the folder name, keyed on the OS:

- `SETUP.INS` 0x0CB9: `GetSystemInfo(150 /*OS*/, n45, s65)` (op 97);
  `n59 = 1` when n45 == 6 (0x0D3F) **and** when n45 == 2 (0x0D6F, which
  also sets n56). At 0x2400, `n59` set -> `s25 = "Davidson" ^ "Reading
  Blaster Ages 9-12"`, else the bare name; 0x2474 op 316 creates `s25`.
- `UNIRBM.INS` 0x0CD2: the same query into n15; `n7 = 1` **only** when
  n15 == 6 (0x0CE1); n15 == 2 sets n8 instead. At 0x1674 it reads
  `[Group] Title` from `WINDIR\rbm16.ini` (op 38; empty on this run),
  then at 0x168C: `n7` set -> `"Davidson" ^ "Reading Blaster Ages 9-12"`,
  else the bare name; 0x1700 op 317 deletes that folder.

So 6 = Windows 95 and 2 = NT: on any NT-family Windows the install
creates `Davidson\Reading Blaster Ages 9-12` and the uninstall deletes
`Reading Blaster Ages 9-12`, which does not exist (`is3x86.log`:
`FindFirstFileA ...\Programs\Reading Blaster Ages 9-12\*.* -> none`).
The port's NT 4.0 answer (item 8) does not cause it: the real platform is
NT anyway. The original on NT 4.0 / 2000 / XP behaves the same.

Same run, also the script's: the desktop-shortcut check uses
`WINDIR\Desktop\...` (the Win95 location), and the empty parent
`Program Files\Davidson` stays (only `RB9_12` is removed). Separately,
this title installed to the 64-bit `C:\Program Files\Davidson\RB9_12`:
the destination is built from literals (`TARGETDISK ^ "Program Files" ^
"Davidson\RB9_12"`, 0x0DE0 area), so the dialog rewrite was display-only
here, as it was for Rugrats before the INI fix.

Tooling note: p-code operand tags as in the Barbie section; op 97 =
GetSystemInfo, op 316 / 317 = create / delete program folder, op 29 =
delete file(s), op 38 = GetProfString.

## 2026-11-12: LZWSERV: the disk-spanning server (engine starts it, not the launcher)

Correction: `LZWSERV.EXE` ("Lzw Server Exe" 2.0.050.0, NE 16-bit, md5
7de04b1d..., identical in every container seen) is **started by the
32-bit engine** to unpack a `.Z` member that **spans volumes**
(`DATA.1`..`DATA.n`, `DISKn.ID`). Single-volume archives (`data.z`) are
unpacked in-process. Field failure 2026-11-12: Abrams (engine 2.20.908),
Fontographer (3.00.095); Nicktoons on the same 3.00.095 engine with one
`data.z` never starts it.

**Spanned archives.** Same Z magic; every volume repeats the full
directory. Directory record byte +0x0B (port's is3lib offsets) = volume
the member ends on. Data region of each volume = 0xFF .. directory
offset (0x29); a continued member starts at 0xFF. Abrams `images.iff`
(c=1,664,204 u=2,980,322): vol 1 0x1531C1 + 40,960, vol 2 0xFF +
1,429,504, vol 3 0xFF + rest; both middle sizes are multiples of 4 KB.

**Client (engine 2.20.908 addresses; same code in 3.00.078/.095/.104,
identical field map).** `sub_432ED0` sets a "server" flag on the
disk-change path; `sub_43712D` reuses a live session (`sub_441CB5`, list
at 0x4976E0) else `sub_442164` builds a 0x280-byte block and
`sub_44297A`: registers class `IS20Client_SE` (wndproc 0x44262A), hidden
popup, `CreateProcessA("<tmp>\_INZ0432._MP %ld /N[ /S]")` (id =
`GetCurrentProcessId()` + counter; `/S` when archive flag 0x774 & 4),
waits <= 60 s (`sub_442DB3`) for the registered `LZW_SERVER_ACK_SE`,
`FindWindowA("LZWServer", "LZWServer-<id>")`, `SendMessage(srv, 0x65C,
0, client_hwnd)`. Then `NTSendData` (`sub_45DDBC`) and `PostMessage(srv,
0x658, block+0xC, ...)`; loop until the wndproc sees 0x65D (state 4) or
0x65E (state 0x20), copy the returned block, return 6 on flag 4 (caller
locates the next volume; session reuse sets source path +0x58, offset
+0x28, **adds** the volume's byte count to +0x2C, flag ^= 4 |= 2, resends,
posts 0x658), -37 on flag 0x10, else result +0x54.

**Wire format.** `0x46F` wParam = field 1..30, lParam = value. Strings:
`0x471` reset, `0x472` (source) / `0x473` (target) chunks: wParam = 1..4
bytes, lParam = 4 bytes; `0x474` wParam = 0x472|0x473, lParam = length.
Server -> client: same, plus `0x65D` (want next volume), `0x65E` (job
over). Gauge messages straight to engine windows: `0x6BC` (value) to
field 6, `0x6BE` (read value) to field 1, `0x6D0` (file %) and `0x6D1`
(overall %) to field 7. Server also handles `0x659` quit, `0x65A`/`0x65B`
pause/resume, registered `LZW_IS_CLIENT_ALIVE_SE` (no engine sends it).

| f | 32-bit | 16-bit | sent back | meaning (server use) |
|---|---|---|---|---|
| 1 | +000 | +00 w | zx | window for 0x6BE |
| 2 | +004 | +02 d | | |
| 3,5 | +008,+010 | +06,+0C w | zx | (5 = server HWND) |
| 4 | +00C | +08 d | | wParam of 0x658 |
| 6,7 | +018,+01C | +10,+12 w | zx | windows for 0x6BC, 0x6D0/0x6D1 |
| 8 | +020 | +14 w | sx | flags: 1 new, 2 source open, 4 want volume, 0x10 failed, 0x20 done, 0x100 dry run |
| 9 | +024 | +16 d | | size: free-space check, % divisor, stored copy count |
| 10 | +028 | +1A d | | source offset in this volume |
| 11 | +02C | +1E d | | source byte limit, cumulative |
| 12 | +030 | +22 d | | bytes read, for 0x6D0 (flushed every > 5000) |
| 13,14 | +034,+038 | +26,+2A d | | gauge divisor / accumulator |
| 15 | +03C | +2E d | | bytes written, reset per volume |
| 16 | +040 | +32 w | zx | attributes, 0x10 = stored |
| 17 | +044 | +34 w | zx | 2 = drive the gauge |
| 18 | +048 b | +36 b | | |
| 19,20 | +04C,+050 | +37,+39 w | sx | gauge range |
| 21 | +054 | +3B w | sx | result |
| strings | +058,+15C | +3D,+141 | | source, target (0x104 each) |
| 22,24 | +260,+27C | +245,+259 d | | |
| 23 | +264 | +249 w | sx | |
| 25 | +014 | +0E w | zx | |
| 26 | +268 | +24B w | sx | mode = archive 0x774: 2 split (compress), 1/2 keep server |
| 27,28 | +26C,+270 | +24D,+24F w | sx | compress path only |
| 29,30 | +274,+278 | +251,+255 d | | overall accumulator / divisor (0x6D1) |

**Server (LZWSERV seg1).** WinMain [0000]: register both messages,
parse "<id> /N /S" [1456], class "LZWServer" (string 1), title
"%s-%ld" with /N, `CreateWindow` WS_POPUP 100,100,10,10 (failure: box
string 2 "#601-Unable to launch isser.ex$. ..." / 3 "InstallSHIELD V
2.0"), `PostMessage(0xFFFF, ACK, 0, hwnd)`. Run [027E]: copy received
block to work block [140E]; work [044A]: open target (create; free space
of the target's directory >= field 9 else -38; exists-but-not-creatable
-46; other failure -3), reset counters, flags ^= 1, open source [0580]
(flags |= 2, read, seek field 10; failure -2), then explode [080A]
(DCL 1.03, read_buf [09EC], write_buf [0D60]) or stored copy [1330] in
4 KB pieces when field 16 & 0x10. read_buf: at cumulative read == field
11 close source, flags ^= 2, [05F0]: flags |= 4, send block, post 0x65D,
pump until flags & 2 (set when 0x658 arrives in that state), take the
new block, field 15 = 0, reopen; reads past the limit return 0. Updates
fields 29 (0x6D1 %), 12 (0x6D0 %, every > 5000 bytes) and, with field 17
& 2, the gauge: p = (f14/100*100)/(f13/100), v = f19 + (f20-f19)*p/100
(16-bit), clamp to f20, 0x6BC if 0x6BE differs. write_buf pumps messages
every call (pause/quit), short write -> -38 if < 16 KB free else -4.
Report [06F2]: close, delete the target on failure, flags 0x20 / 0x10 +
result, send block, `PostMessage(self, WM_CLOSE)` (after success only if
mode & 3 == 0); then post 0x65E. Errors: -1, -2, -3, -4, -6, -37 abort,
-38 disk full, -46 in use.

Ported as `src32/lzwserv.c` (HANDOFF §2 top entry).

**The client's wait (2026-11-20, Abrams 2.20.908, RC43 trace).** After
`PostMessage(srv, 0x658)` the client loops while `[0x497368] == 1`
(0x43727C) calling `sub_4382F5(hMain, 0, 1, 0)`: one **blocking**
`GetMessageA` + Translate / Dispatch per pass (when the engine is
"paused", `[0x49727C]`, a PeekMessage loop instead), then `sub_42E60B`
and `IsWindow(field 1)`. (**Corrected 2026-11-20, second stall capture:**
a pass repeats GetMessage / Dispatch until `GetTickCount() - start > 0`,
0x4383C6..0x4383EB, i.e. until the tick changes: see "how the engine
steps its script", resolution.) Only posted messages end a pass, so the loop
moves on the server's posted 0x65D / 0x65E; its sent gauge messages are
handled inside the wait. The ACK wait `sub_442DB3` is the same shape (60
s, checked after each message). Pause / resume (`sub_43236F` ->
`sub_4424D7`: 0x65A / 0x65B sent to the server) bracket the engine's
dialogs and message boxes (0x401D1C / 0x401D9C, 0x44DCAF / 0x44DDB7).
So anything that holds the engine's thread outside a message wait while
the server sends (a call waiting on the compositor) stops both.

### The fix: record + checked search (owner decision 2026-11-12)

`_WUTL95.DLL` (`WUTL95i.DLL`, base 0x10000000): `Wgrp95DeleteGroup`
at 0x10001635 is stdcall `(DWORD hwnd, LPCSTR group)` (`ret 8`). It
builds the full path (0x10003E26) and deletes through the engine
callbacks `Wgrp95Setup` copied to 0x1000A710 (0x26 dwords). The
engine imports `DeleteFileA` (3 call sites) and `RemoveDirectoryA` (1)
by name, so the is3x86 IAT hook sees the uninstall's deletes.

Port (`src32/grpfix.c`, called from `x86redir.c`):
- `Wgrp95CreateGroupEx` / `AddItemEx`: a folder that did not exist
  before the call and does after is recorded in `%WINDIR%\_is3grp.ini`
  `[Groups] <folder>=<topmost component created>|<package dir>`.
- the engine's `DeleteFileA` / `RemoveDirectoryA`: the folder (long and
  8.3 forms) becomes a package root, unless it is a drive root, a
  guarded folder (Program Files, ProgramData, profiles, ...) or one of
  its parents, or inside Windows, Temp, a desktop or a Programs folder.
  The `-f` script's folder is a root from the start.
- `Wgrp95DeleteGroup` of a folder that does not exist (before the
  call): a live record with the same last name (the package's first)
  is used: its files are deleted, the folder and its empty parents up
  to the recorded top removed. With none, one level of All Users and
  user Programs subfolders is searched for that name; a match must
  hold only `.lnk` files (`desktop.ini` allowed, at least one, no
  subfolder), each with target, working dir or arguments under a
  root. Exactly one match is removed with its parent if that is then
  empty. Two or more: nothing. The script always gets the real return
  value.

Harness `re/grpfix_test.c`, 15/15 (record, record with a shared vendor
folder, RB-like search with 8.3 working dir and README-in-arguments,
foreign shortcut, two matches, subfolder, non-shortcut file, existing
folder untouched, user Programs). Not field-tested.

### Windows 95 shell folders in engine file calls (owner request 2026-11-12)

Reading Blaster 9-12's desktop shortcut was never made: after "Yes" the
script copies `<WINDIR>\Start Menu\Programs\.\Davidson\Reading Blaster
Ages 9-12\Reading Blaster Ages 9-12.lnk` to `<WINDIR>\Desktop` (it
created `C:\Windows\Desktop`, then `CreateFileA` read failed, error 3),
and its uninstall deletes `<WINDIR>\Desktop\...lnk`: the Windows 95
layout, hand-built from WINDIR.

Port (`src32/w95dirs.c`, layer in `x86redir.c` `hook_for`): the engine
image's `CreateFileA`, `OpenFile`, `FindFirstFileA`, `GetFileAttributesA`,
`SetFileAttributesA`, `CreateDirectoryA`, `RemoveDirectoryA`,
`SetCurrentDirectoryA`, `DeleteFileA`, `MoveFileA`, `MoveFileExA` (the
path-taking imports of both engines) get these prefixes rewritten, then
continue to the hook the rest of the file chose, or the real function:

| Windows 95 | NT | CSIDL |
|---|---|---|
| `<WINDIR>\Desktop` | All Users desktop | 0x19 |
| `<WINDIR>\Start Menu` | All Users Start menu | 0x16 |
| `<system drive>\My Documents` | All Users documents | 0x2E |

All Users because `_WUTL95.DLL` writes the shortcuts to the All Users
Start menu. Whole components, case-insensitive; profile-INI file names
and other DLLs' calls are not rewritten. This replaces the MSI
junction idea (no system change, works on XP). Harness
`re/w95dirs_test.c` 15/15. Not field-tested. The empty
`C:\Windows\Desktop` an earlier RB install created stays until deleted
by hand.

## 2026-11-13: standalone engine 3.00.117 and shortcuts (static read only)

Owner's copy: `%USERPROFILE%\Downloads\Is3Engine\setup32.exe`
(677,888 B, version resource "InstallShield Engine EXE" 3.00.117.0,
SHA-256 `3AAA614F...A2BDEE65`). Despite the name it is the engine, not
a launcher. Question: why does it skip shortcuts when run directly?
Read with w64devkit `objdump` only; not run.

- **No v061 bug.** Start-up `0x404803` calls `GetVersion`: NT (high bit
  clear) sets `0x49D8E0` = 1, Win9x major >= 4 sets `0x49D898` = 1;
  either calls `0x405411`, which runs `Kernel32!GetVersionExA`
  (`OSVERSIONINFOA`, 0x94) and sets the shell back-end flag `0x49D8FC`
  when `dwMajorVersion >= 4`. Windows 11 (6.2) passes, so this engine
  picks the new-shell back end without `is3x86.dll`.
- **Back end needs `_WUTL95.DLL` on disk.** `0x4613C1`: with `0x49D8FC`
  set, it builds `<buffer 0x49D938>\_WUTL95.DLL` (string VA `0x498B24`),
  checks it exists (`0x417C91`), and returns 0 if not; otherwise
  `SetErrorMode(0x8001)`, `LoadLibraryA`. The standalone folder holds
  only the engine, so if `0x49D938` is the engine's own folder there,
  the shortcut back end never loads. Which folder `0x49D938` holds
  (filled at start-up around `0x401xxx`-`0x402xxx` via `0x467BE8`
  strcpy / `0x467D35` strcat) is not traced yet.
- Next step to confirm: copy a package's `_WUTL95.DLL` (from any
  `_INST32I.EX_`, `is3unpack`) beside the standalone engine and run it.

## 2026-11-13: `_SETUP.DLL` holds the bootstrap dialog and the error texts (IS3 and IS5)

NE resource tables (read with a short script; owner's eXeScope check
agrees):

| file | resources |
|---|---|
| IS3 `setup.exe` 3.00.116 (repo), Rugrats `IS_SETUP.EXE` 3.00.104 | GROUP_ICON 7001, DIALOG 7501, STRING blocks 442/445, VERSION |
| IS5 16-bit `SETUP.EXE` (JumpStart ABCs 5.00.207, EAW 5.10.156) | GROUP_ICON 7001, DIALOG 3002 + 7501, STRING blocks 442/443/445, VERSION |
| `_SETUP.DLL` (Rugrats, JumpStart ABCs: IS3 and IS5 alike) | two named GROUP_ICONs, **DIALOG 7500**, STRING blocks 442/445/697, VERSION |

Neither generation's `SETUP.EXE` has DIALOG 7500: the bootstrap dialog
exists only in `_SETUP.DLL`. The error texts 7061..7068 (except 7067,
Error 103, `SETUP.EXE`'s own) and the caption 7110 are in `_SETUP.DLL`
too, and differ between generations: Full Tilt's 3.00.077 `_SETUP.DLL`
7065 is "unable to find a compressed library file ... Error 102",
Rugrats' 3.00.104 7065 "requires a different version of Windows ...
Error 102"; Full Tilt's 7064 reads "all the program files" for
"all of the program files".

Port (owner decisions 2026-11-13): the launchers carry no DIALOG 7500 /
STRING 7111 (`launcher.rc`; `_setup32.dll` keeps them); error boxes and
`_iserr31.ini` `[SharedErrors]` take their texts and caption from the
package's `_SETUP.DLL` (`setupres.c` `is3_setupres_pkgstring`, used by
`main.c` `fail` and `handoff.c`), falling back to `is3err.c`'s texts when
the DLL is not usable yet; a package text is used as a format only when
it has the same single `%s` / `%d` as the built-in one.

`SETUP.EXE`'s own strings are exactly two (owner, eXeScope): 7112
"Setup Initialization Error" and 7067 "Setup is unable to find
_SETUP.DLL ... Error 103". `sub_1630` loads text and caption with two
`LoadString`s (0x1655, 0x166A); with `_SETUP.DLL` missing they come
from `SETUP.EXE`, hence Error 103's own caption 7112 (the same words as
`_SETUP.DLL`'s 7110). Its DIALOG 7501 is not an error dialog: empty
caption, OK/Cancel at ~9000 dialog units (off-window), like DIALOG
7500's hidden buttons. Port: the launchers' strings are now exactly
7067 + 7112 (`launcher.rc`); Error 103 loads both from the launcher;
7110 and the gauge format 11146 come from the package (`gauge.c` falls
back to the original's `ds:0x0F27` "%d %%"); `_setup32.dll` keeps
7110/7111/7112/11146 and DIALOG 7500.

## 2026-11-13: running the engine directly (no launcher) -- not supported

Owner tests: the standalone 3.00.117 engine and Reading Blaster 9-12's
own `INSTALL.EXE` (3.00.104-era, 678,400 B) run directly on the
package install but end with "Can't Create Program Group" -- also with
the shortcut helper beside `INSTALL.EXE` as `_WUTL95i.DLL` and renamed
`_WUTL95.DLL`. The engine's only shortcut back ends are `_WUTL95.DLL`
(`Wgrp95*`) and Program Manager DDE; the folder it probes in a direct
run is not the engine's own and was not traced (Process Monitor, filter
"Path contains WUTL95", would show it). `_isenv31.ini` is not involved
(environment block only). A direct run also gets the user's switches
untranslated (the launcher qualifies `-f`, maps `[Mif]`, passes its own
switches / `_INS0432.INI`) and no `is3x86.dll`. Supported route: the
launcher, which the MSI's `NtVdm64` mapping reaches from any 16-bit
stub -- including uninstall entries that call one: Reading Blaster's
`RB9_12` UninstallString is `<pkg>\setup.exe -funiRBM.ins` (16-bit
3.00.098 stub; field-tested through the mapping 2026-11-13: Apps >
Uninstall runs the port and the uninstall script).

Control (owner, 2026-11-13): the same package reinstalled over the
direct-run copy, but started through the current `setup32.exe`
(`-is3pkg"<pkg>\setup.exe"`, self-elevating build), creates the program
group and shortcuts. So the port has no regression; only direct engine
runs lack them.

## 2026-11-13: IS3 branding across launcher revisions

Version strings of the 16-bit IS3 `SETUP.EXE` stubs on the test machine
(owner's observation: the product was renamed and the company too, in
1996, mid-life):

| launcher | ProductName | CompanyName / LegalCopyright |
|---|---|---|
| 3.00.077, .078, .079 | `InstallSHIELD` | Stirling Technologies, Inc.; "1990-1995 Phone : (708) 240-9111" |
| 3.00.095 | `InstallShield` | Stirling Technologies, Inc.; 1990-1995, (708) |
| 3.00.098, .104, .107, .116, .118 | `InstallShield` | InstallShield Corporation, Inc.; "1990-1996 Phone : (847) 240-9111" |

Two separate changes: the spelling between 3.00.079 and 3.00.095, the
company (and copyright year, and the support number's area code) between
3.00.095 and 3.00.098. `LZWSERV.EXE` 2.0.050 still says "Stirling
Technologies, Inc. 1993". Consequence for the MSI: `ntvdm64.dll`
compares `ProductName` case-sensitively, hence the second key
`INSTALLSHIELD3A` (`InstallSHIELD`).

## 2026-11-13: silent mode (-r / -s) is the engine's; the launcher forwards it

The 3.00.116 engine (`INSTALL.EXE` from the repo's `_INST32I.EX_`)
carries the IS silent-mode machinery: strings `setup.iss` (0x93C80,
0x960BC), `setup.log` (0x96078), section `InstallShield Silent`,
`DlgOrder`, `ResponseResult`, `SILENTNOTPOSSIBLEVALUE`, and "Failed
silent installation. May be failed to allocate Memory." (0x938C0); its
command-line parser has `r` (0x402326) and `s` (0x40234C) cases, and
the `setup.iss` writer is the WPPS cluster from 0x45F85F. The launcher's
part, as in the original: `-s` suppresses the bootstrap dialog (engine
gets `-c`, not `-cx`), and the user's arguments go first on the engine
command line unchanged (`is3_build_cmdline`), so `-s` / `-r` reach the
engine. Not traced: where this engine reads/writes `setup.iss` and
`setup.log`. Not field-tested through the port. With self-elevation, a
silent run from a non-elevated process still raises one UAC prompt.

### 2026-11-13 follow-up: `-r` works only in later engines (field test)

Owner ran `setup -r` in Abrams' `DISK1` with the MSI installed. Task
Manager showed the engine started as `_ins0432._mp -r -fC:\...\DISK1\SETUP.INS
 -z1 -cx -x` (so the mapping's `%c`, the self-elevation relaunch and
`is3_build_cmdline` all pass `-r`; note the mapped process keeps the
16-bit stub's path as argv[0]: `"<pkg>\SETUP.EXE" -is3pkg"<pkg>\SETUP.EXE"
-r`). No `setup.iss` anywhere, during or after a completed install.
Abrams' engine 2.20.908: the parser sets the silent-playback flag
`0x4916C0` (`0x402083`, tested in ~20 places) but **nothing sets the
record flag `0x491604`** (only cleared at `0x401DE7` / `0x40457D`), so
`-r` is a no-op there although the recorder (`0x449349`: default path
`GetWindowsDirectoryA` + `setup.iss`, header via `0x449A66` ->
`0x44A64F` "Response File") is present. Engine 3.00.116 sets both
(`r` 0x402329 -> `0x49DBF4`, `s` 0x40238F -> `0x49DCB8`, the latter only
when a space follows). Which revision added `-r` is not known.

### 2026-11-13: silent record / playback on Reading Blaster 9-12

`setup -r` (MSI mapping) recorded `C:\Windows\setup.iss` (498 B: `DlgOrder`
SdWelcome, AskDestPath `szPath=C:\Program Files\Davidson\RB9_12`,
AskYesNo x3, MessageBox, SdFinish), so its engine records. `setup -s`
then wrote `<pkg>\setup.log` with `ResultCode=-1` and installed nothing:
playback reads `<script folder>\setup.iss` (3.00.116 code: the `-s`
branch builds it from the script path `0x49DC08` + `setup.iss`), and the
recording was in the Windows folder. Engine `-f` case (3.00.116
0x402156): `-f1<path>` -> response file `0x49DC68`, `-f2<path>` -> log
file `0x49DD5C`, `-f3<x>` -> a local, plain `-f<path>` -> script
`0x49DC08` and its folder `0x49DD00`. The launcher's `-f` case (original
v116 0x0E4F, RB 0x0C8B; port `parse_launcher_switches`) does not test a
digit, so `-f1...` is taken as the script name and the launcher's own
`-f<SETUP.INS>` is dropped: unusable through the launcher, then and now.
Procedure: copy `setup.iss` beside `SETUP.INS`, run `setup -s`. Recorded
`szPath` is the 64-bit `C:\Program Files`; playback has no dialogs, so
the port's (x86) display fix cannot apply.

Field result (owner, 2026-11-13): with `setup.iss` copied beside `SETUP.INS`
and `szPath` hand-edited to the (x86) folder, `setup -s` installs Reading
Blaster silently (`ResultCode=0`; files in `Program Files (x86)\Davidson\RB9_12`,
Start-menu group, `RB9_12` uninstall entry). The earlier interactive `-r`
install had gone to the 64-bit `C:\Program Files\Davidson` (empty folder left
after its removal): Reading Blaster's default destination is NOT
redirected to (x86) by `is3x86.dll` (open, see HANDOFF).

## 2026-11-13: Reading Blaster's (x86) gap -- the literal in `SETUP.INS`

Reading Blaster 9-12's `SETUP.INS` (69,935 B, compiler "3.00.076" in the
`_MRQ` trailer) holds exactly one path literal "Program Files", at file
offset 0xF0D, in `25 01 | 52 4F 00 | 62 02 00 | 61 0D 00 "Program Files"`
= op 293 string concat: `s4F = s2 (TARGETDISK) ^ "Program Files"`,
followed by `s50 = s4F ^ "Davidson\RB9_12"` (the other "program files"
hits are the status text "Copying program files..."). No API sees the
literal, so neither the dialog-text rewrite nor the script
`GetPrivateProfileStringA` rewrite (Rugrats) reaches it.
Ways considered:
- same-length substitution: impossible cleanly (inline `61 <len> text`
  literals; "PROGRA~2" is shorter and the gap cannot be filled with a
  parseable no-op);
- an engine system variable holding the (x86) folder: none (neither
  3.00.116 nor 2.20.908 contains `ProgramFilesDir`);
- a longer literal: the file ends in a table of absolute offsets
  (`u32 offset, u16` pairs before `_MRQ`; one entry, at 0xF5C4, points
  into the 0xF00..0xF40 area), and header word 0 (0xC9B8) may be a
  checksum, so inserting bytes needs the table format and the checksum
  first;
- in-place change of the destination buffer when `AskDestPath` shows it
  (the `SetDlgItemTextA` hook already sees the pointer): would cover any
  title regardless of how the default is built, if that buffer is the
  builtin's own and large enough -- not traced.

### AskDestPath buffer, traced (Reading Blaster's engine 3.00.104)

`AskDestPath` builtin `0x44D526` (keys `AskDestPath-%d` 0x498198,
`szPath`, `Result`): silent mode reads `szPath` into the local
`ebp-0x8B0` (1,024 B) and returns; otherwise `0x46942C` copies the
script's path variable into `ebp-0x8B0`, the runner `0x4326E6(ctx,
title, msg, path, ...)` shows dialog 10201 (0x27D9), and `0x469ABE`
copies `ebp-0x8B0` back into the script variable (the result); `-r`
records `szPath` from the same buffer. The runner keeps a global
struct `G = [0x49F9B4]`: `lstrcpyA(G+0x111, path)` (0x43274A; field
0x105 B up to `G+0x216`, message at +0x216, title at +0xA20), dialog,
then `lstrcpyA(path, G+0x111)` (0x4327B3). Dialog proc 0x432F34:
WM_INITDIALOG copies `G+0x111` to the edit copy `G+0xC` (0x4340D9,
0x105 B), shows a stack copy through `0x466B2F` -> `SetWindowTextA` on
control 201; Next copies `lstrcpyA(G+0x111, G+0xC)` (0x432F81). A
second runner/proc pair uses `[0x49F9B8]` (0x43385A, same layout).
`AskPath` is 0x429E4B (`AskPath-%d`).
Consequence: the text the port's `SetWindowTextA` hook sees is a
temporary, so rewriting it in place changes only the display. Every
hand-over of the path is `lstrcpyA` (engine import) into fixed
261/1,024-byte fields, so a WOW64-only `lstrcpyA` hook in builtin frames
that rewrites a source equal to / starting with `%ProgramW6432%\` would
make dialog, result, `TARGETDIR` and recordings agree. Risk:
`lstrcpyA` has no size; an exactly sized destination elsewhere would
overflow by 6 bytes (not seen in the traced paths).

### Survey: where IS3 scripts take their default folder (2026-11-13)

Every `SETUP.INS` on the test machine with an IS3 trailer (`_MRQ` +
compiler version; IS5 scripts have none and are left to Windows' IS5
support), scanned for inline literals `61 <len> "Program Files..."` and
`SETUP.INI` values:
- literal (dialog rewrite display-only, not redirected): Full Tilt
  `WIN95` (3.00.061) and its SC2K sampler, Reading Blaster (3.00.076),
  the AT&T `NSD3245E` add-on (3.01.077; also `Product Path=Program
  Files` in its SETUP.INI), Acrobat Reader add-ons (3.00.077,
  `Program Files\Common Files\Adobe\Capserve`);
- `SETUP.INI` `Default_DestinationDirectory=Program Files\...`
  (redirected by the 2026-11-12 INI rewrite): Rugrats, Rugrats Activity
  Challenge;
- neither (no Program Files default): NICKOMATIC / Kids Print
  (`Mattel Media`), Nicktoons (3.00.071), the Reader Rabbit titles
  (3.00.062 / 3.00.077), Fontographer (3.00.071), Abrams (2.20.902),
  Stellaluna (3.00.070), QuickTime, WSGGC.
Silent playback reads `szPath` with `GetPrivateProfileStringA` inside the
builtin (RB 3.00.104: `AskDestPath` -> `0x45F086` -> `0x45F386`), which
the existing INI rewrite already redirects, so a recorded
`C:\Program Files\...` should play back as (x86) -- predicted, not
field-tested (the owner's run used a hand-edited `szPath`).

Implemented 2026-11-13 (owner: "Implement it"): `x86redir.c` `hook_lstrcpyA`,
engine image only, WOW64, dispatch pattern found, `from_script` frame walk,
source = ProgramW6432 followed by `\`, `/` or end (`pf64_prefix`, no read
past a NUL), result < MAX_PATH. Harness `re/hkcpy_test.c`: 11/11 (literal
default, bare folder, Common Files, lower case; untouched: (x86), "Program
Files Extra", mid-path, short/empty, the engine's own copy, too long).
`hkini` 9/9 and `hkredir` PASSED with the new DLL. Not field-tested.

Field test (owner, 2026-11-13, launcher built with the hook, run with
`-is3pkg`): Reading Blaster recorded with `-r` -> `szPath=C:\Program Files
(x86)\Davidson\RB9_12` without editing; played back with `-s` ->
`ResultCode=0`, 27 files in `Program Files (x86)\Davidson\RB9_12`, no
64-bit `Program Files\Davidson`, Start-menu group with 8 shortcuts,
`RB9_12` uninstall entry. Not yet retested: Full Tilt (literal default),
and silent playback of an old 64-bit `szPath` through the INI rewrite.

### `-r` across engine revisions (2026-11-13)

Full Tilt's engine (`WIN95\_INST32I.EX_`, `install.exe` 617,984 B,
FileVersion 3.00.077; its silent header is still spelled
`InstallSHIELD Silent`): the parser sets the silent flag `0x48B728`
(`0x401F4D`) but nothing sets the record flag `0x48B678` (cleared at
`0x401CFD` / `0x40418D` only), so `-r` is a no-op -- the owner's `-r` run
produced no `setup.iss`. Summary of the engines read:

| engine | `-r` | `-s` |
|---|---|---|
| 2.20.908 (Abrams) | no (`0x491604` never set) | yes (`0x402083`) |
| 3.00.077 (Full Tilt) | no (`0x48B678` never set) | yes (`0x401F4D`) |
| 3.00.104 (Reading Blaster, Rugrats) | yes (field-tested) | yes (field-tested) |
| 3.00.116 (repo reference) | yes (`0x402329`) | yes (`0x40238F`) |

Recording appeared between 3.00.077 and 3.00.104.

Regression (owner, 2026-11-13, launcher with the `lstrcpyA` hook): Full Tilt
installs to `C:\Program Files (x86)\Maxis` (188 files), uninstall entry
`C:\Windows\uninst.exe -f"C:\Program Files (x86)\Maxis\FullTilt\DeIsL1.isu"`,
4 Maxis shortcuts, no 64-bit `Program Files\Maxis`.

## 2026-11-13: the disk-meters panel (`VBarClassName`)

The engine's panel with three vertical bars (files, disk transfer, free
space with the "Low" sign) is created by the engine itself, not from
`_ISRES.DLL` (no dialog there holds `ISBarCls`). Reading Blaster's
engine 3.00.104: `RegisterClassA` at `0x4720D5` (style 3, window
procedure `0x471D1B`, extra bytes 4/4, cursor IDC_ARROW,
`hbrBackground = 0x10` = COLOR_BTNFACE + 1, class "VBarClassName"
0x498F48), created at `0x47199E` (window name "VBarWindowName").
The same class name and `RegisterClassA` import are in every engine
read (2.20.908, 3.00.077, 3.00.095, 3.00.104, 3.00.116). The panel's
icons (`LoadBitmapA` + `BitBlt`) have the Windows 95 face `#C0C0C0` as
background, so on today's near-white face they show gray boxes.
Other engine classes seen: `ISINSTALLSCLASS` (main), `ISBarCls`
(progress bar, created over dialog control 1500 at `0x45DDED`),
`ISTWinCls`, `Tbx20cls`, `2xImageClsName`, `DlgcacClsName`,
`FWinClassNm`, `CutClsName`; `FBT32ISCLS` / `FBT16ISCLS` are only
looked up (FindWindow-style), not created.
Port (owner choice: panel gray, not remapped icons, which would make
the "Low" sign hard to see): `is3x86.dll` `hook_RegisterClassA` gives
`VBarClassName` registered with COLOR_BTNFACE + 1 a `#C0C0C0` brush.
Harness `re/hkvbar_test.c` 5/5. Not yet field-tested.

Field run (owner, 2026-11-13): with only `VBarClassName` gray, each bar
got a gray frame and the rest of the panel stayed near white. The bars
are child windows; their parent is the engine class **`FWinWindowNm`**
(the engine swaps its two strings: `FWinWindowNm` is the registered
class, `FWinClassNm` the window title), registered at `0x415089`
(window procedure `0x414DF8`, `hbrBackground = 0x10` = COLOR_BTNFACE
+ 1, name copied from `0x496C60`), created at `0x4142D4`; the three
bars follow at `0x41438D` / `0x4143C7` / `0x4143FB` via `0x47191F`.
Present in every engine read. The hook now grays both classes;
harness 7/7. Field-tested (owner, 2026-11-13, Nicktoons Nick Tunes, engine 3.00.095,
with the `src32` launcher): the whole panel is gray and the icons blend in; the bars,
separators and "Low" sign are unchanged. (A run through the MSI
mapping showed no change: the installed launcher predates the hook.)

The panel is optional: only scripts that enable it create `FWinWindowNm`
(owner: Rugrats does not; Nicktoons Nick Tunes does). Where it is never
created the `RegisterClassA` hook has nothing to change.

### The panel's size (2026-11-14, owner: slim it as at 800x600)

v104 `0x414F7E` (called from the panel builder `0x414168` at
`0x414184`): `GetSystemMetrics(SM_CXSCREEN)` > 900 -> unit width
`[0x496C30]` = cx / 24 and `[0x496C34]` = cy / 7; > 700 -> cx / 22, cy /
7; else cx / 18, cy / 6. The panel (`CreateWindowExA` at `0x4142D4`,
style `0x46800000`, at 0,0; placed later) is `3 * [0x496C30]` wide and
bitmap height + `[0x496C34] / 6 + [0x496C34]` tall; the bars use the
same units. 800x600 -> 108 px wide; 3440x1440 -> 429 px. Signature
`B9 18 00 00 00 99 F7 F9 A3` found once in every engine on the owner's
machine from 2.20.908 to 3.00.118 and in 5.00.200 .. 5.00.221 (not in
5.10 / 5.5x).

## 2026-11-17: status dialog by screen width

v116 `0x45D130`: `[ebp-0xA4]` = 0; `push 0 / call [GetSystemMetrics] /
cmp eax,0x384 / jle` -> above 900 px `[ebp-0xA4]` = 10; then the three
status dialogs are `10301 / 10302 / 10303 + [ebp-0xA4]` (`add eax,0x283D`
..). `_ISRES.DLL` (Acrobat 3.0 and Rugrats identical): 10301 / 10302
no caption, 10303 captioned "Setup", 210 x 67 DLU, MS Sans Serif 8;
10311 / 10312 / 10313 the same at 218 x 67 (69) DLU, MS Sans Serif 10.
So 1024x768 and up got the large form on Windows 95 too. The compare
appears once in every IS3 engine on disk (2.20.908 .. 3.00.118; also in
IS5 5.00.x). Port: `x86redir.c` `find_stat_width` (owner: as at
800x600).

## 2026-11-13: the "Setup" status window (DIALOG 10303 / 10313)

Some scripts show a small captioned progress window (title "Setup")
inside the main window: `_ISRES.DLL` status dialogs 10301-10313 hold
statics 1400 / 1450 and control 1500, which the engine replaces with
an `ISBarCls` gauge (`0x45DD5F` in 3.00.104); 10303 / 10313 are the
WS_CHILD + WS_CAPTION ones, so on today's Windows they get a modern
light caption and near-white face. Port (owner request: Windows 95
navy title bar and gray face, Cancel left alone): `is3x86.dll`
`maybe_status`, called from the `CreateDialogParamA` /
`CreateDialogIndirectParamA` theme wrappers, subclasses a dialog that
is WS_CHILD with a full caption and has controls 1400, 1450 and 1500;
it answers `WM_CTLCOLORDLG` / `WM_CTLCOLORSTATIC` with `#C0C0C0` and
paints the caption strip `#000080` with white `lfCaptionFont` text
after the default `WM_NCPAINT` / `WM_NCACTIVATE` / `WM_SETTEXT`.
Styles in the 3.00.1xx `_ISRES.DLL`: 10300 `0x94C800C0` (popup,
excluded), 10301 / 10302 / 10311 / 10312 `0x40000040` (WS_CHILD |
DS_SETFONT, no caption), 10303 / 10313 `0x40C000C0` (child + caption).
Owner, same day: the captionless variants get the gray face too, so the
match is WS_CHILD + 1400/1450/1500 and the caption is painted only when
WS_CAPTION is set. Harness `re/hkstat_test.c` 11/11 (subclass, both
brushes, caption pixel, captionless variant, non-matching and top-level
dialogs untouched). Themed buttons fill the corners outside their rounded
face with the parent's `WM_CTLCOLORBTN` brush (white by default), so that
message is answered gray too. Field run (owner, 2026-11-13): captioned
window shows the navy caption, gray face and clean Cancel corners;
the captionless variant ("Copying program files...") shows the gray face
and clean Cancel corners.

Then (owner): the status dialogs ignore the manifest. The theme wrappers
read the template first (`tmpl_is_status`: WS_CHILD plus controls 1400,
1450, 1500; DLGTEMPLATE and DLGTEMPLATEEX, DS_SETFONT block skipped) and
create a match without activating the Common Controls 6 context, so its
Cancel is the classic user32 button. Controls in the `_sys1` 32-bit
`_isres.dll`: 10301 / 10303 / 10311 / 10313 have Cancel (id 2); 10302 /
10312 have only statics 1400 / 1450 / 1500 / 1501. Harness 21/21 with
that DLL. Not yet field-tested.

## 2026-11-13: wizard dialogs in the Windows 95 look

Owner decision after the status windows: the wizard dialogs drop the
visual styles and take the Windows 95 gray; message boxes and the
About box stay as they are; title bars (non-MDI, DWM-drawn) stay;
nothing under High Contrast.

Dialog inventory, `_sys1` 32-bit `_isres.dll` (51 dialogs, all default
class, none DLGTEMPLATEEX): wizard pages 10102-10207 and 12001-12033
(`0x90C800C0` / `0x80C800C0` etc., top-level), 10300 "Exit Setup"
(`0x94C800C0`, the cancel prompt), status 10301-10313 (child), 10400
"Read Only File Detected", 10401 "Not Enough Disk Space", 10500
"Choose Folder". The engine image's only dialog is 10106 "About
InstallShield" (`0x80C80040`, Is3Engine `setup32.exe` = 3.00.117).
Its window-menu item (id 1000) is NOT captioned like the box: the
engine appends `_isres.dll` STRING 11182 (0x2BAE; `AppendMenuA` at
`0x405EEB`; the other menu path `0x46DD2D` takes 11412 / 0x2C94), which
reads "About..." in every `_isres.dll` checked (repo `_sys1`, RAG 32).
The box is opened by `0x401DB1` (`DialogBoxParamA(.., 0x277A, owner =
the window that got SC 1000, 0x4029B6)`), whose procedure never sets its
caption. So the box's caption begins with the item's words; it does not
equal them (2026-11-17, `tbar.c` `is_about`).

2026-11-14 (owner): the About box takes the Windows 95 look too, and the
visual styles are dropped. Message boxes: user32 builds them itself and,
since Vista, paints the text on a white panel above the button strip with
or without Common Controls v6 (unhooked harness box: all four client
corners `#FFFFFF`; owner: Windows 7 classic too, High Contrast the
exception). Its children on Windows 11: Button id 2 "OK" (MB_OK),
Static id 20 (icon), Static id 0xFFFF (text). A thread-local `WH_CBT`
hook (`HCBT_CREATEWND`, class atom 32770, the caption, which an ANSI
hook receives translated) subclasses it; `src32/w95box.c`.

Port: `tmpl_kind` reads the template before creation (TM_STATUS as
before; TM_CLASSIC = not WS_CHILD and an empty class field). TM_CLASSIC
from any module but the engine image is created without the Common
Controls 6 activation context, and its DLGPROC is replaced by
`grey_dlgproc`, which learns the real procedure from `g_grey_next` on
the dialog's first message (inside the create call) and keeps it in
the property `IS3X86_GreyDlgProc`; for `WM_CTLCOLORDLG` / `STATIC` /
`BTN` it returns `#C0C0C0` only when the real procedure returned 0.
`DialogBoxParamA` and `DialogBoxIndirectParamA` are covered as well as
the CreateDialog pair. `classic_ok()` (`SPI_GETHIGHCONTRAST`) gates the
wizard, status and disk-meters grays. Harness `re/hkstat_test.c` 32/32.
Not field-tested; High Contrast path untested.

Field run (owner, Barbie from a mounted drive, 2026-11-13): dialog gray,
but the classic push buttons near white and the bitmap in a near-white
frame. Classic user32 buttons paint with the system button face, which
is near white today and cannot be changed per window. The frame is the
engine's bitmap control: 3.00.117 `0x4528CF`..`0x45292F` fills the
control rectangle with `CreateSolidBrush(GetSysColor(COLOR_BTNFACE))`
(`COLOR_WINDOW` when the flag at `0x4984AC` is clear; an explicit color
from the control's data when its flag bit 8 is set, not traced further) and then centers the bitmap. Other engine
`GetSysColor(COLOR_BTNFACE)` callers (`0x40A845`, `0x40AA87`, `0x441E00`,
`0x441FC3`, `0x442A46`, `0x45DD2C`, `0x45E640`, `0x45F4FB`) all paint
engine controls. Port: an engine-image `GetSysColor` hook answers
`COLOR_BTNFACE` with `#C0C0C0` (not under High Contrast), and push
buttons in the gray dialogs and status windows are subclassed and drawn
as Windows 95 drew them. Harness 36/36; offscreen render of 10103 shows
the bevelled gray buttons and the default frame. Field-tested (owner,
2026-11-13, Barbie Print'n Play): Destination page, Exit Setup and the
captionless status window all gray with Windows 95 buttons, the bitmap
frame gray, title bars as Windows draws them.

Choose Directory (owner, same day): `_ISRES.DLL` DIALOG 10500 "Choose
Folder" is an old-style `GetOpenFileNameA` template (`OFN_ENABLETEMPLATE`,
no `OFN_EXPLORER`; v104 `0x41CBB5`), so comdlg32 creates it itself and
the dialog wrappers never see it. Port: a non-Explorer file dialog is
called outside the Common Controls 6 context, with `OFN_ENABLEHOOK` and
`grey_ofnhook` (calling the engine's hook first when it had one). Harness
`re/hkofn_test.c` 11/11 on the real `_isres.dll`. Not field-tested.

Frames, edges and scroll bars (owner, same day): the captionless message
dialog `_ISRES` 12012 (`0x80400040`, WS_POPUP | WS_DLGFRAME, statics
1001 icon and 710 text) showed a near-white band: user32 draws a dialog
frame from COLOR_3DLIGHT / COLOR_3DFACE. Window scroll bars, sunken
client edges and combo buttons come from the same system colors, drawn
inside user32 (not through the engine's imports). The port draws them
again after user32 (frame after `WM_NCPAINT` / `WM_NCACTIVATE`; scroll
bars after the messages that can change them, or when `GetScrollBarInfo`
changed). DIALOG 10500 holds no "Network..." button: comdlg32 adds it
(psh14, 1037) after the hook's `WM_INITDIALOG`, so controls are also
taken on their first `WM_CTLCOLOR*`. Scrollable text boxes: 12007, 12016,
12029, 12030 (read-only multi-line edits, 12007 / 12016 / 12030 with both
bars). Harnesses hkstat 40/40, hkofn
15/15. Not field-tested.

Captioned child windows (owner, same day: the Win95 navy title bar on the
remaining user32-drawn captions). The engine's `CreateWindowExA` calls in
3.00.117: `ISINSTALLSCLASS` `0x404DA4` (`0x86030000`, the main window, no
caption; **correction 2026-11-17:** in Rugrats' 3.00.104, seen running
with `re/tbarwatch.exe`, the visible unowned 0x86030000 background with
the taskbar button is class `InstallShield_Win`, and `ISINSTALLSCLASS`
is a hidden 0x84000000 window owned by it; 3.00.117 not rechecked, but
it has both names, as every engine after 3.00.078 does), `DlgcacClsName` `0x4108D4`, `FWinWindowNm` `0x4143C2`
(`0x46800000`, the disk panel), `CutClsName` `0x41585E`, `button`
`0x43865E` (style from the caller), `2xImageClsName` `0x4520C1`,
`ISBarCls` `0x45F1B7`, **`ISTWinCls`** `0x46E967` (style = caller's |
`0x04FD0000`: WS_CLIPSIBLINGS | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME |
min/max boxes, with `0x40000000` WS_CHILD: an MDI-style child),
`Tbx20cls` `0x470522` (from `0x44000000`), `VBarClassName` `0x47335B`.
No MDI APIs are imported. Port: `th_CreateWindowExA` hands any WS_CHILD +
full WS_CAPTION window to `cap_proc` (frame, navy caption, icon, title,
Windows 95 caption buttons). Harness hkstat 44/44. Not field-tested.

Themed scroll bars on hover (owner field report, Browse dialog, same
day): with uxtheme active in the engine process, a window's scroll bars
are themed and their hover states fade in from uxtheme's own timers, so
a repaint after the window's messages loses (`re/hkofn_test.c` read
`#E7E7E7` / `#EAEAEA` on the arrow after `WM_NCMOUSEMOVE`). Switching the
window's theme off (`SetWindowTheme(h, L"", L"")`) makes user32 draw
it classic, and the Windows 95 paint then holds (`#C0C0C0`).

Scroll bar clicks (owner field report, Barbie's Browse, same day: white
track while scrolling, no pressed arrows). `DefWindowProc`'s
`WM_NCLBUTTONDOWN` on `HTVSCROLL` / `HTHSCROLL` enters user32's modal
tracking loop, which draws the bar itself, classic, from the current
system colors (the track dither is white / `#F0F0F0`, so it reads as
white), and `GetScrollBarInfo` showed no `STATE_SYSTEM_PRESSED` part to
a repaint after `WM_VSCROLL`. Port: `sb_track` in `x86redir.c` runs the
loop instead and keeps the pressed part / thumb position for `sb_draw`.
The edit control (12029) and the list box (10500 lst2, 1121) both
scroll from `HIWORD(wParam)` of `SB_THUMBTRACK` (harness-checked), so
the missing user32 track position (`SIF_TRACKPOS`) does not matter to
them. A dropped-down `ComboLBox` holds the capture; a click on its
scroll bar arrives as `WM_LBUTTONDOWN` outside the client area, and the
list box hands it to itself as `WM_NCLBUTTONDOWN` (harness: with only
the `WM_NCLBUTTONDOWN` path hooked, the Drives list scrolled and showed
the pressed arrow). The held page area on Windows 95 is the track
inverted (`InvertRect`; Wine `NOTPATCOPY`): white / `#C0C0C0` dither
becomes black / `#3F3F3F`.

Selection highlight routes on Windows 11 (owner request: Windows 95
navy; harness-found). A plain user32 list box draws a selected row's
text cell with `SetBkColor` + `ExtTextOutW` and the rest of the row with
`FillRect(GetSysColorBrush(COLOR_HIGHLIGHT))`, which goes out through
user32's `GDI32!PatBlt` / `PolyPatBlt` imports (only the text cell came
out navy until those were wrapped). An edit's text and selection never
reach user32's imports: no `SetBkColor` / `ExtTextOutW` call with the
highlight arrived there while a selected edit painted; the LPK edit
callbacks (`lpk.dll` is a 2.5 KB forwarder to GDI32; the code is in
`gdi32full.dll`) read `USER32!GetSysColor` through gdi32full's own
import and set the color internally. comdlg32's old-style Drives /
Directories lists are owner-drawn with its own `GetSysColor` /
`SetBkColor` imports; their folder and drive bitmaps get the highlight
as background when comdlg32 maps them at dialog set-up (outside any list
paint). The focus rectangle on a selected item is the XOR dot pattern
(dotted `#FFFF7F` on navy). Harness note: a harness exe that plays the
engine image has its own `GetSysColor` and `GetProcAddress` patched, so
"today's highlight" must be read before `is3x86.dll` loads.

Window fade (owner field recording, same day). The owner's "brief light
blue flicker when highlighting fast and when dialogs open or close" was,
frame by frame (60 fps HDR capture tone-mapped with ffmpeg's zscale /
tonemap), Windows 11's open / close fade: Choose Directory blended over
~8 frames into Destination and back, the navy row passing through light
blues. The selection itself never changed color while scrolling (frames
187-192). A screen-watcher thread that only watched inside an open
dialog could not see it. `DwmSetWindowAttribute(h, 3 /*
DWMWA_TRANSITIONS_FORCEDISABLED */, TRUE)` before the first show removes
the fade for that window only.

PolyPatBlt entry size (2026-11-14). user32 (SysWOW64, Windows 11) calls
GDI32 `PolyPatBlt(hdc, rop, entries, count, 0)` for FillRect / DrawEdge
work with 24-byte entries: x, y, cx, cy, HBRUSH, and a sixth DWORD
(seen 0). Wine declares POLYPATBLT as 20 bytes. A wrapper that copies
entries must use the 24-byte stride, or GDI reads shifted rectangles
(observed: a large white fill through a combo box's CS_PARENTDC DC, and
group-box frames filling over push buttons). Not verified on Windows
7/8; the port's wrapper is installed only where win32u.dll exists.

Stored members in `_SETUP.LIB` (2026-11-14, InstallShield Express 2.01's
own setup package). Its 17 members are kept uncompressed: in this
reader's record frame, byte `+0x24` is `0x10` (0 in every compressed
library seen) and csize == usize. Reading them as DCL made the engine
check report "could not classify _ISRES.DLL", which the launcher shows
as Error 112. `is3lib.c` now copies such members as they are (both
conditions required). That package: engine `_INST32I.EX_` 3.00.111,
members INSTALL.EXE / LZWSERV.EXE / WUTL95i.DLL / BOOT16.EXE (no
BOOT32.EXE), `_ISRES.DLL` 32-bit, and an `UNINST.EXE` 2.20.924.0 that is
not byte-identical to ISX 2.12's.

Standalone engine 2.20.903 (2026-11-14, owner's
`Downloads\is2setup\setup.exe`, 621,056 B): "InstallShield Engine EXE"
2.20.903.0, Stirling Technologies, linked 1995-09-07; the bare engine (no
overlay, no package), like the standalone 3.00.117. Static read only:
no `_INS0432.INI` string (command-line handoff, as v104 and Abrams'
2.20.908); `LOGO_MSG_LOGOCLOSE`, `uninst.exe` / `unin%.4x.exe`,
`_WUTL95.DLL`, `_iserr31.ini`, `NOCTL3D` present; imports ADVAPI32, GDI32,
KERNEL32, USER32, VERSION, WINSPOOL.DRV, comdlg32. is3x86's script
dispatch pattern (`find_dispatch`) matches 3 sites (0x41D6B5, 0x41D6D0,
0x41D7F1), as in 3.00.111 (ISX 2.01's engine, 3 sites); no v061 shell
check. So the launcher and is3x86.dll should treat it like 2.20.908.

**3.00.117 has no dispatch sites.** The same scan finds 0 in ISX 2.12's
`_INST32I.EX_` engine (3.00.117.0, 634,880 B): is3x86.dll's
`g_ndispatch`-gated hooks are off for that version -- the script-only
"NT 4.0" GetVersion answer, the script `GetPrivateProfileStringA`
Program Files rewrite and the `lstrcpyA` literal-default rewrite.
Reading Blaster (standalone 3.00.117) still installed to Program Files
(x86) through the AskDestPath path; a 3.00.117 package whose script
checks the OS version, or takes its folder from SETUP.INI, is untested.
Next step: find 3.00.117's builtin-call sequence (its pattern differs).

Launcher DIALOG 7500 (owner, same day): gray face via its own dialog
procedure and the gauge's edge colors; `re/bootw95_test.c` 5/5.

Windows note: on this Windows 11 build a `MessageBoxA(..., MB_OK)` box's
single button has id 2 (IDCANCEL); `WM_COMMAND IDOK` posted to the box is
ignored, while the box still returns IDOK when the button is pressed.

## 2026-11-14: Exit Setup shows itself; the background bitmap dissolve

Exit Setup (DIALOG 10300). 3.00.117 `0x46429F`..`0x4642B2`:
`DialogBoxParamA(.., 10300, .., 0x464428, ..)`. Its procedure's
`WM_INITDIALOG` ends with `ShowWindow(hDlg, SW_SHOW)` at `0x4644EC`,
after `0x440DDF` and `EnableWindow` / `SetFocus` on its button. So the
prompt is on the screen before `WM_INITDIALOG` returns; the dialog
manager's own show comes later. Port consequence: see src32/README
"Seamless page changes", fix 2026-11-14.

Background bitmap dissolve (owner report: on a period PC Rugrats' Broderbund
background dissolved into view). It is the engine's own effect. v104
(Rugrats) `0x464C2A`, 3.00.117 the same code near `0x465770`; it is the
only `CreatePatternBrush` call site in either engine image.
`dissolve(hdc, x, y, cx, cy, hbm)`:
- memory DC A holds the bitmap; memory DC B gets a copy of the screen
  area (`BitBlt` SRCCOPY from hdc); an 8x8 mono bitmap is cleared to
  black (`PatBlt` BLACKNESS);
- `srand(0x21)` (fixed seed: the same pattern every run);
- `steps` times: `pixels` times `SetPixel(mono, rand()%8, rand()%8,
  white)` (cumulative, repeats allowed), `CreatePatternBrush(mono)`
  into B, `BitBlt(B, 0, 0, cx, cy, A, 0, 0, 0xCA0749)` (PSDPxax: bitmap
  where the pattern is white, B elsewhere), `BitBlt(hdc, x, y, cx, cy,
  B, 0, 0, SRCCOPY)`, brush deleted;
- a final `BitBlt(hdc, .., A, SRCCOPY)` draws the whole bitmap.
`steps` / `pixels` are globals (v104 `0x49F9FC` / `0x49F9F8`) set by
`0x464971` from `GetSystemInfo().dwProcessorType`: 386 (0x182) 18 x 5,
486 (0x1E6) 24 x 4, anything else (Pentium) 18 x 5. There is no
`Sleep`, timer or `GetTickCount` anywhere in it: its length is only how
fast the CPU and video card run 2 x `steps` full-size blits (period
hardware: a visible dissolve; today microseconds). The same function
`0x464971` stores the "dissolve on" flag (`0x498C14`; returns the old
value; 8 callers `0x40FA13` .. `0x41919F`, untraced, so which script
option turns it on is not known); the background window's bitmap paint
(`0x4645CA`..) calls the dissolve when the flag is set (`0x46465E`),
then draws the bitmap with one plain `BitBlt` either way (`0x464730`). A second
caller at `0x4514C1`, untraced. Under DWM the whole loop also lands
inside one composed frame, so even a slow-ish run would show only the
end. Paced since 2026-11-14 (owner "yes"): src32/fxpace.c.

Script switch (v104): `0x464971(1)` comes from the Enable builtin's case
at `0x4189DF`, `0x464971(0)` from Disable's case 17 (`0x4192C5` cmp
0x11); the other callers save and restore the value around dialogs
(`[0x49683C]+0x138`). So in the 3.x engines the transition is an on/off
Enable/Disable option (number 17), not a choice of effects.

### Transitions in every engine found (survey 2026-11-14)

The 30 `_INST32I.EX_` on the owner's machine hold 10 distinct engines
(`src32/is3unpack.exe`, then objdump): 2.20.908 (Abrams), 3.0.95
(Fontographer), 3.0.104 (Rugrats, Acrobat 3.0), 3.0.107 (RAG's Adobe
and QuickTime), 3.0.111, 3.0.116 (repo root, Barbie, the IS332
samples), 3.0.117 (pftwisx212em), 3.0.118, and two IS5-era engines in
cab packages that also start from a 16-bit `SETUP.EXE`: 5.0.207 (IS332's
own installer) and 5.10.145 (PFTW201). Every one has exactly one
`CreatePatternBrush` call and one `0xCA0749` blit: the dissolve. None
imports `AnimatePalette`, `SetPaletteEntries`, `StretchDIBits` or
`SetDIBitsToDevice`.
- 3.x (2.20 .. 3.0.118): the dissolve is the only transition. The other
  functions that blit in a loop are the background gradient painters
  (v104 `0x482AB0` dispatching on 0x300 .. 0xF00, color steps by
  `0x485C87`; 3.0.116 `0x4844AA` ..) and two paint helpers.
- 5.x: one `SetDisplayEffect` routine (5.0.207 `0x41756E`, 5.10.145
  `0x414D97`). The dissolve (`0x417C5F`: 20 steps,
  `srand(GetTickCount())`, the `0xCA0749` blit straight onto the target
  DC, no wait). Two clipped stripe / box reveals (`0x417DF9`,
  `0x417FC6`: 20 steps, `CreateRectRgn` + `SelectClipRgn` + blit, then a
  `timeGetTime` busy-wait to 0x19 ms). Three scroll / slide reveals
  (`0x418130`, `0x4182E5`, `0x41849A`: strips of 4, 2 or 1 pixels against
  `GetTickCount` deadlines). Plain placements with `StretchBlt` /
  `PlayMetaFile`. All but the dissolve are timed by the engine itself;
  none pumps messages while it runs.

### When the transitions play (2026-11-14, owner: before the first dialog)

The engines run them in script order themselves; the first dialog
cannot come first.
- 3.x background bitmap (v104): the PlaceBitmap builtin `0x4195A2`
  (5 arguments; mode 0x8000 removes) loads the bitmap (`0x4640F9`) and
  calls the paint `0x464359(id, 0, 0)` at once. With no DC given it first
  repaints the background around this bitmap (`[0x498C1C]` = this one,
  so the WM_PAINT path skips it; `InvalidateRect` + `UpdateWindow`), then
  draws it through `GetDC`, with the dissolve when option 17 is on, all
  before the builtin returns to the script.
- The background window's WM_PAINT (`0x401914` -> `0x4058B0` ->
  `0x406CCC`) calls the same paint with id -1 and its DC: every bitmap
  whose stored rectangle meets the update rectangle is drawn again,
  dissolve included. So on Windows 95 an uncovered part of the background
  dissolved in again when a dialog over it closed. Under DWM nothing over
  the background damages it, so that repaint is rare.
- 3.x wizard-page bitmap: the engine's `2xImageClsName` control
  (registered at `0x451200`, window procedure `0x451321`) dissolves in
  its WM_PAINT (`0x4514C1`) when option 17 is on (`0x45111A` ->
  `0x4649FE`). 3.0.117: `0x43155F`, the same shape.
- 5.x: the effect routine plays an effect once per bitmap (struct
  `+0x18` "shown", set when it plays; later draws are plain), where the
  bitmap is first drawn. That happens at placement when the background
  window is visible (`0x4173DB`, after `IsWindowVisible`), else at the
  window's first WM_PAINT (`0x4189B7` passes 0 = plain; `0x418930` from
  the paint procedures passes 1).
Port consequences (src32/fxpace.c): the pacing waits inside the engine's
own call, so the order stays the engine's. A step onto a hidden window
or a DC clipped to nothing is not paced. A page-change cover (x86redir.c
"seamless page changes") is removed before a step is shown: with it, a
page's bitmap dissolved under the snapshot and only the end showed
(`re/fxpace_test.c` case F with that DLL: 0 in-between states).

### Background repaints replay the dissolve (2026-11-14, owner: flicker after Resume)

v104 background window procedure `0x401914`: `WM_ACTIVATEAPP` (`0x1C`,
compare at `0x401D1D`) -> `0x401C41`: `0x43A9A7(wParam)`, then
`InvalidateRect(hwnd, NULL, FALSE)`. `WM_QUERYNEWPALETTE` (`0x30F`) ->
`0x401C90` (`0x43A9EA` / `0x43A871`), `WM_PALETTECHANGED` (`0x311`) ->
`0x401C72` (skipped when wParam is the window itself, else `0x43A90C`).
So each switch of the active program repaints the whole background:
`0x406CCC` fills the background color (`0x46C227`), then `0x464359(-1,
hdc, rect)` draws every bitmap again, through the dissolve when option 17
is on. The Exit Setup prompt is modal over windows the engine disabled
itself (EnumWindows `0x464B4C` / EnableWindow); when Resume closes it,
Windows can activate another program for a moment, which sends
`WM_ACTIVATEAPP` out and back: two repaints. On a 1997 PC that was a
visible redissolve from the background color; with the port's pacing
it was a half-second flicker. Even with no DLL, the black fill reached a
composed frame now and then (`re/fxpace_test.c` case G: 4 samples short
of the whole picture with no DLL, 258 with 71c0074's pacing, 0 now).

### End of setup: the background goes, the loop ends (2026-11-14, owner: Finish lingered)

v104: the background show / hide helper `0x405F24(obj, show)` calls
`ShowWindow([obj+8], 5 or 0)`; the background procedure's quit path
(`0x401A6A`: `0x413C8B`, `0x4648DB`, then `PostQuitMessage(0)` at
`0x401A74`) ends the message loop, and the engine's clean-up after it
pumps nothing. A WM_TIMER on the engine's thread therefore never comes
after Finish: the port's page cover (400 ms timer) stayed over the
vanished background until the process ended, nearly a second. Imports
of `DestroyWindow` / `ShowWindow` / `PostQuitMessage` in v104 INSTALL.EXE:
IAT `0x4A1A24` / `0x4A1A80` / `0x4A1AC4`.

### Broadcasts that wait on every window (2026-11-14, owner: ShadowPlay stall)

Owner's wait chain while recording with NVIDIA ShadowPlay: the engine
(`_INS0432._MP`) waiting on a thread of `nvcontainer.exe`. The engine's
`SendMessageA(HWND_BROADCAST, LOGO_MSG_LOGOSTATUS_30 | _LOGOCLOSE_30)`
(see "Engine side" above) is a synchronous broadcast: it returns only
when every top-level window of the session has handled it, so one
window that does not answer stops setup at its first progress report.
Windows 95 had no such window; the engine ignores the result.

### Full Tilt's end-of-setup launch (2026-11-14, owner: autoplay not started)

`WIN95\SETUP.INS` 0x1D2A, after the "Reminder" message box: opcode 51
(0x33, launch program) with string literals `maxis.exe` and "" -- no
`CMDLINE` test around it. 3.00.077 engine (`install.exe` md5 0c2018ea,
also SimCity 2000 demo's): p-code table at 0x493EA1 (found by `6B C0 05
8B 80`), entry 51 -> 0x4689C0: copies both strings, `lstrcpyA` /
`lstrcatA` "prog args", `WinExec(cmd, 1)`; result < 32 -> negative
LAST_RESULT. So the program is found through the engine's own folder
and its current directory (`SetCurrentDirectoryA` only in generic
helpers 0x44D78A, 0x485FF1 drive, 0x487697). `MAXIS.EXE` (the CD's
autorun, `OPEN=WIN95\MAXIS.EXE`) starts `\WIN95\Setup32.exe` and refuses
a second copy ("The Maxis autoplay intro is already running").

### Which windows the compositor fades (measured 2026-11-14, Windows 11)

Probe (scratch, one 1x1 `CAPTUREBLT` sample every ~2 ms for 300 ms after
a show or hide, counting samples that are neither the start nor the end
color): style `0x86030000` (ISINSTALLSCLASS, no caption) 0 / 0; a
`WS_POPUP | WS_CAPTION | DS_MODALFRAME` dialog-like window 8 on show / 20
on hide; `WS_OVERLAPPEDWINDOW` 8 / 20. `DWMWA_TRANSITIONS_FORCEDISABLED`
(attribute 3) takes both to 0 when set: on a created, not yet shown
window; or at its first `WM_SHOWWINDOW`. At `HCBT_CREATEWND` DWM refuses
it (`0x80070006` E_HANDLE); at `WM_CREATE` it returns S_OK but the
window still fades (6 / 19).
Set at `WM_WINDOWPOSCHANGING` with `SWP_SHOWWINDOW` (sent by
`ShowWindow(SW_SHOWNORMAL)` and `SetWindowPos(SWP_SHOWWINDOW)`, unlike
`WM_SHOWWINDOW`, which `SW_SHOWNORMAL` may skip) it holds too: 0 / 0. A
window created `WS_VISIBLE` gets no `WM_WINDOWPOSCHANGING` with that
flag, but does get `WM_SHOWWINDOW`.
Popups (`re/popfade_test.c`, no DLL): old-style and Explorer-style
`GetOpenFileNameA`, `_ISRES.DLL` DIALOG 10500 as a template, a
`#32770` dialog and a custom-class dialog all fade (8-20 in-between
samples); `MessageBoxA` showed none in every run.

## 2026-11-15: Apps details -- what the engines write to the Uninstall key

Owner request (Apps entries show no publisher, version, icon or size).
The engines write only `DisplayName` and `UninstallString`. Traced on
3.00.116 (`re/extracted/INSTALL.EXE`, `.data` file 0x93800 = VA
0x496000), with the imports and strings checked in 3.00.077 (Full Tilt)
and 3.00.107 (`Psrugratsuk\ADOBE\READER32`):

- **InstallationInfo** (v116 0x43D3F7..0x43D52A): copies its four
  arguments to globals: company `[0x49DBCC]`, product `[0x49DC80]`,
  version `[0x49DC44]`, product key `[0x49DCA4]` (the main program's
  file name). It then builds `\Software\<company>\<product>\<version>`
  (0x497F2C, separators 0x497F38 / 0x497F3C) in `[0x49DC0C]` and
  creates it under HKLM (0x80000002) right away via 0x462F5E. That
  wrapper drops the leading backslash and calls ADVAPI32
  `RegCreateKeyExA`. Seen on this machine: `Macromedia\Fontographer
  4.1\4.1`, `The Learning Company\Reader Rabbit's Preschool\1.01`,
  `Davidson\RBM\1.0`.
- **DeinstallStart** (v116 0x421E6D..0x421F6F): the key is
  `0x478356(3)` (the Uninstall root) + `[0x49DCAC]` (the script's
  key), under HKLM when `[0x49777C]` == 1, else HKCU. `UninstallString`
  (0x497784) = `[0x49DC94]` (the installed uninst.exe) + `" -f"` +
  the log path. Then 0x439E04 hands product `[0x49DC80]`, version
  `[0x49DC44]` and product key `[0x49DCA4]` to the log through
  `[0x49DC3C]`, not to the registry.
- `RegDBSetItem` (strings 0x49826C App Paths\, 0x4982A4 Uninstall\,
  DisplayName 0x49820C / 0x49822C) writes `App Paths\<product key>`
  (default value = program, `Path`) and `DisplayName`.
- Imports, all three engines: ADVAPI32 `RegCreateKeyExA`,
  `RegSetValueExA`, `RegOpenKeyA`, `RegCloseKey` (v107 / v116 also
  `RegOpenKeyExA`), KERNEL32 `ExitProcess`. All of them have the
  `\Software\` and `...\Uninstall\` strings.
- SETUP.INI (every IS3 package on disk surveyed): only TLC's
  `[Product Information] PRODUCT_VERSION` and AT&T's `[Product
  Defaults] Product Company Name / Product Version` name either, and
  both are the values those scripts pass to InstallationInfo.

The port (`src32/appsinfo.c`, is3x86.dll) takes those keys from the
engine image's `RegCreateKeyExA` calls and fills in what is missing at
its `ExitProcess`.

## DDE (Program Manager) and the "waiting for another process" stall

2026-11-15, owner field report: while ShadowPlay recorded, setup stalled;
wait chain "_INS0432._MP (thread 41280) is waiting for nvcontainer.exe
(thread 6484)", i.e. a message sent to a window of that process.

What in the engine can send to another program's window (repo engine,
`re/extracted/INSTALL.EXE`):
- `SendMessageA(HWND_BROADCAST, LOGO_MSG_...)`: already the port's
  non-waiting `broadcast` (2026-11-14). **WRONG (corrected 2026-11-15,
  this was the stall):** the engine passes `(HWND)-1`, not `0xFFFF`
  (`push 0FFFFFFFFh` before `call [SendMessageA]` at 0x401724, 0x4019B1,
  0x402FB1, 0x4043A5), the 16-bit `HWND_BROADCAST` sign-extended. user32
  takes a handle's low word as its index, so `0xFFFFFFFF` broadcasts,
  but the hook compared with `HWND_BROADCAST` and sent it on to the real
  `SendMessageA`, which waited on nvcontainer. Field capture
  (`re/stallwatch.exe`): stalled thread in `NtUserMessageCall(hwnd
  FFFFFFFF, msg 0xC468)` called from `is3x86.dll`'s `send_any` -> real
  `SendMessageA`. Fix: `is_broadcast()` (low word 0xFFFF, high word 0
  or 0xFFFF). `re/bcast_test.c` now sends `(HWND)-1` like the engine.
- `EnumWindows` callbacks `0x422B84`, `0x457C93`, `0x464B74`: each first
  checks the window against one of the engine's own (owner / process),
  then acts; no sends to other programs.
- `SystemParametersInfoA`: only SPI 0x10 (get screen saver active) and
  0x11 (set it, fWinIni 0) around `0x40181D`; no WM_SETTINGCHANGE.
- **DDEML**: `DdeInitializeA` at `0x480ABB` (APPCMD_CLIENTONLY, callback
  `0x4833C4` returns 0); execute helper `0x4831C6` (10 callers):
  `DdeConnect(inst, svc [0x49947C], topic [0x499478], NULL)`,
  `DdeClientTransaction(cmd, strlen+1, hconv, 0, 0, XTYP_EXECUTE, 10000,
  &res)`, `DdeGetLastError`, `DdeDisconnect`; request helper `0x483251`
  (5 callers): the same with `XTYP_REQUEST`, CF_TEXT, then `DdeGetData`,
  `DdeFreeDataHandle`, `DdeFreeStringHandle`. One connect per command.

Every IS3 engine on disk (17 `_INST32I.EX_`, 547,840-677,888 bytes) and
ISX 2.12's `UNINST.EXE` import exactly these ten DDEML functions:
DdeInitializeA, DdeUninitialize, DdeGetLastError, DdeCreateStringHandleA,
DdeFreeStringHandle, DdeConnect, DdeDisconnect, DdeClientTransaction,
DdeGetData, DdeFreeDataHandle.

DdeConnect sends WM_DDE_INITIATE to every top-level window from inside
user32 and waits. Measured on Windows 11 (scratch probe, then
`re/ddecli_test.c` "none"): 60-94 ms normally; 15.0 s with one or two
non-pumping windows in other processes (probe); 30.0 s for the first
connect with two such windows (harness), later connects fast once
Windows calls them hung. A plain cross-process SendMessage to such a
window never returns. Port: `src32/ddecli.c` and `x86redir.c` `send_any`
(src32/README "No waiting on other programs' silent windows").
Owner (2026-11-15): the stall happens on Vista and later only, never on
XP; the port's replacement is active on Vista and later only.

## 2026-11-15: the bootstrap dialog's animated icon (LgoBitmapCls 7201), traced and ported

setup.exe v116 seg1 (`dis.py`):

- `sub_3DC4` 0x3DF9: `GetDlgItem(hDlg, 7001)`; if `IsWindow`:
  `GetWindowRect` -> `ScreenToClient(hDlg, &top-left)`; `sub_4250(block)`;
  if it found icons: `CreateWindow("LgoBitmapCls", "LgoBitmapWin",
  0x40000000 WS_CHILD, x, y, GetSystemMetrics(SM_CXICON 11),
  GetSystemMetrics(SM_CYICON 12), hDlg, 7201, [0x132A], block)`; a NULL
  result jumps to 0x3DE6 and returns **before the gauge** (0x3EB6);
  else `SetWindowLong(h, 0, block)`, `ShowWindow(7001, SW_HIDE)`,
  `ShowWindow(h, SW_SHOW)`, `UpdateWindow(h)`. 7001 (an empty SS_ICON in
  DIALOG 7500) never gets an icon itself.
- `sub_4250(block)`: zero +0/+2/+4/+6/+8; for i = 0 while i < 20:
  `LoadIcon(sub_4F90(3, 7001+i), sub_4FC4(3, 7001+i))` (the resource
  lookup of sub_5158: `_SETUP.DLL`, else SETUP.EXE); stop at the first
  failure; +0x6E[count++] = icon. None: return 0. Else +0 = [0], +0x96 =
  `GetTickCount()`, return 1. Kind +2 stays 0 (icon).
- `sub_42E0` 0x434E (after the gauge half, which it reaches whether or
  not gauge 7301 exists): `GetDlgItem(7201)`, `IsWindow`,
  `GetWindowLong(h, 0)`; if `GetTickCount() > +0x96 + 90` (32-bit
  unsigned, no wrap handling): `++index`; `if (!(count > index)) index =
  0`; +0 = +0x6E[index]; +0x96 = `GetTickCount()`; `sub_4B4E(h, block)`.
- `sub_4B4E`: `GetDC(h)`; `SelectClipRgn(dc, CreateRectRgn(0x16, 0x14,
  0x1E, 0x19))` = (22,20)-(30,25); `sub_4A0E(h, dc, +0, 0, 0)` -> icon
  kind -> `DrawIcon(dc, 0, 0, icon)`; `ReleaseDC`; `DeleteObject(rgn)`.
- `sub_4AB6` (WM_DESTROY): every non-zero +0x6E[i]: kind != 0 ->
  `DeleteObject`, else `DestroyIcon` (USER.457); +4 palette deleted;
  `SetWindowLong(h, 0, 0)`.

Frames in the field: Full Tilt's and RDL1's `_SETUP.DLL` (1995-06-11)
have ICON 7001 + 7002, 32x32 4-bpp, differing in exactly three pixels,
(23..25, 21), gray (808080) in 7001 and red in 7002: a light that
blinks, inside the clip patch. Rugrats', Nicktoons' and the repo's copy
name theirs `SETUP_ICON1/2`, so SETUP.EXE's own 7001 shows, one frame
(stepping redraws it unchanged).

Port: `bgbitmap.c` `is3_lgoicon_create` / `is3_lgoicon_step` (the same
class and window proc as the background bitmap, icon-kind block),
`statusdlg.c` `load_icons` / `create_icon` / `advance`. Harness
`re/lgoicon_test.c` 20/20 (window, style, size, placement, 7001 hidden,
gauge after it, frame change only after 90 ms, outside-patch pixels
unchanged, wrap, full repaint, one-frame copy).

## 2026-11-15: field round 2 open items -- disk meters, LOGOCLOSE timing, status-bar color

Engines read: repo `extracted/INSTALL.EXE` (3.00.116; addresses below
are its, unless marked) and the containers of Abrams 2.20.908, Full Tilt
/ SimCity demo 3.00.077 (md5-identical), Nicktoons / Fontographer
3.00.095, Reading Blaster / Reader 3.0 3.00.104, Mr. Photo 3.00.107,
ISX 2 3.00.111, ISX 2.12 3.00.117, RRP 3.00.116, AT&T 3.00.118.

### The disk-meters panel: layout (icons "clipped at the bottom")

Builder `0x4142A8` (unit routine `0x4150BE`, signature at `0x4150E5`):
bitmaps 11001 (files, 32x63), 11003 (transfer, 30x63), 11002 (free
space, 32x32), 11004 / 11005 ("Low" / OK sign, 31x31) come from
`_ISRES.DLL` -- **identical in all nine packages checked**. Panel
`FWinWindowNm`, style `0x46800000` (WS_BORDER), `3 * ux` wide and
`bmH(11001) + uy / 6 + uy` tall; bars (`VBarClassName`, `0x47257F`, no
border) `ux / 2` x `uy`, at client y 2, x `ux/4`, `5ux/4`, `right - 3ux/4 -
1` (`0x41459A..0x414601`). Icons (`0x415613`): y = bar bottom + `uy / 12`
(+ 32, the free-space icon's height, for the sign), centered under their
bar. So the content ends at client y `2 + uy + uy/12 + 63` and the client
is `bmH + uy/6 + uy - 2` tall: **`uy/12 - 4` px to spare (3 px at 800x600,
uy 85)**. The same formula and offsets in 2.20.908, 3.00.077, 3.00.095,
3.00.104: the original never clips with the stock bitmaps, and the port
only grays the panel and caps the screen size its unit routine sees.
Cause of the owner's clipped icons not found; it needs the screenshot
and package (115 x 167 px does not match 108 x 162 at the 800x600 cap
nor a 125 % scale of it).

**Screenshot traced (owner, 2026-11-15; 114 x 168 crop):** the panel is
exactly 108 x 162 with the WS_BORDER (client 106 x 160, ux 36, uy 85: the
800x600 cap); the crop just included background. Nothing is cut at the
bottom: the icons end at client y 157, 3 px above the edge. What looks
clipped is the **third column's left side** (drive and "Low" sign), and
that is the engine's own drawing:
- Paint `0x415266`: icons first (`0x4154B5`), then the raised 1-px frame
  inside the client (white pen top/left, COLOR_BTNSHADOW right/bottom),
  then the dividers `0x41537B`: for 3 bars, x = ux, 2ux, a shadow line
  at x and a white one at x + 1, from y = h/20 for h*18/20 px (here
  8..151; the icons reach 157, so they hang 6 px below the dividers).
- Icons `0x415613`: the bar's window rect in panel client coordinates,
  x = left + (width - bmWidth) / 2, y = bottom + uy/12 (+ yoff); BitBlt
  SRCCOPY, no mask.
- Bar 3 sits at `right - 3ux/4 - 1` with right = the client width (3ux -
  2), so its center is 3ux - 3 - ux/2, 3 px left of its column's center;
  its 32-px icons start at 2ux + ux/2 - 19, i.e. on the divider for any
  ux <= 40, and the divider is painted over their first two columns.
  ux 35 (640x480), 36 (800x600): overlap; ux 42 (1024x768): clear by 2 px.
  So a period 640x480 / 800x600 screen showed the same cut.
- One real difference: the WS_BORDER is drawn #646464 (today's
  COLOR_WINDOWFRAME) where Windows 95 drew it black. Owner 2026-11-15:
  the third column stays as the original drew it; the border is drawn
  black by the port (HANDOFF section 5).

### The free-space meter (third bar and the "Low" sign)

`0x414BB3`: `free = W1(dir)` (`0x4692DD`), `total = W2(dir)` (`0x46946B`),
`pct = free * 100.0f / total` (constant at `0x495000`), `ftol`; "Low"
(11004) when `pct < 5` (`0x414B7C`), else 11005. W1 / W2:
`GetDiskFreeSpaceA(root)` (UNC: share root via `0x468F2E`; else
"X:\"), then `0x469C42`: `sectors * bytes`, then `min(clusters * that,
0xFFFFFFFF)`. So any drive with > 4 GB free reads 100 %, and a 2 TB
drive with 3 GB free reads 75 % (no "Low"). 3.00.077's wrappers take one
argument (no `push 0`), otherwise the same. Other W1 / W2 users (script
`GetDiskSpace`-like builtins at `0x4507A5` / `0x450802`) cap at
`0x7FFFFFFF` and are left alone. Port: `x86redir.c` `find_meter` /
`hook_GetDiskFreeSpaceA` (HANDOFF section 5). Routine signature (one hit
in all 13 engines): `E8 W1 / 89 85 a / [6A 00] / 8D 85 x / 50 / E8 W2 /
89 85 b / 83 BD b 00 ... D8 0D <&100.0f>` within 0x80 bytes.

### Every free-space read, and the "Space Available" text (2026-11-16)

All 12 IS3 engines on disk (2.20.908 .. 3.00.117): `GetDiskFreeSpaceA`
only inside W1 / W2; their helper (v104 `0x469C42`) is
`p = spc * bps; if (!p) 0; else if (0xFFFFFFFF / p < clusters)
0xFFFFFFFF; else clusters * p`: saturating. W1 returns -1 when a UNC
`GetDiskFreeSpaceA` fails, 0 for a drive. v104's W1 callers: `0x402CDF`,
`0x402DE6` (`jae`), `0x40819E` (need + 0x7D000, `jbe`), `0x41803A`
(free - 0x1064, `jae`), `0x41B282`, `0x41B5E3`, `0x43F0CD`, `0x447930`,
`0x447BDB`, `0x47662C` (`< 0x4000`, `jae`), `0x450490`, `0x47D82F`,
`0x450514` / `0x450802` / W2 `0x4507A5` (script builtins, capped at
0x7FFFFFFF), the meter `0x414BD6` / `0x414BEA`, and `0x44DCB5`: all
unsigned. `0x44DC93` (h, path) is the component dialog's "Space
Available" updater (callers `0x44C0B0`, `0x44C4F6`): IsWindow(h), `W1(path,
0)`, `0x40E998(v, buf, 1, 1)`, GetWindowTextA(h, 30) / lstrcmpiA /
SetWindowTextA. `0x40E998`: unit = `[0x496838]` ? 1024 : 1 MB, whole =
v / unit, tenths = (v - whole * unit) * 10 / unit, suffix " " + `0x49E380`
when the 4th argument is set; `[0x49683C]` ? `wsprintfA(buf,
"%ld.%ld%s", whole, tenths, suffix)` : `wsprintfA(buf, "%ld%s", whole,
suffix)`. Stock on 4 GB+ free: "4194303 K". 3.00.077 / 3.00.078: W1
takes one argument (no `push 0` before `push [ebp+0Ch]`), the rest the
same. Port: `x86redir.c` `find_space` / `hook_wsprintfA` (HANDOFF section 5).

### The middle (transfer) bar

Panel messages `0x6D0` -> bar `+0x38` (files), `0x6D1` -> bar `+0x3C`
(transfer), value 0..100 (`0x4728A1` clamps). Fed in the copy write
callback `0x41B5C3..0x41B690`: per buffer written, `[0x49E2A8] +=
n` and `[0x49E2DC] += n`; files bar = `[0x49E2A8] * 100 / [0x49E2B0]`
(this file's bytes / its size), transfer bar = `[0x49E2DC] * 100 /
[0x49E2C4]` where `0x41AEB2..0x41AEF4` loads `[0x49E2C4]` / `[0x49E2DC]`
from slots 6 / 7 of the current status context (`0x40D892`, the
context at `0x4967E0`): the bytes planned for the whole status range and
those done so far. So the middle bar is **overall progress**, not speed.

### SimCity 2000 demo: the engine's window before DIALOG 7500 closes

LOGOCLOSE (`SendMessageA((HWND)-1, ...)`) is sent at three places:
script load failure (`0x4019A9`; v077 `0x4017E0`), start-up failures
(v077 `0x4041CC`, 6 callers), and `0x420DFA` (v077 `0x46AE4E`): the
script statement step of the interpreter (`0x4076AB` / `0x4076C6` ->
`0x41E335` / `0x41E386` -> `0x420DFA`), gated by `[0x49770C]` (initial 1,
only ever cleared, at `0x420F20`): **the first script statement**, before
anything the script shows. Then a 300 ms pump (`[0x49DCC8]` /
`[0x49DC7C]`). The original launcher's handler spins until the 7111
minimum and destroys the dialog before returning, so the engine, inside
its SendMessage, shows nothing until the dialog is gone. The port lost
that twice: statusdlg.c answered at once and closed by timer (2026-11-12),
and is3x86.dll's broadcast became a notification (2026-11-14). On fast
machines the script's first window (SimCity: the background) then comes
up within the 2 s. Port: `logo_broadcast` + `hold_minshow` (HANDOFF
section 5).

### Reader 3.0's light-blue status bar

`SetColor` is interpreter opcode 3 (handler `0x419615`, table entry
`0x496FF8`): object 4 sends `0x6C6` to the status window (`0x45D8E8`),
whose proc (`0x45E266`) passes it as `0x493` (bar color) to its
`ISBarCls` (default navy, `0x45E762`); object 12 is the other case.
Reader 3.0 (and Acrobat 3.0) `SETUP.INS` 0xD4A0: `03 00 41 04 00 00 00
41 00 00 FF 00` = `SetColor(4, 0x00FF0000)`, pure blue RGB(0,0,255);
Barbie 0x1006: `SetColor(4, 0xFF)`, red. The package's own color, as
in the original: nothing to change.

### 3.00.077 creates registry keys a level at a time (Full Tilt's Apps entry)

Field round 2 (owner): Full Tilt's Uninstall entry got no Publisher,
DisplayVersion, DisplayIcon or EstimatedSize. 3.00.077 imports
RegCreateKeyExA once, at `0x4495A8` inside `0x4494F4(root, path,
...)`: it copies the path (a leading `\` skipped), splits it with
`0x44E275` (strtok-like, `\`) and creates each level under the handle of
the one before, closing the intermediate handles. The later engines
(3.00.095 on) pass the whole path. Port: x86redir.c maps handles to
paths (HANDOFF field round 2 entry).

## 2026-11-15: Abrams makes no Apps entry -- its script registers no uninstaller

**CORRECTED 2026-11-17: wrong.** `SETUP.INS` 0xAC3 holds `AbramsV051`
followed by the display name: the Uninstall key name. A Sandbox install
through the port leaves `HKLM\SOFTWARE\WOW6432Node\Microsoft\Windows\
CurrentVersion\Uninstall\AbramsV051` (`UninstallString`
`C:\Windows\uninst.exe -fC:\Abrams\DeIsL1.isu`, `DisplayIcon`
`C:\Abrams\Abrams.EXE`). The string pass below missed that literal; the
text below is kept as written.

Owner (host install): iM1A2 Abrams left no Add/Remove Programs entry.
`Downloads\Abrams\DISK1\SETUP.INS` (5,449 bytes, compiler 2.20.902): its
string literals, in order, are the file copy (`abrams.z`), "Creating
Folder and Icons" with two items (`NOTEPAD.EXE ReadME.TXT` "Read Me",
`Abrams.EXE` "Abrams"), the finish / restart texts, the welcome text,
the NT refusal, the disk-space prompt, and one registry write:
`SOFTWARE\` + `Interactive Magic, Inc.` + `Abrams` + `0.51`, value
`AbramsInstalled`. No Uninstall key name, no `-f` log name, no
"Uninstall" item, no `uninst.exe`: the script never calls DeinstallStart
or RegDBSetItem(REGDB_UNINSTALL_NAME). (`UNINST` in the file is only the
system-variable name table at 0x14A.) The `UNINST.EXE` on DISK1 is
unused. So no Apps entry is the original's behavior on Windows 95 too,
and `appsinfo.c` has no Uninstall key to fill. Nothing to change unless
the owner wants a new entry (there is no install log to uninstall from).
On the host (checked the same day) the Abrams folder, shortcuts and its
registry key were already gone; the empty per-user Start menu folder
`iM1A2 Abrams` (16:19) remains.

## Windows 95 USER.EXE: the look, traced (2026-11-15)

Reference: the owner's Windows 95 `USER.EXE` (4.00.950, 1995-07-11, 16-bit
NE, 32 segments, DGROUP = seg 32) copied to `re/USER.EXE` with its
`USER32.DLL` (thunks only); neither is in the repo. Addresses are
segment:offset; functions found through the entry table (`ne.entry_table`
+ non-resident names). Disassembled per segment with `objdump -M
addr16,data16` and the relocation chains; an internal far call's target
offset is the call's immediate (the `seg32:0000`-style labels are the
chain). The 16-bit WND: style dword +0x30 (+0x32 = bits 16..23),
ex-style +0x34, the "4.0 program" flag +0x2E bit 0x40.
Harness: `re/w95user_test.c` (compiles w95box.c in; 32/32 on 2026-11-15).

### System metrics

- `GetSystemMetrics` (ord 179, seg 4 0x0F9D -> 0x4DCA): the table is
  DS:0x204 + 2*index (SM_CYCAPTION = DS:0x20C). A 3.x program gets
  +1 / -1 on 11 indices (seg 4 0x4DB4: VSCROLL / HSCROLL / CAPTION / SIZE
  +1, DLGFRAME / MENU -1); a 4.0 program (the engines are subsystem 4.0)
  the table as is.
- Constants (seg 21 0x40E0): SM_CXBORDER = SM_CYBORDER = 1, SM_CXEDGE =
  SM_CYEDGE = 2, SM_CXDLGFRAME = SM_CYDLGFRAME = 3; DS:0x580 / 0x582 = 4.
- From `HKCU\Control Panel\Desktop\WindowMetrics` (seg 21 0x17CE; value
  names are string resources 0x74..0x7D; defaults when absent:
  BorderWidth 1, ScrollWidth / Height 16, CaptionWidth / Height 18,
  SmCaptionWidth / Height 13, MenuWidth / Height 18; clamped at 0x18AE)
  into the table (seg 21 0x11A2): SM_CXSIZE / SM_CYSIZE = 18; SM_CYCAPTION
  = SM_CYBORDER + CaptionHeight = 19; SM_CXSMICON = (18 - EDGE) & ~1 = 16;
  SM_CYSMCAPTION = 13 + 1 = 14, SM_CXSMSIZE = 13; SM_CYMENU = 19,
  SM_CYMENUSIZE = 18; SM_CXFRAME = (BorderWidth + 1) * BORDER + EDGE = 4.
- Default colors (seg 21, the 25 dwords before "IconTitleFaceName"):
  ACTIVECAPTION #000080, INACTIVECAPTION #808080, CAPTIONTEXT white,
  INACTIVECAPTIONTEXT #C0C0C0, BTNFACE #C0C0C0, BTNSHADOW #808080,
  GRAYTEXT #808080, BTNHIGHLIGHT white, 3DDKSHADOW black, 3DLIGHT
  **#DFDFDF** (the built-in default; the port keeps #C0C0C0, from the
  owner's screenshots, i.e. the "Windows Standard" scheme), HIGHLIGHT
  #000080. Brushes at DS:0xDAA + 2*index, colors at DS:0xC0E + 4*index.

### Frame and caption (seg 6 0x332A, the non-client painter)

- Border count (seg 6 0x3D18): WS_EX_WINDOWEDGE 2 (STATICEDGE 1), + 1 for
  WS_BORDER / WS_DLGFRAME / DLGMODALFRAME, + BorderWidth for
  WS_THICKFRAME. WINDOWEDGE is added (seg 6 0x3F02) for DLGMODALFRAME,
  THICKFRAME, a bare DLGFRAME, and for WS_CAPTION only in a 4.0 program.
  So a 4.0 captioned dialog: 3 px (EDGE_RAISED + 1 px BTNFACE); thick: 4.
  Port `fr_border`: confirmed.
- Frame edge: DrawEdge(EDGE_RAISED, BF_RECT | BF_ADJUST), not soft:
  3DLIGHT / 3DDKSHADOW, then BTNHIGHLIGHT / BTNSHADOW. Confirmed.
- Caption: SM_CYSIZE (18) rows inside the frame, then one row (PatBlt
  SM_CYBORDER) in BTNFACE (WINDOWFRAME without an edge). Every captioned
  window, child or not; tool windows SM_CYSMSIZE (13) + 1. Port: top-level
  18 + 1 confirmed; tool window was 14 + 1, now 13 + 1; the captioned
  child stays 19 + 1 as measured on the owner's Netscape Navigator Gold
  screenshot -- USER.EXE has no child case, so that window's 19th row
  came from something else (open question).
- Buttons (0x3604..0x389E): 2 px (CYEDGE) from the caption's top, 2 px
  (CXEDGE) from its right: close; 2 px; maximize (or restore); minimize
  flush; a tool window close only. Sizes from the frame-control table
  (seg 21 0x0DD2 / 0x0E4B, entries DS:0x614 + 8*i): SM_CXSIZE - 2 x
  SM_CYSIZE - 4 = 16x14; small 11x9. Help (WS_EX_CONTEXTHELP, no min /
  max) where maximize would be. Confirmed (tool window fixed: was 13x11
  with all buttons).
- Button faces (DrawFrameControl ord 656 -> seg 6 0x07C2 -> 0x509A):
  EDGE_RAISED / EDGE_SUNKEN (pushed or checked) with **BF_SOFT** (flags
  0x3000; DrawEdge 0x4E12): raised = BTNHIGHLIGHT / 3DDKSHADOW outer,
  3DLIGHT / BTNSHADOW inner; sunken = 3DDKSHADOW / BTNHIGHLIGHT outer,
  BTNSHADOW / 3DLIGHT inner. The port drew raised caption buttons
  unsoftened (face / black outer, white inner): fixed.
- Glyphs (0x0882, 0x068E, 0x075C): CreateFont(s, ..., SYMBOL_CHARSET,
  "MARLETT"), s = min(w, h) of the button inside its 2 px edge (10 for
  16x14); the character at (left + (w - s)/2, top + (h - s)/2) of that
  rect: 'r' close, '0' min, '1' max, '2' restore, 's' help; pushed or
  DFCS_INACTIVE +1,+1; inactive: BTNHIGHLIGHT there, then BTNSHADOW at
  the unmoved spot. The port drew hand-measured shapes: now Marlett
  (NONANTIALIASED_QUALITY), the old shapes as the fallback.
- DrawCaption (ord 660 -> 0x0E0E -> 0x2E46): flags DC_ACTIVE 1,
  DC_SMALLCAP 2, DC_ICON 4, DC_TEXT 8. Fill ACTIVECAPTION /
  INACTIVECAPTION; text CAPTIONTEXT / INACTIVECAPTIONTEXT. Icon (0x2CA0):
  a square cell as tall as the fill; the icon (SM_CXSMICON) at
  (left + (h - 16)/2 + SM_CXBORDER, top + (h - 16)/2); left += h. Text:
  caption font (DS:0x122, bold MS Sans Serif 8), y = (top + bottom -
  height)/2; ExtTextOut(left + CXEDGE, ETO_CLIPPED) when it fits in the
  width - CXEDGE, else DrawTextEx(DT_END_ELLIPSIS | DT_SINGLELINE |
  DT_NOPREFIX | DT_VCENTER, left margin CXEDGE, right 0). The text rect
  ends at the leftmost button. The port's icon and title were 1 px to
  the left and the title stopped 2 px short: fixed.
- Which windows show the icon (0x31AE): never a tool window; a
  DLGMODALFRAME (or bare DLGFRAME) window only with an icon of its own
  (small / big icon property, else the class icon, not the default
  DS:0x188); others always (the default icon when none). Needs
  WS_SYSMENU (0x2ED6). The port showed none on any DLGMODALFRAME window:
  now the rule (the flag icon `w95_default_icon` sets counts as default).
- Hit test (0x2780..0x28AF): within SM_CYCAPTION: with WS_SYSMENU, x <
  left + SM_CXSIZE -> HTSYSMENU if the icon is shown, else HTCAPTION;
  from the right, SM_CXSIZE (18) slices: HTCLOSE, then (min / max box)
  HTMAXBUTTON, HTMINBUTTON, or (CONTEXTHELP) HTHELP; tool windows
  SM_CXSMSIZE slices, close only. The port hit only the 16x14 buttons:
  now the slices (also while a button is held).

### MessageBox (ord 1 -> seg 2 0x1CD2 -> 0x1BF0 -> builder 0x082E)

Units: the message font's (DS:0x12A, MS Sans Serif 8) character size from
GetCharDimensions (seg 6 0x3F3E: x = (extent of "a..zA..Z" / 26 + 1) / 2,
y = tmHeight; DS:0x852 / 0x854 = 6 / 13), DLU -> px by MulDiv(n, x, 4) /
MulDiv(n, y, 8). The template is in DLUs of the same font (point size
0x7FFF = "the message font", 0x05B4).
- Buttons: count from the type (table seg 2 0x105D: 1 2 3 3 2 2) + 1 for
  MB_HELP; width DS:0xDEC = max(50 DLU, the longest standard string;
  seg 2 0x0EE2), height 14 DLU, gap 4 DLU; default = (flags >> 8) & 0xF
  if < count; the first button WS_GROUP. 75 x 23, 6 apart at 96 dpi.
- Icon static (id 0x14, SS_ICON) at (7, 7) DLU = (11, 11); its width +
  10 DLU (15) before the text.
- Text static (id 0xFFFF, SS_NOPREFIX | SS_EDITCONTROL | WS_GROUP) at
  x = 7 DLU + icon cell, y = 7 DLU, + (icon height - text height) / 2
  when the icon is taller (the icon is never moved). Measured with
  DrawTextEx(DT_CALCRECT | DT_WORDBREAK | DT_EXPANDTABS |
  DT_EXTERNALLEADING | DT_NOPREFIX | DT_EDITCONTROL).
- Width (0x0A51..0x0B02): max client = 5/8 of the work area's width (6/8,
  then 7/8 of the screen, while the box is taller than the work area,
  0x0B72) less 2 SM_CXDLGFRAME; client = text + 14 DLU + icon cell, at
  least the caption's extent in the caption font + 2 SM_CXSIZE, at most
  the max, at least the buttons + 14 DLU; the text then gets the whole
  width. Height: max(text, icon) + 38 DLU + frames + SM_CYCAPTION.
- Buttons centered, their bottom 7 DLU above the client's bottom (0x0D1A,
  0x04D6). At 96 dpi: margins 11, buttons 17 under the content.
- Position: centered on the work area, cascaded SM_CXSIZE / SM_CYSIZE per
  nested box (DS:0x192). The port keeps user32's position.
The port's layout before (16 / 12 px margins, icon centered on the text,
16 px gap, caption room in today's caption font) is replaced by this
(`mb_relayout`); the 800 px screen basis stays (owner).
- Owner (2026-11-16, owner's question "message boxes are a separate
  window"): builder 0x091C validates `hwndOwner` (struct +4); a NULL one
  is replaced (0x0932..0x097A: the caller's expected Windows version,
  KERNEL.167, <= 0x30A, then a module-name list check) only for 3.x
  programs; a 4.0 program's box keeps no owner and the dialog is created
  with it (0x0E6B -> 0x0E79). So on Windows 95 a 32-bit program's
  `MessageBoxA(NULL, ...)` is an unowned top-level window: its own
  taskbar button, nothing disabled, and a click on another of the
  program's windows activates that window (no flash). The repo engine
  (`re/extracted/INSTALL.EXE`) passes NULL at 13 of its 19 `MessageBoxA`
  sites (e.g. 0x405618, 0x421A94, 0x42AE66, 0x4388BB, 0x460553); the
  others pass a caller's window (0x41D50F, 0x41DA2E: `[ebp+0xC]`).
- Caption flash (same date): Windows 11 user32, for a click on a
  disabled window (`DefWindowProc` WM_SETCURSOR HTERROR + WM_LBUTTONDOWN),
  sends the last active popup WM_NCACTIVATE 0/1 alternately, 14 times,
  ~78 ms apart (scratch probe, with and without DWM non-client
  rendering). `w95_frame_hook` windows repaint on each: a framed popup
  over a disabled framed owner flashes navy / gray 14 times (scratch
  probe on `w95box.c`). Windows 95's own count and rate: not traced.

### Push buttons (Button class, seg 8)

- Paint 0x0D2C: state DFCS_CHECKED (0x400) / DFCS_PUSHED (0x200);
  BF_SOFT for a 4.0 program; BS_DEFPUSHBUTTON (param bit 2): a 1 px
  COLOR_WINDOWFRAME frame first (0x0D86), and pushed it is BF_FLAT
  (BTNSHADOW all round, BTNFACE inside); then 0x509A (above). Focus does
  not add the frame (the port framed a focused button too: fixed).
- Text 0x075E: content rect = client less SM_CXEDGE, less 1 more for the
  default (0x0298 case 5, 0x04A9); x = (l + r - w) / 2, y = (t + b -
  (h + 1)) / 2 (a pixel above DT_VCENTER: fixed); pushed +CXBORDER,
  +CYBORDER; drawn by DrawState (seg 7 0x5D14) with DSS_DISABLED
  (embossed) when WS_DISABLED, unless the "slow machine" flags DS:0x296
  (386 CPU, <= 5 MB, palette display; seg 21 0x4DBA) are set -- then
  GRAYTEXT, flat. Confirmed (embossed).
- Focus 0x0AD5: DrawFocusRect on the content rect less 1: 3 px in, 4 on
  the default button. Confirmed for the default, fixed for the others.

### Popup menus (seg 7)

- Menu font DS:0x11E (bold DS:0x120 for the default item): height
  DS:0x9AA, external leading DS:0xAE0, average width DS:0x9B2 (seg 21
  0x1575). Check cell DS:0x7A8 = ((CYBORDER + leading + height) & ~1) - 1
  = 13 (seg 21 0x0E5D); check column (0x4E9A) = ((13 + CXBORDER +
  CXDLGFRAME + 7) & ~7) - CXDLGFRAME = 21.
- Item size 0x406A: a text item's height CYEDGE + leading + height + 2 =
  17; width = text (to the tab) + 21 + 2; separator height SM_CYMENUSIZE
  / 2 = 9 (0x42F7). Column 0x4716: accelerators at the widest + an
  average character; the column's width + an average character + the
  check cell. The menu window's client starts 3 px in (WINDOWEDGE +
  DLGMODALFRAME), so text is 24 px from the menu's edge (harness E:
  today's first item is 3 px in too).
- Item paint 0x53FA: text at (21, leading + (h - CYBORDER - height) / 2),
  a pixel above DT_VCENTER; the check / radio bullet (0x4EAC) the 13 px
  Marlett cell ('a' / 'h'; DFC_MENU, seg 6 0x05EA, draws the character
  1 px left) centered in the 21 px column; the submenu arrow (0x579C) '8'
  at the item's right - 13, y = (h - 13 - 2) / 2.
- Separator 0x5A43: DrawEdge(BDR_SUNKENOUTER, BF_TOP | BF_BOTTOM) over the
  whole item width at top + h/2 - CYBORDER: a #808080 row, a white row.
- Bitmap items 0x5452 know HBMMENU 1..7 (menu bar) only, and the system
  menu (MENU resource 1) is plain text (Restore, Move, Size, Minimize,
  Maximize, separator, "&Close\tAlt+F4"): Windows 95's window menu had no
  item glyphs.
The port before: text 18 px in, centered; 12 px before the accelerators;
an 18 px right margin; the separator 1 px short at each end; window-menu
glyphs; Marlett glyphs centered in 18 px. All changed to the above.

### Not changed, recorded

- The popup menu window's border: EDGE_RAISED + 1 px, unsoftened, as the
  port's `mw_border` draws. Confirmed.
- Caption double-click and the system menu: DefWindowProc's (user32 still
  does the same: HTCAPTION maximizes / restores, HTSYSMENU closes).
- The captioned child's caption height (above) and the 800 px screen for
  message boxes (owner) stay as they were.

### No caption-button tooltips in Windows 95 (checked 2026-11-21)

Owner question (a chatbot answer claimed Windows 95 showed yellow
"Minimize" / "Maximize" / "Restore" / "Close" hover labels). `USER.EXE`
4.00.950 has no tooltip window class and no caption-tooltip text: every
occurrence of those words is accounted for -- the window menu's
`&Restore` / `Mi&nimize` / `Ma&ximize` / `&Close<TAB>Alt+F4` (0x6BB0D..),
the sound-event names `Maximize`, `Minimize`, `RestoreUp`, `RestoreDown`,
`Close` (0x6CBF0..0x6CC28), a dialog's `&Close` (0x6C8EF), `&Help`, and
an error text ("Close the files ...", 0x6D19F). No "tooltips" string
anywhere. So the faithful Windows 95 frame shows no tooltip over its
caption buttons; `w95box.c` `fr_proc` already keeps user32's hover
handling (WM_NCMOUSEMOVE / WM_NCMOUSEHOVER) away from them. Caption
tooltips came with Windows 98: the owner's 98 SE `USER.EXE` (4.10.2222,
`re/w98/`, not in the repo) adds both pieces 95 lacks -- a system class
`ToolTips` in USER's own class-name list (after ScrollBar, ComboBox,
MDIClient, ComboLBox, Message; 0x80B6C) and the caption tooltip texts
`Close`, `Minimize`, `Restore`, `Help`, `Maximize` right after the
`HotTrack` setting name (0x81103). Its `USER32.DLL` is thunks only, as
95's. Windows 98 first edition not checked.

## Windows 95 MessageBeep: one sound at a time, the newer wins (2026-11-25)

Owner question: is w95ui.c's cut-off (RC44, `g_wo_seq`: a new Windows 95
sound stops ours still playing) how Windows 95 did it? Traced in the
owner's Windows 95 `USER.EXE` (4.00.950, `re/USER.EXE`, NE):
- `MESSAGEBEEP` (entry 104) = seg 2:1D42. With sounds on (DGROUP 11Ah)
  and type != -1: index = (type & F0h) >> 4, 5 or more -> 0, then a word
  from seg 2:1073 (91h..95h: Default, Hand, Question, Exclamation,
  Asterisk) is passed to seg 4:3D40. If that returns 0, or type is -1,
  the speaker beep (seg 1:0B9A, -1). Returns 1.
- seg 4:3D40: for ids 91h..95h flags = 10010003h, low byte OR 80h
  (every id but 9Bh): **10010083h** = SND_ASYNC | SND_NODEFAULT |
  SND_APPLICATION | SND_ALIAS, plus 10000000h (an internal Windows 95
  bit). **No SND_NOSTOP (10h).** The event's name is LoadString'd
  (string id = 91h..95h) into DGROUP 50Ch, then `call far [5F4h]`
  (name, module, flags). Other ids (sync events) get 0012h (SND_NOSTOP |
  SND_NODEFAULT, synchronous) instead; MessageBeep never does.
- [5F4h] is filled at seg 21:2261..2280: the module "MMSYSTEM" (cs:2124),
  GetProcAddress ordinal 3 = MMSYSTEM's **PlaySound**.
So a Windows 95 MessageBeep (and a message box's sound) is an async
PlaySound without SND_NOSTOP: it stops the sound playing and plays the
new one; two never play together and the newer wins. RC44's cut-off is
the same. Not changed.
**Same task only (owner's Windows 95 `MMSYSTEM.DLL`, 4.00.950, 1995-07-11,
repo root, read 2026-11-25).** Exports: 2 SNDPLAYSOUND = seg 5:055A,
which is PlaySound(name, 0, flags); 3 PLAYSOUND = seg 5:0530, which (after
seg 3:095A(1)) calls the worker seg 4:0E00. The worker takes the caller's
task (KERNEL.36 GetCurrentTask, at 0E06) and keeps every sound in a list
at DGROUP 34Ah (far pointers, chained by +3Ch, owner task at +42h).
SND_NOSTOP (0F81): 0D98(task) fails the call when that task has a sound
playing. Before every new sound (0FC0): 0D16(task, flags) walks the list
and stops (call 0612) only the entries whose +42h is the caller's task.
So on Windows 95 a new sound stops the same program's sound and no
other's. MessageBeep runs PlaySound in the caller's task (USER.EXE above),
so a Ding or Chord stopped that program's own sndPlaySound sound too:
on Windows 95 Barbie's MYWAV music (the engine's own task) stopped at the
first Ding. RC43 (owner, 2026-11-20) keeps the music playing: a
deviation, now confirmed; owner 2026-11-25: "Keep music playing" (kept).

## Engine clocks and time (2026-11-16)

16 engine builds (3.00.077 .. 5.53.168), CRT linked in.  3.00.116
(`_INST32I.EX_` in the repo root) addresses:

- CRT `time()` at `0x4883F0`: `GetLocalTime` -> `__loctotime_t`
  (`0x48AE10`; years 70..138 else -1), 32-bit `time_t`.  One caller,
  `0x40BB40`, storing it at `0x49E148`; copied into the file-handle
  statistics (`0x49E13C`, `0x49E140`, `0x49E144`, `0x49E14C`,
  `0x49E150`, `0x49E154`, `0x49E158`, handle records +0/+4/+0xC/+0x14/
  +0x24) under the flag `0x49E168`.  No reads: write-only.  5.10.156
  alike (`time()` `0x472AA0` via `GetSystemTime`, one caller `0x408940`
  -> `0x4889B8`).
- `GetLocalTime` elsewhere: `0x439046` (six fields, `wsprintf` to a log
  line), `0x457F09` / `0x457F4A` (date / time strings for the script).
- `GetTimeZoneInformation` only in the CRT's `__tzset` (`0x48D5A8`).
- `GetTickCount` deadlines, `now + delay` then `while (now < dl)`:
  `0x403697` (+0xFA0), `0x413AC0` (+0x1B58), `0x420E56` (+0x12C, pumping
  `0x491890`), `0x43896D` (+0x7530), plus two more; counts per build in
  HANDOFF section 2 (2026-11-16).  Wrap mid-wait = 49.7-day spin.

UNINST.EXE (ISX 2.12): `time()` `0x41C720` (one caller `0x41BF90` ->
`0x4239F8`, statistics, write-only); `GetTickCount` at `0x4010DF` /
`0x401113` (2 s, elapsed: safe), `0x40393D` (now + argument, spin
pumping PeekMessage), `0x41732A` (now + 0x1B58, spin); no
`timeGetTime`, `GetTickCount` named only in the import table.

## 2026-11-16: chained scripts -- the engine starts itself (opcodes 0xE3 / 0xE4)

Owner field report (Sandbox, round 3): Rugrats Adventure Game's own
script (`C:\RAG\SETUP\SETUP.INS`, 3.00.104) offers QuickTime 3.0 and
Adobe Reader 3.01 from `SETUP.INI` (`[QuickTime] item1_executable=
$Install_FromRoot$\QTWSETUP\setup.ins`, `[Third Party Executables.ADOBE]`
`...\adobe\reader32\setup.ins`). A `.ins` target is run as an external
script ("Loading external script - please wait...", SETUP.INS ~0x15FF8):
opcode **0xE4** (wait) or **0xE3** (no wait), operands (script, args,
number).

Handler (v116 `re/extracted/INSTALL.EXE`, table 0x496FE9 + 5*op):
0xE4 = 0x4226C8, 0xE3 = 0x422545. 0x4226C8 checks the script exists
(0x4A171C, 0x417C3C), then builds
`[0x49DC28] + " " + args + " -f" + script + " " + ... + " -ci"`
(0x4977B0..0x4977C0) and calls `CreateProcessA(NULL, cmd, ...)`
(0x422866), `WaitForInputIdle(1000)` (0x42288F), then waits
(0x42299D / 0x422906). `[0x49DC28]` = `GetModuleFileNameA` (0x404BEF)
then 0x4A1A64 in place (short form): **the engine's own image**, so the
child is a second `_INS0432._MP`, not the package's SETUP.EXE. Under the
16-bit original that child ran on the same Windows as its parent; under
the port it ran without is3x86.dll (no NT 4.0 answer, no Windows 95 look,
no Program Files (x86), uninstaller, ...): Reader 3.01's look missing,
and QuickTime 3.0 (3.00.107) stopping with Error 401 ("String variable
is not large enough") -- the 401's exact site not traced; expected to be
an answer the DLL changes (field test pending).

Fix: is3x86.dll's engine `CreateProcessA` hook starts a launch of the
engine's own image suspended, injects itself (LoadLibraryA remote
thread; IS3_X86_* variables inherited), then resumes. The child stays in
the launcher's kill-on-close job (inherited). `re/chain_test.c`.

Which form a script uses is its own choice: Rugrats' `SETUP.INS` reads
`Item%i_Wait` per add-on section (0x15EA1) and picks 0xE4 (0x16031) or
0xE3 (0x16095); its `SETUP.INI` sets `item1_wait=true` for QuickTime
only, so Reader 3.01 runs without a wait (owner field report
2026-11-16: Rugrats goes on). 0xE4's wait (0x422906) polls
`WaitForSingleObject(child, 10)`, pumping messages, with the third
operand as a `GetTickCount` limit (-1 = none; 0x44B864 converts it).

## EXE Builder SFX (16-bit `EXTSTUB*` / 32-bit `I32STUB*`), 2026-11-16

AT&T WorldNet's `UninstallString` runs `C:\Windows\cd32.exe 4.5 (en)`,
a 16-bit InstallShield EXE Builder self-extractor ("InstallShield
Self-extracting Exe"; NE, no version resource) wrapping an IS3 uninstall
package (16-bit IS3 `setup.exe`, uninstall `SETUP.INS`, `_inst32i.ex_`,
`_setup.lib` with a 32-bit `uninst.exe`). Under OTVDM it runs only from
OTVDM's own `WINDOWS` folder (owner).

Layout, from the owner's EXE Builder (`exebuild.exe`; scripted INI
`[EXE Builder]` keys SrcDir, DestDir, CmdLine, Password, Title, Compress,
`32Bit`; stubs `EXTSTUB.EXE` / `EXTSTUBC.EXE` (16-bit plain /
compressed) and `I32STUB.EXE` / `I32STUBC.EXE` (32-bit)):

- file = stub, with a 404-byte settings block patched in place, then
  the payload appended at the stub's end.
- block offset: `EXTSTUBC.EXE` 42064 (stub 44272 B), `i32stubc.exe`
  91728 (stub 100352 B). Header dwords: `0x194`, 6, payload start
  (= stub size), n, file size (the stub's "not the correct size" check),
  m, 0; the rest is obfuscated (CmdLine, Title, Password; a fixed
  8-byte pattern where empty) and the same for both stubs.
- payload (`S\0\0\0`, obfuscated bytes, then a zip) is identical
  behind either stub: zip offsets are payload-relative.
- `CD32.EXE`: bytes 0..42063 and 42468..44271 = `EXTSTUBC.EXE`; header
  (404, 6, 44272, 8, 633992, 78, 0).

Conversion (checked): `i32stubc[:91728]` + the block with dwords @8 and
@16 raised by 56080 (= 100352 - 44272) + `i32stubc[92132:]` +
`file[44272:]`. Built a 2-file SFX both ways with `exebuild` (Compress=1,
`32Bit=0/1`): the converted 16-bit one is byte-identical to the 32-bit
build. The 16-bit stub starts its command with `WinExec`.

## unInstaller switches (`uninst.exe` 2.20.926 = ISX 2.12 2.20.924 layout), 2026-11-16

Parser at 0x40152C in both builds (Netscape's 2.20.926 from WorldNet's
`_SETUP.LIB`, md5 9ca884a0...; the repo's ISX 2.12 `UNINST.EXE`
2.20.924, the same compares at the same addresses). `-` or `/`, one
letter, case-insensitive:
- `-a`: [0x423614] = 1 and [0x421040] = 1.
- `-d<dir>`: path to 0x423300, [0x423610] = 1, [0x423614] = 1.
- `-f<log>`: path to 0x423300, [0x423618] = 1. Copied by 0x401792: up
  to the closing `"` when it starts with one, else up to the first
  SPACE, so an unquoted log path with spaces is cut at the first space.
- `-c<dll>`: path to 0x423405 (copied to 0x42350A), [0x423620] = 1.
- `-x`: [0x4231C0] = 1. `-y`: [0x4232F4] = 1.
- After parsing: neither [0x423610] nor [0x423614] -> [0x42361C] = 1
  (normal, interactive mode).

Effects seen:
- 0x4025A4 (the "Are you sure you want to completely remove ..."
  MessageBox, strings 0x1F8 / 0x1F9): skipped (taken as Yes) under
  `-a`, `-d` or `-y`.
- 0x406D02 (the "Remove Shared File?" dialog 0x2905): under `-a`
  ([0x421040]) returns 0 at once, i.e. shared files are kept.
- 0x40194E: opens and processes the log via 0x402C85(0, log, [0x42362C],
  callback 0x4019FA); the callback returns 1 at once unless normal mode
  (no status UI). Without `-a` the progress object is closed right away
  (0x4034C9); under `-a` the WM_TIMER handler (0x40124D) closes it on
  ticks 3..5.
- `-a` is the form the engines use for their abort rollback
  (`<windir>\uninst.exe -a -f<log>`, v061 0x42C4F8).

Field (owner, Sandbox, 2026-11-16): WorldNet's CD32 uninstall script
runs `C:\WINDOWS\UNINST.EXE -a -f<...>\DeIsL2.isu` then `... -a
-f<...>\DeIsL1.isu -c"<SUPPORTDIR>\uninst.dll"`; with either build,
the deinstaller shows "log 1/2", "2/2" and nothing at all is deleted
(Procmon). `UNINST.EXE -f"...\DeIsL1.isu"` (quoted, no `-a`) removes
Communicator; `UNINST.EXE -y -f<same path unquoted>` fails (owner). So
the cause is the unquoted `-f` path, cut at "C:\Program"; `-a` only
hid the failure (no status UI). The engines' own abort rollback builds
the same unquoted form, so it fails the same way for any log path with
a space (every Program Files install).

Fix (2026-11-16, owner): `is3x86.dll` `uninst_quote` (x86redir.c) quotes
an unquoted `-f` path with blanks when the engine image starts a program
named `uninst.exe` (WinExec / CreateProcessA); `re/uquote_test.c`.
Owner's Sandbox check before the fix: `UNINST.EXE -a -f"<log>"` (quoted,
`-a` kept) removes Communicator.

## unInstaller: "Some elements could not be removed" (ISX 2.12 `UNINST.EXE` 2.20.924), 2026-11-16

Seen on today's Windows for Reader 3.01, NICKOMATIC, Psrugratsuk and
Stellaluna, with the port's install side or OTVDM's, and with the stock
unInstaller (no look DLL / ddecli): the original's behavior. Static trace
of the repo `UNINST.EXE`:
- Final text: 0x404097 loads string 0x1F7 ("Uninstall completed.  Some
  elements could not be removed. ...") when the run object's +0x14 is
  set, else 0x1F6 ("Uninstall successfully completed."); called from the
  step loop 0x403213 once the last step is done (0x403369).
- +0x14 is set in two places only:
  1. 0x4032E2: before the first step, when the shared-file pass 0x4071DD
     returns 0.
  2. 0x40415C (0x40411D, every log record's result): a record handler
     returned -25..-21. Handlers are registered per log tag (0x404297..):
     CF 0x404C17 and CSF 0x404C97 -> -21 (file delete failed), API
     0x404F22 -> -24 (shortcut delete failed: `.lnk` / `.pif` exists and
     0x408A1E fails), CPG 0x405118 -> -25 (Explorer shell: the group
     folder exists, is empty, and RemoveDirectory fails; Program Manager:
     the DDE group still has items), CRK / SRK / URK / MRK 0x405306 ..
     0x405BE0 -> -23 (registry), CDR's directory removal 0x40622A -> -22.
     All are failed operations, which Procmon would show.
- The shared-file pass 0x4071DD (log tag CSF, records with flag 0x20)
  counts a failure (-8, returns 0 when > 0) without any failed file or
  registry operation in three cases:
  - 0x410DFB (SharedDLLs count, delta -1) returns -1 when the file's
    value under `HKLM\Software\Microsoft\Windows\CurrentVersion\SharedDLLs`
    is missing (0x410FA2..0x410FB6; in Procmon only a NAME NOT FOUND on
    the query) or the key cannot be opened / written;
  - an EXE self-unregister (`"%s" /UNREGSERVER`, WinExec) returns < 32;
  - a DLL self-unregister 0x406F39 (CoLoadLibrary + DllUnregisterServer)
    fails: file missing, load fails, no DllUnregisterServer export, or a
    negative HRESULT.
  A value reaching 0 is deleted (0x411B5F), so a shared file named twice
  in a log, or a value removed earlier, makes the second decrement fail.
- So the Procmon captures (every delete SUCCESS, NAME NOT FOUND rows only)
  point at the shared-file pass: a missing SharedDLLs value or a failed
  self-unregister. Check (owner, optional): in an existing capture,
  `Path contains SharedDLLs` with Result NAME NOT FOUND, by
  `UNINST.EXE`. Not a port bug (OTVDM install + stock unInstaller show
  it too); left as the original's.

## RDL1's "Ready to install Start Menu Shortcuts..." page, 2026-11-16

Owner's screenshot (round 5): a wide gap above the folder edit and no
existing-folders list. RDL1 (`C:\Ports\RDL1_Port\INST_32`, 3.00.078) asks
for the folder with the built-in text prompt, not the folder dialog: its
`SETUP.INS` holds the title "Ready to install Start Menu Shortcuts..."
and the six-line message ("Shortcuts will be installed in the following
Start Menu Program folder. ..."; a Program Manager variant "Ready to
install Program Group Items..."), and the only page in its `_ISRES.DLL`
with a message, one edit and no list is DIALOG 10102 "Enter Information"
(AskText): message static 901 at (100,10) 205 x 32 DLU, edit 4 at
(100,81) 205 x 12. The folder dialogs both have the list (10204: edit 401
at y 53, list 501 at y 83; 12008: edit 301 at y 58, list 401 at y 88).
So the gap and the missing list are the package's own template and
script choice: faithful, not the port's. (The message has six lines in
a 32-DLU static, four lines at MS Sans Serif 8; any cut-off last lines
are the template's too.)

## IS332 sample TWO: bold "Choose Directory", 2026-11-16

Owner's round-6 screenshot: every label and button of the Choose
Directory box in bold. Its template is the package's: `_SETUP.LIB`'s
`_ISRES.DLL` (subsystem 4.0) DIALOG 10500 "Choose Directory", style
0x90C80080, i.e. no DS_SETFONT, so no font in the template and Windows
draws it in the (bold) System font, as Windows 95 did for such a
template. RDL1's `_ISRES.DLL` (and the repo's `_sys1` copy) carry
MS Sans Serif 8 in their dialogs instead. The engines are subsystem 4.0
too, so no version-based bolding is involved, and the port's
GetOpenFileNameA hook only rewrites `lpstrInitialDir`. Faithful; nothing
to change.

## 2026-11-24: which Programs folder `_WUTL95.DLL` uses (static read)

Owner's Windows 7 run: Abrams' program folder window opened an empty
`Roaming\...\Programs\iM1A2 Abrams` while its shortcuts were in the All
Users one.

- **3.00.x WUTL95i** (`re/extracted/WUTL95i.DLL`, 36,864 B; imports
  SHELL32 `SHGetSpecialFolderLocation` / `SHGetPathFromIDList`):
  `Wgrp95Setup` (0x10001029) copies the engine's callback table (0x26
  dwords to 0x10009270); its second argument 1 sets [0x10008038], 2 sets
  [0x1000803C] (NT). The folder base (0x10001086, once, cached by
  [0x10008030]) is CSIDL_PROGRAMS (2), or CSIDL_COMMON_PROGRAMS (0x17)
  when [0x1000803C] and [0x10008048] (initial value 1: COMMON) are set,
  stored at [0x1000804C]. `Wgrp95DefGroupType` (0x10002325): argument > 0
  -> [0x10008048] = 1 and, on NT, the common CSIDLs (0x16 Start menu, 0x18
  Startup, 0x19 desktop, 0x17 Programs); else the user's (0x0B, 7, 0x10,
  2). Paths: 0x10003D99 puts a relative folder under [0x1000804C]; a name
  with a drive or a leading `\` is taken as given. `Wgrp95Show` builds its
  folder the same way. So on NT every 3.00.x package is All Users unless
  its script asks PERSONAL.
- **2.20.908 WUTL95i** (Abrams' `_INST32I.EX_`, 27,648 B; no SHELL32
  import): the base (0x100026B0) is the user's
  `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Shell
  Folders\Programs`, read through the engine's registry callback, when
  [0x10008008] (`Wgrp95Setup`'s second argument) is set; else, or when the
  read fails, `GetWindowsDirectory + "Start Menu\Programs\"`. The 2.20.908
  engine passes 1 when [0x4916BC] or [0x491710] is set (0x44C935..0x44C975;
  on NT 4+ with the new shell). CreateGroupEx / AddItemEx / Show all use
  that base (0x10002960). Folder creation goes through the engine's
  callbacks (the engine image's own CreateDirectoryA), the shortcut save
  through IPersistFile with a path from WUTL95's own MultiByteToWideChar.

Port: `w95dirs.c` maps the user's Start menu to All Users at all those
points (HANDOFF section 5); which of the 2.20.908 paths put Abrams'
shortcuts in All Users on the owner's VM was not settled (the per-user
read, or the `<WINDIR>` fallback through w95dirs); the fix does not
depend on it.

## 2026-11-20: WUTL95 `Wgrp95Show` and today's Explorer (RC44)

`_WUTL95.DLL` (WUTL95i, base 0x10000000) export `Wgrp95Show`
(0x100017B7, stdcall, 3 args: hwnd, folder, show command). It returns 0
unless `Wgrp95Setup` ran ([0x10008034]); builds the folder's path and,
through the engine callback at [0x100092B8], its display name; then
`FindWindowA("CabinetWClass", name)` (class string 0x100080D8). With a
window found, a switch on the show command (1, 3, 5, 6, 9; 0x100019C0)
calls `ShowWindow(w, n)` or, for 9, `SendMessageA(w, WM_SYSCOMMAND,
SC_RESTORE, 0)`, and returns 1. With none: `lstrcpyA(buf, "explorer.exe
")` (0x100080E8), `lstrcatA(buf, folder)`, `WinExec(buf, cmd)`
(0x10001A43); returns 1 when WinExec gave >= 32. WUTL95 imports only
`WinExec` to start programs (no ShellExecute / CreateProcess).

Windows 95 titled a folder window with the folder's name alone, so a
second Show found the first window. Windows 11 (host, 2026-11-20) titles
it "<name> - File Explorer" and opens a second window for a second
`explorer.exe <folder>`: every Show of a script opened a new window
(Presto! Mr. Photo: two at once, a third later). Port fix in RC44
(HANDOFF section 5).

2026-11-27 (Sandbox PW, FR8): the Explorer that WinExec starts inherits
the engine's working folder, the package folder (main.c starts the engine
there, as the original's WinExec did). Today the 32-bit
`SysWOW64\explorer.exe` hands the window to the running shell and exits
about 0.3 s later. When the engine is at its end, that is the same moment
the launcher exits and a self-extractor removes its temp folder, so
`RemoveDirectory` fails on the folder Explorer still holds (WorldNet's
7-Zip SFX: files gone, empty folder left, no retry). Port fix in RC52z19:
WUTL95's WinExec gets the same working-folder move as the engine's own
(HANDOFF 2026-11-27 PW entry).

## 2026-11-21: UNINST.EXE's splash and the taskbar (RC45)

After the "Are you sure you want to completely remove ..." box (0x4025A4,
from 0x4010AD) `UNINST.EXE` (ISX 2.12) calls 0x401D71 (from 0x4010EB):
`RegisterClassA` "DeIsAbtClsName" (wndproc 0x401F1D, `hIcon =
LoadIconA(hInst, 1000)`, arrow cursor), `CreateWindowExA(0,
"DeIsAbtClsName", "DeIsAbtWinName", WS_POPUP | WS_BORDER, centered)`,
`SetWindowPos(HWND_TOPMOST, ..., 0x13)`, `ShowWindow(5)`, `UpdateWindow`,
then goes on with its work; 0x401D13 (from 0x40112C) hides and destroys
it. The main window follows from 0x401842 (`CreateWindowExA` at
0x4018E9, icon 0x40187A); the progress dialog from `CreateDialogParamA`
at 0x412046. On today's taskbar (owner's Sandbox recording) the splash's
button is drawn empty until its thread answers WM_GETICON (RC45 fix,
HANDOFF section 5). WM_GETICON is not filtered by UIPI (a Low-integrity
sender to a Medium window gets the answer, host check).

## 2026-11-20: compositor waits measured (RC44, Abrams' copy stall)

Scratch probe on the host (Windows 11, 240 Hz, an 800x600 GDI window):

| call | caller's time | window's thread held |
|---|---|---|
| `DwmSetIconicThumbnail` (200x150) | 0.04 ms | - |
| `DwmSetIconicLivePreviewBitmap` (800x600) | 1.19 ms, flat | - |
| `DwmInvalidateIconicBitmaps` | 0.04 ms | - |
| `PrintWindow(PW_RENDERFULLCONTENT)` | 4.8-6.8 ms, frame-tied | <= ~1 ms |
| `PrintWindow(0)` | 1.5 ms (max 6) | up to 5.1 ms |
| BitBlt from the window DC | 0.6 ms | none |
| `DwmFlush` (reference) | 1.6 ms mean | - |

`PW_RENDERFULLCONTENT` waits on the compositor in the calling thread;
where the compositor presents only on a change (the Sandbox, RC29), that
wait lasts until something moves. The window's own thread only serves
the paint messages it is sent.

## 2026-11-20: how the engine steps its script (Abrams 2.20.908; RC44 Z1 stall log)

**The stall log** (owner, RC44 Sandbox, `stallwatch` Ctrl+Alt+F12 twice, 8 s
apart, mouse still, Abrams' copy stopped): the LZW server's threads were
already gone in the first dump (OpenThread error 87) and the process was
gone in the second. The engine's main thread was not waiting on anything:
first inside script code (`NtUserGetDC` from 0x457635), then in the top
message loop, `PeekMessageA` at 0x40102B, its context switches 9,162 ->
18,603 in 8 s (spinning). Every other thread, ours included, was idle in
its own wait. No cross-process wait anywhere.

**The top loop, `sub_401000(mode)`** (WinMain calls it with 0 at 0x401743,
between SPI_GETSCREENSAVEACTIVE / SPI_SETSCREENSAVEACTIVE): `PeekMessageA
(PM_REMOVE)`; WM_QUIT returns -2; message **0x432** sets `[0x4916C8]` = 1
and `[0x49601C]` = its hwnd and is not dispatched; anything else goes
through `IsDialogMessageA` for the engine's dialogs (0x4473EF ...),
`TranslateAcceleratorA`, `TranslateMessage` / `DispatchMessageA`. With the
queue empty and `[0x4916C8]` set, it calls `[0x4915D8]` = 0x42F644 (the
window procedure of `ISINSTALLSCLASS`) with `(hwnd, WM_TIMER, 100, 0)` and
clears the flag. Mode 0 never blocks and never returns but on WM_QUIT;
mode 1 is the same pump returning after 2000 ms / 200 ms (0x401225..).

**`ISINSTALLSCLASS` (0x42F644; object = `GetWindowLongA(hwnd, 0)`)**:
0x40A start, 0x40B stop, 0x40C next, 0x40E, 0x40F, 0x410; WM_TIMER id 100
runs one script slice, `sub_42F4DB`. Object fields: +0x24 busy, +0x28,
+0x2C / +0x30 step interval, +0x34 state (1 running, 2 stopped, 3, 4 done),
+0x6C / +0x6E step index / count, +0x70 steps. `sub_42DC5A(obj, on)` arms
the next slice: off = `KillTimer(hwnd, 100)`; on, unless busy: with
+0x30 == 25 (0x19) **`PostMessageA(hwnd, 0x432, 100, 0)`**, else
`SetTimer(hwnd, 100, +0x30)`. `sub_42DA0D(obj)` = `SendMessage(0x40A)`
(called from many places, among them the end of a dialog, 0x401951,
0x401DB1); `sub_42ECBC` = 0x40C.

**`sub_42F4DB`, a slice**: only with state 1 and not busy, and
`[0x497B70]` (set / cleared around the engine's dialog functions,
`sub_44E564`, 0x44AA30..0x44AF94) == 0, and not paused (`[0x497184]`:
then `sub_42DBA3` reposts, so a pause keeps the chain); then
`sub_42DC5A(obj, 0)`, busy = 1, `incl [0x49719C]` (a slice counter), one
step (0x46EEFF / 0x46EF50) -> r, busy = 0 (unless +0x28); r > 0: rearm
with interval r once (a delay), then +0x30 = +0x2C; r == 0: rearm; r < 0:
state 4, done.

**So the script advances only by a chain of posted 0x432s** (25 ms mode),
each recognized only by the top loop. The window procedure has no case for
0x432 (the one `cmp $0x432` is 0x40104F). A 0x432 taken off the queue by
any other loop on the engine's thread (the engine's nested pumps: the LZW
wait `sub_4382F5`, mode-1 pumping, modal dialogs and boxes) is dispatched
to the window procedure and dropped; and a WM_TIMER 100 that arrives while
a slice is busy or `[0x497B70]` is set returns without rearming. Either
way nothing posts 0x432 again, and the engine spins in its top loop until
something sends 0x40A / 0x40C or arms a timer: the RC42 / RC43 / RC44
stall. Which of the two broke the chain, and why under the port and not
(as far as known) on Windows 95, is not yet known; none of the port's code
pumps posted messages on the engine's thread (its loops are on its own
threads, `tbar.c` 2714 is PM_NOREMOVE for sent messages only, `ddecli.c`
takes DDE messages only). Next: the same stall with `stallwatch` reading
the object's state / busy / interval, `[0x4916C8]`, `[0x497B70]`,
`[0x49719C]` over time (Abrams 2.20.908 addresses).

**Resolved by the second capture (owner, `stallwatch` v2, 2026-11-20).**
The chain theory above was wrong. +0x24 ("busy") stays 1 for the whole of
a long step (the copy and the wizard dialogs run inside one slice), so
slices are not being skipped. The history: the LZW wait flag `[0x497368]`
went 1 -> 32 -> 1 -> 32 with the server up for each job; after the second
0x20 (job over, set only by the client window procedure on 0x65E,
0x442753) the main thread sat in `GetMessageA` at 0x4383B2, inside
`sub_4382F5` called from the copy's wait (0x437295 / 0x43729A), barely
running; the Ctrl+Alt of the hotkey woke it (second dump: top loop). So
the 0x65E had been dispatched inside a pass that had begun in the same
clock tick, and the pass went on to a second `GetMessage` with nothing
more posted. The same holds for 0x65D (next volume), where the server then
waits for the client: stuck until input. The engine's own logic; the
16-bit server posted its last message a tick or more after the pass
began. Port fix: `lzwserv.c` `nudge_client` (three WM_NULLs 20 ms apart
after each 0x65D / 0x65E). `re/lzw_test.c` `LZWT_FAITHFUL` now runs the
copy wait as `sub_4382F5` does (and `LZWT_RACE` posts a stray message
just before the server's report, as in the engine).

**Rugrats 3.00.104 too (2026-11-28).** Its engine (`_INS0432._MP` from `C:\RAG\SETUP\_INST32I.EX_`,
678,400 bytes) has the same chain: the top loop's `cmp dword [ebp-0x20], 0x432` at 0x401452 and
`PostMessageA(hwnd, 0x432, 100, 0)` at 0x405474. Any loop on the engine's thread that dispatches a
0x432 ends the script for good: the port's own window-move loop did (owner field run, CHK4: the copy
never came back after the progress dialog was moved); `w95box.c` `fr_move` now keeps it back and posts
it again at the end of the move (`re/scriptmove_test.c`).

## 2026-11-28: Windows 95's move loop and posted messages (USER.EXE 4.00.950)

Owner: "Didn't IS3 originally keep the copy going when the copy dialog was moved?" -- read in the
owner's `re/USER.EXE`. The move / size loop is seg 13 0x3D58 (it calls the drag-frame drawer 0x43E2
-> 0x4654, see "Windows 95's move outline" in HANDOFF); `[DS:0x18C]` is the full-window-drag flag (the
frame drawer skips the outline when it is set, 13:4415). Seg 3 routines: 0x08DA an internal
PeekMessage (lpMsg, hwnd, min, max, PM_REMOVE, 1), 0x0CA4 WaitMessage (entry #112), 0x01E9
TranslateMessage, 0x020D DispatchMessage (the #113 / #114 thunks jump there).

- **Outline (`[0x18C]` == 0), 13:4073..40F3**: three PM_REMOVE peeks only: 0x200..0x209 (mouse),
  0x23 (WM_QUEUESYNC), 0x100..0x108 (keys); none -> WaitMessage, again. Nothing else is taken off the
  queue: timers, paints and posted messages (the engine's 0x432 step) wait until the move ends. So
  the copy pauses during an outline move and goes on after it, and nothing can open a window inside it.
- **Full-window drag (`[0x18C]` != 0), 13:40FA..416F**: PeekMessage(0, 0, PM_REMOVE) for everything;
  input (the same ranges) is the move's, anything else goes to TranslateMessage + DispatchMessage, with
  WND +0x15 bit 0x04 set around the dispatch. A posted 0x432 would be dispatched there and lost, as in
  the port's CHK2-CHK4 loop: with full-window drag (a Plus! / later option; off by default on
  Windows 95) the original would have lost the engine's script chain the same way, whenever a 0x432
  was pending (not tried on Windows 95).
- The port (owner, same day: "match Windows 95"): `fr_move`'s outline loop takes the same two input
  ranges only; with full-window drag it dispatches as Windows 95 but keeps a 0x432 back and posts it
  again at the end (`re/scriptmove_test.c`, `re/moveloop_test.c` M7).

## 2026-11-21: Show Desktop and the minimize flight (host probes)

Owner, 2026-11-21: on Windows 95 / 98, Show Desktop put every window
down and back without the caption animation; Win+M (Minimize All) and
Win+Shift+M (its undo) keep it (owner, same day). Not traced here: the
shell is Explorer's, and no Windows 95 `EXPLORER.EXE` is in `re/`
(`USER.EXE`'s xxxMinMaximize animates any minimize when the setting
is on, section "Windows 95 USER.EXE"; so the difference has to come
from the caller).

What today's Windows sends, per route (scratch `sdprobe.c` /
`sdprobe2.c`, Windows 11 26300, one framed top-level window, real keys
and clicks; "sys" = inside the window's own WM_SYSCOMMAND, "insend" =
`InSendMessageEx` at the WM_WINDOWPOSCHANGING that carries
SWP_STATECHANGED):

| route | WM_SYSCOMMAND | insend at the state change |
|---|---|---|
| Win+D (down) | none | ISMEX_SEND (from Explorer's thread) |
| Win+D again (back) | none (WM_QUERYOPEN first) | 0 |
| taskbar's far corner (Show Desktop), down | none | ISMEX_SEND |
| the corner again (back) | none (WM_QUERYOPEN first) | 0 |
| Win+M (down) | none | ISMEX_SEND |
| Win+Shift+M (back) | none (WM_QUERYOPEN first) | 0 |
| Win+Down | SC_MINIMIZE | 0 |
| taskbar button, restore / minimize | SC_RESTORE / SC_MINIMIZE | 0 |
| own ShowWindow(SW_MINIMIZE / SW_RESTORE) | none | 0 |
| ShowWindowAsync from another thread | none | 0 |
| SendMessage(SC_*) from another thread | SC_* | ISMEX_SEND |

Win+D, the corner and Win+M are the same at the window (same messages,
same flags `8170` / `8130`, same sender); only the order of the
deactivation differs (Win+M deactivates first), which depends on what
was in front, so it cannot tell them apart. The key pressed can:
- `GetAsyncKeyState` at the state change shows the Windows key and M
  still held for a person's press (probe `winmdbg2.c`: Win down at 0 ms,
  the minimize at 81 ms, M up at 218 ms).
- Raw input (RIDEV_INPUTSINK) never delivers the key-down of a key that
  fires a shell hotkey: Win+M's M arrives as its key-up only (same
  probe); Win's own down / up arrive.

The port's rule (`w95box.c` `an_poschanging`, `an_winm_recent`): a
minimize outside a command and sent in from another thread is Show
Desktop, marks the window and does not fly, unless Win+M is held right
now or its M was let go with a Windows key down in the last 0.5 s (the
raw-input thread `an_keys_thread` keeps only that time); a command-less
restore of a marked window does not fly; a command restore (its taskbar
button) flies as before and clears the mark. Harness `re/minani_test.c`
(Show Desktop shape from a thread, real Win+D twice, the corner twice,
Win+M / Win+Shift+M held and as a quick tap, Win+D after Win+M; HEAD 9
FAIL) and `ownfly` `OWNFLY_WIND` (no flight, the pages still hidden and
shown with the background; HEAD 1 FAIL). Side finding: with
Win+Shift+M every window comes back at once, the taskbar is busy and
the button lookup (150 ms) can miss; the caption then started at the
taskbar's middle (minani, 2 of 3 runs); now the button found at the
last minimize is used before the middle (`an_last_*`).

**Elevated windows get it differently (2026-11-21 late night; owner's
host H9 / H10 FAIL on src32's 6844d105 build: Win+D and the corner still
flew).** Setup runs elevated (its UAC prompt); every probe and harness
above ran un-elevated. Explorer cannot reach a higher-integrity window
directly, and Windows then delivers the shell's routes as a command.
Scratch `sdprobe3.c` (one framed window, elevated by UAC; real keys and
clicks by the owner, Windows 11 26300; "sent" = `InSendMessageEx` &
ISMEX_SEND, the same at the WM_SYSCOMMAND and at the state change):

| route | un-elevated | elevated |
|---|---|---|
| Win+D, the corner, Win+M (down) | no command; sent | WM_SYSCOMMAND SC_MINIMIZE; sent |
| the same (back), Win+Shift+M | no command; not sent | WM_SYSCOMMAND SC_RESTORE; sent |
| taskbar button (down / back) | SC_MINIMIZE / SC_RESTORE; not sent | the same; not sent |
| Win+Down | SC_MINIMIZE; not sent | the same; not sent |
| caption button | own SC_*; not sent | the same; not sent |

At each shell route the probe also saw the keys still held (Win+D: Win
and D; Win+M: Win and M; Win+Shift+M: Win, Shift, M) and, for the corner,
the cursor over `TrayNotifyWnd` with no button down any more. So "sent
in from another thread" marks the shell's routes in both cases; only
"inside a command" differs. The rule now ignores the command for that
test (`an_poschanging`: a sent-in minimize is Show Desktop unless Win+M;
a marked window's restore flies only as an own command, not sent in).
Nothing in src32 sends SC_MINIMIZE / SC_RESTORE across threads
(`come_forward` runs on the window's thread; `tbar_force_front`'s
cross-thread ShowWindow restore of a minimized uninstaller dialog would
at worst skip one flight). `re/minani_test.c` gained the elevated shape
(SC_MINIMIZE / SC_RESTORE sent from another thread): HEAD 3 FAIL; fixed
PASSED un-elevated and elevated (real Win+D, corner, Win+M held and
tapped all as expected).

## 2026-11-21: Aero Peek with a custom (iconic) thumbnail: what DWM shows

Scratch `peektry.c` / `peektry2.c`, Windows 11 26300 host, the owner
resting the mouse on each thumbnail (windows red, thumbnails green, the
peek picture blue). All windows set DWMWA_FORCE_ICONIC_REPRESENTATION and
DWMWA_HAS_ICONIC_BITMAP and answer WM_DWMSENDICONICTHUMBNAIL (0x323):

| window | WM_DWMSENDICONICLIVEPREVIEWBITMAP (0x326) | peek shows |
|---|---|---|
| A | never answered | gray stand-in, for good |
| B | answered at once, 620x300 | blue, no gray |
| C | DWMWA_DISALLOW_PEEK set as well (still asked) | gray stand-in, for good |
| D | answered at once, work-area size (~2560x1390) | blue, no gray |
| E | answered 40 ms late, small | blue, no gray |
| F | answered 100 ms late, small | gray for a split second, then blue |

So with a custom thumbnail the peek is always iconic: no fallback to
the live window, and DISALLOW_PEEK does not stop it. The stand-in shows
when the answer is later than somewhere between 40 and 100 ms; size does
not matter. Setup's request goes to the engine's main window and waits
for the engine's thread to pump (Sandbox G log: 15-60 ms), which is why
the flash comes and goes.

## 2026-11-21: a restart's "these apps are preventing restart" page and a shutdown reason

Scratch `shutprobe.c`, Windows 11 26300 host, the owner starting Start >
Power > Restart and clicking Cancel. Two un-elevated programs, each with
a ShutdownBlockReasonCreate reason: "block" answers WM_QUERYENDSESSION
FALSE, "yes" answers TRUE (as setup and the original engine do).

| +ms | program | event |
|---|---|---|
| 7765 | yes | WM_QUERYENDSESSION, answers TRUE |
| 7859 | yes | WM_ENDSESSION wParam 1 (the session ends), then terminated (no further log) |
| 11859 | block | WM_QUERYENDSESSION, answers FALSE: the page comes up |
| 23156 | block | WM_ENDSESSION wParam 0 (the owner's Cancel) |

Windows asks the programs one by one and ends each one that answers TRUE
at once, before asking the next and whatever a later one answers: a
program that says yes is closed even if the restart is then cancelled
(this session's Claude app was closed the same way). So a reason set by
a program that answers TRUE is never shown: option (i) of HANDOFF gate
4e is invisible. Only a program that answers FALSE (or does not answer)
is listed on the page with its reason.

## 2026-11-22: XP x64 traces C, D, E (HANDOFF gate step 4)

Read statically (w64devkit `objdump`, `re/is3pack.py`, `re/blast.py`,
`src32/is3lslib.exe`); nothing run. Engines: Rugrats Adventure Game
(`C:\RAG\SETUP`, 3.00.104, `INSTALL.EXE` 678,400 B) and Reading
Journey 2 (`C:\Ports\RRIRJ2_Port\INST_32`, `INSTALL.EXE` 657,408 B, a
different build). Addresses below are Rugrats' (`C:\Ports\RUGRATS_ACT_port\
SETUP32` holds the same engine container).

**The engine's QueryShellMgr (v104 `0x480CA0`).** Answers "Explorer.exe"
outright only when `[0x4993D8]` and `[0x49E1B4]` are both set, else
`GetPrivateProfileStringA("Boot", "Shell", "ProgMan.exe", buf, 0x400,
"system.ini")` (and `0x46654F` on the result). `[0x49E1B4]` = 1 when
`Kernel32!GetVersionExA` (fetched by `GetProcAddress`, `0x4052C8`) reports
major >= 4; `[0x4993D8]` is the first argument of the Program Manager
DDE set-up `0x47FD5B`, called from `0x45FF87` only when `[0x49E1B4]` is 0
(Windows 3.x / Win32s). So on every NT 4+ the builtin reads `system.ini
[Boot] Shell` through IniFileMapping, exactly as the launcher's `sub_28F2`
(`main.c` `shell_is_explorer`) does; the launcher extracted `_WUTL95.DLL`
on XP x64 (owner's screenshot), so that read answered Explorer there.

**C / D, Reading Journey 2.** Its script picks the page from its own OS
test: GetSystemInfo(OS) into a number, then a name string (SETUP.INS
0xCA8..0xD69: 0 -> "Windows 3.1", 2 -> "Windows NT", 6 -> "Windows 95"),
and the Start Menu page ("Ready to install Start Menu Shortcuts...",
0x55C1) only when that name is "Windows 95" (compare at 0x5583); every
NT, XP SP0 and Windows 11 included, gets "Ready to install Program Group
Items..." (0x5723). The version lie (`x86redir.c`) keeps the platform
NT on purpose, so ours matches the original (XR2 / XR4). Its shortcuts
then go through Program Manager DDE: none on XP SP0 with the ORIGINAL
either (XR2), so D is the package's own on NT 5.x. (On Windows 11
`ddecli.c` and Explorer's DDE make the group; Vista+ only.)

**C, Rugrats.** Neither Rugrats' SETUP.INS nor its chained QuickTime 3
and Reader 3 scripts hold a "Program Group" page or any shell test
(no "Explorer", "Windows 95", QueryShellMgr-style string); the main
script only says "Updating Start Menu" and "Start Menu Items". The only
"Program Group" wording in the whole set is the stock status line
"Creating Program Group and Icons..." (`_ISRES.DLL` UTF-16 string,
QuickTime's `QTTEXT.DLL`), which no OS test selects. The owner's XP x64
result (All Users\Start Menu\Programs: Broderbund Software, QuickTime,
Adobe Acrobat, with shortcuts) is the `_WUTL95.DLL` (IShellLinkA) result,
the same as XP SP0's XR3. So nothing differs in what is made; which
screen showed "Program Group" is left to the XP round (X4 screenshot).

**E, Rugrats' System Detection box.** `SETUP.INI [Hardware Reqd5]`
`Test=WaveOut`, `MinValue=16@22.05`, `Message=... (%detected) ... %min.`
The script calls `sysinf.dll` (in `_SETUP32.LIB`) `SysInf_WaveOutCaps(
int *formats, char *buf, int len)` at RVA 0x1630: `waveOutGetNumDevs`,
the widest `dwFormats` of all devices, then the first of 12 table entries
(`0x1000A188..0x1000A1B8`) whose bits it has; it writes that entry's
name into `buf` (`0x10001DD0`, NUL at `len - 1`) **only when one
matches**, and otherwise returns 12 with `buf` untouched. Hyper-V gives
XP no wave device, so `buf` keeps whatever the script's string held:
garbage in "(%detected)" on XP SP0 (XR1, ORIGINAL and port alike) and
all of the text on XP x64 (different leftover memory). The package's own
defect, seen only on a machine with no sound device; neither the port
nor `is3x86.dll` touches `waveOut*` (no hook). `SysInf_Version`
(RVA 0x16C0) is a plain `GetVersionExA` (major, minor) from the DLL, so
it sees the real version (5.1 / 5.2 / 6.2), not the lie.

**B, the watcher without a taskbar.** `tbar.c` `tick()` / `tick_uninst()`
returned when `taskbar()` (ITaskbarList3) failed and `tb_thread` ended,
so on XP and Vista the main window's subclass (`main_proc`: About's OK
focus, click_box, restore handling), the box bring-ups, the uninstaller's
lifts and Vista's shutdown block never ran. RC49: only the taskbar calls
(`show`, the thumbnail buttons) are skipped; the DWM paths already check
for `dwmapi` exports, and the restore cloak falls back to a plain call.
`re/notb_test.c` plays a Windows without the object (`tbar_test_no_taskbar`).

**A, the Luna band, really traced (2026-11-22).** XP x64 SP2 (5.2.3790)
paints its themed caption on WM_NCACTIVATE even with lParam -1, straight
to the window DC with Luna's metrics (caption 25 px + 3 border), so on a
window framed by `fr_proc` (18 + 3) the 7 extra rows land on the client's
top: seen only on an INACTIVE caption (Luna inactive `88A4E0`/`90A8E8`).
Dropping STAP_ALLOW_NONCLIENT (`w95_untheme_frames`) works on its own
(probe `dist\xp\lunaprobe`, active captions clean in modes E / S / L) but
does not stop that paint. XP RTM (5.1.2600) never showed it. Fix: with
no compositor `fr_proc` calls the old procedure for WM_NCACTIVATE with
WS_VISIBLE off, then repaints the frame and the client's top 16 rows.

## 2026-12-01: SetScrollInfo before win32u.dll (XP SP0 .. 10 1507)

Owner, R7 (10 1507 x86, CHK56): Choose Directory's Directories bar flickered with today's
look while scrolling (recording 20261202-0156: frames 38, 68, 167 of 322, a flat light thumb
for one frame).  The CHK42 wrap of NtUserSetScrollInfo is a win32u import slot (1607+ only).
Read in the owner's seven older user32 builds (`user32\`): SetScrollInfo's export never calls
the kernel itself; it calls through user32's UserApiHook table (uxtheme can install its own),
`mov esi, [slot]` + CFG check + `call esi` (8.1, 10 1507: slot 6BB04350 / 69E8A048) or `call
[slot]` (XP SP0, XP x64, Vista, 7: +0x3A into the export), also when no hook is registered.
The slot's default (the data's initial pointer) is RealSetScrollInfo: `mov edi,edi; push ebp;
mov ebp,esp; pop ebp`, then nops / jmp short / jmp near to the NtUserSetScrollInfo stub (4
arguments, ret 10h):

| build | slot | default | stub | service |
|---|---|---|---|---|
| XP SP0 | 77D9D1D0 | 77D446D2 (jmp short back) | 77D446C3 | 1215 |
| XP x64 SP1 / SP2 | 7D9B02D8 | 7D94BF5B / 7D94B147 | 7D94BF68 / 7D94B152 | 102F |
| Vista RTM (WOW64) | 7DD202F8 | 7DCBDC81 (5 nops) | 7DCBDC8C | 1030 |
| 7 RTM (WOW64) | 7DCD04B0 | 7DC745BA (jmp short) | 7DC745C7 | 1030 |
| 8.1 (WOW64) | 6BB04350 | 6BA9DE80 (jmp short 0) | 6BA9DE88 | 141032 |
| 10 1507 x86 | 69E8A048 | 69E1FA00 (jmp near) | 69E38A20 | 1253 |

ShowScrollBar's export is its own stub (3 arguments) in all of them; 10 22H2 has neither
shape (win32u).  The loaded slot may already hold uxtheme's ThemeSetScrollInfo; the finder
then reads the default from user32.dll on disk (`stubhook.c` `file_default`).  Hooking the
stub catches every path (the export, uxtheme's hook calling the real one, user32's own list
code).  `x86redir.c` `sb_hook_stubs` puts CHK42's wraps (`sb_NtSetScrollInfo`: a gray
control's bar not drawn by the kernel, ours at once) on those two stubs where there is no
win32u.  `re/stubhook_test.c` F: all seven builds (60/60).  EnableScrollBar still unwrapped
there (its stub not found by a two-level scan, 2026-11-22).

## 2026-11-22: user32 before win32u.dll (XP SP0 .. 10 1507): sounds and cursors

The owner's 32-bit user32.dll copies (repo `user32\`, not committed;
folders named "Win8.1 x64 (2)" / "(3)" are Vista RTM 6.0.6000.16386 and 7
RTM 6.1.7600.16385). win32u.dll is NOT in 10 1507 either (10.0.10240:
SetCursor is its own `sysenter` stub), so w95ui.c's import-slot hooks
(NtUserMessageBeep / NtUserSetCursor / NtUserMessageCall) do nothing on
XP SP0 .. 10 1507; first seen on 8.1 (owner, step 4 P1).

| user32 | MessageBeep body | CallOneParam stub (svc) | SetCursor (svc) | MessageCall stub (svc) |
|---|---|---|---|---|
| XP SP0 5.1.2600.0 | `push 30h; push [esp+8]; call` | 77D444E1 (11C3), int 2E via 7FFE0300 | export = stub (11FF) | 77D444D2 (11CC) |
| XP x64 SP2 5.2.3790.3959 (WOW64) | hotpatch prologue, `push 31h` | 7D948063 (1002), `call fs:[C0]` | export = stub (1019) | -- |
| Vista RTM 6.0.6000.16386 | `push 32h` | 7DCB74F0 (1002) | export = stub (101A) | -- |
| 7 RTM 6.1.7600.16385 | `push 33h` | 7DC660CD (1002) | export = stub (101A) | -- |
| 8.1 6.3.9600.17415 | `push 37h` | 6BA88B8F (1004) | export = stub (4101C) | 6BA894C0 (1009) |
| 10 1507 10.0.10240.16384 (native x86) | `push 39h` | 69E36CF0 (1160), `sysenter` | export = stub (1266) | 69E38000 (1200) |

- Every MessageBeep is `[mov edi,edi; push ebp; mov ebp,esp;] push
  <routine imm8>; push type; call rel32 <NtUserCallOneParam stub>`; the
  routine number differs per build (30h .. 39h), so it is read from
  MessageBeep's own bytes at run time, never tabled.
- user32's own beeps (message boxes, ~10 sites per build) do not call
  MessageBeep (0 call sites in every build): each is `push <routine>;
  push type; call <stub>` straight to the same stub. So one inline hook
  on that stub, filtering on the routine, takes every sound user32 makes.
- Every stub begins with `B8 imm32` (mov eax, service): a 5-byte jmp
  over it, with a trampoline `mov eax, imm32; jmp stub+5`, is position-
  independent in all six (10 1507's `call +3` / `sysenter` and the WOW64
  `call fs:[C0]` stay in place). Hook only when those 5 bytes are B8.
- SetCursor's export IS the NtUserSetCursor stub in all six: the same
  inline hook catches the engine's hourglass and every user32-internal
  SetCursor.
- NtUserMessageCall (the disabled-click Ding, nonclient cursors) is the
  7-argument stub with the most call sites (XP 11CC, 8.1 1009, 10 1507
  1200), but DefWindowProc's FNID is not pushed as an immediate in any
  build (Win10's 29Eh is), so it is not identified statically. Planned
  instead: the same work at the window level before win32u, in the
  framed windows' own procedures (w95box `fr_proc` / tbar `main_proc`):
  WM_SETCURSOR HTERROR on a button-down = Windows' beep off around the
  call, then the Ding; nonclient hit tests = the "(None)" cursor. Child
  controls reach these through DefWindowProc asking the parent first.
- gdi32 / lpk / usp10 of the same builds (repo `lpk_gdi32\`, ignored;
  "Win10 22H2 x64 (2)" there is 10 1507, 10.0.10240.16384), read
  2026-11-22 night for the Windows 95 highlight:
  - 8.1 and 10 1507: lpk.dll and usp10.dll are forwarders to GDI32; the
    LPK edit code is in gdi32.dll, which imports USER32 GetSysColor (as
    gdi32full does from 1607). XP .. 7: lpk.dll imports GDI32 SetBkColor /
    SetTextColor (its one SetBkColor call inverts GetBkColor) and imports
    usp10.dll, whose ScriptStringOut draws a selection with its own
    USER32 GetSysColor and GDI32 SetBkColor / SetTextColor imports. So
    `hl_patch` now also takes gdi32.dll, lpk.dll and usp10.dll when there
    is no gdi32full.dll.
  - PolyPatBlt's entry, from each gdi32's own loop: XP SP0 count*5*4 =
    20 bytes; XP x64 (WOW64) count*3*8 = 24; Vista / 7 / 8.1 (WOW64)
    imul 0x18 = 24; 10 1507 native x86 imul 0x14 = 20; Windows 11 WOW64
    measured 24 (2026-11-14). Rule: 24 under WOW64, 20 native; the
    wrapper now runs on every Windows with that stride (`g_pp_stride`).
  - Scroll bars: ShowScrollBar's export is its stub in every build, but
    the stubs behind SetScrollInfo / EnableScrollBar could not be told
    apart reliably (a two-level call scan found none, or two, per build),
    so the scroll-bar wraps stay 1607+ only.
- Implemented 2026-11-22 night (src32/stubhook.c, w95ui.c, x86redir.c);
  `re/stubhook_test.c` checks the finders against all eight real
  user32 builds (the addresses above; 10 22H2: none found) and the hook
  on each stub shape: 38/38. The FNID learning (one DefWindowProcA
  WM_SETCURSOR on w95ui's thread) only runs where there is no win32u,
  so it is field-only.
- **2026-11-25, Windows 10 1607 .. 22H2 (owner, 10 x64 22H2 W1: message
  boxes played Windows' own sounds, no Ding on a click behind Choose
  Directory).** win32u.dll is there, but Windows 10's user32 does NOT
  import `win32u!NtUserMessageBeep` (Windows 11's does; the host's
  SysWOW64 user32 lists it, the 22H2 copy in `user32\Win10 22H2 x64`
  does not), so the 1607+ import-slot hook found nothing, `g_sounds`
  stayed 0, and the HTERROR Ding (which needs `g_sounds`) was off too.
  22H2's MessageBeep (RVA 0x90F50): `mov edi,edi; push ebp; mov ebp,esp;
  push 39h; push [ebp+8]; call [69EA9A54]`, that slot being user32's
  import of `win32u!NtUserCallOneParam` (hint 0x30C). Routine 39h, as in
  10 1507. Fix: `stub_beep_import` reads that shape (the call's absolute
  address against the header's ImageBase: a data mapping relocates the
  code to it too, seen on the 22H2 copy), and w95ui.c then hooks every
  user32 import slot of NtUserCallOneParam with `my_callone` (filtered on
  routine 39h), only when the NtUserMessageBeep patch changed nothing.
  DefWindowProc's FNID is learned there too (0x29E kept if none seen).
  `re/stubhook_test.c` 45/45 (22H2: slot 69EA9A54, routine 39h; none on
  the seven older builds). Windows 11's road unchanged (w95ui 29/29,
  w95snd PASS on the host); the Windows 10 road is field-only.

## 2026-11-24: a shut down on 8.1 asks the input-method window first

The owner's 8.1 x64 run of the RC52k DIAG copy (Rugrats, Start screen >
Shut down during the copy; `SD` log lines, tbar.c TB_DIAG). At +30515 ms
the gauge came up and the block turned on: `ShutdownBlockReasonCreate`
returned 1 on DlgcacClsName, ISINSTALLSCLASS and InstallShield_Win. At
+31843 ms the only end-session message setup's thread got was
WM_QUERYENDSESSION (wParam 0, lParam 0) to window `00040022`, class
"MSCTFIME UI" (Windows' text-services input-method window, one per GUI
thread, like "IME"; its procedure a system handle, FFFF01AD). The block
left those windows alone, so it answered DefWindowProc's TRUE, and the
log ends there: 8.1 ended the process at that first TRUE, without
asking the three blocking windows and without the "apps preventing
shut down" page. This settles the open question of the 2026-11-21 probe
("whether Windows ends a program at its first TRUE window is not
known"): it does, at least on 8.1, and it may ask a hidden Windows-
owned window first. The Windows 11 probe (one plain window) could not
show it. RC52l: the "IME" / "MSCTFIME UI" windows answer FALSE too while
the block is on, with no reason of their own (`tbar.c` `sd_ime`;
`re/sdblock_test.c` S2b, RC52k FAIL with both windows TRUE).

**RC52l on 8.1 (owner's DIAG log, 2026-11-24 18:16): the next layer.**
The block was on in all five top-level windows (reasons set on
DlgcacClsName, ISINSTALLSCLASS, InstallShield_Win; MSCTFIME UI and IME
holding "not now"), yet setup was ended: at +17235 ms the main window,
InstallShield_Win, got 0x003B (WM_CLIENTSHUTDOWN, wParam 0x10E, sent from
another thread) and nothing followed, no WM_QUERYENDSESSION to any window.
Host probe (scratch `csd.c`, Windows 11): DefWindowProc turns 0x003B
(wParam 0x10E, 0x10A or 0x2 alike) into WM_QUERYENDSESSION (0, 0) to the
window itself (not its children) and returns 1 when it says TRUE, 3 when
FALSE. So the engine's own procedure for InstallShield_Win does not hand
0x003B to DefWindowProc, the question is never asked, and Windows takes
the answer as "go ahead". (Not read in the engine's code; inferred from
the log and the probe.) In the RC52k log the MSCTFIME UI window's 0x0011
came right after the same 0x003B: Windows' own window, its own
DefWindowProc. RC52m: while blocking, `sd_proc` answers 0x003B through
DefWindowProcA (its WM_QUERYENDSESSION comes back to `sd_proc`: 3);
otherwise the window's own handling, unchanged (`re/sdblock_test.c` S2c:
a main window that swallows 0x003B like the engine's; RC52l FAIL).
UNINST.EXE's dialogs (DefDlgProc) did hand it on: its page showed.

**RC52m on 8.1 (owner's DIAG log, 2026-11-24 18:59; the Start screen's
Shut down, and `shutdown -s` the same): the launcher.** The block on in
all five windows at +21531 ms; the Start screen (ImmersiveLauncher) at
+22687, the power flyout (Shell_Flyout) +23359, the Start screen again
+24078; the log ends 16 ms later with the engine's thread in its copy, and
NO end-session message of any kind reached it (no 0x003B, 0x0011,
0x0016). Something ended the engine from outside: `setup32.exe`. Since
2026-11-15 the launcher waits windowless beside the engine holding a
kill-on-close job (enginejob.c), and a program with no windows is simply
ended at a shut down; every program starts at shutdown level 0x280, so
Windows could end the launcher first, and its job ended the engine
before the engine was asked. This also fits the earlier logs ending
abruptly right after the first message, and the uninstaller's page
showing (UNINST.EXE runs with no launcher). RC52n: the launcher (both
copies with UAC; ending the waiting one ends the engine through
watch_parent) calls `SetProcessShutdownParameters(0x100, 0)`, the
applications' "last" range, so the engine (0x280) is asked first and its
"not now" stops the shut down before the launcher is reached
(`re/sdlast_test.c` 2/2; the order itself only a VM can show).

**RC52n on 8.1 (owner, 2026-11-24): the page shows.** "Closing 4 apps":
"Installing Rugrats(tm) Adventure Game", "C:\IS3test\RAG\SETUP\SETUP.INS"
(the hidden ISINSTALLSCLASS window's title) and "DlgcacWinName" (the
hidden DlgcacClsName window), each with "Setup is copying files. ...",
plus an Explorer folder. So Windows lists every window that carries a
shutdown reason, hidden ones too, and not the input-method windows that
also answered FALSE without one. With the launcher last, the order is
right. During Rugrats' chained Adobe Reader 3.01 (0xE3, no wait) the page
had six entries: the child engine's three windows with the sentence
("C:\IS3test\RAG\adobe\reader32\setup.ins", "Setup", "DlgcacWinName"),
the parent engine's "Setup Complete!" page with Windows' own "This app
is preventing shutdown." and its background without text, and Explorer.
Why the parent blocks is not known yet (its block is off at that point:
no gauge). RC52o: the reason only on the main window (the engine's
background, the uninstaller's dialog), every other window "not now"
without one (`tbar.c` `sd_apply` SD_LP_SILENT; `re/sdblock_test.c` S2,
RC52n FAIL).

**The engine refuses every shut down except its own (static read,
2026-11-24; Rugrats 3.00.104 `INSTALL.EXE`, 678,400 B, from
`RUGRATS_ACT_port\SETUP32\_INST32I.EX_` with `is3unpack`).** The main
window procedure (InstallShield_Win; dispatch at 0x401CD5..0x401D75)
sends WM_QUERYENDSESSION (0x401D0E) to 0x412886, which returns the global
`[0x496934]`; WM_ENDSESSION (0x401CFE) returns 0. `[0x496934]` is written
only by 0x412826: 1 just before the script's own restart (0x41289B, the
ExitWindowsEx path), back to 0 if that fails; its callers are 0x422489 /
0x4224AF (the script's restart opcodes). So the original answers "not
now" (0, no reason) to every shut down Windows starts, at every page,
copying or not; only a restart the script asks for passes. On Windows 95
that cancels the shut down silently; on 8.1 Windows lists the program
with "This app is preventing shutdown." on the window it asked. The owner's
SD5 DIAG log (RC52o, 2026-11-24, Rugrats at its "Setup Complete!" box
while the chained Reader 3.01 copied): the box got 0x003B (0x10E); its
DefWindowProc asked every window of the thread, all said 1 but
InstallShield_Win, which said 0 (sd_proc passed it on, block off), so
the box was listed as preventing. Decision 4e (ii) assumed the engine said
yes outside the copy; it does not.
Correction to "RC52l on 8.1 ... the next layer" above: the engine's main
window procedure DOES hand 0x003B to DefWindowProc (not in its dispatch:
default 0x401CB4 -> `ds:0x4A1AB4`, DefWindowProcA). Those logs ended
because the launcher was ended first (RC52n), not because 0x003B was
swallowed. RC52m's 0x003B answer in sd_proc stays (same result, through
DefWindowProcA). RC52p (owner: "say yes outside copy"): outside the
copy the main window answers WM_QUERYENDSESSION TRUE (`tbar.c`
main_proc, `sd_blocking`), and the Programs and Features details are
written at WM_ENDSESSION (wParam TRUE; `x86redir.c` nofade_cwp ->
`appsinfo_finish`), since Windows then ends the engine without
ExitProcess. `re/sdblock_test.c` (main window playing the engine: 0 to
WM_QUERYENDSESSION, 0x003B to DefWindowProc): RC52o 6 FAIL, RC52p 18/18.

## 2026-11-24: Programs and Features does not read the uninstaller's exit code (Windows 11 appwiz.cpl)

Question (owner): could UNINST.EXE fail with an exit code, so that a
missing or broken `DeIsL<n>.isu` gets Windows' own "An error occurred
while trying to uninstall %1. It may have already been uninstalled.
Would you like to remove %1 from the Programs and Features list?"
Traced statically in the host's `System32\appwiz.cpl` (x64, 614,400 B,
sha256 36cd1657...; strings from `en-US\appwiz.cpl.mui`):

- The question is STRINGTABLE 2031 (2032 for Installed Updates; 144 is
  "It has already been uninstalled."). Its one user is the legacy
  uninstall routine at 0x18002eb34: `add $0x7ef` at 0x18002ee7f.
- That routine evaluates `UninstallString` with
  SHEvaluateSystemCommandTemplate. On success it hands the string to
  the "ARP UninstallString Launcher", {FCC74B77-EC3E-4DD8-A80B-
  008A702075A9}, in appwiz.cpl itself (Elevation Enabled: elevation
  moniker when needed, retried on 0x800702E4). The launcher's method is
  0x18001da50 (vtable at file offset 0x64ac0).
- 0x18001da50: CreateJobObject + completion port, SHEvaluate... again,
  CreateProcessW (CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT),
  AssignProcessToJobObject, ResumeThread, then GetQueuedCompletionStatus
  until message 4 (JOB_OBJECT_MSG_ACTIVE_PROCESS_ZERO): it waits for the
  uninstaller AND every process it starts. If the job cannot be assigned,
  it uses WaitForSingleObject(INFINITE). It returns the HRESULT of the
  launch only: S_OK once the process started. GetExitCodeProcess is
  never called.
- If the string does not evaluate, the fallback (0x18002e470, then
  ShellExecuteExW "RunAs" / NULL, mask 0x2000340, WaitForSingleObject
  INFINITE) does not read an exit code either.
- 2031 is shown when the result is a failure other than ERROR_CANCELLED
  (0x4C7), 0x5B4 (timeout), 0x4EC (blocked by policy), 0x2E4 (elevation
  required) or E_ACCESSDENIED. In practice that means the program could
  not be found or started.
- appwiz.cpl's two GetExitCodeProcess users are unrelated: 0x180027458
  runs `%WINDIR%\system32\FonDUE.EXE` (Features on Demand), and
  0x18003642c runs `ocsetup.exe ... /norestart [/uninstall]`, where 3010
  means a restart is needed.

So on Windows 11, an exit code from UNINST.EXE changes nothing. The
question shows only when the `UninstallString` program is missing or
cannot start.

XP x64 (the owner's copy of XP x64 SP2's 32-bit `SysWOW64\appwiz.cpl`,
5.2.3790.3959 srv03_sp2_rtm, 479,744 B, sha256 3adb1a84...). This is
the copy that runs our entries there: they are in the 32-bit view
(Wow6432Node), and the 64-bit Control Panel hands them over with
`"%s\rundll32.exe" "%s\appwiz.cpl",WOW64Uninstall_RunDLL ...`
(0x72bb6ac3, which reads THAT rundll32's exit code: 0 = done).
- The question is again STRINGTABLE 2031 ("... remove %1. It may have
  already been uninstalled. ... remove %2 from the Add or Remove
  programs list?"). It is shown at 0x72bb6a13, in the legacy uninstall
  routine 0x72bb6929.
- 0x72bb6929 first checks that the program file exists (0x72bb5980). If
  it does not, it shows "Uninstaller Error" 2042 ("You do not have access
  to %s. You can specify the new uninstall program below.") through
  0x72bb5ad2. Then it launches with 0x72bbb011.
- 0x72bbb011 is the same design as Windows 11's: CreateJobObject
  (ERROR_ALREADY_EXISTS fails it), a completion-port thread,
  CreateProcessW (CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT, 0x804),
  AssignProcessToJobObject, ResumeThread, then a message-pumping wait
  (0x72bba4df) for the job's thread (else the process). It returns
  CreateProcessW's BOOL and never calls GetExitCodeProcess.
- 2031 is asked only when that BOOL is FALSE. On Yes, it opens `HKLM` /
  `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall` and deletes
  the entry's key; on failure it shows 2044.

So XP x64 also ignores the uninstaller's exit code. Not traced: XP SP0's
appwiz.cpl (5.1; the same 2001-era code is expected), Vista / 7 / 8.1 /
10, and Windows 11 Settings > Apps > Uninstall (a different caller).
Owner 2026-11-24: "Keep the original": UNINST.EXE is not changed.

## Windows 95's list view (COMCTL32.DLL 4.00.950, owner's copy, 2026-11-28)

Image base 0xBFF00000; LV fields: style +0x10 (view = style & 3), cyLabelChar +0x30, cxLabelChar +0x34,
cxEllipses +0x38, cxSmIcon +0x6C, cySmIcon +0x70, xOrigin +0x74, cxItem +0x78, cyItem +0x7C, cItemCol +0x80,
header height +0xC8, state-image width +0xE8 (0 when none).
- Globals (0xBFF0E71F): g_cxEdge / g_cyEdge 2, g_cxBorder / g_cyBorder 1, g_cxLabelMargin = 2 * cxBorder
  (0xBFF25218), 2 * cyBorder (0xBFF251F4), 8 * cxBorder (0xBFF251EC).
- Font (0xBFF0FA34): GetTextExtentPoint of "0": cx -> cxLabelChar, cy -> cyLabelChar; of "..." -> cxEllipses.
- cxItem (List column) = 16 * cxLabelChar + cxSmIcon (0xBFF0F967, 0xBFF0E14C); changed only by
  LVM_SETCOLUMNWIDTH. cyItem = max(cySmIcon, cyLabelChar) + g_cyBorder (0xBFF1017D; LVS_OWNERDRAWFIXED Details
  keeps its own). MS Sans Serif 8, 96 dpi: 112 x 17.
- Rects (dispatch 0xBFF010AB): List 0xBFF0631C: x = col * cxItem - xOrigin + stateW, y = row * cyItem; icon
  x .. x + cxSmIcon, label icon right .. column right. Details 0xBFF0F138: y = i * cyItem - yOrigin + header,
  icon at -xOrigin + stateW, label to column 0's right. No view margins anywhere.
- Label text (0xBFF041A8): inset g_cxLabelMargin each side (3x with the extra-margin flag 0x40).
- Drag-selection box (0xBFF1C4AB: SetCapture, DrawFocusRect, PeekMessage loop, auto-scroll timer 0x2C) is
  started from the button-down path only when the style lacks LVS_SINGLESEL (0xBFF10B97).

## Windows 95's file list columns and header cursor (SHELL32.DLL / COMCTL32.DLL 4.00.950, owner's copies, 2026-11-28)

- SHELL32 (base 0x7FE00000): file-system column table 0x7FE5F0F4, entries {WORD col, ids, cch, fmt}: Name
  (0x2310) 20, Size (0x2312) 10 LVCFMT_RIGHT, Type (0x2313) 20, Modified (0x2314) 20; GetDetailsOf 0x7FE09B0B
  returns fmt and cxChar = cch. The shell view's column set-up 0x7FE1308B: GetTextExtentPoint("0") in the
  list's WM_GETFONT, then LVM_INSERTCOLUMN cx = cxChar * that (saved per-folder widths override). Three
  more such tables (other folder kinds) sit in the same DLL; not mapped.
- COMCTL32 header WM_SETCURSOR 0xBFF1A48D..0xBFF1A4C3: hit test 0xBFF1A2DE; exactly 4 (ONDIVIDER) -> its cursor
  106, exactly 8 (ONDIVOPEN) -> 107, else IDC_ARROW; both hotspot 9,9. EXPLORER.EXE's cursor 101 (hotspot
  15,12) is a class cursor of one of its own windows (RegisterClassExA 0x408BDF).
- SHELL32 icon 29 (group 30) = the shortcut overlay arrow (32 px and a 16 px corner box).

## Windows 95's Open dialog views (SHELL32.DLL / COMDLG32.DLL 4.00.950, owner's copies, 2026-11-29)

- The background menu's View items are set up at SHELL32 0x7FE1DBF4: CheckMenuRadioItem(0x7029 .. 0x702C, the
  current view's id from 0x7FE1372C: 1 Large Icons 0x7029, 2 Small 0x702A, 3 List 0x702B, 4 Details 0x702C), then
  EnableMenuItem grays only Line up Icons (0x7032) and Auto Arrange (0x7031) in List / Details, and checks Auto
  Arrange. Nothing grays Large / Small Icons, in an Open dialog or anywhere.
- The view's WM_COMMAND (0x7FE1D594, table 0x7FE1D980 / 0x7FE1D938) switches 0x7029 .. 0x702C with no condition
  (0x7FE1D73B ..: the mode into [this+0x78], the list view's LVS_ICON / SMALLICON / LIST / REPORT style bits), then
  0x7FE11AAD tells the browser's toolbar: IShellBrowser::SendControlMsg(FCW_TOOLBAR, TB_CHECKBUTTON, id, id ==
  current) for each of the four.
- COMDLG32's SendControlMsg (0x7FED1317) maps only 0x702B to its List button 0xA003 and 0x702C to Details 0xA004;
  0x7029 / 0x702A go nowhere. So in Large / Small Icons both buttons were let go: neither pressed.
- On a folder change COMDLG32 (0x7FED2B36) reads the old view's FOLDERSETTINGS (IShellView::GetCurrentInfo) and
  opens the new folder in the same view; with no view yet (a new dialog) FVM_LIST (3), FWF_SINGLESEL unless
  OFN_ALLOWMULTISELECT. The view is kept within one dialog, never across openings.
- Today (host, 2026-11-29, the tool's live check): Windows 11's shell view ignores WM_COMMAND 0x7029 / 0x702A;
  0x704F / 0x7050 (Ctrl+Shift+2 / 4) give its Large / Small icons; its menu's View items carry the menu's own ids
  (0x791F / 0x791D), reaching the view by no WM_COMMAND. Its "Large icons" is a ~96 px tile view (no 32 px view
  exists); XP's "Icons" (0x7029) is 32 px.

## Windows 95's Send To and New menus, file-type icons (SHELL32.DLL / EXPLORER.EXE 4.00.950, owner's copies, 2026-11-28)

- Icon groups (`re/peico.py SHELL32.DLL list | get | sheet`): 151 configuration page (.ini / .inf), 152 text
  page, 153 window with gear (MS-DOS batch), 154 page with gears (system file), 155 red "A" (font), 156 "TT"
  (TrueType); group 1 the unknown type (flag page), 3 application, 16 the shell's computer. EXPLORER.EXE group 100
  is the desktop's My Computer.
- Icon sizes (0x7FE115EC..0x7FE116EA): 0x7FE620D8 / DC = "Shell Icon Size" (large, 32), 0x7FE620E0 / E4 =
  "Shell Small Icon Size" (SM_CXICON / 2: 16); the small image list is 0x7FE6212C.
- File menu (Send To; FileMenu_MeasureItem = ordinal 112 at 0x7FE09C20 -> 0x7FE09673 -> 0x7FE091B9): the menu
  font (SPI_GETNONCLIENTMETRICS lfMenuFont); a small-icon row is max(16, text height) + 6 (22 px), large-icon
  rows max(32, text) + 2; width = text + SM_CXMENUCHECK + 16 + 12. FileMenu_DrawItem (ordinal 105 at
  0x7FE062BD): highlight / highlight text when selected (ExtTextOut ETO_OPAQUE over the row), the icon at
  left + 6, centered (ImageList draw from the system list, as is), the text at left + 6 + 16 + 6 = 28, centered
  (DrawStateA DST_PREFIXTEXT, DSS_DISABLED when grayed).  Drawn with ODS_SELECTED it also notes the item as the last
  selected one (0x7FE0637D, globals 0x7FE68094 / 98), which is what Send To then runs: every item shares one command id.
- COMCTL32 4.00.950's tooltip (tooltips_class32 0xBFF04826): WS_POPUP only (0xBFF04900), status font (SPI lfStatusFont,
  0xBFF1206C), text at (2 x SM_CXEDGE, SM_CYEDGE) on COLOR_INFOBK / COLOR_INFOTEXT, DrawEdge(BDR_RAISEDOUTER, BF_RECT)
  (0xBFF0499C..0xBFF04A54); size text + 4 x SM_CYEDGE wide, + 2 x SM_CYEDGE high (0xBFF15D20, 0xBFF15D55); one line.
- COMCTL32 4.00.950's toolbar: a check-group button let go while already checked only clears its pressed bit and is not
  repainted (0xBFF033BC); a checked button is dithered whether pressed or not (0xBFF086CA), so no change is seen.
- New (the folder background's IContextMenu): MENU 220's Folder / Shortcut are plain text items; each registered
  type (HKCR ShellNew) is AppendMenuA(MF_OWNERDRAW) at 0x7FE23D18 with a 0xB0-byte record (icon index at +0xAC,
  -1 until found). Measure 0x7FE23EFB: height max(16, text), width text + 32 + 12. Draw 0x7FE23DAE: icon at
  left + 6, (top + bottom - 16) / 2, ILD_TRANSPARENT from the small list; text right after it (left + 22; with no
  icon, left + 6 + OBM_CHECK's width), centered, ExtTextOut ETO_OPAQUE, highlight colors when selected.
- Today (host, `dist\menuprobe\menuprobe.c`): Send To and New items are the shell's own owner-drawn items with
  today's icons; Text Document and Bitmap image come from no ShellNew key at all (HKCR / HKLM checked), so the
  tool finds their icons by the stock names; a separator stays user32's even when owner-drawn (no WM_DRAWITEM),
  drawn on the menu's MIM_BACKGROUND (today's COLOR_3DSHADOW #A0A0A0 line, as in the look DLL's menus).
- comctl32 6's list and tree read SB_THUMBTRACK's position from GetScrollInfo's nTrackPos, which only user32's
  own tracking loop sets: an owner-drawn scroll loop that only sends SB_THUMBTRACK moves nothing (CHK7 tool,
  host: list and tree "STUCK while held"); stepping SB_LINEDOWN / SB_LINEUP to the mark moves them.
- Today's comdlg32 puts no suggestion list on an old-style (Windows 3.1 template) Open dialog's File name, the
  kind setup's Choose Directory is (host `dist\menuprobe\acprobe.c`: old style none, Explorer style shown).

## Windows 95's Details text and menu separators (SHELL32.DLL 4.00.950; host, 2026-11-28)

- GetDetailsOf (0x7FE09B0B), file-system folder: Size = (bytes + 1023) >> 10 with thousands separators
  (0x7FE0999A) into "%sKB" (string 0x1012, no space; 0x3E "%s KB" is another caller's), blank for folders; Type
  0x7FE47C37 (a folder: "Folder", 0x1023; an unknown type "<EXT> File", 0x1022 via "%s %s"); Modified 0x7FE47C5C
  -> 0x7FE47C96: DosDateTimeToFileTime, FileTimeToLocalFileTime, FileTimeToSystemTime, GetDateFormatA(0x400,
  DATE_SHORTDATE) + " " + GetTimeFormatA(0x400, TIME_NOSECONDS): with Windows 95's US short date M/d/yy,
  "11/28/96 8:59 PM". Today's: "0 KB", "File folder", "11/28/2026 8:59 PM" with U+200E / U+200F marks.
- Today's user32 (Windows 11) draws an owner-drawn menu's separators itself and sends no WM_DRAWITEM for them
  (host log of the tool's menus): COLOR_3DSHADOW #A0A0A0 over white, on the menu's MIM_BACKGROUND. Windows 95
  (USER.EXE seg 7 0x5A43): #808080 over white at top + height / 2 - 1, the whole width. Both the tool's menus and
  the look DLL's (setup, uninstaller, tool) now draw it again from the item below it (`w95_menu_sep_above`,
  `om_sep_above`); host pixels: #808080 / #FFFFFF.

## New > Shortcut, Windows 95 and today (host, 2026-11-28)

- Windows 95's SHELL32 New menu reads ShellNew values Data, NullFile, NoExtension and Command; its .lnk entry was the
  Command "RunDLL32 AppWiz.Cpl,NewLinkHere %1" on an empty "New Shortcut.lnk" (out of process). Today's .lnk ShellNew
  has a Handler {CEEFEA1B-3E29-4EF1-B34C-FEC79C4F70AF} (in process): Windows 11's wizard (NativeHWNDHost) on a new
  thread of the calling process. In the setup tool (subsystem 3.10) it cannot compose its frame (band of the window
  behind, 4 px smaller); from a plain Open dialog, with or without the look DLL, whole. appwiz.cpl,NewLinkHere still
  exists on Windows 11 and opens the same wizard in rundll32; closing it deletes the empty file.
- Today's DefWindowProc hot-tracks a window's scroll bars and fades them from hot to normal (~0.7 s) after
  WM_NCMOUSELEAVE, drawing today's look; not handing WM_NCMOUSEMOVE over HTVSCROLL / HTHSCROLL on stops it.
- comctl32 6 registers its classes with the user's arrow as class cursor; DefWindowProc sets it in the kernel
  (no NtUserSetCursor), so w95ui.c's SetCursor wrapper never sees it: the class cursor itself is swapped.
