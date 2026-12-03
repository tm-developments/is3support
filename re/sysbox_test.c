/* Harness: Windows' own message boxes get the Windows 95 box (src32/w95box.c
 * mb_catch_system, owner 2026-11-29, XP SP0 V1: Choose Directory's "Windows
 * is unable to read drive a:" came up with XP's title bar, a beige face and
 * a gray text strip).  A box a Windows module raises itself goes straight
 * to user32's MessageBox, never through w95_message_box; on a thread where
 * one of our framed windows lives (mn_hook_thread's CBT hook), user32's
 * #32770 is now taken as a box too.
 * Here: a captioned window is framed (w95_frame_hook: the thread's hooks),
 * then user32's MessageBoxA is called directly (as comdlg32 calls user32;
 * not through w95_message_box), and the box is inspected from a second
 * thread: subclassed as a box (W95_MB_PROP), framed (W95_FRAME_PROP), its
 * kind told from its icon (W95_MB_ICON_PROP = MB_ICONEXCLAMATION + 1), its
 * client corner and text static on #C0C0C0 (no white / gray strip).
 * S2: a box on a thread with no framed window is left as Windows makes it.
 * S3: the icon kind told by the picture when the handle is not Windows'
 * shared one (mb_guess_icon: a separate copy of the stock warning icon is
 * still the warning kind; the application icon is no kind).
 * S4: the shell's ShellMessageBoxW (what Vista and later's comdlg32 asks;
 * owner 2026-11-30): a task dialog without the patch (control), the Windows
 * 95 box with it, its text and answer right; S6 the real comdlg32's import is found; S5 on a thread with no framed
 * window: Windows' task dialog.
 * Both boxes play the Windows 95 Chord, once each (owner 2026-11-30: "make
 * sure all no disk messages also play the Win95 sounds"), the refused
 * task dialog adding no sound of its own (w95ui.c; sounds not played here).
 * w95box.c is included (S3 calls its static mb_guess_icon).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -I../src32 -o sysboxt.exe sysbox_test.c
 *   ../src32/w95ui.c ../src32/stubhook.c ../src32/w95icons.res -lgdi32 -lshlwapi -lwinmm -lversion
 * usage: sysboxt   (on the desktop; not under High Contrast) */
#include "w95box.c"
#include <stdio.h>
#include "w95ui.h"

#define FACE RGB(0xC0, 0xC0, 0xC0)

static int fails;
static void check(int ok, const char *what, const char *det)
{
    printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", what, det ? "  -- " : "", det ? det : "");
    if (!ok) fails++;
}

typedef struct { const char *caption; int found, sub, framed, kind, corner, text; } probe;

static DWORD WINAPI inspector(LPVOID p)
{
    probe *q = (probe *)p;
    HWND d = NULL, tx;
    HDC dc;
    RECT r;
    int i;
    for (i = 0; i < 100 && !d; i++) { d = FindWindowA("#32770", q->caption); if (!d) Sleep(30); }
    if (!d) return 1;
    q->found = 1;
    Sleep(300);
    RedrawWindow(d, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    Sleep(100);
    q->sub = w95_prop_get(d, W95_MB_PROP) != NULL;
    q->framed = w95_prop_get(d, W95_FRAME_PROP) != NULL;
    q->kind = (int)(INT_PTR)w95_prop_get(d, W95_MB_ICON_PROP);
    GetClientRect(d, &r);
    dc = GetDC(d);
    q->corner = GetPixel(dc, 2, 2) == FACE && GetPixel(dc, r.right - 3, 2) == FACE;
    ReleaseDC(d, dc);
    tx = GetDlgItem(d, 0xFFFF);
    if (tx) {
        dc = GetDC(tx);
        q->text = GetPixel(dc, 0, 0) == FACE;
        ReleaseDC(tx, dc);
    }
    PostMessageA(d, WM_COMMAND, IDCANCEL, 0);   /* a lone OK is id 2 in user32 boxes */
    return 0;
}

static void run(probe *q, const char *text)
{
    HANDLE th = CreateThread(NULL, 0, inspector, q, 0, NULL);
    MessageBoxA(NULL, text, q->caption, MB_OK | MB_ICONEXCLAMATION);   /* user32's own */
    WaitForSingleObject(th, 5000);
    CloseHandle(th);
}

DECLSPEC_IMPORT int WINAPIV ShellMessageBoxW(HINSTANCE, HWND, LPCWSTR, LPCWSTR, UINT, ...);
static int g_sm_tiedui;

static DWORD WINAPI sm_inspector(LPVOID p)
{
    probe *q = (probe *)p;
    HWND d = NULL;
    int i;
    for (i = 0; i < 100 && !d; i++) { d = FindWindowA("#32770", q->caption); if (!d) Sleep(30); }
    if (!d) return 1;
    q->found = 1;
    Sleep(300);
    g_sm_tiedui = FindWindowExA(d, NULL, "DirectUIHWND", NULL) != NULL;
    q->sub = w95_prop_get(d, W95_MB_PROP) != NULL;
    q->framed = w95_prop_get(d, W95_FRAME_PROP) != NULL;
    q->kind = (int)(INT_PTR)w95_prop_get(d, W95_MB_ICON_PROP);
    q->text = 0;
    if (GetDlgItem(d, 0xFFFF)) {
        char t[200];
        GetWindowTextA(GetDlgItem(d, 0xFFFF), t, sizeof t);
        q->text = !lstrcmpA(t, "Windows can't read drive a:.");
    }
    PostMessageA(d, WM_COMMAND, IDRETRY, 0);
    Sleep(200);
    if (IsWindow(d)) PostMessageA(d, WM_USER + 102 /* TDM_CLICK_BUTTON */, IDRETRY, 0);
    Sleep(300);
    if (IsWindow(d)) PostMessageA(d, WM_CLOSE, 0, 0);
    return 0;
}

static int sm_run(probe *q, HWND owner)
{
    HANDLE th;
    int r;
    memset(q, 0, sizeof *q);
    q->caption = "Choose Directory";
    g_sm_tiedui = 0;
    th = CreateThread(NULL, 0, sm_inspector, q, 0, NULL);
    r = ShellMessageBoxW(NULL, owner, L"Windows can't read drive %1!c!:.", L"Choose Directory",
                         MB_RETRYCANCEL | MB_ICONEXCLAMATION, (DWORD_PTR)'a');
    WaitForSingleObject(th, 8000);
    CloseHandle(th);
    return r;
}

static void sound_mark(void);
static void sound_check(const char *what);
static void sm_cases(HWND w)
{
    probe q;
    char det[96];
    int r;
    r = sm_run(&q, w);
    wsprintfA(det, "found %d dui %d answer %d", q.found, g_sm_tiedui, r);
    check(q.found && g_sm_tiedui && !q.sub, "S4 control, not patched: Windows' task dialog", det);
    r = sm_patch_module(GetModuleHandleA(NULL));
    check(r == 1, "S4 the import found by its value", NULL);
    sound_mark();
    r = sm_run(&q, w);
    sound_check("S4 the Windows 95 sound, once");
    wsprintfA(det, "found %d dui %d sub %d framed %d kind %d", q.found, g_sm_tiedui, q.sub, q.framed, q.kind);
    check(q.found && !g_sm_tiedui && q.sub && q.framed && q.kind == MB_ICONEXCLAMATION + 1,
          "S4 patched: the Windows 95 box", det);
    check(q.text, "S4 its text", NULL);
    wsprintfA(det, "%d", r);
    check(r == IDRETRY, "S4 its answer", det);
}

static DWORD WINAPI sm_plain_thread(LPVOID p)
{
    sm_run((probe *)p, NULL);
    return 0;
}

static int g_sound_at;
static void sound_mark(void) { g_sound_at = w95ui_test_probe()->plays; }
static void sound_check(const char *what)
{
    char det[64];
    wsprintfA(det, "%d sound(s), last %d", w95ui_test_probe()->plays - g_sound_at, w95ui_test_probe()->last_sound);
    check(w95ui_test_probe()->plays == g_sound_at + 1 && w95ui_test_probe()->last_sound > 0, what, det);
}

int main(void)
{
    WNDCLASSA wc;
    HWND w;
    probe a, b;
    char det[96];

    memset(&b, 0, sizeof b);
    b.caption = "IS3 sysbox S2";
    w95ui_init(GetModuleHandleA(NULL), GetModuleHandleA(NULL));
    check(w95ui_ready(5000), "sounds ready", NULL);
    run(&b, "No framed window on this thread yet.");
    check(b.found && !b.sub && !b.framed, "S2 no framed window: Windows' box left alone", NULL);

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "IS3SysboxHost";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassA(&wc);
    w = CreateWindowExA(0, wc.lpszClassName, "sysbox host", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                        100, 100, 300, 200, NULL, NULL, wc.hInstance, NULL);
    w95_frame_hook(w);                     /* the thread's hooks (mn_hook_thread) */
    ShowWindow(w, SW_SHOWNOACTIVATE);

    memset(&a, 0, sizeof a);
    a.caption = "Choose Directory";
    sound_mark();
    run(&a, "Windows is unable to read drive a:. Make sure there is a disk in the drive "
            "and that the disk is formatted and free of errors.");
    check(a.found, "S1 the box came up", NULL);
    sound_check("S1 the Windows 95 sound, once");
    check(a.sub, "S1 taken as a box (mb_proc)", NULL);
    check(a.framed, "S1 Windows 95 frame (frame hook)", NULL);
    wsprintfA(det, "kind %d", a.kind);
    check(a.kind == MB_ICONEXCLAMATION + 1, "S1 its kind told by its icon", det);
    check(a.corner, "S1 client #C0C0C0", NULL);
    check(a.text, "S1 text on #C0C0C0 (no panel / strip)", NULL);
    sm_cases(w);
    {
        int n = sm_patch_module(LoadLibraryA("comdlg32.dll"));
        wsprintfA(det, "%d", n);
        check(n >= 1, "S6 this Windows' comdlg32 asks the shell for its messages: patched", det);
    }
    {
        HANDLE th = CreateThread(NULL, 0, sm_plain_thread, &b, 0, NULL);
        WaitForSingleObject(th, 15000);
        CloseHandle(th);
        check(b.found && g_sm_tiedui && !b.sub, "S5 a thread with no framed window: Windows' task dialog", NULL);
    }
    DestroyWindow(w);

    {   /* S3: a stand-in box: a popup with an icon static 0x14 */
        HWND f = CreateWindowExA(0, "STATIC", "", WS_POPUP, 0, 0, 100, 100, NULL, NULL, wc.hInstance, NULL);
        HWND st = CreateWindowExA(0, "STATIC", "", WS_CHILD | SS_ICON, 0, 0, 32, 32, f,
                                  (HMENU)(INT_PTR)MB_ICON_ID, wc.hInstance, NULL);
        HICON copy = CopyIcon(LoadIconA(NULL, IDI_EXCLAMATION));   /* the same picture, another handle */
        UINT k;
        SetWindowPos(st, NULL, 0, 0, 32, 32, SWP_NOZORDER);
        SendMessageA(st, STM_SETICON, (WPARAM)copy, 0);
        SetWindowPos(st, NULL, 0, 0, 32, 32, SWP_NOZORDER);
        k = mb_guess_icon(f);
        wsprintfA(det, "copy %p shared %p kind %u", (void *)copy, (void *)LoadIconA(NULL, IDI_EXCLAMATION), k);
        check(copy != LoadIconA(NULL, IDI_EXCLAMATION) && k == MB_ICONEXCLAMATION + 1,
              "S3 a separate copy of the warning icon: still the warning kind", det);
        SendMessageA(st, STM_SETICON, (WPARAM)LoadIconA(NULL, IDI_APPLICATION), 0);
        SetWindowPos(st, NULL, 0, 0, 32, 32, SWP_NOZORDER);
        k = mb_guess_icon(f);
        wsprintfA(det, "kind %u", k);
        check(k == 0, "S3 the application icon: no kind", det);
        DestroyWindow(f);
        DestroyIcon(copy);
    }
    printf(fails ? "%d FAIL\n" : "PASSED\n", fails);
    return fails ? 1 : 0;
}
