/* Harness: the Write / WordPad stand-in (x86redir.c hook_WinExec /
 * hook_CreateProcessA, owner field report 2026-11-15: Adobe Reader 3.0
 * runs no readme at Finish -- its script starts "Write.exe" on the
 * readme, and Windows 11 24H2 has no write.exe).  This exe plays the
 * engine image (is3x86.dll patches its IAT at load).
 *   1  CreateProcessA("Write.exe <readme>"), suspended: started, and the
 *      program is the one .txt is registered to (FindExecutableA), not
 *      write.exe; the process is ended at once
 *   2  the same with a quoted path to a missing C:\Windows\write.exe
 *   3  "Write.exe <missing file>": fails as before (no stand-in)
 *   4  "notepad.exe"-style launches are untouched: "cmd.exe /c exit 7",
 *      suspended, is cmd.exe
 *   5  WinExec("Write.exe <missing file>") fails as before (< 32)
 * Skips 1-2 when write.exe exists on this Windows (then nothing is
 * replaced, by design).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -o writet.exe write_test.c -lshell32
 * usage: writet <is3x86.dll> <scratch dir> */
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <string.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

typedef BOOL (WINAPI *QueryFullProcessImageNameA_t)(HANDLE, DWORD, LPSTR, PDWORD);

/* Starts cmd suspended; returns 1 and the image path in img when it ran. */
static int start(const char *app, const char *cmd, char *img, DWORD cap)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char buf[1024];
    QueryFullProcessImageNameA_t q = (QueryFullProcessImageNameA_t)(void (*)(void))
        GetProcAddress(GetModuleHandleA("kernel32.dll"), "QueryFullProcessImageNameA");
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    lstrcpynA(buf, cmd, sizeof buf);
    img[0] = '\0';
    if (!CreateProcessA(app, buf, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, NULL, &si, &pi))
        return 0;
    if (q) q(pi.hProcess, 0, img, &cap);
    TerminateProcess(pi.hProcess, 0);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

static const char *leaf(const char *p)
{
    const char *s = strrchr(p, '\\');
    return s ? s + 1 : p;
}

int main(int argc, char **argv)
{
    char doc[MAX_PATH], cmd[2 * MAX_PATH], img[MAX_PATH], want[MAX_PATH], what[600], found[MAX_PATH];
    FILE *f;
    int have_write;

    if (argc < 3) { printf("usage: writet <is3x86.dll> <scratch dir>\n"); return 2; }
    if (!LoadLibraryA(argv[1])) { printf("FAIL load %s: %lu\n", argv[1], GetLastError()); return 2; }
    snprintf(doc, sizeof doc, "%s\\read me.txt", argv[2]);
    if ((f = fopen(doc, "w")) != NULL) { fputs("readme\n", f); fclose(f); }
    want[0] = '\0';
    FindExecutableA(doc, NULL, want);
    printf("     .txt opens with: %s\n", want[0] ? want : "(nothing registered)");
    have_write = SearchPathA(NULL, "write.exe", NULL, sizeof found, found, NULL) != 0;

    if (have_write || !want[0]) {
        printf("skip 1-2: %s\n", have_write ? "write.exe exists here" : "no .txt handler");
    } else {
        snprintf(cmd, sizeof cmd, "Write.exe %s", doc);         /* unquoted, with a space */
        {
            int ok = start(NULL, cmd, img, sizeof img) && !lstrcmpiA(leaf(img), leaf(want));
            snprintf(what, sizeof what, "1 Write.exe <readme, unquoted, with a space> started %.200s "
                     "(want %.60s)", leaf(img), leaf(want));
            check(ok, what);
        }
        snprintf(cmd, sizeof cmd, "\"C:\\Windows\\write.exe\" \"%s\"", doc);
        {
            int ok = start(NULL, cmd, img, sizeof img) && !lstrcmpiA(leaf(img), leaf(want));
            snprintf(what, sizeof what, "2 \"C:\\Windows\\write.exe\" \"<readme>\" started %.200s",
                     leaf(img));
            check(ok, what);
        }
    }

    snprintf(cmd, sizeof cmd, "Write.exe %s\\missing.txt", argv[2]);
    check(!start(NULL, cmd, img, sizeof img), "3 Write.exe on a missing file still fails");

    check(start(NULL, "cmd.exe /c exit 7", img, sizeof img) && !lstrcmpiA(leaf(img), "cmd.exe"),
          "4 other launches untouched (cmd.exe)");

    snprintf(cmd, sizeof cmd, "Write.exe %s\\missing.txt", argv[2]);
    check(WinExec(cmd, SW_HIDE) < 32, "5 WinExec of Write.exe on a missing file still fails");

    DeleteFileA(doc);
    printf("%s: %d failure(s)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
