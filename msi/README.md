# MSI package: spec for the DevStudio 9 Basic MSI project

The owner builds this package in InstallShield DevStudio 9 (owner
decision 2026-11-12, HANDOFF item 9). This file is the spec to build it
from. Built and installed since 2026-11-13 ("Build result and validation", "Field tests after building").

## Model: Microsoft's `16BitInstallShieldSupport.msi`

Read 2026-11-12 (tables only, HANDOFF item 9). It is a per-machine,
files-only package: product "16-Bit Install Shield Support" 1.0.0.0,
loose files in one folder, no Registry table, no custom actions, no
shortcuts, no uninstaller. Windows itself carries the
`NtVdm64\INSTALLSHIELD5` key that points 16-bit IS5 stubs at
`C:\Windows\SysWOW64\InstallShield\setup.exe`.

Ours follows the same shape, with one addition: Windows has no
`INSTALLSHIELD3` key, so the MSI must write it.

For users who prefer no install, and for Wine (which ignores
`NtVdm64`), `make zip` builds a manual drop-in ZIP instead
(`src32/README.md`, "Manual drop-in ZIP"; user guide `src32/MANUAL.txt`).

## General Information

| setting | value |
|---|---|
| Project type | Basic MSI |
| Product Name | 16-Bit InstallShield3 Support (same as the folder) |
| Product Version | 1.0.0.0 (owner 2026-11-26: the release is named 1.0.0.0; the 11-13 test MSI was 1.0.0) |
| Manufacturer | T.M. DEVELOPMENTS |
| Template Summary | `AMD64;1033` (DevStudio 9's name for x64; see "x64 package from DevStudio 9" below) |
| Schema | 200 (Windows Installer 2.0; the minimum for an x64 template) |
| `ALLUSERS` | `1` (per-machine; the key is in HKLM). Not in a new Basic MSI project's Property Manager: add it by hand |
| Upgrade code | new GUID, keep it for every later version |
| Major upgrade | Upgrades view: remove older versions of this upgrade code **up to and including** this version ("Include maximum version" = Yes, Upgrade Attributes 769: the 11-13 test MSI is 1.00.0000 too, and its row's exclusive maximum would leave it installed beside 1.0.0.0, since Windows Installer compares only the first three fields of a ProductVersion), **before** the new install (RemoveExistingProducts right after InstallValidate). Owner decision 4d (2026-11-25): the files keep the originals' versions in every release, so a later MSI meets `setup.exe` / `_isdel.exe` / `version.dll` at the same version; removing first, plus "Always overwrite" on them, makes sure the new bytes land |
| Launch condition | `VersionNT64 >= 502`, with DevStudio's default message "The operating system is not adequate for running [ProductName]." (string `IDPROP_EXPRESS_LAUNCH_CONDITION_OS`; owner 2026-11-13: kept for the period InstallShield feel): XP x64 is NT 5.2 (owner, 2026-11-13); 32-bit Windows is refused earlier by the x64 template. No prerequisites: XP x64 has Windows Installer 3.1, `setup32.exe` needs only system DLLs. Whether XP x64 / Server 2003 x64 honors `NtVdm64` is untested. Indirect evidence (owner, 2026-11-13): KB306819, XP release notes (web.archive.org/web/20131120183426/http://support.microsoft.com/kb/306819), says 16-bit ACME Setup 2.6-3.1 and InstallShield5.x stubs "should install without error" on Windows XP 64-Bit Edition, i.e. the 2001 Itanium edition; it names no key and does not cover the 2005 x64 Edition (Server 2003 SP1 code base). Check on an XP x64 VM: `reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\NtVdm64"` |
| Launch condition 2 | `NOT Installed OR REMOVE OR REINSTALL`, message "[ProductName] is already installed. To repair or remove it, use Add or Remove Programs, Programs and Features, or Apps, depending on your version of Windows." (owner, 2026-11-13): reopening the installed `.msi` stops here instead of showing the maintenance wizard (no Modify); ARP Remove (`REMOVE=ALL`), ARP Repair (`REINSTALL`), a major upgrade's removal and `msiexec /x` pass. Field-test Remove and Repair from ARP once **Needs** Sequences > Installation > User Interface > `LaunchConditions` condition cleared: DevStudio's template conditions the action itself `Not Installed`, which skips it on reopen (owner's first install, 2026-11-13: maintenance wizard still opened). Leave the Execute sequence's `Not Installed`: ARP Remove/Repair run with basic UI, Execute sequence only |
| ARP | no Modify; keep Repair and Remove |
| Shortcuts | none |

### Launch condition 2 per Windows version (owner idea 2026-11-15; built 2026-11-27)

Built in the 1.0.0.0 .ism as designed below, with `UILevel < 5` (D1) in
all four rows, the `.msi` right-click named first in every message, and
the Settings paths written "Settings > Apps > Apps & features" /
"Settings > Apps > Installed apps" (owner's wording). RegLocator rows
`IS3WinBuildSig` / `IS3Win10Sig` (Type 18), AppSearch properties
`IS3WINBUILD` / `IS3WIN10`.

**Type `&&` for an ampersand in these messages** (found 2026-11-27, step 14c
T5 on 10 x64): Windows Installer shows a launch condition's Description in
its own "Installer Information" box, which takes `&` as a mnemonic prefix,
so "Apps & features" showed as "Apps _features" (an underlined space). The
Windows 10 row's Description must read `... Settings > Apps > Apps &&
features, ...`; it is the only row with an `&` (XP, Vista-8.1 and 11 were
never affected; `/qn` never shows the text, D1). Owner's choice: `&&`, not
"and" (keeps Windows 10's page name). Built 2026-11-27 19:05
(677cc224...; cabinet and other tables unchanged from 17:56).

Replace the one combined "already installed" message with one that names
the place on the running Windows. The package is x64, so `VersionNT64`
is set wherever it runs and holds the version: 502 XP x64 / Server 2003
x64, 600 Vista, 601 7, 602 8, 603 8.1 **and 10 / 11** (Windows Installer
reports 603 and `WindowsBuild` 9600 on 10 and later), so `VersionNT64`
alone cannot tell 8.1 from 10 / 11. A registry search does:

- System Search (AppSearch / RegLocator): property `IS3WINBUILD`, root
  HKLM, key `SOFTWARE\Microsoft\Windows NT\CurrentVersion`, value
  `CurrentBuildNumber`, 64-bit view (RegLocator Type 18 = raw + 64-bit;
  2 also works, the key is not redirected). Gives e.g. `22631`.
- Property `IS3WIN10`: a second search on `CurrentMajorVersionNumber`
  (a DWORD that exists only on 10 and later; set, it reads `#10`).

Four LaunchCondition rows instead of today's one. For an installed
product exactly one of them is false, and its message is shown:

| condition (must be true to go on) | message |
|---|---|
| `NOT Installed OR REMOVE OR REINSTALL OR VersionNT64 <> 502` | [ProductName] is already installed. To repair or remove it, use Add or Remove Programs in Control Panel. |
| `NOT Installed OR REMOVE OR REINSTALL OR VersionNT64 < 600 OR IS3WIN10` | [ProductName] is already installed. To repair or remove it, use Programs and Features in Control Panel. |
| `NOT Installed OR REMOVE OR REINSTALL OR NOT IS3WIN10 OR IS3WINBUILD >= 22000` | [ProductName] is already installed. To remove it, go to Settings, Apps, Apps & features. To repair it, use Programs and Features in Control Panel. |
| `NOT Installed OR REMOVE OR REINSTALL OR NOT IS3WIN10 OR IS3WINBUILD < 22000` | [ProductName] is already installed. To remove it, go to Settings, Apps, Installed apps. To repair it, use Programs and Features in Control Panel. |

Why 10 / 11 name two places (owner note 2026-11-16: Programs and
Features still exists there, reached by `appwiz.cpl` or Control Panel,
while the Control Panel links lead to Settings by default): the Settings
page offers only Modify (grayed here: no Modify) and Uninstall for an
MSI product; Repair is a Programs and Features button only. A message
naming only Settings would leave no visible way to repair. Confirmed by
the owner 2026-11-16: the Settings entry has only Modify and Uninstall,
no Repair. Early Windows 10 (1507 / 1511) keeps
the page under Settings, System, Apps & features: left as is (still
under its own name).

Owner note 2026-11-16: an `.msi` file's own right-click menu in
Explorer has **Repair** and **Uninstall** (Windows Installer's shell
verbs, `msiexec /f` and `msiexec /x`; on every Windows the package
supports). Both set `REINSTALL` / `REMOVE`, so they pass launch
condition 2. Someone who just reopened the `.msi` has that file in front
of them, so each message can name it first, for example: "[ProductName]
is already installed. To repair or remove it, right-click this .msi file
and choose Repair or Uninstall, or use Programs and Features in Control
Panel." (with the per-version place as the second option). To check
with test 6: right-click Repair and Uninstall on the installed product's
`.msi` both run.

Notes: `IS3WINBUILD >= 22000` compares as integers (both sides are
numbers), 22000 being Windows 11's first build. AppSearch must come
before LaunchConditions in both sequences (it does in DevStudio's Basic
MSI template; check the User Interface sequence, whose `LaunchConditions`
condition was cleared on 2026-11-13). Keep the `REMOVE OR REINSTALL`
part in every row so ARP Remove / Repair and the major upgrade still
pass. Test: reopen the installed `.msi` on XP x64 (if NtVdm64 works
there), 7, 10 and 11; each shows its own line; then ARP Repair and
Remove still run.

## Install folder

Owner decision 2026-11-13: `INSTALLDIR =
[ProgramFilesFolder]16-Bit InstallShield3 Support\`, i.e.
`C:\Program Files (x86)\16-Bit InstallShield3 Support\setup.exe` on
64-bit Windows. This mirrors Microsoft's package: Windows' in-box
`SysWOW64\InstallShield\setup.exe` is only a stub that starts
`%ProgramFiles(x86)%\Microsoft\16-Bit Install Shield Support\setup.exe`
(strings read 2026-11-13), so the real IS5 launcher lives in Program
Files too. Ours has no stub: the mapping points straight at the
Program Files copy.

Spaces in the path: every in-box `NtVdm64` mapping points at a path
without spaces, and whether Windows quotes `MappedExeName` in the
mapped command line is not traced. The launcher handles both since
2026-11-13: `main.c` `self_args` matches an unquoted program name
against its own full and short paths (`is3util.c` `is3_skip_argv0`)
before falling back to "up to the first blank", so `-is3pkg` stays the
first argument. Harness-tested (`re/argv0_test.c`, 16/16); test 2 below
is the field test.

## Files (feature `Runtime`, required)

DevStudio 9 creates a component per file by itself when files are added
in Application Data > Files and Folders (owner, 2026-11-13); add them
there, into `INSTALLDIR`, and check that each lands in the right
feature. The component names below are what to look for, not ones to
create by hand. Only the two registry-only components (`NtVdm64Reg64`,
`NtVdm64Reg32`) have no file and are made in Setup Design or the
Components view.

| component | file | notes |
|---|---|---|
| `setup32.exe` | `src32\setup32.exe`, **installed as `setup.exe`** | key file; version 3.0.116.0 (kept, owner 4d), **"Always overwrite"**; `is3x86.dll` and `lzwserv.exe` are embedded |
| `_isdel.exe` | `src32\_isdel.exe` (from `make win`) | the deferred-delete agent (2026-11-17), version 2.20.900.0 (kept, owner 4d), **"Always overwrite"**; its own component (key file), **same folder as `setup.exe`**, name exactly `_isdel.exe` (lowercase). The launcher looks for it only there; without it, no deleter runs (no `setup.exe -isdel` fallback since 2026-11-17) and the engine set stays in `%TEMP%` until the next setup |
| `UNINST.EXE` | repo-root `UNINST.EXE` (ISX 2.12 unInstaller 2.20.924.0, unmodified, 299,520 B, SHA-256 `ca9e0684...7c9ea54384`) | key file of its own component, **same folder as `setup.exe`**; name exactly `UNINST.EXE`; see "`UNINST.EXE`" below |
| (same component) | `src32\UNINST.EXE.manifest` (from `make win`) | companion file installed beside it, name exactly `UNINST.EXE.manifest` |
| `IS3.UninstLook` | `src32\IS3.UninstLook\version.dll` and `src32\IS3.UninstLook\IS3.UninstLook.manifest` (from `make win`) | component of its own, key file `version.dll`, in the subfolder **`INSTALLDIR\IS3.UninstLook`** (folder and file names exactly as here); the uninstaller's Windows 95 look, see "`UNINST.EXE`" below. Required: the manifest names it, and Windows refuses to start `UNINST.EXE` (error 14001) if it is missing |

Not in the MSI (owner decision 2026-11-13): `is3conv.exe` and its
reference engine (`_INST32I.EX_`, `_setup.lib`). They are their own
download, the converter ZIP (`make convzip`, `src32/README.md`), so
the MSI has no `Tools` feature and carries no InstallShield3 engine.

`setup32x64.exe` no longer exists (removed from the sources and
`make win`, owner decision 2026-11-13).

**Installed name `setup.exe`** (owner decision 2026-11-13), like
Microsoft's IS5 support (`SysWOW64\InstallShield\setup.exe` and its
Program Files `setup.exe`). Only the MSI renames it: DevStudio's `File`
row keeps the key `setup32.exe` and the source `src32\setup32.exe`, with
FileName `setup.exe` (same 8.3 name), and all six `MappedExeName` values
are `[INSTALLDIR]setup.exe`. The build output and the manual ZIP stay
`setup32.exe`: the ZIP's drop-in method copies the launcher into the
package folder, where `setup.exe` would overwrite the package's own
16-bit `SETUP.EXE` (what the mapping matches and what uninstall entries
such as Reading Blaster's call). The launcher finds itself with
`GetModuleFileName`, so no code depends on its name.

`setup32.exe`'s own version resource says ProductName "16-Bit
InstallShield3 Support" (owner, 2026-11-13), like this product. That is
unrelated to the `ProductName` value in the `NtVdm64` key below, which
must stay `InstallShield`: it is matched against the package's 16-bit
`SETUP.EXE`.

Build `make win` first (w64devkit first on `PATH`; see the
`.clauderules` build notes).

## Registry: `NtVdm64\INSTALLSHIELD3`

Key: `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\NtVdm64\INSTALLSHIELD3`

| value | type | data |
|---|---|---|
| `CommandLine` | REG_SZ | `-is3pkg"%m" %c` |
| `InternalName` | REG_SZ | `*` |
| `MappedExeName` | REG_SZ | `[INSTALLDIR]setup.exe` |
| `ProductName` | REG_SZ | `InstallShield` |
| `ProductVersion` | REG_SZ | `3*` |

Matching: the 16-bit IS3 `SETUP.EXE` carries `ProductName InstallShield`,
`ProductVersion 3.00.116.0`; Windows' IS5 entry is `InstallShield*` /
`5*`, so the two never overlap. `-is3pkg` must stay the first argument
(`is3util.c` `is3_take_pkg_switch` only looks there).

**Second key `INSTALLSHIELD3A`** (owner decision 2026-11-13): identical
except `ProductName` = `InstallSHIELD`. IS3 stubs up to 3.00.079 spell
it that way (Full Tilt's `WIN95\SETUP32.EXE` and the SimCity 2000
sampler, 3.00.077; Let's Start / RDL1, 3.00.078/079); from 3.00.095 it
is `InstallShield` (Rugrats' `IS_SETUP.EXE` 3.00.104, the 3.00.107
QuickTime and Acrobat Reader stubs). The publisher also changes, from
Stirling Technologies, Inc. to InstallShield Corporation, Inc., at
3.00.098 (FINDINGS "IS3 branding across launcher revisions").

**Third key `INSTALLSHIELD3B`** (owner decision 2026-11-13): identical
to `INSTALLSHIELD3` (ProductName `InstallShield`) except
`ProductVersion` = `2.20.909*`. iM1A2 Abrams is an IS3 package whose
16-bit launcher (`DISK1\SETUP.EXE`) reports version 2.20.909.0, ProductName
`InstallShield` (read from the file 2026-11-13; first noted as
2.20.209, which never matched: the first MSI with the key still failed). Kept that narrow on purpose: every IS3 package's
16-bit `_ISDEL.EXE` helper is `InstallShield` 2.20.900.0, which `2*` or
`2.20*` would also map.

All three keys in both registry components, each with its `*` row
(6 rows per key per component, 36 in all).

How Windows matches (`System32\ntvdm64.dll`, read 2026-11-13): it
reads `InternalName`, `ProductName`, `ProductVersion` from the stub's
`\StringFileInfo\<Translation>\` (all stubs seen: `040904E4`; a missing
string reads as empty) and compares each with the key's value: exact
match, else the value must contain `*` and the text before it must be a
**case-sensitive** prefix; a value starting with `*` matches anything,
empty included. File names do not matter (`IS_SETUP.EXE` matches).

Not mappable: CD front ends that are plain 16-bit programs, not IS3
stubs -- Rugrats' top-level `SETUP.EXE` ("International Switcher",
60,416 B, no ProductName) and Full Tilt's ("Maxis Setup Launcher",
`LAUNCHER` 1.0.001). Start those packages from the IS3 stub in their
subfolder.

Write the key to **both** registry views (HANDOFF item 9: both views
hold an identical `NtVdm64` key here, and which one `CreateProcess`
reads for a 64-bit caller such as Explorer is untested). With the x64
template (next section) both are ordinary Registry view entries, no
custom actions:

| component | 64-Bit Component | writes to | key path |
|---|---|---|---|
| `NtVdm64Reg64` | **Yes** (Attributes bit 256) | 64-bit view | the `INSTALLSHIELD3` key |
| `NtVdm64Reg32` | No | `WOW6432Node` (redirected) | the `INSTALLSHIELD3` key |

Both in the `Runtime` feature, no component condition, each with the
five values above and the key marked "delete on uninstall" (`-` key
entry). They need separate component GUIDs: the same key written from
two components is fine because redirection puts them in different
places.

## x64 package from DevStudio 9

DevStudio 9 predates InstallShield's 64-bit support, but an x64 package
is just a 32-bit-style database with two markers, both settable by hand:

1. **Template Summary** (General Information > Summary Information
   Stream): type **`AMD64;1033`**. DevStudio 9 (2003) predates the name
   "x64" (2005): with a 64-bit component its build stops with error
   -5008 "Intel64 or AMD64 must be specified in the template of the
   Summary Stream" (owner's build, 2026-11-13), and `AMD64` is the
   pre-2005 Windows Installer name for x64. Field-tested: the AMD64
   package installs on XP x64 and on Windows 11 (Sandbox rounds from
   2026-11-13 on). Should an x64 Windows ever refuse it as the wrong
   processor type,
   patch it to the modern name with the Windows SDK script
   `cscript WiSumInf.vbs <pkg>.msi Template=x64;1033` (or
   `msiinfo.exe <pkg>.msi /p x64;1033`). Check with Orca: View >
   Summary Information > Platform. Warning -6261 (ALLUSERS in the
   Property table, always per-machine) is intended.
2. **64-bit component**: DevStudio 9 does have it (owner, 2026-11-13):
   component property **64-Bit Component** = Yes on `NtVdm64Reg64`
   (that is `Attributes` bit 256; check it in Orca after the build).
   The bit is the same for Itanium and x64 (DevStudio 9 likely added
   the property for Itanium); the processor comes only from the
   Template. If DevStudio writes `Intel64;1033` (Itanium only; x64
   Windows refuses it) when it sees a 64-bit component, patch the built
   package to `AMD64;1033` / `x64;1033` as in step 1 and check Orca's Platform.
   Set **Shared** = No on both registry components (shared-DLL ref
   counting, meaningless without files). Leave every other
   component 32-bit.

What the x64 template changes, and what it leaves alone:
- `ProgramFilesFolder` still resolves to `Program Files (x86)` (the
  64-bit one is `ProgramFiles64Folder`), so `INSTALLDIR` is unchanged.
  `setup32.exe` (as `setup.exe`), `UNINST.EXE` with its manifest, `IS3.UninstLook` and the text files stay in 32-bit
  components.
- A 32-bit component's HKLM\SOFTWARE entries go to `WOW6432Node`; a
  64-bit component's go to the 64-bit view. That is the whole point.
- The product's own Add/Remove Programs entry lands in the 64-bit
  Uninstall key.
- **x64 only, by design** (owner, 2026-11-13): 32-bit Windows refuses
  the package ("This installation package is not supported by this
  processor type"), and that is intended. 32-bit Windows has NTVDM,
  which runs the original 16-bit `SETUP.EXE` without trouble, so the
  port isn't needed there. The manual ZIP remains for anyone who wants
  the launcher there anyway.
- DevStudio's own built-in DLL custom actions (if the project template
  adds any) are 32-bit and still run: Windows Installer hosts them in
  its 32-bit server. Keep the release uncompressed `.msi` without the
  `setup.exe` bootstrapper if the bootstrapper objects to the template.
- ICE validation: DevStudio 9's `.cub` may predate ICE80 (64-bit
  checks); build warnings about the template from an older cub can be
  ignored, but run Orca's current `darice.cub` once if available.

Notes:
- `[INSTALLDIR]` ends with a backslash, so `[INSTALLDIR]setup.exe`
  has no doubled separator.
- `CommandLine` is entered literally in the Registry view
  (`-is3pkg"%m" %c`); no escaping is needed there, unlike the earlier
  `reg.exe` plan this replaces. `%m`/`%c` are not MSI properties
  (properties use brackets), so Windows Installer leaves them alone;
  check with `reg query` after install.

Superseded (2026-11-13, owner: x64 template): the earlier plan of
`reg.exe ... /reg:64` deferred custom actions (`NtVdm64Add`,
`NtVdm64AddRollback`, `NtVdm64Remove`) for the 64-bit view. Fall back
to it only if DevStudio 9 cannot produce a working x64 package.

## `UNINST.EXE`

Owner decision 2026-11-14 (replacing 2026-11-13's IS5 `IsUninst.exe`,
which is to be removed from the MSI): the MSI (and the ZIP) include
InstallShield Express 2.12's `UNINST.EXE` (1999), the unInstaller 2.20.924,
**unmodified**, with `UNINST.EXE.manifest` beside it (this project's
file, from `src32/uninst.manifest`: requireAdministrator and the
`IS3.UninstLook` private assembly; Windows uses it because the exe has
no manifest of its own). Since 2026-11-15 (owner) the uninstaller gets
the installer's Windows 95 look instead of Common Controls v6: the
assembly folder `IS3.UninstLook` beside `UNINST.EXE` holds a
`version.dll` stand-in (the theme-only build of `is3x86.dll`, which
forwards every call to the real System32 `version.dll`) and its
manifest; see `src32/README.md` "verproxy". The launcher (installed as
`setup.exe`) finds `UNINST.EXE` in its own folder; when a setup installs
it as `%WINDIR%\uninst.exe`, `is3x86.dll` copies the assembly folder and
then the manifest beside that copy, and makes the engine replace any
`uninst.exe` already there, IS5 5.51 included. The file is not in the
public repo; it comes from the repo root at build time.

DevStudio 9 changes:
- remove the `IsUninst.exe` component;
- add a component with `UNINST.EXE` (key file) and `UNINST.EXE.manifest`,
  both in `INSTALLDIR` next to `setup.exe`, file names exactly as here;
- add the `IS3.UninstLook` component (2026-11-15): destination folder
  `INSTALLDIR\IS3.UninstLook`, files `version.dll` (key file) and
  `IS3.UninstLook.manifest`, in the `Runtime` feature like the others;
- `License.rtf` is updated for the new file (reimport it).

### `%WINDIR%\uninst.exe` installed by the MSI itself (owner, 2026-11-15)

Until now the Windows-folder copy appeared only when a game's setup
installed its uninstaller (the takeover in `is3x86.dll`), so every IS3
program installed **before** that kept its own, older `uninst.exe`
without the manifest -- no `requireAdministrator` guard, no Windows 95
look. The MSI puts the whole set in place at once, so the guard holds
for every IS3 uninstall entry on the computer, old or new:

- a new component **`WinUninst`** in `[WindowsFolder]`: our `UNINST.EXE`
  installed under the name **`uninst.exe`** (key file) and
  `UNINST.EXE.manifest` installed as **`uninst.exe.manifest`**;
- a new component **`WinUninstLook`** in `[WindowsFolder]IS3.UninstLook`:
  `version.dll` (key file) and `IS3.UninstLook.manifest` (the same two
  files as the `INSTALLDIR\IS3.UninstLook` component). Required with
  `WinUninst`: the manifest names the assembly, and without the folder
  Windows refuses to start `uninst.exe` (error 14001);
- **all four files "Always overwrite"** (DevStudio 9: file properties,
  *Always overwrite*; it writes the maximum version into the File table).
  DevStudio 9 has no such box: tick *Override system version* and type
  `65535.0.0.0` in the file's Properties, which sets `ISAttributes` bit
  16 in the .ism. A Version typed in Direct Editor alone is replaced by
  the file's own version (or, unversioned, by an MsiFileHash row) at
  build, and an Attributes value typed there is dropped the same way
  (found in the first 1.0.0.0 build, 2026-11-27).
  Windows Installer's default rule would keep a *higher* version in place
  -- e.g. IS5 5.51's `IsUninst.exe` that an earlier build of this port
  installed as `uninst.exe` -- and would keep an unversioned manifest the
  takeover wrote (it is hidden and read-only; Windows Installer replaces
  read-only files);
- `uninst.exe.manifest` with the file attributes **Hidden** and
  **Read-only** (file properties), as the takeover writes it; the
  takeover also hides the `IS3.UninstLook` folder, which a Basic MSI
  cannot do without a custom action -- leave it visible (cosmetic);
- **both components Permanent** (component property *Permanent* = Yes):
  every IS3 program's uninstall entry runs `%WINDIR%\uninst.exe`, so
  removing this MSI -- normally, or forced with Revo -- must not delete it
  (it would leave those programs impossible to uninstall). Repair puts a
  deleted file back. State in the uninstall section of the user
  guide that these four files stay;
- in the same feature as `UNINST.EXE` (`Runtime`, or the optional
  `UNINST.EXE` feature if one is made): declining it declines both;
- keep the `INSTALLDIR` copy too: the launcher hands the engine the
  `UNINST.EXE` beside itself (`IS3_X86_UNINST`), and the takeover still
  runs for every setup (harmless: same file, manifest already there);
- 32-bit and 64-bit Windows alike: `uninst.exe` is a 32-bit program in
  the Windows folder itself, which WOW64 does not redirect.

Field test: on a Sandbox with an IS3 game installed **before** the MSI
(its own 2.x `uninst.exe` in `%WINDIR%`), install the MSI, check
`%WINDIR%\uninst.exe` is 2.20.924 with `uninst.exe.manifest` and
`IS3.UninstLook\` beside it, then uninstall that game from Apps: one UAC
prompt, Windows 95 look. Uninstall the MSI: the four files stay.

Disclaimers to carry in the MSI (from `NOTICE.txt`, section "InstallShield
3 uninstaller"; the "InstallShield3 engine" section concerns the
converter ZIP only):
- install `NOTICE.txt` and `LICENSE.txt` (repo root, CRLF, names as is)
  in `INSTALLDIR`, in the `Runtime` feature;
- License Agreement dialog: `msi/License.rtf` (MIT text, then this
  disclaimer), in a Scrollable Text control (DevStudio 9's template has
  none: add one, File Name = the .rtf, Sunken = True). Its content, after the MIT
  license: `UNINST.EXE` is third-party InstallShield software
  (trademark of Flexera Software LLC), not covered by the MIT license,
  not affiliated with or supported by its rights holder, included
  without a license from them, provided as-is without warranty, and
  once installed as `%WINDIR%\uninst.exe` it uninstalls every
  InstallShield3 program on the computer;
- InstallWelcome (owner, 2026-11-27): the template's `Copyright` text
  (X 135, Y 144, W 228, H 73; shown, `SHOWCOPYRIGHT` unset) reads "Not
  affiliated with or endorsed by Flexera Software (Revenera), InstallShield
  Corporation or Microsoft. InstallShield is a registered trademark of
  Flexera Software LLC." `License.rtf` ends with "Other third-party
  material" (the InstallShield3 setup icons; the Windows 95 icons and
  sounds, Microsoft's). Type a multi-line text in the "..." editor: the
  property grid keeps only the first line;
- consider making `UNINST.EXE` (with its manifest) its own feature (on by default) so a
  user can decline it in Custom Setup; without it the launcher works and
  setups install the package's own uninstaller.

## User interface (owner, 2026-11-13)

A short wizard, not Microsoft's no-UI package, so the `UNINST.EXE`
disclaimer is shown before installing:

    InstallWelcome <-> LicenseAgreement <-> ReadyToInstall -> SetupProgress -> SetupCompleteSuccess

- Sequences view: unchanged (it schedules only the first dialog). The
  path is the dialogs' `NewDialog` events (Dialogs > dialog > Behavior):
  LicenseAgreement Next -> `ReadyToInstall` (condition
  `AgreeToLicense = "Yes"`), ReadyToInstall Back -> `LicenseAgreement`
  (condition `NOT Installed`; delete the template's `SetupType` row),
  keep its `Installed AND _IsMaintenance = "Reinstall"` row. An event
  with an **empty condition never fires**: use `1` for "always".
  CustomerInformation, SetupType, CustomSetup, DestinationFolder stay in
  the project, unreachable.
- License text: the template's hidden Scrollable Text control
  `LicenseAgreement.Memo` (the dialog editor cannot add a second one,
  and cannot create controls that prompt for input). Direct Editor >
  `Control`: X 8, Y 55, W 358, H 130, Attributes 7; `ISBuildSourcePath`
  = `<repo>\msi\License.rtf` (minimal RTF: DevStudio 9 rejects
  `\viewkind4`, `\uc1`, `\bullet`); the build copies it into `Text`.
- UAC shield on ReadyToInstall's `InstallNow` button: `Control`
  Attributes + 8388608 (`msidbControlAttributesElevationShield`,
  Windows Installer 4.0+). Older installers (XP x64's 3.1) ignore the
  bit; one more ICE45 warning. Shown on Windows 11 (owner, 2026-11-13).
- Dialog art: `IsDialogBitmap.bmp` / `IsDialogBanner.bmp` from
  InstallShield for Windows Installer 1.0's Redist (501x314 / 501x58,
  16 colors), copied beside the `.ism`; the `Binary` rows point at them.
- Releases: product configuration `x64` (its own Template Summary
  empty, so General Information's applies), release `1.0.0.0` (the 11-13 build's was `1.0.0`): Network
  Image, compressed, no setup launcher, MSI engine 2.0.

## Build result and validation (2026-11-13)

`x64\1.0.0\DiskImages\DISK1\16BitInstallShield3Support.msi`, checked
with the Windows Installer COM API: Template `AMD64;1033`, schema 200;
Component Attributes: files 0, `NtVdm64Reg64` 260 (64-bit + registry
key path), `NtVdm64Reg32` 4; KeyPath `Registry2` / `Registry7` (the
`CommandLine` values); `INSTALLSHIELD3` has a `*` row (create on
install, delete with contents on uninstall) in both components; Upgrade
row min inclusive, max `1.00.0000` exclusive, migrate features;
`SecureCustomProperties` = `ISACTIONPROP1`.

Fixed on the way (DevStudio pitfalls):
- the `.reg` import left an empty row for `...\Windows NT\CurrentVersion`
  itself (ISAttributes 1); deleted it (`Registry1`);
- registry components had no key path and Shared = Yes (Attributes 8);
- `ISAttributes` is DevStudio's private column (17 for every component):
  MSI attribute values go in `Attributes`;
- in MSI SQL, quote `` `Key` `` (reserved word) when querying `Registry`.

Expected darice.cub results (DevStudio 9's 2003 ICEs), 4 errors:
ICE39 x2 (does not know `AMD64`), ICE80 "no Intel64" (Itanium was the
only 64-bit template in 2003), ICE80 "64-bit component in 32-bit
directory `INSTALLDIR`" (the component has no files); warnings: ICE45
on the template's bitmap controls and the shield button, ICE36 (the
ARP icon), -6261 (`ALLUSERS`, intended).

## Revo Uninstaller and forced uninstall (2026-11-14)

What the 1.0.0 build already has (read from its tables, 16:55 build):
an Add / Remove Programs entry (no `ARPSYSTEMCOMPONENT`, no
`ARPNOREMOVE`; `ARPNOMODIFY` 1), `Manufacturer` T.M. DEVELOPMENTS, and
`InstallLocation` published by DevStudio's `SetARPINSTALLLOCATION`
(type 51, `ARPINSTALLLOCATION` = `[INSTALLDIR]`, condition `Not
Installed`, sequence 1010). That is what Revo's normal route uses: it
runs the entry's `MsiExec.exe /X{ProductCode}`, then scans for leftovers.
Revo's "Forced Uninstall" (entry or cached package broken) searches by
the name and folder you give it; our leftovers then are the
`INSTALLDIR` files, the `NtVdm64` keys (`INSTALLSHIELD3`, `3A`, `3B`, in
both registry views: their `MappedExeName` holds the install folder's
path, so a search on the folder can find them) and the Windows Installer
registration. Revo is closed source; how its scan matches was not
verified.

DevStudio 9, to make a normal or forced uninstall leave nothing:
1. Direct Editor > `RemoveFile`, two rows, so the folder goes even if
   someone dropped files into it:
   - `RemoveAllFiles` | Component_ `setup32.exe` | FileName `*.*` |
     DirProperty `INSTALLDIR` | InstallMode `2` (on remove);
   - `RemoveInstallDir` | Component_ `setup32.exe` | FileName (empty:
     the folder itself) | DirProperty `INSTALLDIR` | InstallMode `2`.
2. Keep the entry visible and removable: Behavior and Logic > Property
   Manager must have no `ARPSYSTEMCOMPONENT` and no `ARPNOREMOVE` row
   (the build has neither), and General Information > Add or Remove
   Programs keeps "Disable Remove Button" at No; optionally fill the
   publisher / support URLs there (Revo shows them). The display name
   stays "16-Bit InstallShield3 Support" (the name to give Revo's forced
   uninstall).
3. Nothing else: the `NtVdm64` keys already go with their components
   (`*` rows, delete on uninstall), and uninstall needs no source media.

Test on a VM snapshot:
1. Revo > Uninstall (Moderate or Advanced scan): MSI removal runs, the
   scan reports no leftovers; `reg query` with `/reg:64` and `/reg:32`:
   no `INSTALLSHIELD3*` key; the folder is gone.
2. Forced: reinstall, delete the cached package (the `LocalPackage`
   value under `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Installer\
   UserData\S-1-5-18\Products\<packed code>\InstallProperties` names it),
   then Revo > Forced Uninstall with the product name and folder. Check
   that it lists the three keys in both views and the folder, and that
   afterward double-clicking an IS3 `SETUP.EXE` gives Windows' own
   "unsupported 16-bit application" message (left-over keys would point
   Windows at a missing `setup.exe` instead).

XP x86: this package is `AMD64` and does not install there, and 32-bit
Windows never reads `NtVdm64` (it runs the 16-bit `SETUP.EXE` itself,
under NTVDM). XP x86 users take the manual ZIP (`make zip`, drop-in).

## Silent and managed deployment (owner, 2026-11-16)

Requirement: the MSI installs, repairs and removes with no user
interaction and no roadblock, so it can be pushed by Active Directory
Group Policy (Computer Configuration > Software Installation, assigned),
SCCM / ConfigMgr or Intune (line-of-business app), or a script:

```bat
msiexec /i "16-Bit InstallShield3 Support.msi" /qn /norestart /l*v "%TEMP%\is3msi.log"
msiexec /x {ProductCode} /qn /norestart
```

What the spec already gives (keep it that way):
- Per-machine (`ALLUSERS` 1): GPO computer assignment and SCCM run as
  SYSTEM, so nothing may live in HKCU or a user profile. Nothing does:
  the only registry is HKLM `NtVdm64`, the files go to Program Files
  (x86) and `%WINDIR%`.
- No custom actions, no prerequisites, no network access, no reboot
  (nothing the package installs is in use during an install).
- The License Agreement and every other dialog are in the UI sequence
  only; `/qn` skips them (installing silently accepts the license, as
  usual for MSI deployment).
- `INSTALLDIR` is public, so `INSTALLDIR="D:\Apps\IS3"` works on the
  command line or in a transform (`.mst`), and `MappedExeName`
  (`[INSTALLDIR]setup.exe`) follows it. The optional `UNINST.EXE`
  feature can be left out with `ADDLOCAL=Runtime`.

Changes needed for managed deployment:
1. **Launch condition 2 must not fire without full UI.** Today
   reopening the installed `.msi` is stopped by "is already installed".
   In `/qn` that becomes error 1603 (a failure to SCCM, Intune and
   scripts that rerun the install command), where a plain MSI quietly
   does nothing and returns 0. Add `OR UILevel < 5` to the condition
   (and to each of the four per-version rows, if built): UILevel is 5
   only with full UI, 2 with `/qn`, 3 with `/qb`, 4 with `/qr`.
2. **One file to deploy.** Build it as a single compressed `.msi`
   (Release Wizard / Releases view: media type Network Image, Compress
   all files, cabinets embedded in the `.msi`), so a GPO share or an
   SCCM content folder holds only the `.msi`.
3. **Fixed codes per release.** Keep the UpgradeCode for ever; give each
   release a new ProductCode and Product Version (major upgrade), so GPO
   "upgrade" and SCCM supersedence work and detection by ProductCode is
   exact.
4. Optional: sign the `.msi` (Authenticode), so SmartScreen and
   AppLocker / WDAC rules can trust it by publisher.

Known limits, not roadblocks:
- x64 only: on 32-bit Windows the install refuses (the x64 template).
  In GPO, target only 64-bit machines (WMI filter on
  `Win32_OperatingSystem.OSArchitecture`); 32-bit Windows runs 16-bit
  setups itself and needs no port.
- After deployment, starting an old setup still needs administrator
  rights (the launcher elevates, as the games write to Program Files and
  HKLM); a standard user sees a UAC prompt for credentials. That is the
  setups' own requirement, not the MSI's.
- For SCCM / Intune detection use the MSI ProductCode; return codes 0,
  3010 and 1641 are success.

## Bundling an IS3 app: silent MSI, then the game's own setup (owner, 2026-11-16: for later)

Goal (owner): an MSI that ships with one IS3 package, installs the
support files silently with no questions of its own, checks what is
needed, and then starts the package's setup normally, wizard and all.
Not designed or built yet; the shape that fits DevStudio 9:

- **The MSI's part is silent.** No dialogs of its own (empty UI
  sequence, or run as `Setup.exe /s /v"/qn"`), so the license page and
  the rest never show; the user sees only UAC and then the game's
  setup.
- **Check.** Nothing to repair if the support files are already
  there: the same components (same GUIDs, as in this MSI) in every
  bundle are ref-counted by Windows Installer, so two bundled games
  share one copy and removing one leaves the other working. Launch
  condition 2 ("already installed") must not apply to a bundle (its own
  ProductCode per game).
- **Start the game's setup.** A custom action after `InstallFinalize`:
  EXE from the installed `setup.exe` (this port), arguments
  `-is3pkg"[SourceDir]<game folder>\SETUP.INS"`, In-Script Execution
  *Immediate*, Return Processing *Asynchronous (no wait)*, condition
  `NOT Installed` (first install only). Immediate + asynchronous
  because the game's wizard must appear in the user's session and the
  MSI must not wait for it (a deferred action runs as SYSTEM, where
  nothing shows). The port could also be started by running the
  package's own 16-bit `SETUP.EXE` (the `NtVdm64` mapping), but naming
  the port directly does not depend on the mapping being read yet.

To check when it is built:
1. UAC: the launcher elevates itself; whether that is a second prompt
   after the MSI's own depends on how the custom action is started
   (test both double-click and `Setup.exe`).
2. The game's setup must find its files: `[SourceDir]` is the MSI's
   folder (CD or download); a single compressed `.msi` still needs the
   game folder beside it, uncompressed.
3. Managed deployment (GPO, SCCM, `/qn` as SYSTEM) cannot show the
   game's wizard: there the custom action should be skipped (condition
   `UILevel > 2`, or a public property), leaving only the support files.
4. The game keeps its own Apps entry and uninstaller; removing the MSI
   does not remove the game (as with any setup it started).
5. Redistribution rights for the bundled package are the owner's call.

## Field tests after building

Done (owner, Windows 11, 2026-11-13):
- Install of the first build; ARP Remove of it (the second build then
  installed; Windows error 1638 "Another version of this product is
  already installed" when a rebuilt package with the same ProductCode
  is run over an installed one is expected: remove first, or bump the
  version for a real upgrade).
- Reopening the installed `.msi` shows launch condition 2's message
  (after clearing the UI sequence's `LaunchConditions` condition).
- UAC shield on ReadyToInstall's Install button.
- Test 1 (registry part): `reg query` `/reg:64` and `/reg:32` both show
  `INSTALLSHIELD3` with the five values, `CommandLine` exactly
  `-is3pkg"%m" %c`, `MappedExeName` =
  `C:\Program Files (x86)\16-Bit InstallShield3 Support\setup32.exe`
  (that build; the spec now installs it as `setup.exe`,
  `[INSTALLDIR]setup.exe`: recheck in "Still to do" test 1);
  the folder holds the four files. ARP Remove deleted the old folder.
  Pitfall: renaming the folder with F2 in the Set INSTALLDIR dialog did
  not reach the build (the first install went to `My Product Name`):
  set Direct Editor > `Directory` > `MY_PRODUCT_NAME` DefaultDir to
  `16-BIT~1|16-Bit InstallShield3 Support`.

- Mapping (owner, 2026-11-13, after the self-elevation and
  `INSTALLSHIELD3A` fixes): double-clicking Rugrats' `SETUP\IS_SETUP.EXE`
  (3.00.104) and Full Tilt's `WIN95\SETUP32.EXE` (3.00.077,
  `InstallSHIELD`) starts the port with one UAC prompt; both install.
- Final 1.0.0 build (16:39, 755,712 B; three keys, 36 registry rows,
  table-checked): Rugrats, Full Tilt and iM1A2 Abrams
  (`DISK1\SETUP.EXE`, 2.20.909.0 via `INSTALLSHIELD3B`) each start the
  port by double-click and install (owner, 2026-11-13).
- Uninstall through the mapping: removing Reading Blaster 9-12 from Apps
  (its entry runs the 16-bit `setup.exe -funiRBM.ins`) starts the port,
  which qualifies `-f` and runs the uninstall script (owner, 2026-11-13).
- Coverage scan of every 16-bit EXE under `C:\Ports`, `C:\RAG`, and the
  owner's Downloads packages (version strings, Windows' matching rules):
  every IS3 stub found is 3.00.077-3.00.118 with ProductName
  `InstallShield` or `InstallSHIELD`, so one of the two keys matches
  (Let's Start / RDL1 `INST_32\SETUP_32.EXE` 3.00.078, Reader Rabbit's Preschool 1.02 3.00.116,
  Nicktoons and Fontographer 3.00.095, Reading Blaster 3.00.098, Acrobat
  and QuickTime add-ons 3.00.107, AT&T add-ons 3.00.118). Not matched by
  design: `_ISDEL.EXE` (2.20.900, a helper), IS5 stubs (Windows' own
  key). Not mappable: 16-bit CD front ends with no IS3 version strings
  (Rugrats' switcher, Maxis launcher, TLC 37 KB front ends, Arthur's Mini
  Launcher, MAVIS autorun); start the IS3 stub in the subfolder. Not
  checked (package gone): Barbie. Abrams: launcher 2.20.909.0, hence
  `INSTALLSHIELD3B`; field-tested (above).
Still to do:

1. Orca on the built `.msi`: Platform `x64`, `NtVdm64Reg64`
   Attributes includes 256. Install it; `reg query` with `/reg:64` and
   `/reg:32` both show `INSTALLSHIELD3` with the five values (and
   `CommandLine` reads exactly `-is3pkg"%m" %c`); the folder in
   `Program Files (x86)` holds `setup.exe`, `_isdel.exe`, `UNINST.EXE`,
   `UNINST.EXE.manifest` and `IS3.UninstLook\` (`version.dll`,
   `IS3.UninstLook.manifest`).
2. Double-click an IS3 package's 16-bit `SETUP.EXE` in Explorer (64-bit
   caller): the port starts, UAC prompts once (the launcher's
   self-elevation; `requireAdministrator` made the redirect fail with
   error 740, first field run 2026-11-13), and Rugrats installs as in the
   2026-11-12 field runs.
3. Same from a 32-bit caller (e.g. a 32-bit file manager, or
   `C:\Windows\SysWOW64\cmd.exe` → `start "" "<pkg>\SETUP.EXE"`), to
   learn which view each caller reads; then remove the key from one view
   at a time to see which one matters. Record the result in HANDOFF.
4. A package path with spaces (`%m` quoting) and switches (`%c`), e.g.
   `SETUP.EXE -s`.
5. Uninstall the MSI: the key is gone from both views, the folder is
   removed, and already-installed games still uninstall (their IS3
   entries use `%WINDIR%\uninst.exe`, not this folder).
6. Repair and a major upgrade (bump Product Version, new Product Code).
7. Silent (section "Silent and managed deployment"): from an elevated
   prompt, `msiexec /i <msi> /qn /norestart /l*v <log>` returns 0 and
   test 1 holds; running it again returns 0 (with `UILevel < 5` in
   launch condition 2); `/qn` with `INSTALLDIR=` elsewhere and with
   `ADDLOCAL=Runtime`; `msiexec /x {ProductCode} /qn` returns 0 and
   test 5 holds. None of them shows a window or asks for a reboot.
8. As SYSTEM, the way GPO and SCCM run it: `psexec -s msiexec /i ...
   /qn` (or a scheduled task as SYSTEM) installs the same as test 7.
   If a domain or ConfigMgr lab is at hand: a GPO computer assignment
   and an SCCM application (ProductCode detection) on a 64-bit VM.
