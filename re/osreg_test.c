/* Harness: self-registering Windows' own components (x86redir.c
 * hook_GetProcAddress / os_component, owner field round 2026-11-15:
 * InstallShield Express 2 "failed to Self Register ... OLEPRO32.DLL").
 * This exe plays the engine image (is3x86.dll patches its IAT).
 *   1  a package's copy of OLEPRO32.DLL (here: the system's, copied to
 *      <scratch>\redist): DllRegisterServer / DllUnregisterServer are the
 *      success stub, not the DLL's own, and return S_OK
 *   2  the same file copied as MYOLE.DLL (no Windows file of that name):
 *      the DLL's own DllRegisterServer, untouched (not called)
 *   3  other exports of the copy are its own (DllGetClassObject)
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o osreg.exe osreg_test.c
 * usage: osreg <is3x86.dll | none> <scratch dir> */
#include <windows.h>
#include <stdio.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

typedef HRESULT (WINAPI *reg_t)(void);

/* The export's address inside the module's own image? */
static int inside(HMODULE m, FARPROC p)
{
    MEMORY_BASIC_INFORMATION mbi;
    return p && VirtualQuery((LPCVOID)(ULONG_PTR)p, &mbi, sizeof mbi) && mbi.AllocationBase == (PVOID)m;
}

int main(int argc, char **argv)
{
    char sys[MAX_PATH], dir[MAX_PATH], a[MAX_PATH + 32], b[MAX_PATH + 32];
    HMODULE m1, m2;
    FARPROC r1, u1, r2, g1;
    int dll;

    if (argc != 3) { printf("usage: osreg <is3x86.dll | none> <scratch dir>\n"); return 2; }
    dll = lstrcmpiA(argv[1], "none") != 0;
    if (dll && !LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }
    GetSystemDirectoryA(sys, sizeof sys);
    snprintf(dir, sizeof dir, "%s\\redist", argv[2]);
    CreateDirectoryA(dir, NULL);
    snprintf(a, sizeof a, "%s\\olepro32.dll", sys);
    snprintf(b, sizeof b, "%s\\OLEPRO32.DLL", dir);
    if (!CopyFileA(a, b, FALSE)) { printf("cannot copy %s\n", a); return 2; }
    m1 = LoadLibraryA(b);
    snprintf(b, sizeof b, "%s\\MYOLE.DLL", dir);
    CopyFileA(a, b, FALSE);
    m2 = LoadLibraryA(b);
    if (!m1 || !m2) { printf("cannot load the copies\n"); return 2; }

    r1 = GetProcAddress(m1, "DllRegisterServer");
    u1 = GetProcAddress(m1, "DllUnregisterServer");
    g1 = GetProcAddress(m1, "DllGetClassObject");
    r2 = GetProcAddress(m2, "DllRegisterServer");
    if (dll) {
        check(r1 && !inside(m1, r1) && ((reg_t)(void (*)(void))r1)() == S_OK,
              "1 redist\\OLEPRO32.DLL DllRegisterServer: the success stub, S_OK");
        check(u1 && !inside(m1, u1) && ((reg_t)(void (*)(void))u1)() == S_OK,
              "1 redist\\OLEPRO32.DLL DllUnregisterServer: the success stub, S_OK");
    } else {
        check(r1 && inside(m1, r1), "1 (stock) redist\\OLEPRO32.DLL DllRegisterServer is its own");
    }
    check(r2 && inside(m2, r2), "2 MYOLE.DLL (no Windows file of that name): its own DllRegisterServer");
    check(g1 && inside(m1, g1), "3 other exports of the copy are its own");
    FreeLibrary(m1);
    FreeLibrary(m2);
    printf("%s: %d failure(s)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
