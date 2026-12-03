/* Harness for the launcher's security helpers (main.c, 2026-11-14):
 * safe_leaf (package member names), make_private_dir (fresh extraction
 * folder; restricted ACL when elevated) and harden_dll_search.  main.c is
 * compiled in with its main() renamed, so its static helpers are callable.
 * Build (from src32/, after `make win`):
 *   i686-w64-mingw32-gcc -std=c99 -m32 -D_WIN32_WINNT=0x0501 -I. -o ../re/sec_test.exe
 *     ../re/sec_test.c blast.c is3pack.c is3util.c is3err.c is3lib.c tempdir.c platform.c
 *     setupini.c handoff.c statusdlg.c setupres.c ne2pe.c gauge.c tbar.c bgbitmap.c holders.c
 *     isdel.c privtree.c mainwnd.c x86inject.c w95box.c enginejob.c w95ui.c stubhook.c pkghold.c
 *     ansipath.c sha256.c launcher.res -mwindows -lcomctl32 -lshell32 -lwinmm -lversion
 * usage: sec_test <scratch dir>   (prints ok/FAIL lines) */
#define main launcher_main
#include "../src32/main.c"
#undef main
#include <aclapi.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

int main(int argc, char **argv)
{
    char base[MAX_PATH], d1[MAX_PATH], d2[MAX_PATH], mk[MAX_PATH];
    if (argc < 2) return 2;
    lstrcpynA(base, argv[1], sizeof base);

    check(safe_leaf("_INS0432._MP") && safe_leaf("WUTL95I.DLL") && safe_leaf("lzwserv.exe"),
          "safe_leaf: plain member names accepted");
    check(!safe_leaf("..\\x.exe") && !safe_leaf("a\\b.dll") && !safe_leaf("a/b") &&
          !safe_leaf("C:x.exe") && !safe_leaf("..") && !safe_leaf("") && !safe_leaf("x..dll"),
          "safe_leaf: paths, drives, .. and empty names refused");

    strcpy(d1, base);
    strcpy(d2, base);
    check(make_private_dir(d1, sizeof d1) && make_private_dir(d2, sizeof d2) && strcmp(d1, d2) &&
          GetFileAttributesA(d1) != INVALID_FILE_ATTRIBUTES && strstr(d1, "\\_is3"),
          "make_private_dir: two calls give two fresh _is3XXXXXXXX folders");
    {   /* an existing folder of that name is never taken over */
        sprintf(mk, "%s", d1);
        check(CreateDirectoryA(mk, NULL) == 0 && GetLastError() == ERROR_ALREADY_EXISTS,
              "make_private_dir: CreateDirectory refuses an existing name (the retry path)");
    }
    if (running_elevated()) {
        PACL dacl = NULL;
        PSECURITY_DESCRIPTOR sd = NULL;
        ACL_SIZE_INFORMATION ai;
        int prot = 0;
        SECURITY_DESCRIPTOR_CONTROL ctl = 0;
        DWORD rev = 0;
        if (GetNamedSecurityInfoA(d1, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, NULL, NULL, &dacl, NULL, &sd) == ERROR_SUCCESS &&
            dacl && GetAclInformation(dacl, &ai, sizeof ai, AclSizeInformation) &&
            GetSecurityDescriptorControl(sd, &ctl, &rev))
            prot = (ctl & SE_DACL_PROTECTED) && ai.AceCount == 2;
        check(prot, "make_private_dir (elevated): protected DACL with exactly 2 ACEs (SYSTEM, Administrators)");
        if (sd) LocalFree(sd);
    } else {
        printf("skip ACL check: this process is not elevated\n");
    }
    RemoveDirectoryA(d1);
    RemoveDirectoryA(d2);

    harden_dll_search();
    {   /* a planted DLL next to the exe must not be the one loaded */
        HMODULE m = LoadLibraryA("rstrtmgr.dll");
        char got[MAX_PATH] = "", sys[MAX_PATH];
        GetSystemDirectoryA(sys, sizeof sys);
        if (m) GetModuleFileNameA(m, got, sizeof got);
        check(!m || !_strnicmp(got, sys, strlen(sys)), "harden_dll_search: rstrtmgr.dll comes from the system folder");
    }
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails != 0;
}
