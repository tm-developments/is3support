/* Harness: the port's real-Windows check (src32/osver.h, owner 2026-11-29:
 * no compatibility override honored, KernelEx refused).
 *   O1  is3_real_version = ntdll's RtlGetVersion (major, minor, build) on
 *       the host, with no layer;
 *   O2  is3_os_supported() on the host;
 *   (setup32.exe itself is not started: its normal start asks for UAC on
 *   the host; the refusal comes before that, from is3_os_supported, O2)
 *   O5  is3_strip_version_layers / is3_drop_version_layers: only the
 *       version modes (WIN95 .. WIN81RTM) go; Installer, RunAsAdmin,
 *       HighDpiAware ... and the "~" flag stay
 *   O6  test builds of XP ("Whistler"): the rule on released and test build
 *       numbers, and the build read from ntdll's own version resource (and
 *       from any file given: osver_test <XP's ntdll.dll / user32.dll>)
 *   O7  WOW64 told with and without IsWow64Process (XP 64-Bit Edition), the
 *       machine's processor and product type (as this host is: x64, no server)
 *   O4  the same child under the layer: is3_real_version in a child run
 *       of this harness under WIN2000 still gives the host's numbers while
 *       its GetVersionExA is lied to (shows the lie is real here).
 * Windows 9x / KernelEx cannot be run here.
 * Build (from re):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o osver_test.exe osver_test.c
 * usage: osver_test (from re) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "osver.h"

static int fails, oks;
static void ok(int c, const char *what, const char *detail)
{
    printf("%s %s%s%s\n", c ? "ok  " : "FAIL", what, detail ? "  -- " : "", detail ? detail : "");
    if (c) oks++; else fails++;
}

typedef LONG (WINAPI *rgv_t)(OSVERSIONINFOW *);

static void self_dir(char *out, DWORD n)
{
    char *e;
    GetModuleFileNameA(NULL, out, n);
    e = strrchr(out, '\\');
    if (e) e[1] = 0;
}

/* child mode: print "real a.b lie c.d" */
static int child(void)
{
    DWORD a = 0, b = 0, c = 0;
    OSVERSIONINFOA o;
    memset(&o, 0, sizeof o);
    o.dwOSVersionInfoSize = sizeof o;
    GetVersionExA(&o);
    is3_real_version(&a, &b, &c);
    printf("real %lu.%lu.%lu lie %lu.%lu platform %lu\n", a, b, c, o.dwMajorVersion, o.dwMinorVersion,
           o.dwPlatformId);
    return 0;
}

static HANDLE start_layered(const char *exe, const char *args, const char *layer, HANDLE out)
{
    char cmd[MAX_PATH * 2];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    BOOL r;
    wsprintfA(cmd, "\"%s\"%s", exe, args);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (out) { si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = out; si.hStdError = out; }
    SetEnvironmentVariableA("__COMPAT_LAYER", layer);
    r = CreateProcessA(exe, cmd, NULL, NULL, out != NULL, 0, NULL, NULL, &si, &pi);
    SetEnvironmentVariableA("__COMPAT_LAYER", NULL);
    if (!r) return NULL;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

int main(int argc, char **argv)
{
    DWORD a = 0, b = 0, c = 0;
    OSVERSIONINFOW w;
    rgv_t rgv = (rgv_t)(void (*)(void))GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion");
    char dir[MAX_PATH], exe[MAX_PATH], det[200], txt[300];
    HANDLE p;

    if (argc > 1 && !strcmp(argv[1], "-child")) return child();

    memset(&w, 0, sizeof w);
    w.dwOSVersionInfoSize = sizeof w;
    if (rgv) rgv(&w);
    ok(is3_real_version(&a, &b, &c), "O1 a kernel version read", NULL);
    wsprintfA(det, "kernel %lu.%lu.%lu, RtlGetVersion %lu.%lu.%lu", a, b, c,
              w.dwMajorVersion, w.dwMinorVersion, w.dwBuildNumber);
    ok(a == w.dwMajorVersion && b == w.dwMinorVersion && (a < 10 || c == w.dwBuildNumber),
       "O1 = RtlGetVersion", det);
    ok(is3_os_supported(), "O2 is3_os_supported on the host", NULL);

    /* O4: a child of this harness under WIN95 */
    self_dir(dir, sizeof dir);
    {
        SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
        HANDLE rd, wr;
        DWORD got = 0;
        char buf[200];
        GetModuleFileNameA(NULL, exe, sizeof exe);
        if (CreatePipe(&rd, &wr, &sa, 0)) {
            p = start_layered(exe, " -child", "WIN2000", wr);
            CloseHandle(wr);
            if (p) { WaitForSingleObject(p, 10000); CloseHandle(p); }
            memset(buf, 0, sizeof buf);
            ReadFile(rd, buf, sizeof buf - 1, &got, NULL);
            CloseHandle(rd);
            buf[strcspn(buf, "\r\n")] = 0;
            wsprintfA(txt, "real %lu.%lu.%lu lie ", a, b, c);
            ok(!strncmp(buf, txt, strlen(txt)), "O4 a WIN2000-layered child reads the kernel's numbers", buf);
            ok(strstr(buf, "lie 5.0") != NULL, "O4 and its GetVersionExA is lied to (the layer took)", buf);
        } else ok(0, "O4 pipe", NULL);
    }

    /* O5: only version layers taken out of __COMPAT_LAYER; others kept */
    {
        static const char *const cases[][2] = {
            { "WIN95", "" },
            { "~ WIN95 RUNASADMIN", "~ RUNASADMIN" },
            { "Installer", "Installer" },
            { "~WIN2000 HIGHDPIAWARE", "~ HIGHDPIAWARE" },
            { "WIN98 win7rtm DisableThemes", "DisableThemes" },
            { "RUNASADMIN WINXPSP3", "RUNASADMIN" },
            { "ElevateCreateProcess", "ElevateCreateProcess" },
            { "  NT4SP5   256COLOR  ", "256COLOR" },
            { "VISTASP2 WIN8RTM WIN81RTM WINSRV03SP1 WINSRV08SP1 WINXP WINXPSP2 VISTARTM VISTASP1", "" },
        };
        char s[128], gotv[128];
        int i;
        DWORD n;
        for (i = 0; i < (int)(sizeof cases / sizeof cases[0]); i++) {
            lstrcpyA(s, cases[i][0]);
            is3_strip_version_layers(s);
            wsprintfA(det, "\"%s\" -> \"%s\" (want \"%s\")", cases[i][0], s, cases[i][1]);
            ok(!strcmp(s, cases[i][1]), "O5 strip", det);
        }
        /* the environment itself: flags alone or nothing left = no variable */
        SetEnvironmentVariableA("__COMPAT_LAYER", "~ WIN95 RUNASADMIN");
        is3_drop_version_layers();
        n = GetEnvironmentVariableA("__COMPAT_LAYER", gotv, sizeof gotv);
        ok(n && !strcmp(gotv, "~ RUNASADMIN"), "O5 drop: \"~ WIN95 RUNASADMIN\" -> \"~ RUNASADMIN\"", n ? gotv : "(gone)");
        SetEnvironmentVariableA("__COMPAT_LAYER", "~ WIN95");
        is3_drop_version_layers();
        ok(!GetEnvironmentVariableA("__COMPAT_LAYER", gotv, sizeof gotv), "O5 drop: \"~ WIN95\" -> no variable", NULL);
        SetEnvironmentVariableA("__COMPAT_LAYER", "Installer");
        is3_drop_version_layers();
        n = GetEnvironmentVariableA("__COMPAT_LAYER", gotv, sizeof gotv);
        ok(n && !strcmp(gotv, "Installer"), "O5 drop: \"Installer\" kept", n ? gotv : "(gone)");
        SetEnvironmentVariableA("__COMPAT_LAYER", NULL);
    }

    /* O6 */
    {
        static const struct { DWORD a, b, n, r; int arch, beta; } v[] = {
            /* released */
            { 5, 1, 2600, 0, 0, 0 }, { 5, 1, 2600, 5512, 0, 0 },      /* XP, SP3 */
            { 5, 1, 2600, 0, 6, 0 },                                  /* XP 64-Bit Edition (Itanium) */
            { 5, 2, 3790, 0, 0, 0 }, { 5, 2, 3790, 1830, 0, 0 },      /* Server 2003, SP1 */
            { 5, 2, 3790, 0, 6, 0 }, { 5, 2, 3790, 3959, 6, 0 },      /* Itanium: XP 64-Bit 2003, servers */
            { 5, 2, 3790, 1830, 9, 0 }, { 5, 2, 3790, 3959, 9, 0 },   /* XP x64, Server 2003 x64 */
            { 5, 0, 2195, 1, 0, 0 }, { 6, 0, 6000, 16386, 0, 0 }, { 6, 1, 7600, 0, 9, 0 },
            { 10, 0, 26300, 0, 9, 0 },
            /* Whistler (XP) */
            { 5, 1, 2257, 1, 0, 1 }, { 5, 1, 2416, 1, 0, 1 }, { 5, 1, 2462, 0, 0, 1 },
            { 5, 1, 2505, 0, 0, 1 }, { 5, 1, 2526, 0, 0, 1 }, { 5, 1, 2545, 0, 0, 1 },
            { 5, 1, 2462, 0, 6, 1 }, { 5, 1, 2526, 0, 6, 1 },         /* Itanium */
            /* Whistler Server, .NET Server, Server 2003 */
            { 5, 1, 3505, 0, 0, 1 }, { 5, 1, 3590, 0, 0, 1 }, { 5, 1, 3604, 0, 6, 1 },
            { 5, 2, 3615, 0, 0, 1 }, { 5, 2, 3663, 0, 0, 1 }, { 5, 2, 3718, 0, 0, 1 },
            { 5, 2, 3788, 0, 0, 1 }, { 5, 2, 3718, 0, 6, 1 },
            /* x64: XP x64 and Server 2003 x64 test builds, all 3790 */
            { 5, 2, 3790, 1039, 9, 1 }, { 5, 2, 3790, 1069, 9, 1 }, { 5, 2, 3790, 1218, 9, 1 },
            { 5, 2, 3790, 1433, 9, 1 },
            /* Neptune (5.50; setup32.exe's imports keep it from starting there,
             * so the launcher has no check of its own for it) */
            { 5, 50, 5111, 1, 0, 0 },
            { 5, 1, 0, 0, 0, 1 }, { 5, 2, 0, 0, 9, 1 },               /* not read */
        };
        int i;
        HMODULE m = GetModuleHandleA("ntdll.dll");
        for (i = 0; i < (int)(sizeof v / sizeof v[0]); i++) {
            wsprintfA(det, "%lu.%lu.%lu.%lu arch %d %s", v[i].a, v[i].b, v[i].n, v[i].r, v[i].arch, v[i].beta ? "refused" : "not a test build");
            ok(is3_beta_build(v[i].a, v[i].b, v[i].n, v[i].r, v[i].arch) == v[i].beta, "O6 rule", det);
        }
        wsprintfA(det, "ntdll build %lu.%lu", is3_module_build(m) >> 16, is3_module_build(m) & 0xFFFF);
        ok((is3_module_build(m) >> 16) >= 2600, "O6 ntdll's version resource read", det);
        ok(!is3_os_beta(), "O6 the host is no test build", NULL);
        ok(is3_module_build(NULL) == 0, "O6 no module: 0", NULL);
        wsprintfA(det, "IsWow64Process road %d, kernel road %d, machine %d, server %d", is3_on_wow64(),
                  is3_wow64_by_kernel(), is3_native_arch(), is3_os_server());
        ok(is3_on_wow64() == 1 && is3_wow64_by_kernel() == 1 &&
           is3_native_arch() == PROCESSOR_ARCHITECTURE_AMD64 && !is3_os_server(),
           "O7 WOW64 both ways, an x64 machine, a workstation (this host)", det);
        for (i = 1; i < argc; i++) {
            m = LoadLibraryExA(argv[i], NULL, LOAD_LIBRARY_AS_DATAFILE);
            printf("     %s: build %lu.%lu\n", argv[i], is3_module_build(m) >> 16, is3_module_build(m) & 0xFFFF);
        }
    }

    printf("%d ok, %d FAIL\n", oks, fails);
    return fails ? 1 : 0;
}
