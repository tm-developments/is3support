/* Harness for src32/ansipath.c (owner 2026-11-23, the fifth wide-API
 * exception): paths the ANSI launcher cannot spell reach it in 8.3 form.
 * A package folder is made under %TEMP% with a name in Chinese
 * (\u5f20\u4e09 setup pkg), which no Western ANSI code page can spell,
 * holding SETUP.EXE and SETUP.INS (copies of this exe / an empty file).
 *  P  is3_ansi_from_w: the folder comes back as an ANSI path with no
 *     '?' that names the same folder; an ANSI-only path comes back as is
 *  L  the command line: -is3pkg"<folder>\SETUP.EXE", -f"<folder>\SETUP.INS"
 *     and -f<folder>\SETUP.INS unquoted become usable ANSI paths; a plain
 *     ANSI line is left byte for byte; a non-path argument does not break
 *  E  is3_ansi_start: TEMP / TMP and the working folder set to the folder
 *     become ANSI paths that exist
 *  H  pkghold through it: a program running from the folder is held
 * Skipped (not failed) when the volume keeps no 8.3 names, or the code
 * page can spell the name after all.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -Wno-format-truncation
 *     -I../src32 -o ansipath.exe ansipath_test.c ../src32/ansipath.c
 *     ../src32/pkghold.c
 * usage: ansipath */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "ansipath.h"
#include "pkghold.h"

static int runs, fails, skips;
static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static int is_dir(const char *a)
{
    DWORD x = GetFileAttributesA(a);
    return x != INVALID_FILE_ATTRIBUTES && (x & FILE_ATTRIBUTE_DIRECTORY);
}
static int is_file(const char *a)
{
    DWORD x = GetFileAttributesA(a);
    return x != INVALID_FILE_ATTRIBUTES && !(x & FILE_ATTRIBUTE_DIRECTORY);
}

/* the text between the first quote after key and the next quote */
static int quoted_after(const char *line, const char *key, char *out, size_t cap)
{
    const char *p = strstr(line, key), *q;
    if (!p) return 0;
    p += strlen(key);
    if (*p != '"') return 0;
    q = strchr(++p, '"');
    if (!q || (size_t)(q - p) >= cap) return 0;
    memcpy(out, p, (size_t)(q - p));
    out[q - p] = '\0';
    return 1;
}

int main(int argc, char **argv)
{
    WCHAR tmp[MAX_PATH], dir[MAX_PATH], exe[MAX_PATH], ins[MAX_PATH], wl[2048];
    WCHAR stub[MAX_PATH], dir2[MAX_PATH], ins2[MAX_PATH];
    WCHAR selfw[MAX_PATH];
    char a[MAX_PATH * 2], b[MAX_PATH * 2], line[4096], what[600];
    HANDLE f;
    BOOL lossy = FALSE;

    if (argc > 2 && !strcmp(argv[1], "child")) { Sleep((DWORD)atoi(argv[2])); return 0; }

    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(dir, MAX_PATH, L"%ls\u5f20\u4e09 setup pkg %lu", tmp, (unsigned long)GetTickCount());
    dir[MAX_PATH - 1] = 0;
    CreateDirectoryW(dir, NULL);
    _snwprintf(exe, MAX_PATH, L"%ls\\GAME.EXE", dir);
    _snwprintf(ins, MAX_PATH, L"%ls\\SETUP.INS", dir);
    _snwprintf(stub, MAX_PATH, L"%ls\\SETUP.EXE", dir);
    /* the unquoted -f case: a folder without spaces (an unquoted path
     * with spaces is split by any parser, the original's too) */
    _snwprintf(dir2, MAX_PATH, L"%ls张三%lu", tmp, (unsigned long)GetTickCount());
    _snwprintf(ins2, MAX_PATH, L"%ls\\SETUP.INS", dir2);
    CreateDirectoryW(dir2, NULL);
    GetModuleFileNameW(NULL, selfw, MAX_PATH);
    CopyFileW(selfw, exe, FALSE);
    CopyFileW(selfw, stub, FALSE);
    f = CreateFileW(ins, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    f = CreateFileW(ins2, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);

    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, dir, -1, a, sizeof a, NULL, &lossy);
    {
        WCHAR s[MAX_PATH];
        DWORD n = GetShortPathNameW(dir, s, MAX_PATH);
        if (!lossy || !n || !wcscmp(s, dir)) {
            printf("skip all (code page spells the name: %d, or no 8.3 name)\n", !lossy);
            skips++;
            goto done;
        }
    }

    /* P */
    check("P the folder: converted", is3_ansi_from_w(dir, a, sizeof a));
    snprintf(what, sizeof what, "P   as %s: no '?', and it is the folder", a);
    check(what, !strchr(a, '?') && is_dir(a));
    {
        WCHAR gone[MAX_PATH];
        char *bs;
        _snwprintf(gone, MAX_PATH, L"%ls\\NOTHERE.EXE", dir);
        snprintf(what, sizeof what, "P a file not there: the folder's 8.3 form + its name");
        check(what, is3_ansi_from_w(gone, b, sizeof b) && !strchr(b, '?') &&
                    (bs = strrchr(b, '\\')) != NULL && !strcmp(bs, "\\NOTHERE.EXE") &&
                    (*bs = '\0', is_dir(b)));
    }
    check("P an ANSI-only path comes back as it is",
          is3_ansi_from_w(L"C:\\Windows\\System32", b, sizeof b) &&
          !strcmp(b, "C:\\Windows\\System32"));

    /* L */
    _snwprintf(wl, 2048,
               L"\"C:\\Program Files (x86)\\16-Bit InstallShield3 Support\\setup.exe\" "
               L"-is3pkg\"%ls\\SETUP.EXE\" -f\"%ls\" -f%ls -t\u5f20 /s", dir, ins, ins2);
    wl[2047] = 0;
    is3_ansi_cmdline_of(wl, line, sizeof line);
    printf("     line: %s\n", line);
    {
        static const char prog[] =
            "\"C:\\Program Files (x86)\\16-Bit InstallShield3 Support\\setup.exe\" ";
        check("L the program name kept as it was", !strncmp(line, prog, sizeof prog - 1));
    }
    {
        char pkg[MAX_PATH * 2], fq[MAX_PATH * 2];
        check("L -is3pkg names the stub (an ANSI path that exists)",
              quoted_after(line, "-is3pkg", pkg, sizeof pkg) && !strchr(pkg, '?') && is_file(pkg));
        check("L -f\"...\" names the script", quoted_after(line, " -f", fq, sizeof fq) &&
              !strchr(fq, '?') && is_file(fq));
    }
    {
        const char *p = strstr(line, "\" -f");
        char uq[MAX_PATH * 2];
        size_t k = 0;
        if (p) p = strstr(p + 4, " -f");
        if (p) {
            p += 3;
            while (*p && *p != ' ' && k + 1 < sizeof uq) uq[k++] = *p++;
        }
        uq[k] = '\0';
        snprintf(what, sizeof what, "L -f unquoted names the script (%s)", uq);
        check(what, k && !strchr(uq, '?') && is_file(uq));
    }
    check("L the rest kept (-t as before, /s)", strstr(line, " -t") && strstr(line, " /s") != NULL);
    is3_ansi_cmdline_of(L"\"C:\\x\\setup.exe\" -is3pkg\"C:\\Pkg\\RAG\\SETUP\\IS_SETUP.EXE\"  -f  /m",
                        line, sizeof line);
    check("L a plain ANSI line byte for byte",
          !strcmp(line, "\"C:\\x\\setup.exe\" -is3pkg\"C:\\Pkg\\RAG\\SETUP\\IS_SETUP.EXE\"  -f  /m"));

    /* E */
    {
        WCHAR oldcwd[MAX_PATH];
        char t[MAX_PATH], m[MAX_PATH], c[MAX_PATH];
        GetCurrentDirectoryW(MAX_PATH, oldcwd);
        SetEnvironmentVariableW(L"TEMP", dir);
        SetEnvironmentVariableW(L"TMP", dir);
        SetCurrentDirectoryW(dir);
        is3_ansi_start();
        GetEnvironmentVariableA("TEMP", t, sizeof t);
        GetEnvironmentVariableA("TMP", m, sizeof m);
        GetCurrentDirectoryA(sizeof c, c);
        snprintf(what, sizeof what, "E TEMP = %s", t);
        check(what, !strchr(t, '?') && is_dir(t));
        check("E TMP the same", !strcmp(t, m));
        snprintf(what, sizeof what, "E working folder = %s", c);
        check(what, !strchr(c, '?') && is_dir(c));
        SetCurrentDirectoryW(oldcwd);
    }

    /* H */
    {
        STARTUPINFOW si;
        PROCESS_INFORMATION pi;
        SYSTEMTIME st;
        FILETIME since;
        const char *dirs[1];
        DWORD t;
        WCHAR cl[MAX_PATH * 2];
        is3_ansi_from_w(dir, a, sizeof a);
        dirs[0] = a;
        GetSystemTime(&st);
        SystemTimeToFileTime(&st, &since);
        memset(&si, 0, sizeof si);
        si.cb = sizeof si;
        _snwprintf(cl, MAX_PATH * 2, L"\"%ls\" child 1500", exe);
        cl[MAX_PATH * 2 - 1] = 0;
        if (CreateProcessW(exe, cl, NULL, NULL, FALSE, 0, NULL, L"C:\\", &si, &pi)) {
            t = GetTickCount();
            is3_pkg_hold(dirs, 1, &since, NULL);
            t = GetTickCount() - t;
            snprintf(what, sizeof what, "H a program from the folder held (%lu ms)", (unsigned long)t);
            check(what, t >= 1300);
            WaitForSingleObject(pi.hProcess, 5000);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        } else {
            check("H the program from the folder started", 0);
        }
    }

done:
    DeleteFileW(exe);
    DeleteFileW(stub);
    DeleteFileW(ins);
    DeleteFileW(ins2);
    RemoveDirectoryW(dir);
    RemoveDirectoryW(dir2);
    printf("%d checks, %d FAIL, %d skipped\n", runs, fails, skips);
    if (!fails && !skips) printf("PASSED\n");
    return fails ? 1 : 0;
}
