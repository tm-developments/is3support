/* Harness: does Windows read an external manifest for the engine's
 * extracted name (_INS0432._MP, not .exe), and does a manifest with the
 * port's gdiScaling element parse?  2026-11-15.
 *
 * The parent copies this exe to <dir>\_INS0432._MP, writes beside it
 * <dir>\_INS0432._MP.manifest = the port's engine manifest text plus a
 * Common Controls 6 dependency (a marker we can observe at 96 dpi: GDI
 * scaling itself only shows on a scaled display), starts it with
 * CreateProcess, and the child reports the comctl32 it loaded.  A second
 * run with the port's exact text (no marker) must start too (a manifest
 * error is ERROR_SXS_CANT_GEN_ACTCTX, 14001).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o gdiscale.exe
 *          gdiscale_test.c -lcomctl32 -lversion -mwindows
 * usage: gdiscale <scratch dir inside the project>   (writes gdiscale.txt) */
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <string.h>

#define MARK "<dependency><dependentAssembly><assemblyIdentity type=\"win32\" " \
    "name=\"Microsoft.Windows.Common-Controls\" version=\"6.0.0.0\" " \
    "processorArchitecture=\"x86\" publicKeyToken=\"6595b64144ccf1df\" " \
    "language=\"*\"/></dependentAssembly></dependency>"

/* Keep in step with src32/main.c GDI_MANIFEST. */
#define HEAD "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n" \
    "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\r\n" \
    "  <application xmlns=\"urn:schemas-microsoft-com:asm.v3\">\r\n" \
    "    <windowsSettings>\r\n" \
    "      <gdiScaling xmlns=\"http://schemas.microsoft.com/SMI/2017/WindowsSettings\">true</gdiScaling>\r\n" \
    "    </windowsSettings>\r\n" \
    "  </application>\r\n"
#define TAIL "</assembly>\r\n"

static int fails;
static FILE *out;
#define CHECK(c, msg) do { if (c) fprintf(out, "ok   %s\n", msg); \
    else { fprintf(out, "FAIL %s\n", msg); fails++; } fflush(out); } while (0)

static int child(const char *res)
{
    char p[MAX_PATH] = "";
    DWORD h, n;
    char ver[64] = "?";
    FILE *f;
    InitCommonControls();
    GetModuleFileNameA(GetModuleHandleA("comctl32.dll"), p, sizeof p);
    if ((n = GetFileVersionInfoSizeA(p, &h)) != 0) {
        static char buf[8192];
        VS_FIXEDFILEINFO *fi; UINT l;
        if (n <= sizeof buf && GetFileVersionInfoA(p, 0, n, buf) &&
            VerQueryValueA(buf, "\\", (void **)&fi, &l))
            sprintf(ver, "%lu.%lu", (unsigned long)HIWORD(fi->dwFileVersionMS),
                    (unsigned long)LOWORD(fi->dwFileVersionMS));
    }
    f = fopen(res, "w");
    if (!f) return 2;
    fprintf(f, "%s %s\n", ver, p);
    fclose(f);
    return 0;
}

static int run(const char *dir, int marker, char *res, size_t cap, DWORD *err)
{
    char self[MAX_PATH], mp[MAX_PATH], man[MAX_PATH], rf[MAX_PATH], cl[3 * MAX_PATH];
    STARTUPINFOA si; PROCESS_INFORMATION pi;
    FILE *f;
    GetModuleFileNameA(NULL, self, sizeof self);
    sprintf(mp, "%s\\_is3probe%d", dir, marker);
    CreateDirectoryA(mp, NULL);       /* fresh folder per run: no actctx cache */
    sprintf(man, "%s\\_INS0432._MP.manifest", mp);
    sprintf(rf, "%s\\result.txt", mp);
    DeleteFileA(rf);
    f = fopen(man, "wb");
    if (!f) return 0;
    fputs(HEAD, f);
    if (marker) fputs(MARK "\r\n", f);
    fputs(TAIL, f);
    fclose(f);
    sprintf(mp + strlen(mp), "\\_INS0432._MP");
    if (!CopyFileA(self, mp, FALSE)) return 0;
    sprintf(cl, "\"%s\" -child \"%s\"", mp, rf);
    memset(&si, 0, sizeof si); si.cb = sizeof si;
    if (!CreateProcessA(mp, cl, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        *err = GetLastError();
        return 0;
    }
    WaitForSingleObject(pi.hProcess, 10000);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    f = fopen(rf, "r");
    res[0] = '\0';
    if (f) { if (!fgets(res, (int)cap, f)) res[0] = '\0'; fclose(f); }
    return 1;
}

int main(int argc, char **argv)
{
    char p[MAX_PATH], res[512], m[700];
    DWORD err = 0;
    int ok;

    if (argc > 2 && !strcmp(argv[1], "-child")) return child(argv[2]);
    if (argc < 2) return 2;
    sprintf(p, "%s\\gdiscale.txt", argv[1]);
    out = fopen(p, "w");
    if (!out) return 2;

    ok = run(argv[1], 1, res, sizeof res, &err);
    sprintf(m, "marker manifest: started (err %lu), child loaded comctl32 %s",
            (unsigned long)err, res);
    CHECK(ok && !strncmp(res, "6.", 2), m);

    err = 0;
    ok = run(argv[1], 0, res, sizeof res, &err);
    sprintf(m, "port's exact manifest: started (err %lu), comctl32 %s",
            (unsigned long)err, res);
    CHECK(ok && res[0] && strncmp(res, "6.", 2), m);

    /* Further arguments: manifests that must build an activation context
     * (the shipped launcher and UNINST.EXE ones). */
    {
        int i;
        for (i = 2; i < argc; i++) {
            ACTCTXA ac;
            HANDLE h;
            memset(&ac, 0, sizeof ac);
            ac.cbSize = sizeof ac;
            ac.lpSource = argv[i];
            {   /* an .exe: its embedded manifest, resource 1 */
                size_t n = strlen(argv[i]);
                if (n > 4 && !lstrcmpiA(argv[i] + n - 4, ".exe")) {
                    ac.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID;
                    ac.lpResourceName = MAKEINTRESOURCEA(1);
                }
            }
            h = CreateActCtxA(&ac);
            sprintf(m, "CreateActCtx(%s): %s (err %lu)", argv[i],
                    h != INVALID_HANDLE_VALUE ? "built" : "refused",
                    h != INVALID_HANDLE_VALUE ? 0UL : (unsigned long)GetLastError());
            CHECK(h != INVALID_HANDLE_VALUE, m);
            if (h != INVALID_HANDLE_VALUE) ReleaseActCtx(h);
        }
    }

    fprintf(out, "%s: %d failure(s)\n", fails ? "FAILED" : "PASSED", fails);
    fclose(out);
    return fails ? 1 : 0;
}
