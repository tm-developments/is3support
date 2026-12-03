/* Harness for the uninstaller's Windows 95 look (2026-11-15): the
 * IS3.UninstLook private assembly (src32/verproxy.c, version.dll built
 * from x86redir.c with IS3_THEME_ONLY) reaching the unmodified ISX 2.12
 * UNINST.EXE through its external manifest.
 *
 * Runs the real UNINST.EXE from scratch folders.  The manifest used is
 * src32/uninst.manifest with requireAdministrator turned into asInvoker
 * (the harness runs unelevated; the dependency part is byte-for-byte the
 * shipped one).  With no arguments the uninstaller shows a message box.
 *   A  exe + manifest + assembly: the proxy is loaded from the assembly
 *      folder, the real version.dll from the system folder, comctl32 v6
 *      is not, and the uninstaller's window(s) carry the Windows 95 hook
 *      markers (message box / frame / gray dialog).
 *   B  no assembly folder: the manifest as is3x86.dll then writes it,
 *      without its <dependency> block (a required one that is missing
 *      stops the start with error 14001; optional="yes" is ignored by
 *      Windows): starts, elevation part kept, no proxy, not gray.
 * No case without a manifest: Windows' installer detection elevates an
 * unmanifested exe named *uninst* (UAC prompt), and for the same reason
 * the harness binary must not be named *uninst*: ulook.exe.
 * Build (from re/, w64devkit):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o ulook.exe
 *     uninstlook_test.c -lpsapi -lgdi32
 * usage: ulook <UNINST.EXE> <src32 dir> <scratch dir> */
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <string.h>

static int runs, fails;
static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static int copyf(const char *s, const char *d)
{
    if (!CopyFileA(s, d, FALSE)) { printf("copy %s -> %s failed (%lu)\n", s, d, GetLastError()); return 0; }
    return 1;
}

/* src32/uninst.manifest with requireAdministrator -> asInvoker; with
 * no_dep, its <dependency> block left out as is3x86.dll writes it when
 * the look could not be copied (x86redir.c uninst_manifest_copy). */
static int write_manifest(const char *src32, const char *dst, int no_dep)
{
    char p[1024], buf[4096], *at;
    FILE *f;
    size_t n;
    sprintf(p, "%s\\uninst.manifest", src32);
    if (!(f = fopen(p, "rb"))) return 0;
    n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    if (!(at = strstr(buf, "requireAdministrator"))) return 0;
    {
        char out[4200];
        size_t k = (size_t)(at - buf);
        memcpy(out, buf, k);
        strcpy(out + k, "asInvoker");
        strcat(out, at + strlen("requireAdministrator"));
        if (no_dep) {
            char *a = strstr(out, "<dependency"), *b = a ? strstr(a, "</dependency>") : NULL;
            if (!b) return 0;
            b += strlen("</dependency>");
            while (a > out && (a[-1] == ' ' || a[-1] == '\t')) a--;
            if (*b == '\r') b++;
            if (*b == '\n') b++;
            memmove(a, b, strlen(b) + 1);
            if (strstr(out, "IS3.UninstLook")) return 0;
        }
        if (!(f = fopen(dst, "wb"))) return 0;
        fwrite(out, 1, strlen(out), f);
        fclose(f);
    }
    return 1;
}

struct seen { DWORD pid; int wins, mb, frame, gray, btn; char first[160]; HWND top; COLORREF face, cap;
              int ism, ibig;      /* the first window's icons (widths; 0: none) */
              int csm, cbig; };   /* its class's icons (widths; 0: none) */

static int icon_width(HICON ic)
{
    ICONINFO ii;
    BITMAP bm;
    if (!ic || !GetIconInfo(ic, &ii)) return 0;
    GetObjectA(ii.hbmMask, sizeof bm, &bm);
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    DeleteObject(ii.hbmMask);
    return bm.bmWidth;
}

static BOOL CALLBACK child_one(HWND c, LPARAM l)
{
    struct seen *s = (struct seen *)l;
    if (GetPropA(c, "IS3X86_BtnProc")) s->btn++;
    return TRUE;
}

static BOOL CALLBACK top_one(HWND h, LPARAM l)
{
    struct seen *s = (struct seen *)l;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != s->pid || !IsWindowVisible(h)) return TRUE;
    s->wins++;
    if (!s->first[0]) {
        char cls[64] = "", t[80] = "";
        s->top = h;
        GetClassNameA(h, cls, sizeof cls);
        GetWindowTextA(h, t, sizeof t);
        sprintf(s->first, "%s \"%s\"", cls, t);
        {   /* owner 2026-11-17: the thumbnail's header icon is this */
            DWORD_PTR r = 0;
            SendMessageTimeoutA(h, WM_GETICON, ICON_SMALL, 0, SMTO_ABORTIFHUNG, 2000, &r);
            s->ism = icon_width((HICON)r);
            r = 0;
            SendMessageTimeoutA(h, WM_GETICON, ICON_BIG, 0, SMTO_ABORTIFHUNG, 2000, &r);
            s->ibig = icon_width((HICON)r);
            /* owner 2026-11-19: what the header shows while the thread is slow */
            s->csm = icon_width((HICON)GetClassLongPtrA(h, GCLP_HICONSM));
            s->cbig = icon_width((HICON)GetClassLongPtrA(h, GCLP_HICON));
        }
    }
    if (GetPropA(h, "IS3X86_MsgBoxProc")) s->mb++;
    if (GetPropA(h, "IS3X86_FrameProc")) s->frame++;
    if (GetPropA(h, "IS3X86_GreyDlgProc")) s->gray++;
    EnumChildWindows(h, child_one, l);
    return TRUE;
}

struct mods { int proxy, sysver, comctl6, comctl; char proxy_path[MAX_PATH]; };

static void list_mods(HANDLE p, const char *look_dir, struct mods *m)
{
    HMODULE hm[512];
    DWORD need = 0, i;
    char sys[MAX_PATH], path[MAX_PATH];
    memset(m, 0, sizeof *m);
    GetSystemDirectoryA(sys, sizeof sys);    /* WOW64 reports System32 paths */
    if (!EnumProcessModulesEx(p, hm, sizeof hm, &need, LIST_MODULES_32BIT)) return;
    for (i = 0; i < need / sizeof hm[0] && i < 512; i++) {
        const char *leaf;
        if (!GetModuleFileNameExA(p, hm[i], path, sizeof path)) continue;
        leaf = strrchr(path, '\\');
        leaf = leaf ? leaf + 1 : path;
        if (!lstrcmpiA(leaf, "version.dll")) {
            if (look_dir && !strnicmp(path, look_dir, strlen(look_dir))) {
                m->proxy = 1;
                strcpy(m->proxy_path, path);
            } else if (!strnicmp(path, sys, strlen(sys))) m->sysver = 1;
            else { m->proxy = 2; strcpy(m->proxy_path, path); }
        }
        if (!lstrcmpiA(leaf, "comctl32.dll")) {
            m->comctl = 1;
            if (strstr(path, "6.0.") || strstr(path, "6.0_")) m->comctl6 = 1;
        }
    }
}

/* With ULOOK_SHOT set: the window as seen on screen, saved as
 * <dir>\shot.bmp (24 bpp), for comparing by eye with Windows 95. */
static void shot(HDC screen, const RECT *r, const char *dir)
{
    char path[1024];
    int w = r->right - r->left, h = r->bottom - r->top;
    HDC mem;
    HBITMAP bm;
    BITMAPINFOHEADER bi;
    BITMAPFILEHEADER fh;
    DWORD stride, size, n;
    unsigned char *bits;
    HANDLE f;
    if (!getenv("ULOOK_SHOT") || w <= 0 || h <= 0) return;
    mem = CreateCompatibleDC(screen);
    bm = CreateCompatibleBitmap(screen, w, h);
    SelectObject(mem, bm);
    BitBlt(mem, 0, 0, w, h, screen, r->left, r->top, SRCCOPY);
    memset(&bi, 0, sizeof bi);
    bi.biSize = sizeof bi; bi.biWidth = w; bi.biHeight = h;
    bi.biPlanes = 1; bi.biBitCount = 24; bi.biCompression = BI_RGB;
    stride = ((DWORD)w * 3 + 3) & ~3u;
    size = stride * (DWORD)h;
    bits = malloc(size);
    if (bits && GetDIBits(mem, bm, 0, (UINT)h, bits, (BITMAPINFO *)&bi, DIB_RGB_COLORS)) {
        memset(&fh, 0, sizeof fh);
        fh.bfType = 0x4D42;
        fh.bfOffBits = sizeof fh + sizeof bi;
        fh.bfSize = fh.bfOffBits + size;
        sprintf(path, "%s\\shot.bmp", dir);
        f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            WriteFile(f, &fh, sizeof fh, &n, NULL);
            WriteFile(f, &bi, sizeof bi, &n, NULL);
            WriteFile(f, bits, size, &n, NULL);
            CloseHandle(f);
            printf("  shot: %s (%dx%d)\n", path, w, h);
        }
    }
    free(bits);
    DeleteObject(bm);
    DeleteDC(mem);
}

/* Starts dir\UNINST.EXE, waits for a visible window, returns what it saw. */
static int run_case(const char *dir, const char *look_dir, struct seen *s, struct mods *m)
{
    char exe[1024], cmd[1100];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    int t;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    memset(s, 0, sizeof *s);
    sprintf(exe, "%s\\UNINST.EXE", dir);
    sprintf(cmd, "\"%s\"", exe);
    if (!CreateProcessA(exe, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
        printf("  CreateProcess failed (%lu)\n", GetLastError());
        return 0;
    }
    s->pid = pi.dwProcessId;
    for (t = 0; t < 60; t++) {                         /* up to 6 s */
        Sleep(100);
        if (WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0) break;
        s->wins = s->mb = s->frame = s->gray = s->btn = 0;
        EnumWindows(top_one, (LPARAM)s);
        if (s->wins) { Sleep(400); s->wins = s->mb = s->frame = s->gray = s->btn = 0;
                       s->first[0] = 0; EnumWindows(top_one, (LPARAM)s); break; }
    }
    s->face = s->cap = CLR_INVALID;
    if (s->top) {
        RECT wr; POINT o = { 4, 4 };
        HDC dc = GetDC(NULL);
        SetWindowPos(s->top, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        RedrawWindow(s->top, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
        Sleep(300);
        GetWindowRect(s->top, &wr);
        ClientToScreen(s->top, &o);
        s->face = GetPixel(dc, o.x, o.y);                           /* client corner */
        s->cap  = GetPixel(dc, wr.left + (wr.right - wr.left) / 2, wr.top + (o.y - 4 - wr.top) / 2);
        shot(dc, &wr, dir);
        ReleaseDC(NULL, dc);
    }
    list_mods(pi.hProcess, look_dir, m);
    printf("  face #%06lX caption #%06lX (RGB as BGR)\n", (unsigned long)s->face,
           (unsigned long)s->cap);
    {
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        if (code != STILL_ACTIVE) printf("  exited early, code 0x%lX\n", code);
    }
    printf("  windows %d (%s), msgbox %d, frame %d, gray %d, buttons %d; proxy %d %s, system version.dll %d, comctl32 %d (v6 %d)\n",
           s->wins, s->first, s->mb, s->frame, s->gray, s->btn, m->proxy, m->proxy_path, m->sysver,
           m->comctl, m->comctl6);
    TerminateProcess(pi.hProcess, 0);
    WaitForSingleObject(pi.hProcess, 3000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

int main(int argc, char **argv)
{
    char d[512], p[1024], q[1024], look[768];
    struct seen s;
    struct mods m;
    if (argc != 4) { printf("usage: ulook <UNINST.EXE> <src32 dir> <scratch dir>\n"); return 2; }
    CreateDirectoryA(argv[3], NULL);

    /* A */
    printf("A: exe + manifest + IS3.UninstLook\n");
    sprintf(d, "%s\\A", argv[3]);
    CreateDirectoryA(d, NULL);
    sprintf(look, "%s\\IS3.UninstLook", d);
    CreateDirectoryA(look, NULL);
    sprintf(p, "%s\\UNINST.EXE", d);
    if (!copyf(argv[1], p)) return 1;
    sprintf(p, "%s\\UNINST.EXE.manifest", d);
    if (!write_manifest(argv[2], p, 0)) { printf("manifest not written\n"); return 1; }
    sprintf(p, "%s\\IS3.UninstLook\\version.dll", argv[2]);
    sprintf(q, "%s\\version.dll", look);
    if (!copyf(p, q)) return 1;
    sprintf(p, "%s\\IS3.UninstLook\\IS3.UninstLook.manifest", argv[2]);
    sprintf(q, "%s\\IS3.UninstLook.manifest", look);
    if (!copyf(p, q)) return 1;
    if (run_case(d, look, &s, &m)) {
        check("A starts and shows a window", s.wins > 0);
        check("A proxy version.dll from the assembly folder", m.proxy == 1);
        check("A real version.dll from the system folder", m.sysver);
        check("A no Common Controls 6", !m.comctl6);
        check("A dialog face is Windows 95 gray #C0C0C0", s.face == RGB(0xC0, 0xC0, 0xC0));
        check("A caption is Windows 95 navy #000080", s.cap == RGB(0, 0, 0x80));
        printf("  icons on its first window: small %d px, big %d px\n", s.ism, s.ibig);
        check("A its window has UNINST.EXE's icon, small and big (owner 2026-11-17: blank "
              "thumbnail icon before)", s.ism >= 16 && s.ibig == 2 * s.ism);
        printf("  its class's icons: small %d px, big %d px\n", s.csm, s.cbig);
        check("A its class carries the same icons (owner 2026-11-19: the blank icon for a "
              "moment while the thread was slow)", s.csm == s.ism && s.cbig == s.ibig && s.csm);
    } else check("A starts", 0);

    /* B */
    printf("B: exe + manifest without the dependency (look not copied)\n");
    sprintf(d, "%s\\B", argv[3]);
    CreateDirectoryA(d, NULL);
    sprintf(p, "%s\\UNINST.EXE", d);
    if (!copyf(argv[1], p)) return 1;
    sprintf(p, "%s\\UNINST.EXE.manifest", d);
    if (!write_manifest(argv[2], p, 1)) { printf("manifest not written\n"); return 1; }
    if (run_case(d, NULL, &s, &m)) {
        check("B starts and shows a window", s.wins > 0);
        check("B no proxy", m.proxy == 0);
        check("B dialog face not Windows 95 gray", s.face != RGB(0xC0, 0xC0, 0xC0));
        check("B without the look: no icon of its own (Windows' behavior)", !s.ism && !s.ibig);
        check("B without the look: no class icon either", !s.csm && !s.cbig);
    } else check("B starts", 0);

    printf("%d/%d %s\n", runs - fails, runs, fails ? "FAILED" : "ALL OK");
    return fails ? 1 : 0;
}
