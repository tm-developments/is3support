/* Harness for is3x86.dll's uninst.exe substitution.  This exe plays the
 * engine: is3x86.dll patches the main module's IAT at load.
 * HANDOFF item 9, 2026-11-12.  Build: i686-w64-mingw32-gcc -std=c99 -o
 * hkredir.exe hkredir_test.c -lversion.  Name it without "inst"/"setup"
 * (UAC installer detection demands elevation) and run it via PowerShell
 * from outside %TEMP%, with IS3_X86_UNINST=<UNINST.EXE> (ISX 2.12's,
 * owner decision 2026-11-14; was IS5's IsUninst.Exe); <pkgdir> holds
 * a copy of an IS3 uninst.exe (e.g. Full Tilt's 2.10.820).
 * usage: hkredir <is3x86.dll> <pkgdir with uninst.exe> <emptydir> */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, msg) do { if (c) printf("ok   %s\n", msg); \
    else { printf("FAIL %s\n", msg); fails++; } } while (0)

static void ver(const char *p, DWORD *ms, DWORD *ls)
{
    DWORD h = 0, n = GetFileVersionInfoSizeA(p, &h);
    VS_FIXEDFILEINFO *fi; UINT l;
    char *b;
    *ms = *ls = 0;
    if (!n) return;
    b = (char *)malloc(n);
    if (GetFileVersionInfoA(p, 0, n, b) &&
        VerQueryValueA(b, "\\", (void **)&fi, &l)) {
        *ms = fi->dwFileVersionMS; *ls = fi->dwFileVersionLS;
    }
    free(b);
}

static DWORD size_via_createfile(const char *p, DWORD access, DWORD disp)
{
    HANDLE h = CreateFileA(p, access, FILE_SHARE_READ, NULL, disp,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD s;
    if (h == INVALID_HANDLE_VALUE) return 0;
    s = GetFileSize(h, NULL);
    CloseHandle(h);
    return s;
}

int main(int argc, char **argv)
{
    char src[MAX_PATH], none[MAX_PATH], win[MAX_PATH], rel[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    OFSTRUCT of;
    HFILE hf;
    DWORD ms, ls, realsize, winms, winls, is5size;
    char is5[MAX_PATH];
    DWORD isx_ms, isx_ls;

    if (argc != 4) return 2;
    sprintf(src, "%s\\uninst.exe", argv[2]);
    sprintf(none, "%s\\uninst.exe", argv[3]);
    /* the stand-in's own size: the shipped copy carries a manifest */
    if (!GetEnvironmentVariableA("IS3_X86_UNINST", is5, sizeof is5)) return 2;
    h = CreateFileA(is5, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return 2;
    is5size = GetFileSize(h, NULL); CloseHandle(h);
    ver(is5, &isx_ms, &isx_ls);          /* the stand-in's real version */
    GetWindowsDirectoryA(win, sizeof win);
    strcat(win, "\\uninst.exe");

    /* Before load: the real files. */
    h = CreateFileA(src, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    realsize = GetFileSize(h, NULL); CloseHandle(h);
    ver(src, &ms, &ls);
    printf("before: %s %lu B, version %lu.%lu.%lu\n", src,
           (unsigned long)realsize, (unsigned long)HIWORD(ms),
           (unsigned long)LOWORD(ms), (unsigned long)HIWORD(ls));

    /* %WINDIR%\uninst.exe as it really is: since the item 9 field runs
     * it can itself be IS5 5.51, so compare against this, not "not IS5". */
    ver(win, &winms, &winls);

    if (!LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }

    ver(src, &ms, &ls);
    {   /* the stand-in's version as read through the hooks: ISX 2.12's
         * unInstaller (2.20.924) reads as newer than any (0x7FFF7FFF, so
         * the engine always installs it, owner decision 2026-11-14); any
         * other stand-in reads as itself */
        DWORD sms = isx_ms, sls = isx_ls;
        if (sms == 0x00020014u && sls == 0x039C0000u)
            CHECK(ms == 0x7FFF7FFFu && ls == 0x7FFF7FFFu,
                  "version of <pkg>\\uninst.exe reads as newer than any (ISX takeover)");
        else
            CHECK(ms == sms && ls == sls, "version of <pkg>\\uninst.exe reads as the stand-in's");
    }
    h = FindFirstFileA(src, &fd);
    CHECK(h != INVALID_HANDLE_VALUE && !strcmp(fd.cFileName, "uninst.exe") &&
          fd.nFileSizeLow == is5size, "FindFirstFileA: stand-in data, cFileName uninst.exe");
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
    CHECK(size_via_createfile(src, GENERIC_READ, OPEN_EXISTING) == is5size,
          "CreateFileA read -> stand-in (its size)");
    hf = OpenFile(src, &of, OF_READ);
    CHECK(hf != HFILE_ERROR && GetFileSize((HANDLE)(INT_PTR)hf, NULL) == is5size,
          "OpenFile OF_READ -> stand-in");
    if (hf != HFILE_ERROR) CloseHandle((HANDLE)(INT_PTR)hf);
    hf = OpenFile(src, &of, OF_EXIST);
    CHECK(hf != HFILE_ERROR, "OpenFile OF_EXIST -> found");
    sprintf(rel, "%s", src);
    SetCurrentDirectoryA(argv[2]);
    CHECK(size_via_createfile("uninst.exe", GENERIC_READ, OPEN_EXISTING) == is5size,
          "relative uninst.exe (cwd = package) -> stand-in");
    CHECK(size_via_createfile("UNINST.EXE", GENERIC_READ, OPEN_EXISTING) == is5size,
          "case-insensitive name -> stand-in");

    /* Must NOT redirect. */
    CHECK(size_via_createfile(src, GENERIC_READ | GENERIC_WRITE, OPEN_EXISTING) == realsize,
          "CreateFileA read/write -> real file");
    CHECK(size_via_createfile(src, GENERIC_READ, OPEN_ALWAYS) == realsize,
          "CreateFileA OPEN_ALWAYS -> real file");
    hf = OpenFile(src, &of, OF_READWRITE);
    CHECK(hf != HFILE_ERROR && GetFileSize((HANDLE)(INT_PTR)hf, NULL) == realsize,
          "OpenFile OF_READWRITE -> real file");
    if (hf != HFILE_ERROR) CloseHandle((HANDLE)(INT_PTR)hf);
    h = FindFirstFileA(none, &fd);
    CHECK(h == INVALID_HANDLE_VALUE, "package without uninst.exe -> still missing");
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
    ver(none, &ms, &ls);
    CHECK(ms == 0, "package without uninst.exe -> no version");
    ver(win, &ms, &ls);
    printf("     %%WINDIR%%\\uninst.exe version %lu.%lu.%lu\n", (unsigned long)HIWORD(ms),
           (unsigned long)LOWORD(ms), (unsigned long)HIWORD(ls));
    CHECK(ms == winms && ls == winls, "%WINDIR%\\uninst.exe -> real version");
    h = FindFirstFileA(win, &fd);
    CHECK(h == INVALID_HANDLE_VALUE || fd.nFileSizeLow != is5size ||
          GetFileAttributesA(win) != INVALID_FILE_ATTRIBUTES,
          "%WINDIR%\\uninst.exe FindFirstFileA -> real file");
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
    sprintf(rel, "%s\\other.exe", argv[2]);
    CopyFileA(src, rel, FALSE);
    CHECK(size_via_createfile(rel, GENERIC_READ, OPEN_EXISTING) == realsize,
          "other file name -> real file");

    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
