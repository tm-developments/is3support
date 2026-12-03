/* Harness for src32/w95ui.c (owner decisions 2026-11-16 / 2026-11-17):
 * Windows 95 sounds, cursors and no cursor shadow in the port's processes.
 * This exe plays the launcher: w95ui_init(own module, own module).
 *  S  sounds: MessageBeep and a message box reach user32's import of
 *     win32u!NtUserMessageBeep, which w95ui answers from a scheme kept
 *     under HKCU\Software\IS3UiTest (the user's own scheme is never read
 *     or written here) without playing: Default Beep -> DING, a silent
 *     event stays silent, Question -> CHORD even when the scheme leaves
 *     it empty (Windows 95's default; owner 2026-11-17) but not under the
 *     "No Sounds" scheme, an event with no entry is left to Windows; W:
 *     with one of Windows' own windows in front (the native test) the beep
 *     is Windows' own (owner, 8.1: Map Network Drive).  Needs win32u.dll (Windows 10 on) and the
 *     sounds built into w95icons.res (make w95sounds).
 *  C  cursors: the user's standard cursors map to user32.dll's own
 *     "(None)" ones; SetCursor, a class this exe registers, and the
 *     system Button / Edit classes all get them; any other cursor is
 *     left alone.  Skipped under High Contrast or an enlarged pointer.
 *     N: a thread marked as Windows' own (w95ui_native_cursors_here) keeps
 *     the user's cursors, even given a Windows 95 one; other threads not.
 *  H  shadow (state faked, the desktop's own setting never touched):
 *     off while one of ours is in front, back on for another program,
 *     not turned on when it was off to begin with, back at exit.
 *  H2 the setup tool's rule (owner 2026-11-29, w95ui_shadow_by_pointer): a
 *     process by the pointer in front does not turn it off; the pointer
 *     over one of its setup windows does, and leaving puts it back.
 * Build (from re/, after make win in src32 with the sounds):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -D_WIN32_WINNT=0x0600 -I../src32 -o w95ui.exe
 *     w95ui_test.c ../src32/w95ui.c ../src32/stubhook.c ../src32/w95icons.res
 * usage: w95ui */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "w95ui.h"

static int runs, fails, skips;
static HCURSOR g_n[3];
static HWND g_n_win;
static int n_is(HWND h) { return h == g_n_win; }
static DWORD WINAPI n_thread(LPVOID p)
{
    HCURSOR arrow = LoadCursorA(NULL, IDC_ARROW);
    (void)p;
    w95ui_native_cursors_here();
    SetCursor(arrow);
    g_n[0] = GetCursor();
    SetCursor(w95ui_cursor(arrow));
    g_n[1] = GetCursor();
    {   /* a system class (its class cursor the Windows 95 one) through DefWindowProc */
        HWND st = CreateWindowExA(0, "Static", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
        SetCursor(NULL);
        if (st) DefWindowProcA(st, WM_SETCURSOR, (WPARAM)st, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
        g_n[2] = GetCursor();
        if (st) DestroyWindow(st);
    }
    return 0;
}
static int h2_ours(HWND h) { (void)h; return 1; }
static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

#define ROOT "Software\\IS3UiTest\\Schemes"

static void scheme(const char *event, const char *value)   /* NULL: no entry */
{
    char k[256];
    HKEY h;
    sprintf(k, ROOT "\\Apps\\.Default\\%s\\.Current", event);
    if (!value) return;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, k, 0, NULL, 0, KEY_SET_VALUE, NULL, &h, NULL)) return;
    RegSetValueExA(h, NULL, 0, REG_SZ, (const BYTE *)value, (DWORD)strlen(value) + 1);
    RegCloseKey(h);
}

static BOOL g_on;           /* the faked shadow setting */
static int  g_sets;
static BOOL fake_get(void) { return g_on; }
static void fake_set(BOOL on) { g_on = on; g_sets++; }

static VOID CALLBACK closer(HWND h, UINT m, UINT_PTR id, DWORD t)
{
    HWND box = FindWindowA("#32770", "w95ui probe");
    (void)h; (void)m; (void)id; (void)t;
    /* a lone OK is id 2 (IDCANCEL) in user32's boxes, not IDOK (sysbox_test;
     * owner 2026-12-02: this box waited for a click) */
    if (box) {
        PostMessageA(box, WM_COMMAND, IDCANCEL, 0);
        PostMessageA(box, WM_COMMAND, IDOK, 0);
        PostMessageA(box, WM_CLOSE, 0, 0);
    }
}

/* ---- D: clicks on a window disabled by a box (real mouse input) ---- */
static HWND g_dw, g_dx;
static volatile LONG g_nc;
static volatile LONG g_d_done;     /* d_thread finished (or gave up) */
static int g_d[7];
static LRESULT CALLBACK d_cwp(int c, WPARAM w, LPARAM l)
{
    CWPSTRUCT *s = (CWPSTRUCT *)l;
    char cls[16];
    if (c >= 0 && s->message == WM_NCACTIVATE && GetClassNameA(s->hwnd, cls, sizeof cls) &&
        !strcmp(cls, "#32770"))
        InterlockedIncrement(&g_nc);
    return CallNextHookEx(NULL, c, w, l);
}
static void d_click(HWND h, int dx, DWORD dn, DWORD up)
{
    RECT r;
    INPUT in[2];
    GetWindowRect(h, &r);
    SetCursorPos(r.left + dx, (r.top + r.bottom) / 2);
    Sleep(150);
    memset(in, 0, sizeof in);
    in[0].type = in[1].type = INPUT_MOUSE;
    in[0].mi.dwFlags = dn;
    in[1].mi.dwFlags = up;
    SendInput(2, in, sizeof in[0]);
}
static DWORD WINAPI d_thread(LPVOID unused)
{
    const w95ui_probe *p = w95ui_test_probe();
    HWND box = NULL;
    BOOL on = FALSE;
    int plays, i;
    (void)unused;
    for (i = 0; i < 50 && !box; i++) { Sleep(100); box = FindWindowA("#32770", "w95ui disabled"); }
    if (!box) { InterlockedExchange(&g_d_done, 1); return 0; }
    g_d[6] = 1;
    d_click(box, 20, MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP);    /* the box in front */
    Sleep(500);
    plays = p->plays; g_nc = 0;
    d_click(g_dw, 40, MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP);
    Sleep(1300);
    g_d[0] = p->plays == plays + 1 && p->last_sound == W95_SND_DING;
    g_d[1] = g_nc >= 4;
    g_d[2] = SystemParametersInfoA(SPI_GETBEEP, 0, &on, 0) && on;
    plays = p->plays;
    d_click(g_dw, 40, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_RIGHTUP);
    Sleep(1300);
    g_d[3] = p->plays == plays + 1 && p->last_sound == W95_SND_DING;
    d_click(g_dx, 40, MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP);   /* another window in front */
    Sleep(500);
    g_d[4] = GetForegroundWindow() == g_dx;
    plays = p->plays;
    d_click(g_dw, 40, MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP);
    Sleep(800);
    g_d[5] = p->plays == plays && GetForegroundWindow() == box;
    InterlockedExchange(&g_d_done, 1);            /* d_closer presses OK until the box is gone */
    return 0;
}

/* The D box is closed by this timer on the main thread (its message box's
 * own loop runs it): OK pressed every 300 ms once d_thread is done, or
 * after 20 s whatever happened, until the box is gone -- the harness never
 * waits for a person (owner 2026-12-02). */
static DWORD g_d_start;
static VOID CALLBACK d_closer(HWND h, UINT m, UINT_PTR id, DWORD t)
{
    HWND box = FindWindowA("#32770", "w95ui disabled");
    (void)h; (void)m; (void)id; (void)t;
    if (!box || (!g_d_done && GetTickCount() - g_d_start < 20000)) return;
    PostMessageA(box, WM_COMMAND, IDCANCEL, 0);           /* a lone OK's id (closer) */
    PostMessageA(box, WM_COMMAND, IDOK, 0);
    PostMessageA(box, WM_CLOSE, 0, 0);
}

static HWND make(const char *cls)
{
    return CreateWindowExA(0, cls, "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
}

int main(void)
{
    const w95ui_probe *p = w95ui_test_probe();
    HMODULE me = GetModuleHandleA(NULL);
    int sounds = GetModuleHandleA("win32u.dll") &&
                 FindResourceA(me, MAKEINTRESOURCEA(W95_SND_DING), "WAVE") &&
                 FindResourceA(me, MAKEINTRESOURCEA(W95_SND_CHORD), "WAVE");
    DWORD other = 0;

    RegDeleteTreeA(HKEY_CURRENT_USER, "Software\\IS3UiTest");
    scheme(".Default", "ding.wav");
    scheme("SystemHand", "");                        /* silent in the scheme */
    scheme("SystemQuestion", "");                    /* empty, as today's defaults */
    scheme("SystemExclamation", "chord.wav");
    /* SystemAsterisk: no entry */
    w95ui_test_scheme(ROOT);
    g_on = TRUE;
    w95ui_test_shadow(fake_get, fake_set);
    w95ui_init(me, me);
    w95ui_ready(5000);

    /* ---- S ---- */
    if (!sounds) {
        printf("skip S (no win32u.dll or no sounds built in)\n");
        skips++;
    } else {
        UINT_PTR tm;
        MessageBeep(MB_OK);
        check("S Default Beep -> DING", p->last_sound == W95_SND_DING);
        {   /* W: one of Windows' own windows in front: Windows' own sound (owner, 8.1) */
            HWND fw = CreateWindowExA(WS_EX_TOPMOST, "Static", "w95ui windows' own",
                                      WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 60, 300, 200,
                                      NULL, NULL, NULL, NULL);
            int plays;
            g_n_win = fw;
            w95ui_set_native_test(n_is);
            SetForegroundWindow(fw);
            Sleep(100);
            plays = p->plays;
            MessageBeep(MB_OK);
            check("S W Windows' own window in front: Windows' own beep",
                  GetForegroundWindow() == fw && p->plays == plays + 1 && p->last_sound == -1);
            w95ui_set_native_test(NULL);
            MessageBeep(MB_OK);
            check("S W not Windows' own: DING again", p->last_sound == W95_SND_DING);
            DestroyWindow(fw);
            g_n_win = NULL;
        }
        MessageBeep(MB_ICONHAND);
        check("S a silent event stays silent", p->last_sound == 0);
        MessageBeep(MB_ICONQUESTION);
        check("S Question with an empty entry -> CHORD", p->last_sound == W95_SND_CHORD);
        MessageBeep(MB_ICONASTERISK);
        check("S an event with no scheme entry is left to Windows", p->last_sound == -1);
        tm = SetTimer(NULL, 0, 400, closer);
        MessageBoxA(NULL, "w95ui probe", "w95ui probe", MB_ICONEXCLAMATION);
        KillTimer(NULL, tm);
        check("S a message box's Exclamation -> CHORD", p->last_sound == W95_SND_CHORD);
        {
            HKEY h;
            if (!RegCreateKeyExA(HKEY_CURRENT_USER, ROOT, 0, NULL, 0, KEY_SET_VALUE, NULL, &h, NULL)) {
                RegSetValueExA(h, NULL, 0, REG_SZ, (const BYTE *)".None", 6);
                RegCloseKey(h);
            }
            MessageBeep(MB_ICONQUESTION);
            check("S Question under the \"No Sounds\" scheme stays silent", p->last_sound == 0);
        }
    }

    /* ---- D ---- */
    {
        BOOL on = FALSE;
        if (!sounds || !SystemParametersInfoA(SPI_GETBEEP, 0, &on, 0) || !on) {
            printf("skip D (no sounds, or the beep setting is off)\n");
            skips++;
        } else {
            HHOOK hk;
            WNDCLASSA wc;
            memset(&wc, 0, sizeof wc);
            wc.lpfnWndProc = DefWindowProcA;
            wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
            wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
            wc.lpszClassName = "w95uiD";
            RegisterClassA(&wc);
            HANDLE th;
            g_dw = CreateWindowExA(WS_EX_TOPMOST, "w95uiD", "w95ui owner",
                                   WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 60, 700, 500,
                                   NULL, NULL, NULL, NULL);
            g_dx = CreateWindowExA(WS_EX_TOPMOST, "w95uiD", "w95ui other",
                                   WS_OVERLAPPEDWINDOW | WS_VISIBLE, 800, 60, 300, 200,
                                   NULL, NULL, NULL, NULL);
            hk = SetWindowsHookExA(WH_CALLWNDPROC, d_cwp, NULL, GetCurrentThreadId());
            th = CreateThread(NULL, 0, d_thread, NULL, 0, NULL);
            g_d_start = GetTickCount();
            {
                UINT_PTR dt = SetTimer(NULL, 0, 300, d_closer);
                MessageBoxA(g_dw, "w95ui disabled", "w95ui disabled", MB_OK);
                if (dt) KillTimer(NULL, dt);
            }
            if (th) { WaitForSingleObject(th, 5000); CloseHandle(th); }
            UnhookWindowsHookEx(hk);
            DestroyWindow(g_dx);
            DestroyWindow(g_dw);
            check("D the box came up", g_d[6]);
            check("D left click on the disabled owner, box in front -> DING", g_d[0]);
            check("D Windows still flashes the box", g_d[1]);
            check("D the beep setting is back on", g_d[2]);
            check("D right click on the disabled owner -> DING", g_d[3]);
            check("D another window in front", g_d[4]);
            check("D left click that brings the box forward stays silent", g_d[5]);
        }
    }

    /* ---- C ---- */
    {
        HCURSOR arrow = LoadCursorA(NULL, IDC_ARROW), ibeam = LoadCursorA(NULL, IDC_IBEAM);
        HCURSOR m_arrow = w95ui_cursor(arrow), m_ibeam = w95ui_cursor(ibeam);
        if (m_arrow == arrow) {
            printf("skip C (High Contrast or an enlarged pointer: cursors left alone)\n");
            skips++;
        } else {
            WNDCLASSA wc;
            HWND h;
            static BYTE andm[128], xorm[128];
            HCURSOR own;
            memset(andm, 0xFF, sizeof andm);
            own = CreateCursor(me, 0, 0, 32, 32, andm, xorm);
            check("C arrow and I-beam map to other (user32's own) cursors",
                  m_arrow && m_ibeam && m_ibeam != ibeam && m_ibeam != m_arrow);
            check("C any other cursor is left alone", w95ui_cursor(own) == own);
            SetCursor(arrow);
            check("C SetCursor(the user's arrow) shows the Windows 95 arrow", GetCursor() == m_arrow);
            {   /* N2: one window of Windows' own on this thread */
                HWND st = CreateWindowExA(0, "Static", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
                HWND s2 = CreateWindowExA(0, "Static", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
                g_n_win = st;
                w95ui_set_native_test(n_is);
                DefWindowProcA(st, WM_SETCURSOR, (WPARAM)st, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
                check("C N2 a window of Windows' own on our thread: the user's arrow", GetCursor() == arrow);
                DefWindowProcA(s2, WM_SETCURSOR, (WPARAM)s2, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
                check("C N2 another window there: the Windows 95 arrow", GetCursor() == m_arrow);
                w95ui_set_native_test(NULL);
                DestroyWindow(st);
                DestroyWindow(s2);
            }
            {   /* N: a thread of Windows' own keeps the user's (owner 2026-11-29) */
                HANDLE t = CreateThread(NULL, 0, n_thread, NULL, 0, NULL);
                if (t) { WaitForSingleObject(t, 5000); CloseHandle(t); }
                check("C N a thread of Windows' own: SetCursor(the user's arrow) stays the user's", g_n[0] == arrow);
                check("C N there: SetCursor(the Windows 95 arrow) shows the user's", g_n[1] == arrow);
                check("C N there: a system class's cursor through DefWindowProc is the user's", g_n[2] == arrow);
                SetCursor(arrow);
                check("C N this thread still: the Windows 95 arrow", GetCursor() == m_arrow);
            }
            memset(&wc, 0, sizeof wc);
            wc.lpfnWndProc = DefWindowProcA;
            wc.hInstance = me;
            wc.hCursor = ibeam;
            wc.lpszClassName = "W95UiTestClass";
            RegisterClassA(&wc);
            h = make("W95UiTestClass");
            check("C a class this exe registers gets the Windows 95 cursor",
                  h && (HCURSOR)(ULONG_PTR)GetClassLongPtrA(h, GCLP_HCURSOR) == m_ibeam);
            if (h) DestroyWindow(h);
            h = make("Button");
            check("C system class Button: Windows 95 arrow",
                  h && (HCURSOR)(ULONG_PTR)GetClassLongPtrA(h, GCLP_HCURSOR) == m_arrow);
            if (h) DestroyWindow(h);
            h = make("Edit");
            check("C system class Edit: Windows 95 I-beam",
                  h && (HCURSOR)(ULONG_PTR)GetClassLongPtrA(h, GCLP_HCURSOR) == m_ibeam);
            if (h) DestroyWindow(h);
            /* the title bar and frame (DefWindowProc sets those in the kernel) */
            {
                HCURSOR we = LoadCursorA(NULL, IDC_SIZEWE), m_we = w95ui_cursor(we);
                HCURSOR nesw = LoadCursorA(NULL, IDC_SIZENESW), m_nesw = w95ui_cursor(nesw);
                WNDCLASSA wc;
                HWND f;
                memset(&wc, 0, sizeof wc);
                wc.lpfnWndProc = DefWindowProcA;
                wc.hCursor = own;
                wc.lpszClassName = "w95uiF";
                RegisterClassA(&wc);
                f = CreateWindowExA(0, "w95uiF", "frame", WS_OVERLAPPEDWINDOW, 0, 0, 200, 150,
                                    NULL, NULL, NULL, NULL);
                SetCursor(own);
                SendMessageA(f, WM_SETCURSOR, (WPARAM)f, MAKELPARAM(HTCAPTION, WM_MOUSEMOVE));
                check("C title bar: Windows 95 arrow", GetCursor() == m_arrow);
                SetCursor(own);
                SendMessageA(f, WM_SETCURSOR, (WPARAM)f, MAKELPARAM(HTCLOSE, WM_MOUSEMOVE));
                check("C caption button: Windows 95 arrow", GetCursor() == m_arrow);
                SendMessageA(f, WM_SETCURSOR, (WPARAM)f, MAKELPARAM(HTLEFT, WM_MOUSEMOVE));
                check("C left frame: Windows 95 left-right arrow", m_we != we && GetCursor() == m_we);
                SendMessageA(f, WM_SETCURSOR, (WPARAM)f, MAKELPARAM(HTBOTTOMLEFT, WM_MOUSEMOVE));
                check("C corner: Windows 95 diagonal arrow", m_nesw != nesw && GetCursor() == m_nesw);
                SetCursor(m_arrow);
                SendMessageA(f, WM_SETCURSOR, (WPARAM)f, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
                check("C client area: the class cursor, as before", GetCursor() == own);
                DestroyWindow(f);
            }
        }
    }

    /* ---- H ---- */
    GetWindowThreadProcessId(GetShellWindow(), &other);
    if (!other) other = 4;
    g_on = TRUE; g_sets = 0;
    w95ui_test_decide(GetCurrentProcessId());
    check("H ours in front: shadow off", !g_on && g_sets == 1);
    w95ui_test_decide(GetCurrentProcessId());
    check("H ours again: nothing more", !g_on && g_sets == 1);
    w95ui_test_decide(other);
    check("H another program in front: shadow back on", g_on && g_sets == 2);
    g_on = FALSE; g_sets = 0;                           /* the user has it off */
    w95ui_test_decide(GetCurrentProcessId());
    w95ui_test_decide(other);
    check("H shadow off to begin with: never turned on", !g_on && g_sets == 0);
    {   /* H3: a dialog of Windows' own in this process in front (setup's Map
         * Network Drive, owner 2026-11-30): the user's shadow */
        HWND st = CreateWindowExA(0, "Static", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
        HWND s2 = CreateWindowExA(0, "Static", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
        g_on = TRUE; g_sets = 0;
        g_n_win = st;
        w95ui_set_native_test(n_is);
        w95ui_test_front(s2);
        check("H3 a window of setup's in front: shadow off", !g_on);
        w95ui_test_front(st);
        check("H3 Windows' own dialog in front: shadow back on", g_on);
        w95ui_test_front(s2);
        check("H3 setup's again: off", !g_on);
        w95ui_test_decide(other);
        w95ui_set_native_test(NULL);
        DestroyWindow(st);
        DestroyWindow(s2);
    }
    /* ---- H2: this process now goes by the pointer (the tool) ---- */
    g_on = TRUE; g_sets = 0;
    w95ui_shadow_by_pointer(h2_ours);
    w95ui_test_decide(GetCurrentProcessId());
    check("H2 the tool in front: shadow stays on", g_on && g_sets == 0);
    w95ui_test_over(1);
    check("H2 pointer over a tool window: shadow off", !g_on && g_sets == 1);
    w95ui_test_over(0);
    check("H2 pointer elsewhere: shadow back on", g_on && g_sets == 2);
    w95ui_test_over(1);
    w95ui_exit();
    check("H2 at exit: shadow back on", g_on && g_sets == 4);

    RegDeleteTreeA(HKEY_CURRENT_USER, "Software\\IS3UiTest");
    printf("%d/%d passed, %d skipped\n", runs - fails, runs, skips);
    return fails ? 1 : 0;
}
