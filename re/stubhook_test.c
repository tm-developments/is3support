/* Harness for src32/stubhook.c: user32's kernel-call stubs before
 * win32u.dll (owner 2026-11-22: Windows 95 sounds and cursors "on every
 * Windows possible"; re/FINDINGS.md "user32 before win32u.dll").
 *  F  the finders on the owner's real 32-bit user32.dll builds, mapped
 *     as images (never run): XP SP0, XP x64 SP1 / SP2, Vista RTM, 7 RTM,
 *     8.1, 10 1507 x86 -- MessageBeep's stub and routine, SetCursor's
 *     stub and NtUserMessageCall's, against the addresses read by hand
 *     with objdump; 10 22H2 (win32u era): no stub found at all, but
 *     MessageBeep's call [win32u!NtUserCallOneParam] slot and routine 39h
 *     found by stub_beep_import (none on the older builds; 2026-11-25).
 *  H  stub_hook on stubs of each shape built in memory: the jmp goes in,
 *     the trampoline reaches the original with the same arguments and
 *     service number; a stub not beginning B8 is left untouched.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o stubhook.exe
 *     stubhook_test.c ../src32/stubhook.c
 * usage: stubhook [user32 folder]   (default ..\user32) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "stubhook.h"

static int runs, fails, skips;
static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

/* ---- F ---------------------------------------------------------------- */

typedef struct {
    const char *dir;            /* folder under the user32 folder */
    DWORD base;                 /* preferred image base */
    DWORD beep, routine, cursor, msgcall;   /* VAs; 0 = must not be found */
} build_t;

static const build_t k_builds[] = {
    { "XP SP0",         0x77D40000, 0x77D444E1, 0x30, 0x77D4630D, 0x77D444D2 },
    { "XP x64 (SP2)",   0x7D930000, 0x7D948063, 0x31, 0x7D949116, 0x7D948493 },
    { "Win8.1 x64 (2)", 0x7DCA0000, 0x7DCB74F0, 0x32, 0x7DCBAD96, 0x7DCBA786 },  /* Vista RTM */
    { "Win8.1 x64 (3)", 0x7DC60000, 0x7DC660CD, 0x33, 0x7DC74076, 0x7DC67226 },  /* 7 RTM */
    { "Win8.1 x64",     0x6BA80000, 0x6BA88B8F, 0x37, 0x6BA908A0, 0x6BA894C0 },
    { "Win10 1507 x86", 0x69E10000, 0x69E36CF0, 0x39, 0x69E38C80, 0x69E38000 },
    { "Win10 22H2 x64", 0,          0,          0,    0,          0 },
};

/* The file's own ImageBase (the mapped header carries the base it was
 * mapped at, which differs). */
static DWORD pref_base(const char *path)
{
    BYTE hdr[1024];
    DWORD got = 0, lfa;
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    ReadFile(f, hdr, sizeof hdr, &got, NULL);
    CloseHandle(f);
    if (got < 0x40) return 0;
    memcpy(&lfa, hdr + 0x3C, 4);
    if (lfa + 0x38 > got) return 0;
    return ((IMAGE_NT_HEADERS *)(void *)(hdr + lfa))->OptionalHeader.ImageBase;
}

static void test_build(const char *root, const build_t *bd)
{
    char path[MAX_PATH], what[200];
    HMODULE h;
    BYTE *b, *s;
    DWORD r = 0, pb;

    snprintf(path, sizeof path, "%s\\%s\\user32.dll", root, bd->dir);
    h = LoadLibraryExA(path, NULL, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    if (!h) { printf("skip %s (not there)\n", path); skips++; return; }
    b = (BYTE *)((ULONG_PTR)h & ~(ULONG_PTR)3);
    pb = pref_base(path);
#define VA(p) ((p) ? (DWORD)((p) - b) + pb : 0)
    s = stub_beep(b, &r);
    snprintf(what, sizeof what, "F %s: MessageBeep's stub %08lX routine %02lX", bd->dir,
             (unsigned long)VA(s), (unsigned long)r);
    check(what, VA(s) == bd->beep && (!bd->beep || r == bd->routine));
    s = stub_setcursor(b);
    snprintf(what, sizeof what, "F %s: SetCursor's stub %08lX", bd->dir, (unsigned long)VA(s));
    check(what, VA(s) == bd->cursor);
    s = stub_msgcall(b);
    snprintf(what, sizeof what, "F %s: NtUserMessageCall's stub %08lX", bd->dir,
             (unsigned long)VA(s));
    check(what, VA(s) == bd->msgcall);
    r = 0;
    s = stub_beep_import(b, &r);
    {   /* only 22H2's MessageBeep calls win32u!NtUserCallOneParam (slot 69EA9A54, routine 39h) */
        int w10 = !strcmp(bd->dir, "Win10 22H2 x64");
        snprintf(what, sizeof what, "F %s: MessageBeep's NtUserCallOneParam slot %08lX routine %02lX",
                 bd->dir, (unsigned long)VA(s), (unsigned long)r);
        check(what, w10 ? VA(s) == 0x69EA9A54 && r == 0x39 : !s);
    }
    {   /* SetScrollInfo's stub through its hook-table slot's default (owner, 10
         * 1507 2026-12-01; re/FINDINGS.md "SetScrollInfo before win32u.dll") */
        static const struct { const char *dir; DWORD va, svc; } k_sb[] = {
            { "XP SP0",         0x77D446C3, 0x1215 },
            { "XP x64 (SP2)",   0x7D94B152, 0x102F },
            { "Win8.1 x64 (2)", 0x7DCBDC8C, 0x1030 },
            { "Win8.1 x64 (3)", 0x7DC745C7, 0x1030 },
            { "Win8.1 x64",     0x6BA9DE88, 0x141032 },
            { "Win10 1507 x86", 0x69E38A20, 0x1253 },
        };
        DWORD want = 0, svc = 0, got_svc = 0;
        size_t k;
        BYTE *sb = stub_setscrollinfo(b, 0), *ss = stub_showscrollbar(b);
        for (k = 0; k < sizeof k_sb / sizeof k_sb[0]; k++)
            if (!strcmp(k_sb[k].dir, bd->dir)) { want = k_sb[k].va; svc = k_sb[k].svc; }
        if (sb) memcpy(&got_svc, sb + 1, 4);
        snprintf(what, sizeof what, "F %s: SetScrollInfo's stub %08lX service %lX", bd->dir,
                 (unsigned long)VA(sb), (unsigned long)got_svc);
        check(what, VA(sb) == want && (!want || got_svc == svc));
        snprintf(what, sizeof what, "F %s: ShowScrollBar's stub %08lX", bd->dir, (unsigned long)VA(ss));
        check(what, want ? ss == stub_export(b, "ShowScrollBar") && ss != NULL : !ss);
    }
#undef VA
    FreeLibrary(h);
}

/* XP x64 SP1: not read by hand; the same stub services as SP2 */
static void test_sp1(const char *root)
{
    char path[MAX_PATH];
    HMODULE h;
    BYTE *b, *s1, *s2, *s3;
    DWORD r = 0, sv;
    snprintf(path, sizeof path, "%s\\XP x64 (SP1)\\user32.dll", root);
    h = LoadLibraryExA(path, NULL, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    if (!h) { printf("skip %s (not there)\n", path); skips++; return; }
    b = (BYTE *)((ULONG_PTR)h & ~(ULONG_PTR)3);
    s1 = stub_beep(b, &r);
    s2 = stub_setcursor(b);
    s3 = stub_msgcall(b);
    check("F XP x64 (SP1): all three stubs found", s1 && s2 && s3);
    {
        BYTE *sb = stub_setscrollinfo(b, 0);
        sv = 0;
        if (sb) memcpy(&sv, sb + 1, 4);
        check("F XP x64 (SP1): SetScrollInfo's stub, service 102F (as SP2)", sb && sv == 0x102F);
    }
    if (s1 && s2 && s3) {
        memcpy(&sv, s1 + 1, 4); check("F XP x64 (SP1): CallOneParam service 1002, routine 31", sv == 0x1002 && r == 0x31);
        memcpy(&sv, s2 + 1, 4); check("F XP x64 (SP1): SetCursor service 1019", sv == 0x1019);
        memcpy(&sv, s3 + 1, 4); check("F XP x64 (SP1): MessageCall service 1007", sv == 0x1007);
    }
    FreeLibrary(h);
}

/* ---- H ---------------------------------------------------------------- */

typedef DWORD (WINAPI *two_t)(DWORD, DWORD);
static two_t g_orig;
static int g_calls;
static DWORD g_a, g_b;

static DWORD WINAPI repl(DWORD a, DWORD b)
{
    g_calls++;
    g_a = a; g_b = b;
    return g_orig(a + 1, b);        /* changes an argument on the way */
}

/* Each shape (stubhook.c's header) with the kernel call replaced by code
 * that returns eax (the service) + 2 * first argument, so a trampoline
 * that lost the service number or the arguments shows. */
static void test_hook(const char *name, const BYTE *tail, size_t n)
{
    BYTE *m = (BYTE *)VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    char what[160];
    two_t call;
    stub_fn tr;
    DWORD r;
    static const BYTE body[] = {           /* add eax,[esp+4]; add eax,[esp+4]; ret 8 */
        0x03, 0x44, 0x24, 0x04, 0x03, 0x44, 0x24, 0x04, 0xC2, 0x08, 0x00 };
    if (!m) { check("H VirtualAlloc", 0); return; }
    m[0] = 0xB8; m[1] = 0x34; m[2] = 0x12; m[3] = 0; m[4] = 0;   /* mov eax, 1234h */
    memcpy(m + 5, tail, n);
    memcpy(m + 5 + n, body, sizeof body);
    memcpy(&call, &m, sizeof call);
    r = call(10, 99);
    snprintf(what, sizeof what, "H %s: stub alone returns 1234h + 20", name);
    check(what, r == 0x1234 + 20);
    g_calls = 0;
    tr = stub_hook(m, (stub_fn)repl);
    snprintf(what, sizeof what, "H %s: hooked (jmp in place)", name);
    check(what, tr && m[0] == 0xE9);
    if (!tr) return;
    memcpy(&g_orig, &tr, sizeof g_orig);
    r = call(10, 99);
    snprintf(what, sizeof what, "H %s: ours ran with (10, 99), the original with (11, 99)", name);
    check(what, g_calls == 1 && g_a == 10 && g_b == 99 && r == 0x1234 + 22);
}

int main(int argc, char **argv)
{
    char root[MAX_PATH];
    size_t i;
    if (argc > 1) lstrcpynA(root, argv[1], sizeof root);
    else lstrcpyA(root, "..\\user32");

    for (i = 0; i < sizeof k_builds / sizeof k_builds[0]; i++) test_build(root, &k_builds[i]);
    test_sp1(root);

    {   /* shapes: everything after mov eax, service, kernel call left out */
        static const BYTE xp[]   = { 0xBA, 0x00, 0x03, 0xFE, 0x7F };           /* mov edx,7FFE0300 */
        static const BYTE wow[]  = { 0x8D, 0x54, 0x24, 0x04, 0xB9, 0, 0, 0, 0 };/* lea edx; mov ecx */
        static const BYTE w81[]  = { 0x90, 0x90 };
        static const BYTE w10[]  = { 0xEB, 0x00 };                             /* jmp +0 */
        BYTE *m;
        test_hook("XP SP0 shape", xp, sizeof xp);
        test_hook("WOW64 shape", wow, sizeof wow);
        test_hook("8.1 shape", w81, sizeof w81);
        test_hook("10 1507 shape", w10, sizeof w10);
        m = (BYTE *)VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (m) {
            static const BYTE jmpimp[] = { 0xFF, 0x25, 0, 0, 0, 0, 0x90, 0x90 };
            memcpy(m, jmpimp, sizeof jmpimp);
            check("H not a B8 stub: refused, bytes untouched",
                  !stub_hook(m, (stub_fn)repl) && !memcmp(m, jmpimp, sizeof jmpimp));
        }
    }

    printf("%d checks, %d FAIL, %d skipped\n", runs, fails, skips);
    if (!fails) printf("PASSED\n");
    return fails ? 1 : 0;
}
