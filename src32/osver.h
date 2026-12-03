/* osver.h -- the running Windows as it really is (PORT ADDITION, owner
 * 2026-11-29: "doesn't honor KernelEx (Win95/98/2000) compatibility
 * overrides and be aggressive about compatibility checks").
 *
 * On Windows 2000 and earlier, and on plain Windows 95 / 98 / Me, setup32.exe
 * and is3x86.dll never start: they import XP's PrintWindow,
 * RegisterRawInputDevices, GetRawInputData (and GetModuleHandleExA), and
 * Windows stops with "entry point not found".  Two ways around that are
 * closed here:
 *   - KernelEx (Windows 98 / Me extended with XP's functions, and telling
 *     programs they run on XP): the launcher refuses to run.  Its kexbases
 *     gives all four of the functions above, as stubs (its source, read
 *     2026-11-30), so this check does run there; extended kernels for
 *     Windows 2000 come under the version check.  No check of its own for
 *     Windows Neptune (5.50): before XP's functions, so Windows stops it
 *     (owner 2026-11-30); only 5.1, 5.2 and 6.0 on are taken anyway;
 *   - a compatibility mode on Windows XP and later (often set on an old
 *     package's 16-bit SETUP.EXE): GetVersion / GetVersionExA, and the PEB
 *     RtlGetVersion reads, can then report Windows 95 / 98 / 2000.  Nothing
 *     the port decides by version asks them: the kernel's own numbers are
 *     read from the page every process shares (KUSER_SHARED_DATA at
 *     0x7FFE0000: NtMajorVersion +0x26C, NtMinorVersion +0x270, NT 4 on;
 *     NtBuildNumber +0x260, Windows 10 on), and the launcher takes the
 *     layer out of its environment so the engine does not inherit it.
 * Header-only (static inline functions), for the launcher and is3x86.dll alike. */
#ifndef IS3_OSVER_H
#define IS3_OSVER_H

#include <windows.h>
#include <string.h>

#define IS3_KUSER ((const volatile BYTE *)0x7FFE0000)

/* 1 with the kernel's own major / minor (build: Windows 10 and later, else
 * 0); 0 when there is no such page (Windows 9x / Me). */
static __inline int is3_real_version(DWORD *maj, DWORD *min, DWORD *build)
{
    DWORD a, b, c = 0;
    if (!GetModuleHandleA("ntdll.dll") || IsBadReadPtr((const void *)(IS3_KUSER + 0x260), 0x14))
        return 0;
    a = *(const volatile DWORD *)(IS3_KUSER + 0x26C);
    b = *(const volatile DWORD *)(IS3_KUSER + 0x270);
    if (a < 4 || a > 99) return 0;
    if (a >= 10) c = *(const volatile DWORD *)(IS3_KUSER + 0x260) & 0xFFFF;
    if (maj) *maj = a;
    if (min) *min = b;
    if (build) *build = c;
    return 1;
}

#ifndef PROCESSOR_ARCHITECTURE_IA64
#define PROCESSOR_ARCHITECTURE_IA64 6
#endif
#ifndef PROCESSOR_ARCHITECTURE_AMD64
#define PROCESSOR_ARCHITECTURE_AMD64 9
#endif

/* 1 under WOW64 (this 32-bit program on 64-bit Windows).  IsWow64Process
 * came with XP SP2 / Server 2003 SP1, so Windows XP 64-Bit Edition
 * (Itanium, 5.1.2600 and 5.2.3790) may be without it: there the kernel is
 * asked what that call asks (NtQueryInformationProcess,
 * ProcessWow64Information; owner 2026-11-29). */
static __inline int is3_wow64_by_kernel(void)
{
    typedef LONG (WINAPI *nqip_t)(HANDLE, int, PVOID, ULONG, PULONG);
    FARPROC f = GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationProcess");
    nqip_t q = (nqip_t)(void (*)(void))f;
    ULONG_PTR v = 0;
    return q && q(GetCurrentProcess(), 26, &v, sizeof v, NULL) >= 0 && v;
}

static __inline int is3_on_wow64(void)
{
    typedef BOOL (WINAPI *iw_t)(HANDLE, PBOOL);
    FARPROC f = GetProcAddress(GetModuleHandleA("kernel32.dll"), "IsWow64Process");
    iw_t iw = (iw_t)(void (*)(void))f;
    BOOL w = FALSE;
    if (iw && iw(GetCurrentProcess(), &w)) return w != 0;
    return is3_wow64_by_kernel();
}

/* The machine's own processor architecture.  GetNativeSystemInfo is XP's;
 * 64-bit Windows without it could only be an Itanium one (x64 Windows
 * starts with 5.2 SP1). */
static __inline int is3_native_arch(void)
{
    typedef void (WINAPI *gnsi_t)(LPSYSTEM_INFO);
    FARPROC f = GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetNativeSystemInfo");
    gnsi_t g = (gnsi_t)(void (*)(void))f;
    SYSTEM_INFO si;
    memset(&si, 0, sizeof si);
    if (!g) return is3_on_wow64() ? PROCESSOR_ARCHITECTURE_IA64 : PROCESSOR_ARCHITECTURE_INTEL;
    g(&si);
    return si.wProcessorArchitecture;
}

/* 1: a test build of Windows XP or Server 2003 ("Whistler", "Whistler
 * Server", .NET Server ...), by the kernel's major / minor, the build and
 * revision, and the machine: 5.1 was released as 2600 only (XP, every
 * service pack; XP 64-Bit Edition), 5.2 as 3790 only (Server 2003, XP
 * 64-Bit Edition Version 2003; XP x64 and the x64 servers, whose first
 * release is 3790.1830, SP1's level).  Other versions are not looked at
 * here, nor are test service packs of a released Windows. */
static __inline int is3_beta_build(DWORD maj, DWORD min, DWORD build, DWORD rev, int arch)
{
    if (maj != 5) return 0;
    if (min == 1) return build != 2600;
    if (min == 2) return build != 3790 || (arch == PROCESSOR_ARCHITECTURE_AMD64 && rev < 1830);
    return 0;
}

/* The Windows build and revision by ntdll.dll's own version resource, read
 * from the loaded image (owner 2026-11-29: not on Whistler test builds).
 * The shared page has no build number before Windows 10, and
 * GetVersionExA's can be changed by a compatibility mode; this cannot.
 * ntdll always comes with the system, so its number is the system's
 * (5.1.2600.x, 5.2.3790.x ...).  The fixed part sits 40 bytes in (its
 * header and L"VS_VERSION_INFO").  build << 16 | revision; 0: not read. */
static __inline DWORD is3_module_build(HMODULE m)
{
    HRSRC r = m ? FindResourceA(m, MAKEINTRESOURCEA(1), (LPCSTR)RT_VERSION) : NULL;
    HGLOBAL g = r ? LoadResource(m, r) : NULL;
    const BYTE *p = g ? (const BYTE *)LockResource(g) : NULL;
    const VS_FIXEDFILEINFO *f;
    if (!p || SizeofResource(m, r) < 40 + sizeof *f) return 0;
    f = (const VS_FIXEDFILEINFO *)(const void *)(p + 40);
    return f->dwSignature == 0xFEEF04BDUL ? f->dwFileVersionLS : 0;
}

/* 1: the running Windows is such a test build. */
static __inline int is3_os_beta(void)
{
    DWORD maj = 0, min = 0, b;
    if (!is3_real_version(&maj, &min, NULL) || maj != 5) return 0;
    b = is3_module_build(GetModuleHandleA("ntdll.dll"));
    return is3_beta_build(maj, min, HIWORD(b), LOWORD(b), is3_native_arch());
}

/* 1: a server edition (NtProductType at 0x264 of the shared page: 1 a
 * workstation, 2 a domain controller, 3 a server; XP and Server 2003 both
 * come out of Whistler). */
static __inline int is3_os_server(void)
{
    return *(const volatile DWORD *)(IS3_KUSER + 0x264) != 1;
}

/* 1: Windows XP or later, as it really is.  0: Windows 9x / Me (kernel32
 * in the shared arena above 2 GB there, never on NT), KernelEx loaded, no
 * kernel version, one older than 5.1, or a test build of XP or
 * Server 2003. */
static __inline int is3_os_supported(void)
{
    static const char *const kex[] = { "KERNELEX.DLL", "KEXBASES.DLL", "KEXBASEN.DLL", "KEXCOM.DLL" };
    DWORD maj = 0, min = 0;
    int i;
    if ((ULONG_PTR)GetModuleHandleA("kernel32.dll") >= 0x80000000UL) return 0;
    for (i = 0; i < (int)(sizeof kex / sizeof kex[0]); i++)
        if (GetModuleHandleA(kex[i])) return 0;
    if (!is3_real_version(&maj, &min, NULL)) return 0;
    if (is3_os_beta()) return 0;
    return maj > 5 || (maj == 5 && (min == 1 || min == 2));
}

/* A compatibility layer that changes the reported Windows version (the
 * Compatibility tab's "Run this program in compatibility mode for" names,
 * XP through 11).  Other layers -- "Installer" or "ElevateCreateProcess"
 * from installer detection, RunAsAdmin, HighDpiAware, 256Color, 640X480,
 * DisableThemes ... -- are not version modes and are kept. */
static __inline int is3_version_layer(const char *t, int n)
{
    static const char *const v[] = {
        "WIN95", "WIN98", "NT4SP5", "WIN2000", "WINXP", "WINXPSP2", "WINXPSP3",
        "WINSRV03SP1", "WINSRV08SP1", "VISTARTM", "VISTASP1", "VISTASP2",
        "WIN7RTM", "WIN8RTM", "WIN81RTM"
    };
    int i;
    for (i = 0; i < (int)(sizeof v / sizeof v[0]); i++)
        if (lstrlenA(v[i]) == n &&
            CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, t, n, v[i], n) == CSTR_EQUAL)
            return 1;
    return 0;
}

/* The layer list s (__COMPAT_LAYER: names split by blanks, a list may
 * start with "~" or "!" flags) with every version mode taken out, in
 * place.  1: something was taken out. */
static __inline int is3_strip_version_layers(char *s)
{
    char *r = s, *w = s;
    int cut = 0, len, keep, f;
    while (*r) {
        while (*r == ' ') r++;
        if (!*r) break;
        for (len = 0; r[len] && r[len] != ' '; len++) ;
        for (f = 0; f < len && (r[f] == '~' || r[f] == '!'); f++) ;   /* "~WIN95": flags kept */
        keep = len;
        if (f < len && is3_version_layer(r + f, len - f)) {
            cut = 1;
            keep = f;                                /* only the flags stay */
        }
        if (keep > 0) {
            if (w != s) *w++ = ' ';
            if (w != r) memmove(w, r, (size_t)keep);
            w += keep;
        }
        r += len;
    }
    *w = '\0';
    return cut;
}

/* This process's __COMPAT_LAYER without its version modes, so the engine
 * and everything else it starts inherit only the other layers (none left
 * but flags: the variable goes). */
static __inline void is3_drop_version_layers(void)
{
    char s[1024];
    DWORD n = GetEnvironmentVariableA("__COMPAT_LAYER", s, sizeof s);
    int i, only_flags = 1;
    if (!n || n >= sizeof s) return;
    if (!is3_strip_version_layers(s)) return;
    for (i = 0; s[i]; i++)
        if (s[i] != '~' && s[i] != '!' && s[i] != ' ') only_flags = 0;
    SetEnvironmentVariableA("__COMPAT_LAYER", only_flags ? NULL : s);
}

#endif
