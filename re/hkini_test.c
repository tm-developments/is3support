/* Harness for is3x86.dll's script-INI Program Files rewrite (2026-11-12).
 * This exe plays the engine: it carries the interpreter's builtin-dispatch
 * byte pattern (find_dispatch) and calls GetPrivateProfileStringA through
 * it, as v104's GetProfString builtin does.  Must run under WOW64.
 * Build: i686-w64-mingw32-gcc -std=c99 -O0 -fno-omit-frame-pointer
 *        -masm=intel -o hkini.exe hkini_test.c
 * Run via PowerShell from a project folder (not %TEMP%, not the bash tool).
 * usage: hkini <is3x86.dll> <scratch dir> */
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

typedef struct { const char *sec, *key; char *out; DWORD size; const char *file; } req;
typedef DWORD (__cdecl *builtin)(void *, void *);
extern DWORD dispatch(void **argblock, void *arg2, builtin fn);

static DWORD __cdecl b_profstring(void *a, void *b)
{
    req *r = (req *)a;
    (void)b;
    return GetPrivateProfileStringA(r->sec, r->key, "", r->out, r->size, r->file);
}

static int fails;
static char g_ini[MAX_PATH];

static void via_script(const char *sec, const char *key, char *out, DWORD size)
{
    req r = { sec, key, out, size, g_ini };
    void *block[3] = { NULL, NULL, &r };
    dispatch(block, NULL, b_profstring);
}

static void expect(const char *what, const char *got, const char *want)
{
    if (!strcmp(got, want)) printf("ok   %s: %s\n", what, got);
    else { printf("FAIL %s: got \"%s\" want \"%s\"\n", what, got, want); fails++; }
}

int main(int argc, char **argv)
{
    char pf64[MAX_PATH], pf32[MAX_PATH], want[MAX_PATH * 2], out[1024];
    FILE *f;

    if (argc != 3) return 2;
    if (!GetEnvironmentVariableA("ProgramW6432", pf64, sizeof pf64) ||
        !GetEnvironmentVariableA("ProgramFiles(x86)", pf32, sizeof pf32)) {
        printf("not WOW64\n"); return 2;
    }
    sprintf(g_ini, "%s\\t.ini", argv[2]);
    f = fopen(g_ini, "w");
    fprintf(f, "[Startup]\nDefault_DestinationDirectory=Program Files\\Broderbund Software\\Rugrats\n"
               "Abs=%s\\Foo\\Bar\nAbs32=%s\\Foo\nSlash=program files/Lower\n"
               "[Components]\nItem1=Program Files\nItem2=Program Filesxyz\\a\n", pf64, pf32);
    fclose(f);

    if (!LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }

    via_script("Startup", "Default_DestinationDirectory", out, sizeof out);
    sprintf(want, "%s\\Broderbund Software\\Rugrats", pf32 + 3);
    expect("relative default dir (script)", out, want);

    via_script("Startup", "Abs", out, sizeof out);
    sprintf(want, "%s\\Foo\\Bar", pf32);
    expect("absolute (script)", out, want);

    via_script("Startup", "Abs32", out, sizeof out);
    sprintf(want, "%s\\Foo", pf32);
    expect("already (x86) (script)", out, want);

    via_script("Startup", "Slash", out, sizeof out);
    sprintf(want, "%s/Lower", pf32 + 3);
    expect("lower case, forward slash (script)", out, want);

    via_script("Components", "Item1", out, sizeof out);
    expect("component name Item1 untouched", out, "Program Files");

    via_script("Components", "Item2", out, sizeof out);
    expect("Program Filesxyz untouched", out, "Program Filesxyz\\a");

    GetPrivateProfileStringA("Startup", "Default_DestinationDirectory", "", out, sizeof out, g_ini);
    expect("engine's own read untouched", out, "Program Files\\Broderbund Software\\Rugrats");

    via_script("Startup", "Default_DestinationDirectory", out, 45);
    expect("result too long for buffer: kept", out, "Program Files\\Broderbund Software\\Rugrats");

    memset(out, 0, sizeof out);
    via_script("Startup", NULL, out, sizeof out);
    expect("key list untouched (first key)", out, "Default_DestinationDirectory");

    DeleteFileA(g_ini);
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
