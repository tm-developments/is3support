/* lslwatch.c -- host probe for Let's Start Learning's "Program Requirements"
 * box (PRG_REQ.DLL, a script DLL's own DialogBoxParamA; CHK-5c / CHK-5d,
 * owner 2026-12-02: "at least for the DLL going to the front immediately").
 * Runs unelevated beside an elevated setup (reading window order and the
 * foreground window needs no rights).  For each box that shows it records,
 * from the first moment it is visible (QueryPerformanceCounter, 1 ms polls):
 *   cover  how long a page snapshot (IS3X86_PageCover) stayed visible ABOVE
 *          the box in the z-order, overlapping it (CHK-5b: the whole 400 ms)
 *   above  how long any other visible window stayed above it, overlapping
 *   front  when it became the foreground window
 * Ends after N boxes (default 5) or 10 minutes; prints a line per box and a
 * verdict: every box with the cover above it at most one frame (16 ms) and in front within 100 ms.
 * Every line also goes to %USERPROFILE%\Desktop\lslwatch.txt (replaced each
 * run), and the window waits for Enter at the end (owner 2026-12-02: started
 * by a double-click, its console closed with the results at the end); -q
 * skips the wait (harness use).
 * Build (from re\):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o lslwatch.exe lslwatch.c
 * usage: lslwatch [boxes] [-q]   (start it, then RUN-LSL.cmd, then click) */
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define TITLE "Program Requirements"

static FILE *g_out;
static void out(const char *fmt, ...)       /* the console and Desktop\lslwatch.txt */
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fflush(stdout);
    if (g_out) {
        va_start(ap, fmt);
        vfprintf(g_out, fmt, ap);
        va_end(ap);
        fflush(g_out);
    }
}

static LARGE_INTEGER g_f;
static double now_ms(void)
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)g_f.QuadPart;
}

static HWND g_box;
static BOOL CALLBACK find_box(HWND h, LPARAM l)
{
    char t[64];
    (void)l;
    if (IsWindowVisible(h) && GetWindowTextA(h, t, sizeof t) && !strcmp(t, TITLE)) {
        g_box = h;
        return FALSE;
    }
    return TRUE;
}

/* Visible windows above the box that overlap it: *cover set if one is a
 * page snapshot, return the count of any other kind. */
static int above(HWND box, int *cover, char *who, int whon)
{
    RECT b, r, x;
    HWND w;
    int n = 0;
    char cls[64];
    *cover = 0;
    if (!GetWindowRect(box, &b)) return 0;
    for (w = GetWindow(box, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) {
        if (!IsWindowVisible(w) || !GetWindowRect(w, &r) || !IntersectRect(&x, &b, &r)) continue;
        cls[0] = 0;
        GetClassNameA(w, cls, sizeof cls);
        if (!strcmp(cls, "IS3X86_PageCover")) { *cover = 1; continue; }
        if (!strcmp(cls, "Shell_TrayWnd") || !strcmp(cls, "tooltips_class32")) continue;
        if (!n && who) lstrcpynA(who, cls, whon);
        n++;
    }
    return n;
}

int main(int argc, char **argv)
{
    int want = 5, got = 0, bad = 0, quiet = 0, i, rc;
    double start;
    char path[MAX_PATH];
    DWORD n;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-q")) quiet = 1;
        else if (atoi(argv[i]) > 0) want = atoi(argv[i]);
    }
    n = GetEnvironmentVariableA("USERPROFILE", path, MAX_PATH - 32);
    if (n && n < MAX_PATH - 32) {
        lstrcatA(path, "\\Desktop\\lslwatch.txt");
        g_out = fopen(path, "w");
    }
    QueryPerformanceFrequency(&g_f);
    start = now_ms();
    out("lslwatch: waiting for %d \"%s\" boxes (10 min at most)...\n", want, TITLE);
    if (g_out) out("(also written to %s)\n", path);
    while (got < want && now_ms() - start < 600000.0) {
        HWND box;
        double t0, cover_ms = 0, above_ms = 0, front_ms = -1, last;
        int cv, other;
        char who[64] = "";
        g_box = NULL;
        EnumWindows(find_box, 0);
        if (!(box = g_box)) { Sleep(1); continue; }
        t0 = last = now_ms();
        /* follow it while it is up: the first 1.5 s closely, then until it goes */
        while (IsWindow(box) && IsWindowVisible(box)) {
            double t = now_ms(), dt = t - last;
            last = t;
            other = above(box, &cv, who[0] ? NULL : who, sizeof who);
            if (cv) cover_ms += dt;
            if (other) above_ms += dt;
            if (front_ms < 0 && GetForegroundWindow() == box) front_ms = t - t0;
            Sleep(t - t0 < 1500.0 ? 1 : 20);
        }
        got++;
        {
            int ok = cover_ms <= 16.0 && front_ms >= 0 && front_ms <= 100.0;
            if (!ok) bad++;
            out("box %d: cover above it %.0f ms, other window above it %.0f ms%s%s%s, in front at %s%.0f ms  -- %s\n",
                got, cover_ms, above_ms, above_ms > 0 ? " (" : "", above_ms > 0 ? who : "",
                above_ms > 0 ? ")" : "", front_ms < 0 ? "never " : "", front_ms < 0 ? 0.0 : front_ms,
                ok ? "ok" : "FAIL");
        }
    }
    if (!got) {
        out("no box seen\n");
        rc = 2;
    } else {
        if (bad) out("FAILED (%d of %d boxes)\n", bad, got);
        else out("PASSED (%d boxes)\n", got);
        rc = bad;
    }
    if (g_out) fclose(g_out);
    if (!quiet) {
        printf("Press Enter to close.\n");
        fflush(stdout);
        getchar();
    }
    return rc;
}
