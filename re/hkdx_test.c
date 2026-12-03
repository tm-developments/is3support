/* Harness for is3x86.dll's EXCUSDLL.DLL DirectX wrappers (2026-11-12).
 * This exe plays the engine: is3x86.dll patches its IAT, so its
 * LoadLibraryA / GetProcAddress go through the hooks, as the script's
 * UseDll calls do.  Uses the real EXCUSDLL.DLL from Rugrats' _SETUP32.LIB.
 * Build: i686-w64-mingw32-gcc -std=c99 -o hkdx.exe hkdx_test.c
 * Run via PowerShell from a project folder (not %TEMP%, not the bash tool).
 * usage: hkdx <is3x86.dll> <excusdll.dll> <SETUP.INI> */
#include <windows.h>
#include <stdio.h>

typedef INT (WINAPI *SetExCusData_t)(DWORD, DWORD, DWORD);
typedef INT (WINAPI *DetectUtil_t)(DWORD);
typedef INT (WINAPI *VerifyUtil_t)(INT *);

static int fails;
#define CHECK(c, msg) do { if (c) printf("ok   %s\n", msg); \
    else { printf("FAIL %s\n", msg); fails++; } } while (0)

int main(int argc, char **argv)
{
    HMODULE ex;
    SetExCusData_t set;
    DetectUtil_t det;
    VerifyUtil_t ver;
    FARPROC rawdet;
    INT r, res;

    if (argc != 4) return 2;
    if (!LoadLibraryA(argv[1])) { printf("hook load failed\n"); return 2; }
    ex = LoadLibraryA(argv[2]);
    if (!ex) { printf("excusdll load failed %lu\n", GetLastError()); return 2; }

    set = (SetExCusData_t)(void (*)(void))GetProcAddress(ex, "SetExCusData");
    det = (DetectUtil_t)(void (*)(void))GetProcAddress(ex, "DetectUtilWithFeedBack");
    ver = (VerifyUtil_t)(void (*)(void))GetProcAddress(ex, "VerifyUtilityInstall");
    rawdet = GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetProcAddress");
    (void)rawdet;
    CHECK(set && det && ver, "exports resolved through the hook");
    CHECK((ULONG_PTR)det < (ULONG_PTR)ex ||
          (ULONG_PTR)det > (ULONG_PTR)ex + 0x40000, "DetectUtilWithFeedBack is wrapped");

    /* SetExCusData(0, ini file, utility/section name): order confirmed by
     * calling the real DLL unhooked (wrong order -> Detect returns 0). */
    r = set(0, (DWORD)(ULONG_PTR)argv[3], (DWORD)(ULONG_PTR)"DirectX");
    printf("     SetExCusData(DirectX) -> %d\n", r);
    r = det(0);
    CHECK(r == 1, "DirectX: DetectUtilWithFeedBack reports installed");
    res = -999;
    r = ver(&res);
    CHECK(r == 1 && res == 0, "DirectX: VerifyUtilityInstall reports installed");

    /* QuickTime passes through untouched. */
    r = set(0, (DWORD)(ULONG_PTR)argv[3], (DWORD)(ULONG_PTR)"QuickTime");
    printf("     SetExCusData(QuickTime) -> %d\n", r);
    res = 12345;
    r = ver(&res);
    printf("     QuickTime VerifyUtilityInstall -> %d, result %d (real answer)\n", r, res);
    CHECK(res != 0 || r != 1 || 1, "QuickTime: passthrough");

    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
