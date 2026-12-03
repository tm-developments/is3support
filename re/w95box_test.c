/* Harness for the Windows 95 message boxes (src32/w95box.c, owner
 * decision 2026-11-14) and for the engine without visual styles
 * (theme.manifest dropped the same day; replaces theme_test.c).
 *
 * Part 1, the launcher's path: w95_message_box linked in directly, as
 * setup32.exe and lzwserv.exe use it.  Part 2, the engine's path: this
 * exe then plays the engine image (is3x86.dll patches its IAT at load),
 * so its plain MessageBoxA goes through th_MessageBoxA, and its windows
 * must come out classic (no Common Controls v6 anywhere).
 *
 * Each box is inspected from a second thread once it is up, then its
 * button is clicked.  Checks: subclassed; client corners and the text
 * static's background #C0C0C0 (no white text panel); the icon static
 * drawn (not plain gray); push button Windows 95 (#C0C0C0 face,
 * black / #808080 bottom-right edge); focus cues not hidden; result
 * passed through.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -I../src32 -o w95boxt.exe w95box_test.c ../src32/w95box.c [../src32/w95icons.res] -lgdi32
 *   (with w95icons.res, from make w95icons + make win, the launcher path checks the icons too)
 * usage: w95boxt <is3x86.dll>   (run on the desktop; not under High Contrast) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "w95box.h"
#ifndef BCM_GETIDEALSIZE
#define BCM_GETIDEALSIZE 0x1601
#endif

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

#define FACE RGB(0xC0, 0xC0, 0xC0)

typedef struct {
    const char *caption;
    int found, sub, corners, text_bg, icon, button, cues;
    int centered, gap, bottom;              /* Windows 95 layout: OK centered, 16 px under, 12 px */
    int icon_w95;                          /* 1 swapped in, 0 not, -1 not built in */
    int via_engine;
    int focus4;                            /* the focus dots 4 px from the edge */
} probe;

/* The focused button's dotted focus rectangle: on the 4th row from the
 * top (index 4), nothing on the 5th, as Windows 95 drew it (owner
 * 2026-11-14: ours sat one pixel further in). */
static int focus_at_4(HWND b)
{
    RECT r;
    HDC sdc = GetDC(NULL), dc = CreateCompatibleDC(sdc);
    HBITMAP bm, old;
    int x, row4 = 0, row5 = 0;
    GetClientRect(b, &r);
    bm = CreateCompatibleBitmap(sdc, r.right, r.bottom);
    old = (HBITMAP)SelectObject(dc, bm);
    SendMessageA(b, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT);
    for (x = 6; x < r.right - 6; x++) {
        if (GetPixel(dc, x, 4) == RGB(0, 0, 0)) row4++;
        if (GetPixel(dc, x, 5) == RGB(0, 0, 0)) row5++;
    }
    if (getenv("W95BOX_DEBUG")) printf("     focus dots: row 4 %d, row 5 %d\n", row4, row5);
    SelectObject(dc, old);
    DeleteObject(bm);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
    return row4 > (r.right - 12) / 3 && row5 == 0;
}

static HWND find_child(HWND d, const char *cls, int id)
{
    HWND c;
    char n[32];
    for (c = GetWindow(d, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
        if (GetClassNameA(c, n, sizeof n) && !lstrcmpiA(n, cls) &&
            (id < 0 || GetDlgCtrlID(c) == id))
            return c;
    return NULL;
}

static int btn_win95(HWND b)
{
    RECT r;
    HDC sdc = GetDC(NULL), dc = CreateCompatibleDC(sdc);
    HBITMAP bm, old;
    int ok, k;
    GetClientRect(b, &r);
    bm = CreateCompatibleBitmap(sdc, r.right, r.bottom);
    old = (HBITMAP)SelectObject(dc, bm);
    SendMessageA(b, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT);
    /* a default button has one more black frame outside (focus alone none:
     * Windows 95 USER.EXE seg 8 0x0D74, re/FINDINGS.md 2026-11-15) */
    k = (GetWindowLongA(b, GWL_STYLE) & BS_TYPEMASK) == BS_DEFPUSHBUTTON;
    ok = GetPixel(dc, 5, 5) == FACE &&
         GetPixel(dc, r.right - 1, r.bottom - 1) == RGB(0, 0, 0) &&
         GetPixel(dc, r.right - 2 - k, r.bottom - 2 - k) == RGB(0x80, 0x80, 0x80) &&
         GetPixel(dc, k, k) == RGB(0xFF, 0xFF, 0xFF);
    if (!ok && getenv("W95BOX_DEBUG")) {
        int i;
        printf("     button %ldx%ld k %d diag:", r.right, r.bottom, k);
        for (i = 0; i < 6; i++) printf(" %06lx", (unsigned long)GetPixel(dc, i, i));
        printf(" | br:");
        for (i = 1; i < 6; i++) printf(" %06lx", (unsigned long)GetPixel(dc, r.right - i, r.bottom - i));
        printf("\n");
    }
    SelectObject(dc, old);
    DeleteObject(bm);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
    return ok;
}

static DWORD WINAPI inspector(LPVOID p)
{
    probe *q = (probe *)p;
    HWND d = NULL, b, ic, tx;
    int i;
    for (i = 0; i < 100 && !d; i++) { d = FindWindowA("#32770", q->caption); if (!d) Sleep(30); }
    if (!d) return 1;
    q->found = 1;
    Sleep(300);                                   /* painted, no animation left */
    SetForegroundWindow(d);
    RedrawWindow(d, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    Sleep(100);
    q->sub = GetPropA(d, W95_MB_PROP) != NULL;
    if (getenv("W95BOX_DEBUG")) {
        HWND c;
        char n[32], t[64];
        printf("     box %p pid-thread %lu, children:\n", (void *)d,
               (unsigned long)GetWindowThreadProcessId(d, NULL));
        for (c = GetWindow(d, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
            GetClassNameA(c, n, sizeof n);
            GetWindowTextA(c, t, sizeof t);
            printf("       %s id %d [%s]\n", n, GetDlgCtrlID(c), t);
        }
    }
    {
        RECT r;
        HDC dc = GetDC(d);
        GetClientRect(d, &r);
        /* top corners: today's white panel; bottom corners: its button strip */
        q->corners = GetPixel(dc, 2, 2) == FACE && GetPixel(dc, r.right - 3, 2) == FACE &&
                     GetPixel(dc, 2, r.bottom - 3) == FACE &&
                     GetPixel(dc, r.right - 3, r.bottom - 3) == FACE;
        if (!q->corners)
            printf("     corners %06lx %06lx %06lx %06lx\n",
                   (unsigned long)GetPixel(dc, 2, 2), (unsigned long)GetPixel(dc, r.right - 3, 2),
                   (unsigned long)GetPixel(dc, 2, r.bottom - 3),
                   (unsigned long)GetPixel(dc, r.right - 3, r.bottom - 3));
        ReleaseDC(d, dc);
    }
    /* the message text is a Static with id 0xFFFF; the icon one with id 20 */
    tx = find_child(d, "Static", 0xFFFF);
    if (tx) {
        RECT r;
        HDC dc = GetDC(tx);
        GetClientRect(tx, &r);
        q->text_bg = GetPixel(dc, r.right - 1, r.bottom - 1) == FACE;   /* past the text */
        ReleaseDC(tx, dc);
    }
    ic = find_child(d, "Static", 20);
    if (ic) {
        {   /* the Windows 95 icon (owner 2026-11-14), when the DLL has it built in */
            HMODULE m = q->via_engine ? GetModuleHandleA("is3x86.dll") : GetModuleHandleA(NULL);
            q->icon_w95 = -1;
            if (m && FindResourceA(m, MAKEINTRESOURCEA(7811), (LPCSTR)RT_GROUP_ICON)) {
                RECT ir;
                HICON want;
                GetClientRect(ic, &ir);
                want = (HICON)LoadImageA(m, MAKEINTRESOURCEA(7811), IMAGE_ICON, ir.right, ir.bottom, LR_SHARED);
                q->icon_w95 = want && (HICON)SendMessageA(ic, STM_GETICON, 0, 0) == want;
            }
        }
        RECT r;
        HDC dc = GetDC(ic);
        int x, y, other = 0, face = 0;
        GetClientRect(ic, &r);
        for (y = 0; y < r.bottom; y++)
            for (x = 0; x < r.right; x++) {
                COLORREF c = GetPixel(dc, x, y);
                if (c == FACE) face++; else other++;
            }
        q->icon = other > 20 && face > 0;         /* glyph drawn, gray around it */
        ReleaseDC(ic, dc);
    }
    b = find_child(d, "Button", -1);
    if (b && tx) {                             /* Windows 95 layout (owner 2026-11-14) */
        RECT cr, br, trc, irc;
        int low;
        GetClientRect(d, &cr);
        GetWindowRect(b, &br);   MapWindowPoints(NULL, d, (POINT *)&br, 2);
        GetWindowRect(tx, &trc); MapWindowPoints(NULL, d, (POINT *)&trc, 2);
        low = trc.bottom;
        if (ic) { GetWindowRect(ic, &irc); MapWindowPoints(NULL, d, (POINT *)&irc, 2); if (irc.bottom > low) low = irc.bottom; }
        q->centered = abs((br.left + br.right) / 2 - cr.right / 2) <= 2;
        q->gap = abs(br.top - low - 16) <= 1;
        q->bottom = abs(cr.bottom - br.bottom - 12) <= 1;
        printf("     layout: button %ld..%ld of %ld, %ld px under the text, %ld px from the bottom\n",
               (long)br.left, (long)br.right, (long)cr.right, (long)(br.top - low), (long)(cr.bottom - br.bottom));
    }
    q->button = b && GetPropA(b, W95_BTN_PROP) != NULL && btn_win95(b);
    if (!q->button && b)
        printf("     button: prop %d, style %08lx, win95 %d\n", GetPropA(b, W95_BTN_PROP) != NULL,
               (unsigned long)GetWindowLongA(b, GWL_STYLE), btn_win95(b));
    q->cues = !(SendMessageA(d, WM_QUERYUISTATE, 0, 0) & (UISF_HIDEFOCUS | UISF_HIDEACCEL));
    q->focus4 = b && focus_at_4(b);
    if (b) PostMessageA(b, BM_CLICK, 0, 0);
    return 0;
}

static void report(const char *who, probe *q, int r)
{
    char w[160];
#define C(f, s) do { sprintf(w, "%s: %s", who, s); check(f, w); } while (0)
    C(q->found, "message box shown");
    C(q->sub, "box subclassed (Windows 95 look)");
    C(q->corners, "client corners #C0C0C0 (no white text panel, no strip)");
    C(q->text_bg, "message text on #C0C0C0");
    C(q->icon, "icon drawn on #C0C0C0");
    C(q->button, "push button drawn Windows 95");
    C(q->cues, "focus rectangles and shortcut underlines not hidden");
    C(q->focus4, "focus rectangle 4 px from the button's edge, as Windows 95");
    C(q->centered, "Windows 95 layout: button centered");
    C(q->gap, "Windows 95 layout: button 16 px under the text and icon");
    C(q->bottom, "Windows 95 layout: 12 px under the button");
    if (q->icon_w95 >= 0) C(q->icon_w95 == 1, "the Windows 95 error icon swapped in");
    else printf("     %s: Windows 95 icons not built in (no check)\n", who);
    C(r == IDOK, "result IDOK passed through");
#undef C
}

static int show(int via_engine, const char *caption, probe *q)
{
    HANDLE t;
    int r;
    memset(q, 0, sizeof *q);
    q->caption = caption;
    q->via_engine = via_engine;
    t = CreateThread(NULL, 0, inspector, q, 0, NULL);
    if (via_engine)
        r = MessageBoxA(NULL, "Setup could not find the file.\n\nSecond line.", caption,
                        MB_OK | MB_ICONSTOP);
    else
        r = w95_message_box(MessageBoxA, NULL, "Setup could not find the file.\n\nSecond line.",
                            caption, MB_OK | MB_ICONSTOP | MB_SETFOREGROUND);
    if (t) { WaitForSingleObject(t, 10000); CloseHandle(t); }
    return r;
}

/* Which module implements this window's class (comctl32 v6 or user32). */
static int v6_class(HWND h)
{
    char path[MAX_PATH] = "";
    HMODULE m = NULL;
    DWORD_PTR proc = (DWORD_PTR)GetClassLongPtrA(h, GCLP_WNDPROC);
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)proc, &m) ||
        !GetModuleFileNameA(m, path, MAX_PATH))
        return 0;
    return strstr(path, "comctl32") != NULL && strstr(path, "6.0.") != NULL;
}

/* ---- every icon kind, both paths (owner 2026-11-14/15: the other icons
 * must not be the setup icon either, and each box must keep its own
 * system sound).  Windows picks the sound from the MB_ICON* flag the box
 * is created with; the wrapper only swaps the picture afterwards, so the
 * flags reaching the real MessageBoxA must be the caller's. ---- */
static UINT g_seen_flags;
static int WINAPI recorder(HWND h, LPCSTR t, LPCSTR c, UINT f)
{
    /* user32's own MessageBoxA, as setup32.exe calls it: this exe's import
     * is patched by is3x86.dll once loaded (it plays the engine image) */
    typedef int (WINAPI *mb_t)(HWND, LPCSTR, LPCSTR, UINT);
    mb_t real = (mb_t)(void (*)(void))GetProcAddress(GetModuleHandleA("user32.dll"), "MessageBoxA");
    g_seen_flags = f;
    return real ? real(h, t, c, f) : 0;
}

typedef struct { const char *cap; int id; HMODULE m; int got; } kprobe;

static DWORD WINAPI kinspect(LPVOID p)
{
    kprobe *k = (kprobe *)p;
    HWND d = NULL, ic, b;
    int i;
    for (i = 0; i < 100 && !d; i++) { d = FindWindowA("#32770", k->cap); if (!d) Sleep(30); }
    if (!d) return 1;
    Sleep(200);
    if ((ic = find_child(d, "Static", 20)) != NULL) {
        RECT ir;
        HICON want;
        GetClientRect(ic, &ir);
        want = (HICON)LoadImageA(k->m, MAKEINTRESOURCEA(k->id), IMAGE_ICON, ir.right, ir.bottom, LR_SHARED);
        k->got = want && (HICON)SendMessageA(ic, STM_GETICON, 0, 0) == want;
        if (getenv("W95BOX_DEBUG")) {
            HMODULE dll = GetModuleHandleA("is3x86.dll");
            HICON fromdll = dll ? (HICON)LoadImageA(dll, MAKEINTRESOURCEA(k->id), IMAGE_ICON, ir.right,
                                                     ir.bottom, LR_SHARED) : NULL;
            printf("     %s: box %p, want(this module) %p, dll's %p, prop %d, subclassed %d\n", k->cap,
                   (void *)SendMessageA(ic, STM_GETICON, 0, 0), (void *)want, (void *)fromdll,
                   (int)(ULONG_PTR)w95_prop_get(d, W95_MB_ICON_PROP), w95_prop_get(d, W95_MB_PROP) != NULL);
        }
    }
    if ((b = find_child(d, "Button", -1)) != NULL) PostMessageA(b, BM_CLICK, 0, 0);
    return 0;
}

static void kinds(int only_path)
{
    static const struct { UINT f; int id; const char *name; } K[4] = {
        { MB_ICONSTOP,        7811, "stop" },
        { MB_ICONINFORMATION, 7812, "information" },
        { MB_ICONQUESTION,    7813, "question" },
        { MB_ICONEXCLAMATION, 7814, "warning" } };
    HMODULE mod[2];
    int k, path;
    mod[0] = GetModuleHandleA(NULL);                 /* launcher path: w95box.c in this exe */
    mod[1] = GetModuleHandleA("is3x86.dll");         /* engine path */
    for (path = only_path; path <= only_path; path++) {
        if (!mod[path] || !FindResourceA(mod[path], MAKEINTRESOURCEA(7811), (LPCSTR)RT_GROUP_ICON)) {
            printf("     %s path: Windows 95 icons not built in (no kind checks)\n", path ? "engine" : "launcher");
            continue;
        }
        for (k = 0; k < 4; k++) {
            char cap[96], what[160];
            kprobe kp;
            HANDLE t;
            sprintf(cap, "w95boxt %s %s", path ? "engine" : "launcher", K[k].name);
            memset(&kp, 0, sizeof kp);
            kp.cap = cap; kp.id = K[k].id; kp.m = mod[path];
            t = CreateThread(NULL, 0, kinspect, &kp, 0, NULL);
            if (path) {
                MessageBoxA(NULL, "Kind test.", cap, MB_OK | K[k].f);
            } else {
                g_seen_flags = 0;
                w95_message_box(recorder, NULL, "Kind test.", cap, MB_OK | K[k].f);
                sprintf(what, "launcher path: %s box reaches MessageBoxA with its own flags (its sound)", K[k].name);
                check(g_seen_flags == (MB_OK | K[k].f), what);
            }
            if (t) { WaitForSingleObject(t, 10000); CloseHandle(t); }
            sprintf(what, "%s path: %s box shows the Windows 95 %s icon (%d)", path ? "engine" : "launcher",
                    K[k].name, K[k].name, K[k].id);
            check(kp.got, what);
        }
    }
}

int main(int argc, char **argv)
{
    probe q;
    int r;
    HWND b;

    if (argc != 2) { printf("usage: w95boxt <is3x86.dll>\n"); return 2; }
    if (!w95_classic_ok()) { printf("skip: High Contrast is on\n"); return 0; }

    r = show(0, "w95boxt launcher", &q);
    report("launcher path", &q, r);
    kinds(0);                                     /* launcher path: before the DLL is loaded */

    {   /* the process-local table (security, 2026-11-14) */
        static HWND fake[5000];
        static const char *const nm[] = { "IS3X86_A", "IS3X86_B" };
        int k, ok = 1;
        for (k = 0; k < 5000; k++) fake[k] = (HWND)(ULONG_PTR)(0x10000 + 4 * k);
        for (k = 0; k < 5000; k++)
            ok &= w95_prop_set(fake[k], nm[k & 1], (void *)(ULONG_PTR)(k + 1));
        for (k = 0; k < 5000; k += 3) w95_prop_del(fake[k], nm[k & 1]);
        for (k = 0; k < 5000; k++) {
            void *v = w95_prop_get(fake[k], nm[k & 1]);
            ok &= (k % 3 == 0) ? v == NULL : v == (void *)(ULONG_PTR)(k + 1);
            ok &= w95_prop_get(fake[k], nm[!(k & 1)]) == NULL;
        }
        for (k = 0; k < 5000; k++) w95_prop_del(fake[k], nm[k & 1]);
        for (k = 0; k < 5000; k++) ok &= w95_prop_get(fake[k], nm[k & 1]) == NULL;
        check(ok, "table: 5000 entries set, a third deleted, the rest intact, then all gone");
    }
    {   /* a value planted in the window property is never called */
        HWND w = CreateWindowExA(0, "BUTTON", "OK", WS_POPUP | WS_VISIBLE | BS_PUSHBUTTON,
                                 20, 20, 80, 24, NULL, NULL, GetModuleHandleA(NULL), NULL);
        MSG pm;
        w95_btn_hook(w);
        check(w && GetPropA(w, W95_BTN_PROP) == (HANDLE)1,
              "hooked button: window property is a marker (1), not the procedure");
        SetPropA(w, W95_BTN_PROP, (HANDLE)(ULONG_PTR)0x41414140);   /* as another program could */
        InvalidateRect(w, NULL, TRUE);
        UpdateWindow(w);
        SendMessageA(w, WM_SETTEXT, 0, (LPARAM)"Next >");
        while (PeekMessageA(&pm, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&pm);
        check(w && btn_win95(w), "planted property value ignored: button still drawn, no crash");
        if (w) DestroyWindow(w);
        check(w && w95_prop_get(w, W95_BTN_PROP) == NULL, "destroyed button left the table");
    }

    if (!LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }
    r = show(1, "w95boxt engine", &q);
    report("engine path (th_MessageBoxA)", &q, r);
    kinds(1);                                     /* engine path: the DLL is loaded now */

    b = CreateWindowExA(0, "BUTTON", "x", WS_POPUP | BS_PUSHBUTTON, 0, 0, 80, 24,
                        NULL, NULL, GetModuleHandleA(NULL), NULL);
    {
        SIZE sz = { 0, 0 };
        check(b && !v6_class(b) && !SendMessageA(b, BCM_GETIDEALSIZE, 0, (LPARAM)&sz),
              "engine CreateWindowExA button: classic user32, no visual styles");
    }
    if (b) DestroyWindow(b);
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
