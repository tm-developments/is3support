/* Harness: is3x86.dll's version lie still works with the real-Windows
 * check (osver.h, kit CHK13; owner 2026-11-29: "make sure it doesn't
 * break lie version functions ... as well as Win95 version lies").
 * This exe plays the engine: is3x86.dll patches its imports at load and
 * scans its code for the interpreter's builtin-dispatch bytes
 * ("push [ebp+0Ch] / mov eax,[ebp+8] / push [eax+8] / call [ebp-0Ch]")
 * and v3.00.061's new-shell test ("call [GetVersion] / mov [ebp-4],eax /
 * ... / cmp eax,4 / jne"), both laid down here byte for byte.
 *   V1  a script builtin's GetVersion (called from the dispatch site) =
 *       NT 4.0 build 1381 (0x05650004);
 *   V2  its GetVersionExA = 4.0.1381, platform NT;
 *   V3  the new-shell site's GetVersion = 0x05650004 (major exactly 4:
 *       the Explorer shell path, Full Tilt's shortcuts);
 *   V4  the engine's own GetVersion (no script frame) = the real one, the
 *       same as kernel32's unhooked answer;
 *   V5  the engine's own GetVersionExA = kernel32's unhooked answer.
 * Run once plainly and once as a child under a compatibility layer
 * (__COMPAT_LAYER=WIN2000; WIN95 asks for elevation on Windows 11, so
 * WIN95 only when this harness runs elevated): the lie is the same under
 * the layer (V1-V3), and V4 / V5 follow the layer as kernel32 does (in a
 * real install the launcher takes the version layers out first).
 * Build (from re, w64devkit):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -O0 -fno-omit-frame-pointer
 *     -o verlie.exe verlie_test.c
 * usage: verlie <is3x86.dll>          (from re; runs its layered child) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails, oks;
static void ok(int c, const char *what, const char *detail)
{
    printf("%s %s%s%s\n", c ? "ok  " : "FAIL", what, detail ? "  -- " : "", detail ? detail : "");
    if (c) oks++; else fails++;
}

/* GetVersion as the IAT holds it after is3x86.dll patched it (the shell
 * site calls through this cell: FF 15 <&g_gv>) */
void *g_gv;

/* disp(ctx, arg, builtin): the engine's dispatch shape.  ctx+8 = 1st arg. */
extern DWORD disp(void *ctx, DWORD arg, void *builtin);
/* shellsite(): call [g_gv] then the v3.00.061 test bytes; returns eax */
extern DWORD shellsite(void);
__asm__(
    ".text\n"
    ".globl _disp\n"
    "_disp:\n"
    "  .byte 0x55\n"                      /* push ebp */
    "  .byte 0x89,0xE5\n"                 /* mov ebp,esp */
    "  .byte 0x83,0xEC,0x10\n"            /* sub esp,16 */
    "  .byte 0x8B,0x45,0x10\n"            /* mov eax,[ebp+10h] */
    "  .byte 0x89,0x45,0xF4\n"            /* mov [ebp-0Ch],eax */
    "  .byte 0xFF,0x75,0x0C\n"            /* push [ebp+0Ch]      | the pattern */
    "  .byte 0x8B,0x45,0x08\n"            /* mov eax,[ebp+8]     | */
    "  .byte 0xFF,0x70,0x08\n"            /* push [eax+8]        | */
    "  .byte 0xFF,0x55,0xF4\n"            /* call [ebp-0Ch]      | */
    "  .byte 0xC9\n"                      /* leave */
    "  .byte 0xC3\n"                      /* ret */
    ".globl _shellsite\n"
    "_shellsite:\n"
    "  .byte 0x55\n"
    "  .byte 0x89,0xE5\n"
    "  .byte 0x83,0xEC,0x10\n"
    "  .byte 0xFF,0x15\n"                 /* call [g_gv] */
    "  .long _g_gv\n"
    "  .byte 0x89,0x45,0xFC\n"            /* mov [ebp-4],eax */
    "  .byte 0x8B,0x45,0xFC\n"            /* mov eax,[ebp-4] */
    "  .byte 0x66,0x89,0x45,0xF8\n"       /* mov [ebp-8],ax */
    "  .byte 0x0F,0xB6,0x45,0xF8\n"       /* movzx eax,byte [ebp-8] */
    "  .byte 0x83,0xF8,0x04\n"            /* cmp eax,4 */
    "  .byte 0x0F,0x85,0,0,0,0\n"         /* jne +0 */
    "  .byte 0x8B,0x45,0xFC\n"            /* mov eax,[ebp-4] */
    "  .byte 0xC9\n"
    "  .byte 0xC3\n"
);

static DWORD g_b_ver;
static OSVERSIONINFOA g_b_vx;
static BOOL g_b_ok;

/* a script builtin (stdcall, two arguments as the dispatcher pushes) */
static DWORD __stdcall builtin(DWORD a, DWORD b)
{
    (void)a; (void)b;
    g_b_ver = GetVersion();
    memset(&g_b_vx, 0, sizeof g_b_vx);
    g_b_vx.dwOSVersionInfoSize = sizeof g_b_vx;
    g_b_ok = GetVersionExA(&g_b_vx);
    return 0;
}

static int run(const char *tag)
{
    typedef DWORD (WINAPI *gv_t)(void);
    typedef BOOL (WINAPI *gvx_t)(LPOSVERSIONINFOA);
    HMODULE k = GetModuleHandleA("kernel32.dll");
    gv_t raw_gv = (gv_t)(void (*)(void))GetProcAddress(k, "GetVersion");
    gvx_t raw_gvx = (gvx_t)(void (*)(void))GetProcAddress(k, "GetVersionExA");
    DWORD ctx[4] = { 0, 0, 0x1234, 0 };
    DWORD own, real, sh;
    OSVERSIONINFOA vo, vr;
    char det[160], w[64];

    g_gv = (void *)GetVersion;            /* the IAT's cell, as patched */
    disp(ctx, 7, (void *)builtin);
    wsprintfA(det, "0x%08lX", g_b_ver);
    wsprintfA(w, "V1 %s script GetVersion = NT 4.0 (0x05650004)", tag);
    ok(g_b_ver == 0x05650004UL, w, det);
    wsprintfA(det, "%lu.%lu.%lu platform %lu", g_b_vx.dwMajorVersion, g_b_vx.dwMinorVersion,
              g_b_vx.dwBuildNumber, g_b_vx.dwPlatformId);
    wsprintfA(w, "V2 %s script GetVersionExA = 4.0.1381 NT", tag);
    ok(g_b_ok && g_b_vx.dwMajorVersion == 4 && g_b_vx.dwMinorVersion == 0 &&
       g_b_vx.dwBuildNumber == 1381 && g_b_vx.dwPlatformId == VER_PLATFORM_WIN32_NT, w, det);
    sh = shellsite();
    wsprintfA(det, "0x%08lX", sh);
    wsprintfA(w, "V3 %s new-shell site GetVersion = NT 4.0", tag);
    ok(sh == 0x05650004UL, w, det);
    own = GetVersion();                    /* through the hook, no script frame */
    real = raw_gv ? raw_gv() : 0;
    wsprintfA(det, "hooked 0x%08lX, kernel32 0x%08lX", own, real);
    wsprintfA(w, "V4 %s engine's own GetVersion = kernel32's", tag);
    ok(own == real && own != 0x05650004UL, w, det);
    memset(&vo, 0, sizeof vo); vo.dwOSVersionInfoSize = sizeof vo;
    memset(&vr, 0, sizeof vr); vr.dwOSVersionInfoSize = sizeof vr;
    GetVersionExA(&vo);
    if (raw_gvx) raw_gvx(&vr);
    wsprintfA(det, "hooked %lu.%lu, kernel32 %lu.%lu", vo.dwMajorVersion, vo.dwMinorVersion,
              vr.dwMajorVersion, vr.dwMinorVersion);
    wsprintfA(w, "V5 %s engine's own GetVersionExA = kernel32's", tag);
    ok(vo.dwMajorVersion == vr.dwMajorVersion && vo.dwMinorVersion == vr.dwMinorVersion &&
       vo.dwBuildNumber == vr.dwBuildNumber, w, det);
    return fails;
}

int main(int argc, char **argv)
{
    char exe[MAX_PATH], cmd[MAX_PATH * 3];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 1;
    const char *layer;

    if (argc < 2) { printf("usage: verlie <is3x86.dll> [-child <tag>]\n"); return 2; }
    if (!LoadLibraryA(argv[1])) { printf("hook load failed %lu\n", GetLastError()); return 2; }
    if (argc == 4 && !strcmp(argv[2], "-child")) {
        run(argv[3]);
        return fails ? 1 : 0;
    }
    run("plain:");

    /* the same under a compatibility layer, in a child */
    GetModuleFileNameA(NULL, exe, sizeof exe);
    {
        HANDLE t = NULL;
        TOKEN_ELEVATION e = { 0 };
        DWORD got = 0;
        layer = "WIN2000";
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) {
            if (GetTokenInformation(t, TokenElevation, &e, sizeof e, &got) && e.TokenIsElevated)
                layer = "WIN95";
            CloseHandle(t);
        }
    }
    wsprintfA(cmd, "\"%s\" \"%s\" -child %s:", exe, argv[1], layer);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    fflush(stdout);
    SetEnvironmentVariableA("__COMPAT_LAYER", layer);
    if (CreateProcessA(exe, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 20000);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        ok(code == 0, "the layered child: V1-V5 all ok", layer);
    } else ok(0, "layered child started", NULL);
    SetEnvironmentVariableA("__COMPAT_LAYER", NULL);
    printf("%d ok, %d FAIL\n", oks, fails);
    return fails ? 1 : 0;
}
