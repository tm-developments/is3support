/* rt586.c -- Pentium-safe stand-ins for MinGW runtime pieces.
 *
 * The port's own code is built for the original Pentium (-march=i586:
 * no CMOV, FCOMI or SSE).  The toolchain's prebuilt runtime libraries
 * are not: w64devkit's libmingw32.a / libmingwex.a / libmsvcrt.a are
 * compiled for the Pentium Pro and later, and the members every program
 * links put CMOV into code that runs at each start (the pseudo-relocation
 * pass, the PE section helpers, the _configthreadlocale shim, the
 * main -> WinMain wrapper) and SSE2 into the math-error printer (scan
 * 2026-11-18, owner: "Pentium-safe").  On a Pentium or Pentium MMX --
 * which Windows XP supports -- CMOV is an illegal instruction, so every
 * program stopped at start there.  The definitions below take the
 * place of those members (an object file is searched before the
 * libraries, so the members are never linked); `make cpucheck` scans
 * every shipped binary for instructions past the Pentium.
 *
 * Each stand-in does what the runtime's own does for these programs:
 *   _matherr                    math errors: the C library's default
 *                               handling (the runtime's printed to
 *                               stderr, which a GUI program has not)
 *   _pei386_runtime_relocator   nothing to do: every binary links with
 *                               --disable-runtime-pseudo-reloc, so the
 *                               linker refuses any data import that
 *                               would need it
 *   _configthreadlocale         msvcrt.dll's own when it has one (Vista
 *                               on), else XP's single global locale
 *   _vscprintf                  (called by the runtime's vsnprintf)
 *                               msvcrt.dll's own when it has one, else
 *                               measured with _vsnprintf into a growing
 *                               buffer, as the runtime's shim did
 * rt586win.c holds the main -> WinMain wrapper for the WinMain programs. */
#include <windows.h>
#include <stdarg.h>
#include <stdlib.h>

/* not stdio.h: it declares _vscprintf dllimport, and this file defines it */
int __cdecl _vsnprintf(char *buf, size_t n, const char *fmt, va_list ap);

struct _exception;                              /* math.h declares _matherr dllimport */
int __cdecl _matherr(struct _exception *e);

int __cdecl _matherr(struct _exception *e)
{
    (void)e;
    return 0;                                   /* the library's default */
}

void _pei386_runtime_relocator(void)
{
}

typedef int (__cdecl *rt_ctl_t)(int);

int __cdecl _configthreadlocale(int flag)
{
    static rt_ctl_t real;
    static int tried;
    if (!tried) {
        HMODULE m = GetModuleHandleA("msvcrt.dll");
        tried = 1;
        if (m) real = (rt_ctl_t)(void (*)(void))GetProcAddress(m, "_configthreadlocale");
    }
    if (real) return real(flag);
    return flag == 0 || flag == -1 || flag == 2 /* _DISABLE_PER_THREAD_LOCALE */ ? 2 : -1;
}

typedef int (__cdecl *rt_vsc_t)(const char *, va_list);

int __cdecl _vscprintf(const char *fmt, va_list ap)
{
    static rt_vsc_t real;
    static int tried;
    size_t cap = 256;
    if (!tried) {
        HMODULE m = GetModuleHandleA("msvcrt.dll");
        tried = 1;
        if (m) real = (rt_vsc_t)(void (*)(void))GetProcAddress(m, "_vscprintf");
    }
    if (real) return real(fmt, ap);
    for (;;) {
        char *buf = (char *)malloc(cap);
        va_list cp;
        int n;
        if (!buf) return -1;
        va_copy(cp, ap);
        n = _vsnprintf(buf, cap, fmt, cp);
        va_end(cp);
        free(buf);
        if (n >= 0 && (size_t)n < cap) return n;
        if (cap > (size_t)1 << 26) return -1;
        cap *= 2;
    }
}
