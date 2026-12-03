/* Harness for src32/tbar.c's watcher with no ITaskbarList3 (RC49).
 *
 * XP x64 field run (owner, 2026-11-21, RC49-pre2): the uninstaller was not
 * brought forward and About's OK was not focused.  Cause: the watcher
 * returned from each pass, and its thread ended, as soon as the taskbar
 * object could not be made (XP, Vista), so everything else it does went
 * too.  This harness plays that Windows (tbar_test_no_taskbar) on any host:
 *  N1  the engine's main window (a stand-in, class IS3TbMain) is
 *      subclassed by one pass (main_proc: come_forward, click_box, the
 *      restore handling); HEAD: never.
 *  N2  one UNINST.EXE pass brings its progress dialog's first showing
 *      forward while another program (a child of this exe) is in front;
 *      HEAD: the pass returned before the lift.
 *  N3  the real watcher thread keeps running: a second dialog shown
 *      later is brought forward by the thread alone; HEAD: the thread
 *      ended after its first pass.
 *  N4  no progress was set (no taskbar object to set it on).
 * The host's foreground lock timeout is 0 here, so a refused front is
 * never seen (the Sandbox's default is not tested by this harness).
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o notb.exe
 *     notb_test.c ../src32/tbar.c ../src32/w95box.c -lgdi32
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tbar.h"

static int runs, fails;
static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static void pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    MSG m;
    do {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        Sleep(10);
    } while ((LONG)(end - GetTickCount()) > 0);
}

/* ---- the other program: a window that takes the front, and takes it
 * again on WM_APP (with the front window's input attached when refused,
 * as tbar_test's notepad child) ---- */
static void take_front(HWND me)
{
    MSG m;
    int i;
    for (i = 0; i < 50 && GetForegroundWindow() != me; i++) {
        HWND fg = GetForegroundWindow();
        DWORD ft = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
        if (!SetForegroundWindow(me) && ft && AttachThreadInput(GetCurrentThreadId(), ft, TRUE)) {
            SetForegroundWindow(me);
            AttachThreadInput(GetCurrentThreadId(), ft, FALSE);
        }
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        Sleep(20);
    }
    SetWindowPos(me, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static LRESULT CALLBACK other_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_APP) { take_front(h); return 0; }
    if (m == WM_CLOSE) { DestroyWindow(h); PostQuitMessage(0); return 0; }
    return DefWindowProcA(h, m, w, l);
}

static int other_child(void)
{
    WNDCLASSA wc;
    HWND h;
    MSG m;
    UINT_PTR life;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = other_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "NotbOther";
    RegisterClassA(&wc);
    h = CreateWindowExA(0, "NotbOther", "notb other", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                        420, 320, 300, 200, NULL, NULL, wc.hInstance, NULL);
    take_front(h);
    life = SetTimer(NULL, 0, 30000, NULL);       /* never outlive the harness for long */
    {
        int r;
        while ((r = GetMessageA(&m, NULL, 0, 0)) > 0) {
            if (m.message == WM_TIMER && !m.hwnd && m.wParam == life) break;
            DispatchMessageA(&m);
        }
        fprintf(stderr, "child: window %p, GetMessage %d, last 0x%X\n", (void *)h, r, m.message);
    }
    return 0;
}

static HANDLE start_child(void)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char exe[MAX_PATH], cmd[MAX_PATH + 32];
    GetModuleFileNameA(NULL, exe, sizeof exe);
    sprintf(cmd, "\"%s\" -other", exe);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return NULL;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

static HWND progress_dialog(HINSTANCE inst)
{
    HWND d = CreateWindowExA(0, "#32770", "Remove Programs From Your Computer",
                             WS_POPUP | WS_CAPTION | WS_SYSMENU, 150, 150, 320, 200, NULL, NULL,
                             inst, NULL);
    CreateWindowExA(0, "Static", "", WS_CHILD | WS_VISIBLE, 10, 100, 200, 12, d,
                    (HMENU)(ULONG_PTR)711, inst, NULL);
    ShowWindow(d, SW_SHOWNOACTIVATE);
    return d;
}

int main(int argc, char **argv)
{
    const tbar_probe *p = tbar_test_probe();
    HINSTANCE inst = GetModuleHandleA(NULL);
    WNDCLASSA wc;
    HWND mainw, other = NULL, d1, d2;
    HANDLE np;
    int i, lifts, firsts, sets;
    static LONG fake[32];
    static LONG *fake_ptr = fake;
    static BYTE code[128];
    static const BYTE glob[] = { 0x68, 0xC7, 0x02, 0x00, 0x00, 0xFF, 0x35 };
    static const BYTE fill[] = { 0x8B, 0x40, 0x2C, 0x8B, 0x4D, 0x08, 0x0F, 0xAF, 0x41, 0x30,
                                 0x8B, 0x4D, 0x08, 0x99, 0xF7, 0x79, 0x28 };
    static const BYTE flag[] = { 0x68, 0xC7, 0x02, 0x00, 0x00, 0xFF, 0x75, 0x08, 0xE8, 1, 2,
                                 3, 4, 0x83, 0xC4, 0x0C, 0x8B, 0x45, 0x08, 0xC7, 0x40, 0x38,
                                 0x01, 0x00, 0x00, 0x00 };
    LONG **gp = &fake_ptr;

    if (argc > 1 && !strcmp(argv[1], "-other")) return other_child();

    tbar_test_no_taskbar();                      /* XP / Vista */
    tbar_test_class("IS3TbMain");

    /* N1: the main window subclassed */
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = inst;
    wc.hbrBackground = (HBRUSH)(COLOR_APPWORKSPACE + 1);
    wc.lpszClassName = "IS3TbMain";
    RegisterClassA(&wc);
    mainw = CreateWindowExA(0, "IS3TbMain", "notb setup", WS_POPUP | WS_CAPTION | WS_SYSMENU |
                            WS_VISIBLE, 100, 100, 400, 300, NULL, NULL, inst, NULL);
    pump(100);
    sets = p->sets;
    tbar_test_tick();
    check("N1 no taskbar object: the main window is found", p->main == mainw);
    check("N1 ... and subclassed all the same (main_proc)", tbar_test_main_hooked(mainw));
    DestroyWindow(mainw);
    tbar_test_tick();
    pump(100);

    /* N2: the uninstaller's progress dialog brought forward by one pass */
    memcpy(code, glob, sizeof glob);
    memcpy(code + 7, &gp, sizeof gp);
    memcpy(code + 20, fill, sizeof fill);
    memcpy(code + 50, flag, sizeof flag);
    check("N2 the stand-in bar structure is found", tbar_uninst_layout(code, code + sizeof code));
    fake[0x28 / 4] = 60;  fake[0x2C / 4] = 0;  fake[0x38 / 4] = 0;
    np = start_child();
    for (i = 0; np && i < 60 && !(other = FindWindowA("NotbOther", "notb other")); i++) pump(50);
    pump(400);
    {
        char t[64] = "", c[64] = "";
        HWND fg = GetForegroundWindow();
        if (fg) { GetWindowTextA(fg, t, sizeof t); GetClassNameA(fg, c, sizeof c); }
        printf("        other %p, in front %p \"%s\" (%s)\n", (void *)other, (void *)fg, t, c);
    }
    {
        DWORD pid = 0;
        HWND fg = GetForegroundWindow();
        if (fg) GetWindowThreadProcessId(fg, &pid);
        check("N2 another program in front", fg && pid != GetCurrentProcessId());
    }
    lifts = p->un_lifts;
    d1 = progress_dialog(inst);
    tbar_test_tick_uninst();
    pump(200);
    check("N2 the dialog's first showing given the front with no taskbar (HEAD: never)",
          GetForegroundWindow() == d1 && p->un_lifts == lifts + 1);

    /* N3: the real thread keeps running without a taskbar */
    tbar_test_start_uninst();
    pump(600);                                   /* the thread's first passes */
    /* in front now, this process may hand the front to the other program */
    {
        HWND fg0 = GetForegroundWindow();
        BOOL r = other ? SetForegroundWindow(other) : FALSE;
        pump(300);
        {
            DWORD code = 0;
            if (np) GetExitCodeProcess(np, &code);
            printf("        child exit code %lu (259 = running)\n", (unsigned long)code);
        }
        printf("        before %p (d1 %p), handed to %p: %d, window %d, now %p\n", (void *)fg0,
               (void *)d1, (void *)other, (int)r, other && IsWindow(other),
               (void *)GetForegroundWindow());
    }
    DestroyWindow(d1);
    pump(600);                                   /* it sees no dialog: the next is new */
    check("N3 the other program in front again", other && GetForegroundWindow() == other);
    lifts = p->un_lifts;
    firsts = p->un_firsts;
    d2 = progress_dialog(inst);
    for (i = 0; i < 70 && GetForegroundWindow() != d2; i++) pump(50);   /* UN_LIFT_MS: 3 s of retries */
    printf("        d1 %p, d2 %p, watcher saw %p, lifts %d (was %d), firsts %d, in front %p\n",
           (void *)d1, (void *)d2, (void *)p->main, p->un_lifts, lifts, p->un_firsts,
           (void *)GetForegroundWindow());
    /* Windows may give the new dialog the front itself (this host's lock
     * is 0): then the lift counts nothing, but its first showing is still
     * handled, which only a running thread does. */
    check("N3 a later dialog's first showing handled by the watcher thread alone, in front "
          "(HEAD: thread gone)", GetForegroundWindow() == d2 && p->un_firsts == firsts + 1);
    DestroyWindow(d2);

    check("N4 no progress set (no taskbar object)", p->sets == sets && p->taskbar == 0);

    if (other) PostMessageA(other, WM_CLOSE, 0, 0);
    if (np) { WaitForSingleObject(np, 3000); CloseHandle(np); }
    printf("%s: %d of %d\n", fails ? "FAILED" : "PASSED", runs - fails, runs);
    return fails ? 1 : 0;
}
