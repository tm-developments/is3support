/* Harness: a chained script's engine gets is3x86.dll too (owner field
 * report 2026-11-16: Rugrats Adventure Game's QuickTime 3.0 script ->
 * Error 401, its Adobe Reader 3.01 script without the Windows 95 look).
 * A script that runs another SETUP.INS has the engine start its own image
 * again: CreateProcessA(NULL, "<own short path> <args> -f<script> -ci")
 * (v116 0x422866).  This exe plays the engine:
 *   chain <dll|none>     parent: starts "chain parent <dll>" suspended,
 *                        injects the DLL (unless none), resumes, waits,
 *                        reports;
 *   chain parent <dll>   the engine: CreateProcessA(NULL, "<own short
 *                        path> -fX.INS -ci") through its import table,
 *                        waits for the child, exits with its code;
 *   chain child          exits 1 if is3x86.dll is loaded, else 0.
 * Checks: with the DLL, the child has it, and the parent's path is
 * started (exit code passes through); with none, the child has none
 * (the stock behavior, so the harness can tell the difference).
 * Also: a CreateProcessA of another program (cmd.exe /c exit 7) is not
 * injected (exit 7 seen; the hook leaves it alone).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o chain.exe chain_test.c
 * usage: chain <full path of is3x86.dll | none>  (run from a project folder) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static int inject(HANDLE process, const char *dll)
{
    SIZE_T len = strlen(dll) + 1, put = 0;
    LPVOID remote = VirtualAllocEx(process, NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    HANDLE th;
    DWORD code = 0;
    FARPROC ll = GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryA");
    if (!remote || !ll) return 0;
    if (!WriteProcessMemory(process, remote, dll, len, &put) || put != len) return 0;
    th = CreateRemoteThread(process, NULL, 0, (LPTHREAD_START_ROUTINE)ll, remote, 0, NULL);
    if (!th) return 0;
    WaitForSingleObject(th, 10000);
    GetExitCodeThread(th, &code);
    CloseHandle(th);
    return code != 0;
}

static DWORD run_wait(char *cmd, DWORD flags, const char *dll)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 0xDEAD;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, flags, NULL, NULL, &si, &pi))
        return 0xBAD;
    if (dll && !inject(pi.hProcess, dll)) printf("note: injection into parent failed\n");
    if (flags & CREATE_SUSPENDED) ResumeThread(pi.hThread);
    if (WaitForSingleObject(pi.hProcess, 20000) != WAIT_OBJECT_0) {
        TerminateProcess(pi.hProcess, 0xDEAD);
        code = 0xDEAD;
    } else {
        GetExitCodeProcess(pi.hProcess, &code);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

int main(int argc, char **argv)
{
    char self[MAX_PATH], sp[MAX_PATH], cmd[3 * MAX_PATH];
    GetModuleFileNameA(NULL, self, sizeof self);
    if (!GetShortPathNameA(self, sp, sizeof sp)) lstrcpyA(sp, self);

    if (argc >= 2 && !strcmp(argv[1], "child"))
        return (GetModuleHandleA("is3x86.dll") || GetModuleHandleA("_IS3X86.DLL")) ? 1 : 0;

    if (argc >= 2 && !strcmp(argv[1], "parent")) {
        DWORD c1, c2;
        char other[] = "cmd.exe /c exit 7";
        /* the engine's own launch: unquoted short path, as at 0x42277C */
        wsprintfA(cmd, "%s child -fQTWSETUP\\SETUP.INS -ci", sp);
        c1 = run_wait(cmd, 0, NULL);
        c2 = run_wait(other, 0, NULL);
        return (int)(c1 | (c2 << 4));
    }

    if (argc < 2) {
        printf("usage: chain <is3x86.dll | none>\n");
        return 2;
    }
    {
        int with = strcmp(argv[1], "none") != 0;
        DWORD r;
        wsprintfA(cmd, "\"%s\" parent", self);
        r = run_wait(cmd, CREATE_SUSPENDED, with ? argv[1] : NULL);
        printf("parent exit 0x%lX\n", (unsigned long)r);
        check(((r >> 4) & 0xF) == 7, "other program launched and returned its own code (7)");
        if (with)
            check((r & 0xF) == 1, "engine's own-image child has is3x86.dll");
        else
            check((r & 0xF) == 0, "stock: child without the DLL");
    }
    printf(fails ? "%d FAIL\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
