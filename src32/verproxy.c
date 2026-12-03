/* verproxy.c -- version.dll stand-in that gives the unmodified ISX 2.12
 * UNINST.EXE (unInstaller 2.20.924) the engine's Windows 95 look.
 *
 * PORT DEVIATION, cosmetic (owner decision 2026-11-15: "remove theming
 * with it like with the main installer").  UNINST.EXE is never changed.
 * Its only import outside the KnownDLLs is VERSION.dll, so that is the
 * one name through which our code can enter its process.  The DLL is
 * not placed beside the exe (in %WINDIR% every program started from
 * that folder would pick it up): UNINST.EXE.manifest names a private
 * assembly, IS3.UninstLook, whose folder beside the exe holds
 * IS3.UninstLook.manifest (<file name="version.dll"/>) and this DLL.
 * Activation-context redirection then applies to the uninstaller's
 * process only, the way Common Controls 6 reaches a manifested program.
 *
 * The DLL is is3x86.dll's own sources built with IS3_THEME_ONLY
 * (x86redir.c): only the window look is installed -- gray dialogs,
 * Windows 95 frames and title bars, push buttons, message boxes, edges,
 * scroll bars, highlight colors, no compositor fade -- and none of the
 * engine's hooks (version answers, path rewrites, uninstaller swap,
 * folder fixes, transitions).
 *
 * Every export of the real version.dll is forwarded: the redirect
 * applies to every module in the process, so a system DLL's import of
 * version.dll binds here too.  The real DLL is loaded by full path from
 * the system folder (a full path is not redirected).  The table is
 * filled in DllMain, before any module that imports us is initialized.
 * Names the running Windows lacks (XP has no *Ex / ByHandle forms) stay
 * NULL; only programs written for a later Windows call them. */
#include <windows.h>
#include <string.h>

#define VP_LIST(X) \
    X(0,  GetFileVersionInfoA)        X(1,  GetFileVersionInfoByHandle) \
    X(2,  GetFileVersionInfoExA)      X(3,  GetFileVersionInfoExW) \
    X(4,  GetFileVersionInfoSizeA)    X(5,  GetFileVersionInfoSizeExA) \
    X(6,  GetFileVersionInfoSizeExW)  X(7,  GetFileVersionInfoSizeW) \
    X(8,  GetFileVersionInfoW)        X(9,  VerFindFileA) \
    X(10, VerFindFileW)               X(11, VerInstallFileA) \
    X(12, VerInstallFileW)            X(13, VerLanguageNameA) \
    X(14, VerLanguageNameW)           X(15, VerQueryValueA) \
    X(16, VerQueryValueW)
#define VP_COUNT 17

/* Read by the thunks below (one indirect jump each: the caller's
 * arguments and return address are untouched). */
FARPROC vp_tab[VP_COUNT];

#define VP_NAME(k, fn) #fn,
static const char *const vp_names[VP_COUNT] = { VP_LIST(VP_NAME) };

#define VP_THUNK(k, fn) \
    ".globl _vp_" #fn "\n_vp_" #fn ":\n\tjmp *_vp_tab+" #k "*4\n"
__asm__(".text\n\t.p2align 2\n" VP_LIST(VP_THUNK));

/* The real system version.dll; 0 if it cannot be loaded. */
int verproxy_load(void)
{
    char p[MAX_PATH + 16];
    UINT n = GetSystemDirectoryA(p, MAX_PATH);
    HMODULE m;
    int k;
    if (n == 0 || n >= MAX_PATH) return 0;
    lstrcatA(p, "\\version.dll");
    m = LoadLibraryExA(p, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!m) return 0;
    for (k = 0; k < VP_COUNT; k++) vp_tab[k] = GetProcAddress(m, vp_names[k]);
    return vp_tab[0] && vp_tab[4] && vp_tab[15];
}
