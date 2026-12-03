/* Harness for is3x86.dll's script path-copy rewrite (2026-11-13).
 * This exe plays the engine: it carries the interpreter's builtin-dispatch
 * byte pattern (find_dispatch) and copies paths with lstrcpyA from a
 * "runner" called by a builtin, as v104's AskDestPath (0x44D526) ->
 * runner 0x4326E6 -> lstrcpyA does.  Must run under WOW64.
 * Build: i686-w64-mingw32-gcc -std=c99 -O0 -fno-omit-frame-pointer
 *        -masm=intel -o hkcpy.exe hkcpy_test.c
 * Run via PowerShell from a project folder (not %TEMP%, not the bash tool).
 * usage: hkcpy <is3x86.dll> */
#include <windows.h>
#include <stdio.h>
#include <string.h>

/* int dispatch(void **argblock, void *arg2, builtin fn):
 * "push [ebp+0Ch] / mov eax,[ebp+8] / push [eax+8] / call [ebp-0Ch]" */
__asm__(
    ".text\n"
    ".globl _dispatch\n"
    "_dispatch:\n"
    "  push ebp\n"
    "  mov ebp, esp\n"
    "  sub esp, 12\n"
    "  mov eax, DWORD PTR [ebp+16]\n"
    "  mov DWORD PTR [ebp-12], eax\n"
    "  push DWORD PTR [ebp+12]\n"
    "  mov eax, DWORD PTR [ebp+8]\n"
    "  push DWORD PTR [eax+8]\n"
    "  call DWORD PTR [ebp-12]\n"
    "  leave\n"
    "  ret\n");

typedef struct { char *dst; const char *src; } req;
typedef DWORD (__cdecl *builtin)(void *, void *);
extern DWORD dispatch(void **argblock, void *arg2, builtin fn);

/* The dialog runner: one more engine frame between builtin and copy. */
static __attribute__((noinline)) void runner(char *dst, const char *src)
{
    lstrcpyA(dst, src);
}

static DWORD __cdecl b_askdestpath(void *a, void *b)
{
    req *r = (req *)a;
    (void)b;
    runner(r->dst, r->src);
    return 0;
}

static int fails;

static void via_script(char *dst, const char *src)
{
    req r = { dst, src };
    void *block[3] = { NULL, NULL, &r };
    dispatch(block, NULL, b_askdestpath);
}

static void expect(const char *what, const char *got, const char *want)
{
    if (!strcmp(got, want)) printf("ok   %s: %s\n", what, got);
    else { printf("FAIL %s: got \"%s\" want \"%s\"\n", what, got, want); fails++; }
}

int main(int argc, char **argv)
{
    char pf64[MAX_PATH], pf32[MAX_PATH], src[MAX_PATH * 2], want[MAX_PATH * 2];
    char out[1024];
    size_t i;

    if (argc != 2) return 2;
    if (!GetEnvironmentVariableA("ProgramW6432", pf64, sizeof pf64) ||
        !GetEnvironmentVariableA("ProgramFiles(x86)", pf32, sizeof pf32)) {
        printf("not WOW64\n"); return 2;
    }
    if (!LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }

    sprintf(src, "%s\\Davidson\\RB9_12", pf64);
    sprintf(want, "%s\\Davidson\\RB9_12", pf32);
    via_script(out, src);
    expect("literal default (script)", out, want);

    via_script(out, pf64);
    expect("the folder itself (script)", out, pf32);

    sprintf(src, "%s\\Common Files\\Adobe\\Capserve", pf64);
    sprintf(want, "%s\\Common Files\\Adobe\\Capserve", pf32);
    via_script(out, src);
    expect("Common Files (script)", out, want);

    strcpy(src, pf64);
    for (i = 0; src[i]; i++) src[i] = (char)tolower((unsigned char)src[i]);
    strcat(src, "\\lower");
    sprintf(want, "%s\\lower", pf32);
    via_script(out, src);
    expect("lower case (script)", out, want);

    sprintf(src, "%s\\Foo", pf32);
    via_script(out, src);
    expect("already (x86) untouched", out, src);

    sprintf(src, "%s Extra\\Foo", pf64);
    via_script(out, src);
    expect("Program Files Extra untouched", out, src);

    sprintf(src, "D:\\Games\\%s", pf64 + 3);
    via_script(out, src);
    expect("not at the start: untouched", out, src);

    via_script(out, "C:\\");
    expect("short string untouched", out, "C:\\");

    via_script(out, "");
    expect("empty string", out, "");

    sprintf(src, "%s\\Davidson\\RB9_12", pf64);
    lstrcpyA(out, src);
    expect("engine's own copy untouched", out, src);

    memset(src, 'a', sizeof src);
    sprintf(src, "%s\\", pf64);
    memset(src + strlen(src), 'x', MAX_PATH - 2 - strlen(src));
    src[MAX_PATH - 2] = '\0';                 /* fits; +6 would not */
    via_script(out, src);
    expect("result of MAX_PATH or more: kept", out, src);

    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
