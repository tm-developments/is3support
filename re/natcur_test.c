/* Harness: the user's own pointer over one of Windows' own windows in setup,
 * set straight away (src32/w95ui.c my_msgcall; owner, 10 x64 at 150 %,
 * 2026-12-02: over Map Network Drive the pointer flipped between the user's
 * arrow and Windows 95's).  The system classes carry the Windows 95 cursors
 * in setup's processes; DefWindowProc's WM_SETCURSOR sets the class cursor
 * inside the kernel, so the old way put Windows 95's arrow on the screen for
 * an instant before the user's was put back (probe native_fixups).  Now,
 * in the client area, the user's is set directly (native_direct).
 *   N1  a Windows'-own Static window, client area: the user's arrow, set
 *       directly, no Windows 95 cursor first (native_fixups unchanged)
 *   N2  an Edit: the user's I-beam, directly
 *   N3  a child whose parent answers WM_SETCURSOR itself: the parent's
 *       choice stands (asked first, as DefWindowProc does)
 *   N4  setup's own Static (not Windows' own): Windows 95's arrow
 *   N5-N7 the classes the user's while Windows' own window is in front
 *   N8  (MSI5 round) setup's Edit in its dialog: one cursor set, not the
 *       dialog's arrow first (the arrow flashing over Choose Directory)
 *   N9  a front wrongly judged Windows' own is judged again
 * Shadow faked (w95ui_test_shadow): the desktop's own setting untouched.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -D_WIN32_WINNT=0x0600 -I../src32 -o natcur_test.exe
 *     natcur_test.c ../src32/w95ui.c ../src32/stubhook.c ../src32/w95icons.res
 * usage: natcur_test   (skips under High Contrast or an enlarged pointer) */
#include <windows.h>
#include <stdio.h>
#include "w95ui.h"

static int fails;
static void check(int ok, const char *what, const char *det)
{
    printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", what, det ? "  -- " : "", det ? det : "");
    if (!ok) fails++;
}

static BOOL g_on = TRUE;
static BOOL fake_get(void) { return g_on; }
static void fake_set(BOOL on) { g_on = on; }

static HWND g_native[3];
static int n_is(HWND h)
{
    int i;
    for (i = 0; i < 3; i++) if (h && h == g_native[i]) return 1;
    return 0;
}

static HCURSOR g_parent_cur;
static LRESULT CALLBACK parent_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_SETCURSOR) { SetCursor(g_parent_cur); return TRUE; }
    return DefWindowProcA(h, m, w, l);
}

int main(void)
{
    const w95ui_probe *p = w95ui_test_probe();
    HMODULE me = GetModuleHandleA(NULL);
    HCURSOR arrow = LoadCursorA(NULL, IDC_ARROW), ibeam = LoadCursorA(NULL, IDC_IBEAM);
    HWND st, ed, par, kid, mine;
    WNDCLASSA wc;
    int d, f;
    char det[160];

    w95ui_test_shadow(fake_get, fake_set);
    w95ui_init(me, me);
    w95ui_ready(5000);
    if (w95ui_cursor(arrow) == arrow) { printf("skip: no Windows 95 cursors here (High Contrast / big pointer)\n"); return 0; }

    st = CreateWindowExA(0, "Static", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
    ed = CreateWindowExA(0, "Edit", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = parent_proc;
    wc.hInstance = me;
    wc.lpszClassName = "NatcurParent";
    RegisterClassA(&wc);
    par = CreateWindowExA(0, "NatcurParent", "", WS_POPUP, 0, 0, 50, 50, NULL, NULL, me, NULL);
    kid = CreateWindowExA(0, "Static", "", WS_CHILD, 0, 0, 10, 10, par, NULL, NULL, NULL);
    mine = CreateWindowExA(0, "Static", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
    g_native[0] = st; g_native[1] = ed; g_native[2] = kid;
    w95ui_set_native_test(n_is);
    g_parent_cur = LoadCursorA(NULL, IDC_CROSS);

    SetCursor(NULL); d = p->native_direct; f = p->native_fixups;
    DefWindowProcA(st, WM_SETCURSOR, (WPARAM)st, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    wsprintfA(det, "cursor %p (user's %p), direct %d, fix-ups %d", (void *)GetCursor(), (void *)arrow,
              p->native_direct - d, p->native_fixups - f);
    check(GetCursor() == arrow && p->native_direct == d + 1 && p->native_fixups == f,
          "N1 Windows' own Static: the user's arrow, set directly (no Windows 95 one first)", det);

    SetCursor(NULL); d = p->native_direct; f = p->native_fixups;
    DefWindowProcA(ed, WM_SETCURSOR, (WPARAM)ed, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    wsprintfA(det, "cursor %p (user's I-beam %p), direct %d, fix-ups %d", (void *)GetCursor(), (void *)ibeam,
              p->native_direct - d, p->native_fixups - f);
    check(GetCursor() == ibeam && p->native_direct == d + 1 && p->native_fixups == f,
          "N2 Windows' own Edit: the user's I-beam, directly", det);

    SetCursor(NULL);
    DefWindowProcA(kid, WM_SETCURSOR, (WPARAM)kid, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    wsprintfA(det, "cursor %p (the parent's %p)", (void *)GetCursor(), (void *)g_parent_cur);
    check(GetCursor() == g_parent_cur || GetCursor() == w95ui_cursor(g_parent_cur),
          "N3 a child: its parent's answer stands (its cross, either form)", det);

    SetCursor(NULL);
    DefWindowProcA(mine, WM_SETCURSOR, (WPARAM)mine, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    wsprintfA(det, "cursor %p (Windows 95's %p)", (void *)GetCursor(), (void *)w95ui_cursor(arrow));
    check(GetCursor() == w95ui_cursor(arrow), "N4 setup's own Static: Windows 95's arrow", det);

    {   /* N5 / N6 (owner, 10 x64 at 150 %, second run): the system classes carry
         * the user's cursors while one of Windows' own windows is in front */
        HWND nat = CreateWindowExA(WS_EX_TOPMOST, "Static", "natcur Windows' own",
                                   WS_OVERLAPPEDWINDOW | WS_VISIBLE, 80, 80, 300, 160, NULL, NULL, NULL, NULL);
        HWND own = CreateWindowExA(WS_EX_TOPMOST, "NatcurParent", "natcur setup's",
                                   WS_OVERLAPPEDWINDOW | WS_VISIBLE, 420, 80, 300, 160, NULL, NULL, me, NULL);
        HCURSOR c1, c2;
        MSG msg;
        DWORD t0;
        g_native[2] = nat;
        keybd_event(VK_MENU, 0, 0, 0); keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);   /* may take the front */
        int took = 0;
        SetForegroundWindow(nat);
        for (t0 = GetTickCount(); GetTickCount() - t0 < 400; Sleep(10)) {
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
            if (GetForegroundWindow() == nat) took = 1;
        }
        c1 = (HCURSOR)(ULONG_PTR)GetClassLongPtrA(st, GCLP_HCURSOR);
        wsprintfA(det, "front %s; Static's class cursor %p (user's %p)",
                  took ? "Windows' own" : "NOT taken", (void *)c1, (void *)arrow);
        if (!took) printf("skip N5 / N6: Windows did not give the test window the front  -- %s\n", det);
        else check(c1 == arrow && p->cls_user == 1,
                   "N5 Windows' own window in front: the system classes carry the user's cursors", det);
        if (p->cls_user == 1) {   /* N7 (MSI4 round: Choose Directory behind Map Network Drive) */
            int od = p->own_direct;
            SetCursor(NULL);
            DefWindowProcA(mine, WM_SETCURSOR, (WPARAM)mine, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
            wsprintfA(det, "cursor %p (Windows 95's %p), set directly %d", (void *)GetCursor(),
                      (void *)w95ui_cursor(arrow), p->own_direct - od);
            check(GetCursor() == w95ui_cursor(arrow) && p->own_direct == od + 1,
                  "N7 meanwhile setup's own window keeps Windows 95's arrow", det);
            {   /* N8 (MSI5 round: Windows 95's arrow flashing among the I-beams
                 * over Choose Directory's Path box): a child of setup's dialog
                 * sets its own cursor only, not its parent's first */
                HWND dlg = CreateWindowExA(0, "#32770", "", WS_POPUP, 0, 0, 100, 60, NULL, NULL, NULL, NULL);
                HWND box = CreateWindowExA(0, "Edit", "", WS_CHILD | WS_VISIBLE, 5, 5, 80, 20, dlg, NULL, NULL, NULL);
                od = p->own_direct;
                SetCursor(NULL);
                DefWindowProcA(box, WM_SETCURSOR, (WPARAM)box, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
                wsprintfA(det, "cursor %p (Windows 95's I-beam %p), cursors set %d (the dialog's arrow first: 2)",
                          (void *)GetCursor(), (void *)w95ui_cursor(ibeam), p->own_direct - od);
                check(GetCursor() == w95ui_cursor(ibeam) && p->own_direct == od + 1,
                      "N8 setup's Edit in its dialog: Windows 95's I-beam, the dialog's arrow never set", det);
                DestroyWindow(dlg);
            }
            {   /* N9: the front, judged Windows' own, turns out setup's: the
                 * next WM_SETCURSOR in setup's window has it judged again */
                int rf = p->refronts;
                g_native[2] = NULL;                       /* the front is no longer Windows' own */
                DefWindowProcA(mine, WM_SETCURSOR, (WPARAM)mine, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
                for (t0 = GetTickCount(); GetTickCount() - t0 < 500 && p->cls_user; Sleep(10))
                    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                wsprintfA(det, "judged again %d, classes %s", p->refronts - rf,
                          p->cls_user ? "still the user's" : "Windows 95's again");
                check(p->refronts > rf && p->cls_user == 0,
                      "N9 setup's window in front after all: judged again, Windows 95's classes back", det);
                g_native[2] = nat;
            }
        }
        keybd_event(VK_MENU, 0, 0, 0); keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
        {
            int took2 = 0;
            SetForegroundWindow(own);
            for (t0 = GetTickCount(); GetTickCount() - t0 < 400; Sleep(10)) {
                while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                if (GetForegroundWindow() == own) took2 = 1;
            }
            c2 = (HCURSOR)(ULONG_PTR)GetClassLongPtrA(st, GCLP_HCURSOR);
            wsprintfA(det, "front %s; Static's class cursor %p (Windows 95's %p)",
                      took2 ? "setup's" : "NOT taken", (void *)c2, (void *)w95ui_cursor(arrow));
            if (!took2 && p->cls_user == 1)
                printf("skip N6: Windows did not give setup's test window the front  -- %s\n", det);
            else if (took || took2)
                check(c2 == w95ui_cursor(arrow) && p->cls_user == 0,
                      "N6 setup's own window in front: Windows 95's again", det);
        }
        DestroyWindow(nat); DestroyWindow(own);
    }
    w95ui_set_native_test(NULL);
    DestroyWindow(st); DestroyWindow(ed); DestroyWindow(par); DestroyWindow(mine);
    printf(fails ? "FAILED (%d)\n" : "PASSED\n", fails);
    return fails;
}
