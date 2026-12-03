/* Harness: Windows' own windows keep their themed frame where setup turns
 * frame theming off (w95box.c w95_retheme_foreign / rt_cwp; owner, XP SP0
 * 2026-11-28: Choose Directory's Network... opened Map Network Drive with a
 * classic caption over its Luna body).
 *
 * The switch (SetThemeAppProperties without STAP_ALLOW_NONCLIENT) only runs
 * without a compositor (XP; Vista / 7 with Aero off).  Windows 11 keeps
 * drawing themed frames whatever the switch says (DWM's non-client
 * rendering stays on: tried), so what XP's uxtheme then draws is for the
 * XP VMs.  Here the harness checks the rule and the order of calls: the
 * switch functions are stand-ins that record each call (the real switch is
 * not touched), and the dialogs count the WM_THEMECHANGED they get and the
 * switch's state at that moment.  w95box.c is included whole.
 *   R0  no hook yet (as before the fix): a Windows module's dialog shown,
 *       nothing sent, switch untouched
 *   R1  with the thread hook: a dialog whose instance is a Windows module
 *       (shell32), shown: one WM_THEMECHANGED, with the switch on
 *   R2  the switch off again after it (on, then off: two calls)
 *   R3  shown again (hide / show): nothing more (once per window)
 *   R4  a dialog of this program's own module: nothing sent
 *   R5  a framed dialog (W95_FRAME_PROP) of a Windows module: nothing sent
 *   R6  a captionless popup of a Windows module: nothing sent
 *   R7  frames not unthemed here (compositor: g_stap_set unset): nothing
 *   R8  Windows' own = System32 / SysWOW64 / WinSxS: shell32 yes, this program
 *       no, <Windows>uninst.exe (the root) no, a WinSxS comctl32 yes
 *   R9  (V1b, XP SP0 2026-11-29: one WM_THEMECHANGED with the switch on left
 *       Map Network Drive a classic-drawn bar) every later message to that
 *       window runs with the switch on, and it is off again after
 *   R10 our own window's message (rt_off_call, as fr_proc / mb_proc) inside
 *       one of them sees the switch off; with it on outside, on again after
 *   R11 when that window is destroyed, a framed window of ours on the thread
 *       gets WM_THEMECHANGED with the switch off; the switch stays off
 *   R12 (owner, XP SP0 2026-11-29, kit CHK18: the tool's Properties, on a
 *       thread of the shell's own, kept the flat bar) a thread with no hooks
 *       of ours (rt_show_hook's event hook only): a dialog of a Windows
 *       module made hidden gets its WM_SHOWWINDOW with the switch on already
 *       (taken at creation: rt_cwp put on the thread), one WM_THEMECHANGED;
 *       HEAD: taken only after it was on screen, WM_SHOWWINDOW with it off
 *   R13 the same thread kind, a dialog made visible (WS_VISIBLE): taken by
 *       the event (one WM_THEMECHANGED, with the switch on)
 *   R14 (owner's XP SP0 DIAG log, kit CHK20: Properties taken at its
 *       WM_SHOWWINDOW still drew the flat bar; XP decides as the window is
 *       made) on such a thread, after its first window, a captioned window
 *       of a Windows module gets WM_NCCREATE and WM_CREATE with the switch
 *       on (rt_cbt); since CHK24 it stays on while the window lives (its
 *       first page is made after creation: owner, XP SP0, CHK23) and goes
 *       off when it is gone (rt_cwpret, never shown); a window of this
 *       program made there: the switch stays off
 *   R16 (owner, XP SP0, CHK23: the tool's Browse... showed a Luna bar for a
 *       moment) on a thread that frames windows of ours (mn_hook_thread), a
 *       Windows module's window is made with the switch off (CHK23: on)
 *   R15 (owner, XP SP0 2026-11-29, kits CHK21 / SUB40: Properties still
 *       flat) on such a thread a re-themed window keeps the switch on for
 *       its whole life, seen from another thread while it is up; off again
 *       once it is gone (CHK22: on only inside its own messages)
 *   (R17 / R18, the Common Controls 6 pages of CHK26 .. CHK34, went with
 *   their code in CHK35)
 *   R19 (owner 2026-11-29: the cursor shadow only over setup's windows)
 *       w95_window_is_setups: this program's window yes, a Windows module's
 *       no, the same framed by us yes, re-themed (Windows' own) no, a menu
 *       window yes
 *   R20 (owner, XP SP0, CHK32: the tool's right-drag drop menu came up in
 *       Windows 95 style but empty) in the tool's mode (w95_menus_all_ours),
 *       a popup menu owned by a plain window no one attached: the owner is
 *       attached as the menu opens, the menu converted, and its items
 *       measured with a size (CHK32: converted with no one to measure or
 *       draw them); given back after
 *   R21 (owner, XP SP0: Confirm File Delete over the tool's Browse... flat)
 *       in the tool's mode, on its own thread: a Windows module's dialog
 *       owned by a Windows module's dialog is marked Windows' own, its
 *       WM_INITDIALOG sees the switch on, it is not a setup window, and the
 *       thread is not given the user's cursors; off and unmarked after.
 *       One owned by this program's window (Browse... itself): not marked
 *   R25 (owner, XP SP0 2026-12-01, kit CHK53: Map Network Drive's second
 *       Browse For Folder flat, after a path that does not exist) a window
 *       of Windows' own comes and goes on a hookless thread while a message
 *       of a re-themed window runs: the switch stays on there (CHK53: off),
 *       and is off once that message is done
 *   R26 a Windows module's dialog owned by a re-themed window, made with the
 *       switch off on a thread of ours: on at its WM_INITDIALOG and while
 *       it lives, off after (CHK53: off); owned by a framed one: off
 * Build (from re/):
 *   R23 (owner, 7: setup's Map Network Drive kept the Windows 95 pointers)
 *      w95_window_is_windows_own: a Windows module's dialog yes, a control in
 *      it yes, this program's no, one framed by us no
 *   R22 (owner, Vista and 7, CHK41: Properties' pages gray) the first window
 *      of its thread, a Windows module's dialog: the switch is on from its
 *      create event, before WM_INITDIALOG; HEAD: off
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o retheme.exe retheme_test.c -lgdi32
 * usage: retheme */
#include "../src32/w95box.c"
#include <stdio.h>

static int fails;
static DWORD g_flags = 0x7;                       /* STAP_ALLOW_NONCLIENT | CONTROLS | WEBCONTENT */
static int g_sets;
static DWORD g_set_log[16];

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static DWORD WINAPI fake_get(void) { return g_flags; }
static void WINAPI fake_set(DWORD f)
{
    if (g_sets < 16) g_set_log[g_sets] = f;
    g_sets++;
    g_flags = f;
}

/* per dialog: [0] WM_THEMECHANGED count, [1] the switch's state then */
static void r25_run(void);
static INT_PTR CALLBACK dlgp(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)w; (void)l;
    if (m == WM_USER + 9)                         /* R9: the switch as this message runs */
        SetPropA(h, "rt_now", (HANDLE)(ULONG_PTR)(g_flags | 0x100));
    if (m == WM_USER + 10) {                      /* R10: one of ours reached from inside */
        SetWindowLongPtrA(h, DWLP_MSGRESULT, SendMessageA((HWND)w, WM_USER + 11, 0, 0));
        return TRUE;
    }
    if (m == WM_USER + 12) r25_run();             /* R25: in a message of Windows' own */
    if (m == WM_SHOWWINDOW && w)                  /* R12: the switch as it is shown */
        SetPropA(h, "rt_show", (HANDLE)(ULONG_PTR)(g_flags | 0x100));
    if (m == 0x031A) {
        LONG_PTR n = GetWindowLongPtrA(h, DWLP_USER);
        SetWindowLongPtrA(h, DWLP_USER, n + 1);
        SetPropA(h, "rt_state", (HANDLE)(ULONG_PTR)(g_flags | 0x100));
    }
    return m == WM_INITDIALOG;
}

static HWND make_dlg(HINSTANCE inst, DWORD style)
{
    static WORD tmpl[64];
    DLGTEMPLATE *t = (DLGTEMPLATE *)tmpl;
    memset(tmpl, 0, sizeof tmpl);
    t->style = style;
    t->cx = 160; t->cy = 80;
    return CreateDialogIndirectParamA(inst, t, NULL, dlgp, 0);
}

static int sent(HWND h) { return (int)GetWindowLongPtrA(h, DWLP_USER); }

/* R10: "our" window: its procedure goes through rt_off_call as fr_proc does */
static LRESULT ours_main(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_USER + 11) return (LRESULT)(g_flags | 0x100);
    return DefWindowProcA(h, m, w, l);
}
static LRESULT CALLBACK ours_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return rt_off_call(ours_main, h, m, w, l);
}
static DWORD state_then(HWND h) { return (DWORD)(ULONG_PTR)GetPropA(h, "rt_state") & 0xFF; }

#define CAPDLG (WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME)

/* R12 / R13: a thread of "the shell's": no hooks of ours on it */
static HINSTANCE g_shell;
static DWORD g_r12[4];                            /* show state, sent; visible-made sent, state */
/* R14: the switch as a window is made */
static DWORD g_r14[5];                            /* nccreate, create, alive; ours nccreate; gone */
static LRESULT CALLBACK r14_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    int ours = GetWindowLongPtrA(h, GWLP_HINSTANCE) == (LONG_PTR)GetModuleHandleA(NULL);
    if (m == WM_NCCREATE) g_r14[ours ? 3 : 0] = g_flags | 0x100;
    if (m == WM_CREATE && !ours) g_r14[1] = g_flags | 0x100;
    return DefWindowProcA(h, m, w, l);
}

static DWORD WINAPI r14_thread(LPVOID p)
{
    WNDCLASSA wc;
    HWND first, h;
    (void)p;
    first = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);  /* the stub */
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = r14_proc;
    wc.hInstance = g_shell;
    wc.lpszClassName = "r14_shell";
    RegisterClassA(&wc);
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "r14_ours";
    RegisterClassA(&wc);
    h = CreateWindowA("r14_shell", "R14", WS_OVERLAPPEDWINDOW, 0, 0, 200, 100, NULL, NULL, g_shell, NULL);
    g_r14[2] = g_flags | 0x100;
    if (h) DestroyWindow(h);
    g_r14[4] = g_flags | 0x100;
    h = CreateWindowA("r14_ours", "R14", WS_OVERLAPPEDWINDOW, 0, 0, 200, 100, NULL, NULL,
                      GetModuleHandleA(NULL), NULL);
    if (h) DestroyWindow(h);
    if (first) DestroyWindow(first);
    return 0;
}


/* R16: a thread of ours: hooked by the event first (rt_hook_thread), then
 * its menus (mn_hook_thread), then a Windows module's window made */
static DWORD g_r16;
static DWORD WINAPI r16_thread(LPVOID p)
{
    HWND first, h;
    (void)p;
    first = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
    mn_hook_thread();
    h = CreateWindowA("r14_shell", "R16", WS_OVERLAPPEDWINDOW, 0, 0, 200, 100, NULL, NULL, g_shell, NULL);
    g_r16 = g_r14[0];
    if (h) DestroyWindow(h);
    if (first) DestroyWindow(first);
    return 0;
}

/* R20: a right-drag's drop menu, played by a plain window's TrackPopupMenu */
static int g_r20_attached, g_r20_conv, g_r20_h;
static HMENU g_r20_menu;
static HWND g_r20_owner;
static void CALLBACK r20_tick(HWND h, UINT m, UINT_PTR id, DWORD t)
{
    MEASUREITEMSTRUCT mi;
    (void)m; (void)t;
    KillTimer(h, id);
    g_r20_attached = w95_prop_get(g_r20_owner, W95_MENU_PROP) != NULL;
    g_r20_conv = mn_find(g_r20_menu) >= 0;
    memset(&mi, 0, sizeof mi);
    mi.CtlType = ODT_MENU;
    mi.itemID = 0x7001;
    {   /* the owner answers for the converted item now */
        MENUITEMINFOA ii;
        memset(&ii, 0, sizeof ii);
        ii.cbSize = sizeof ii;
        ii.fMask = MIIM_DATA;
        GetMenuItemInfoA(g_r20_menu, 0, TRUE, &ii);
        mi.itemData = ii.dwItemData;
    }
    SendMessageA(g_r20_owner, WM_MEASUREITEM, 0, (LPARAM)&mi);
    g_r20_h = (int)mi.itemHeight;
    EndMenu();
}

static DWORD WINAPI r20_thread(LPVOID unused)
{
    HWND o = CreateWindowA("STATIC", "", WS_POPUP | WS_VISIBLE, 10, 10, 50, 50, NULL, NULL, NULL, NULL);
    HMENU pm = CreatePopupMenu();
    char what2[200];
    MENUITEMINFOA ii;
    (void)unused;
    AppendMenuA(pm, MF_STRING, 0x7001, "Open &With");
    AppendMenuA(pm, MF_STRING, 0x7002, "Cancel");
    g_r20_menu = pm;
    g_r20_owner = o;
    mn_hook_thread();
    SetForegroundWindow(o);
    SetTimer(o, 1, 300, r20_tick);
    TrackPopupMenu(pm, TPM_RETURNCMD, 30, 30, 0, o, NULL);
    sprintf(what2, "R20 a drop menu's owner attached %d, menu converted %d, an item measured %d px high",
            g_r20_attached, g_r20_conv, g_r20_h);
    check(g_r20_attached && g_r20_conv && g_r20_h > 0, what2);
    memset(&ii, 0, sizeof ii);
    ii.cbSize = sizeof ii;
    ii.fMask = MIIM_TYPE;
    GetMenuItemInfoA(pm, 0, TRUE, &ii);
    check(!(ii.fType & MFT_OWNERDRAW) && mn_find(pm) < 0, "R20 the menu given back after");
    DestroyMenu(pm);
    DestroyWindow(o);
    return 0;
}

static int g_r21[7], g_r21_thread;
static DWORD g_r21_init;
static void r21_on_thread(void) { g_r21_thread++; }
static INT_PTR CALLBACK r21_dlgp(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)h; (void)w;
    if (m == WM_INITDIALOG && l) g_r21_init = g_flags | 0x100;
    return m == WM_INITDIALOG;
}
/* R25 */
static HANDLE g_r15_up, g_r15_go;
static DWORD WINAPI r15_thread(LPVOID p);
static DWORD g_r25[3];
static void r25_run(void)
{
    HANDLE t;
    g_r15_up = CreateEventA(NULL, TRUE, FALSE, NULL);
    g_r15_go = CreateEventA(NULL, TRUE, FALSE, NULL);
    t = CreateThread(NULL, 0, r15_thread, NULL, 0, NULL);
    WaitForSingleObject(g_r15_up, 10000);
    g_r25[0] = g_flags | 0x100;
    SetEvent(g_r15_go);
    if (t) { WaitForSingleObject(t, 10000); CloseHandle(t); }
    g_r25[1] = g_flags | 0x100;
}
static int g_r24[6];
/* Copying...: the shell's progress dialog, on a thread of its own */
static DWORD WINAPI r24_copy(LPVOID p)
{
    HWND h = make_dlg(g_shell, CAPDLG), h2 = make_dlg(g_shell, CAPDLG);
    (void)p;
    rt_hook_thread();
    LoadLibraryA("comctl32.dll");
    {
        typedef void (WINAPI *Icc_t)(void);
        Icc_t f = (Icc_t)(void (*)(void))GetProcAddress(GetModuleHandleA("comctl32.dll"), "InitCommonControls");
        if (f) f();
    }
    g_r24[5] = CreateWindowExA(0, "SysAnimate32", "", WS_CHILD, 0, 0, 10, 10, h, NULL, NULL, NULL) != NULL;
    ShowWindow(h, SW_SHOWNA);
    g_r24[3] = GetWindow(h, GW_OWNER) != NULL && !IsWindowVisible(GetWindow(h, GW_OWNER));
    ShowWindow(h2, SW_SHOWNA);
    g_r24[4] = GetWindow(h2, GW_OWNER) == NULL;
    DestroyWindow(h);
    DestroyWindow(h2);
    return 0;
}

static DWORD WINAPI r21_thread(LPVOID p)
{
    static WORD tm[32];
    DLGTEMPLATE *d = (DLGTEMPLATE *)tm;
    HWND mine, browse, del;
    (void)p;
    d->style = CAPDLG;
    d->cx = 80; d->cy = 40;
    mn_hook_thread();
    mine = make_dlg(GetModuleHandleA(NULL), CAPDLG);
    browse = CreateDialogIndirectParamA(g_shell, d, mine, r21_dlgp, 0);
    g_r21[0] = w95_window_is_foreign(browse);
    del = CreateDialogIndirectParamA(g_shell, d, browse, r21_dlgp, 1);
    g_r21[1] = w95_window_is_foreign(del);
    g_r21[2] = (int)(g_r21_init & 1);
    g_r21[3] = w95_window_is_setups(del);
    g_r21[4] = g_r21_thread;
    DestroyWindow(del);
    g_r21[5] = (int)(g_flags & 1);
    del = CreateDialogIndirectParamA(g_shell, d, NULL, r21_dlgp, 1);    /* Confirm File Replace */
    g_r21[6] = w95_window_is_foreign(del);
    /* R24: tied to the front window of ours from its show */
    w95_prop_set(browse, W95_FRAME_PROP, (void *)(ULONG_PTR)GetWindowLongPtrA(browse, GWLP_WNDPROC));
    ShowWindow(browse, SW_SHOWNA);
    ShowWindow(del, SW_SHOWNA);
    g_r24[0] = GetWindow(del, GW_OWNER) == browse;
    g_r24[1] = !IsWindowEnabled(browse);
    SetWindowPos(del, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_HIDEWINDOW);
    g_r24[2] = IsWindowEnabled(browse);
    DestroyWindow(del);
    w95_prop_del(browse, W95_FRAME_PROP);
    DestroyWindow(browse);
    DestroyWindow(mine);
    return 0;
}

/* R15: a window of Windows' own up on a hookless thread */
static DWORD WINAPI r15_thread(LPVOID p)
{
    HWND h = make_dlg(g_shell, CAPDLG);
    MSG m;
    (void)p;
    ShowWindow(h, SW_SHOWNA);
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    SetEvent(g_r15_up);
    WaitForSingleObject(g_r15_go, 10000);
    DestroyWindow(h);
    return 0;
}

static DWORD WINAPI r12_thread(LPVOID p)
{
    HWND h = make_dlg(g_shell, CAPDLG);
    MSG m;
    (void)p;
    ShowWindow(h, SW_SHOWNA);
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    g_r12[0] = (DWORD)(ULONG_PTR)GetPropA(h, "rt_show");
    g_r12[1] = (DWORD)sent(h);
    DestroyWindow(h);
    h = make_dlg(g_shell, CAPDLG | WS_VISIBLE);
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    g_r12[2] = (DWORD)sent(h);
    g_r12[3] = state_then(h);
    DestroyWindow(h);
    return 0;
}

static int g_r22[3];
static DWORD WINAPI r22_thread(LPVOID p)
{
    HWND h = make_dlg((HINSTANCE)GetModuleHandleA("shell32.dll"), CAPDLG);
    MSG m;
    (void)p;
    PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE);
    rt_show_event(NULL, 0x8000, h, 0, 0, 0, 0);          /* its create event, hidden */
    g_r22[0] = w95_prop_get(h, W95_RTLIVE_PROP) != NULL;
    g_r22[1] = (int)(g_flags & 1);
    DestroyWindow(h);
    g_r22[2] = (int)(g_flags & 1);
    return 0;
}

int main(void)
{
    HINSTANCE shell = (HINSTANCE)LoadLibraryA("shell32.dll");
    HWND a, b, c, d, z;
    char what[300];

    if (!shell) { printf("no shell32\n"); return 2; }

    /* R7 / R0: before frames are unthemed here, and before the hook */
    rt_cwp(HC_ACTION, 0, 0);                      /* harmless with nothing */
    z = make_dlg(shell, CAPDLG);
    w95_retheme_foreign(z);
    sprintf(what, "R7 no switch kept (compositor): nothing sent (%d), no switch call (%d)", sent(z), g_sets);
    check(sent(z) == 0 && g_sets == 0, what);
    g_stap_get = fake_get;                        /* what w95_untheme_frames keeps */
    g_stap_set = fake_set;
    g_flags = 0x6;                                /* the switch as setup left it: off */
    ShowWindow(z, SW_SHOWNA);
    sprintf(what, "R0 no hook yet: shown, nothing sent (%d), no switch call (%d)", sent(z), g_sets);
    check(sent(z) == 0 && g_sets == 0, what);
    DestroyWindow(z);

    mn_hook_thread();                             /* the thread's hooks, rt_cwp with them */

    a = make_dlg(shell, CAPDLG);
    ShowWindow(a, SW_SHOWNA);
    sprintf(what, "R1 a Windows module's dialog shown: %d WM_THEMECHANGED, switch then %lu (want 1, on)",
            sent(a), (unsigned long)state_then(a));
    check(sent(a) == 1 && (state_then(a) & 1), what);
    sprintf(what, "R2 the switch off again: first calls (%lu, %lu), now %lu",
            (unsigned long)g_set_log[0], (unsigned long)g_set_log[1], (unsigned long)g_flags);
    check(g_sets >= 2 && (g_set_log[0] & 1) && !(g_set_log[1] & 1) && !(g_flags & 1), what);
    ShowWindow(a, SW_HIDE);
    ShowWindow(a, SW_SHOWNA);
    sprintf(what, "R3 shown again: still %d WM_THEMECHANGED (once per window), switch now %lu",
            sent(a), (unsigned long)g_flags);
    check(sent(a) == 1 && !(g_flags & 1), what);

    SendMessageA(a, WM_USER + 9, 0, 0);
    sprintf(what, "R9 a later message to it: switch then %lu (want on), now %lu (want off)",
            (unsigned long)((DWORD)(ULONG_PTR)GetPropA(a, "rt_now") & 0xFF), (unsigned long)g_flags);
    check(((DWORD)(ULONG_PTR)GetPropA(a, "rt_now") & 0x101) == 0x101 && !(g_flags & 1), what);

    {
        WNDCLASSA wc;
        HWND o;
        DWORD in;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = ours_proc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.lpszClassName = "rt_ours";
        RegisterClassA(&wc);
        o = CreateWindowA("rt_ours", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, wc.hInstance, NULL);
        in = (DWORD)SendMessageA(a, WM_USER + 10, (WPARAM)o, 0);
        sprintf(what, "R10 ours inside it: switch then %lu (want off), now %lu (want off)",
                (unsigned long)(in & 0xFF), (unsigned long)g_flags);
        check((in & 0x100) && !(in & 1) && !(g_flags & 1), what);
        g_flags |= 1;                                 /* and with it on outside: */
        g_rt_live = 1;                                /* (one of Windows' own live) */
        in = (DWORD)SendMessageA(o, WM_USER + 11, 0, 0);
        sprintf(what, "R10 ours with the switch on: off inside (%lu), on again after (%lu)",
                (unsigned long)(in & 0xFF), (unsigned long)g_flags);
        check((in & 0x100) && !(in & 1) && (g_flags & 1), what);
        g_flags &= ~1u;
        g_rt_live = 0;
        DestroyWindow(o);
    }

    b = make_dlg(GetModuleHandleA(NULL), CAPDLG);
    ShowWindow(b, SW_SHOWNA);
    sprintf(what, "R4 this program's own dialog: %d sent", sent(b));
    check(sent(b) == 0 && !w95_prop_get(b, W95_RETHEME_PROP), what);

    c = make_dlg(shell, CAPDLG);
    w95_prop_set(c, W95_FRAME_PROP, (void *)1);  /* framed (the prop is what the rule reads) */
    ShowWindow(c, SW_SHOWNA);
    sprintf(what, "R5 a framed dialog of a Windows module: %d sent", sent(c));
    check(sent(c) == 0 && !w95_prop_get(c, W95_RETHEME_PROP), what);

    d = make_dlg(shell, WS_POPUP | WS_BORDER);
    ShowWindow(d, SW_SHOWNA);
    sprintf(what, "R6 a captionless popup of a Windows module: %d sent", sent(d));
    check(sent(d) == 0 && !w95_prop_get(d, W95_RETHEME_PROP), what);

    /* R11: a (Windows' own) goes; c is "ours" (the framed prop) on this thread */
    DestroyWindow(a);
    sprintf(what, "R11 Windows' own gone: ours told %d time(s), switch then %lu (want off), now %lu",
            sent(c), (unsigned long)state_then(c), (unsigned long)g_flags);
    check(sent(c) == 1 && GetPropA(c, "rt_state") && !(state_then(c) & 1) && !(g_flags & 1), what);
    w95_prop_del(c, W95_FRAME_PROP);

    /* R8: Windows' own = System32 / SysWOW64 / WinSxS, not the Windows
     * folder's root (UNINST.EXE runs as <Windows>\uninst.exe) */
    {
        char dir[MAX_PATH], win[MAX_PATH], p[MAX_PATH];
        UINT n = GetWindowsDirectoryA(win, MAX_PATH);
        (void)n;
        check(!w95_module_is_windows(GetModuleHandleA(NULL)), "R8 this program is not Windows' own");
        check(w95_module_is_windows((HINSTANCE)shell), "R8 shell32 (SysWOW64 / System32) is Windows' own");
        GetSystemDirectoryA(dir, MAX_PATH);
        lstrcpyA(p, win); lstrcatA(p, "\\uninst.exe");
        check(!w95_path_under(p, dir, (UINT)lstrlenA(dir)), "R8 <Windows>\\uninst.exe is not under System32");
        lstrcpyA(dir, win); lstrcatA(dir, "\\WinSxS");
        lstrcpyA(p, dir); lstrcatA(p, "\\x86_microsoft.windows.common-controls\\comctl32.dll");
        check(w95_path_under(p, dir, (UINT)lstrlenA(dir)), "R8 a WinSxS comctl32 is under WinSxS");
    }

    /* R12 / R13: rt_show_hook, then a new thread */
    {
        HANDLE t;
        g_shell = shell;
        rt_show_hook();
        t = CreateThread(NULL, 0, r12_thread, NULL, 0, NULL);
        if (t) { WaitForSingleObject(t, 10000); CloseHandle(t); }
        sprintf(what, "R12 made hidden on a hookless thread: WM_SHOWWINDOW with the switch %s, %lu WM_THEMECHANGED",
                (g_r12[0] & 0x100) ? ((g_r12[0] & 1) ? "on" : "off") : "(not seen)", (unsigned long)g_r12[1]);
        check((g_r12[0] & 0x101) == 0x101 && g_r12[1] == 1, what);
        sprintf(what, "R13 made visible there: %lu WM_THEMECHANGED, switch then %lu (want 1, on)",
                (unsigned long)g_r12[2], (unsigned long)g_r12[3]);
        check(g_r12[2] == 1 && (g_r12[3] & 1), what);
        check(!(g_flags & 1), "R12 the switch off again after");
        t = CreateThread(NULL, 0, r14_thread, NULL, 0, NULL);
        if (t) { WaitForSingleObject(t, 10000); CloseHandle(t); }
        sprintf(what, "R14 made on such a thread: WM_NCCREATE switch %lx, WM_CREATE %lx, alive %lx (want on), gone %lx (want off)",
                (unsigned long)g_r14[0], (unsigned long)g_r14[1], (unsigned long)g_r14[2], (unsigned long)g_r14[4]);
        check((g_r14[0] & 0x101) == 0x101 && (g_r14[1] & 0x101) == 0x101 && (g_r14[2] & 0x101) == 0x101 &&
              (g_r14[4] & 0x101) == 0x100, what);
        sprintf(what, "R14 this program's window there: WM_NCCREATE switch %lx (want off)", (unsigned long)g_r14[3]);
        check((g_r14[3] & 0x101) == 0x100, what);
        {
            DWORD up, after;
            g_r15_up = CreateEventA(NULL, TRUE, FALSE, NULL);
            g_r15_go = CreateEventA(NULL, TRUE, FALSE, NULL);
            t = CreateThread(NULL, 0, r15_thread, NULL, 0, NULL);
            WaitForSingleObject(g_r15_up, 10000);
            up = g_flags;
            SetEvent(g_r15_go);
            if (t) { WaitForSingleObject(t, 10000); CloseHandle(t); }
            after = g_flags;
            sprintf(what, "R15 while it is up the switch is %s (want on), after it %s (want off)",
                    (up & 1) ? "on" : "off", (after & 1) ? "on" : "off");
            check((up & 1) && !(after & 1), what);
        }
        g_r14[0] = 0;
        t = CreateThread(NULL, 0, r16_thread, NULL, 0, NULL);
        if (t) { WaitForSingleObject(t, 10000); CloseHandle(t); }
        sprintf(what, "R16 a thread of ours: a Windows module's window made with the switch %lx (want off)",
                (unsigned long)g_r16);
        check((g_r16 & 0x101) == 0x100 && !(g_flags & 1), what);
    }

    {   /* R25, R26 */
        static WORD tm[32];
        DLGTEMPLATE *dt = (DLGTEMPLATE *)tm;
        HWND k, a2 = make_dlg(shell, CAPDLG);
        ShowWindow(a2, SW_SHOWNA);
        dt->style = CAPDLG;
        dt->cx = 80; dt->cy = 40;
        SendMessageA(a2, WM_USER + 12, 0, 0);
        sprintf(what, "R25 a Windows' window of another thread gone inside a message: switch %lx (want on), "
                "after the message %lu (want off)", (unsigned long)g_r25[1], (unsigned long)g_flags);
        check((g_r25[0] & 0x101) == 0x101 && (g_r25[1] & 0x101) == 0x101 && !(g_flags & 1), what);
        g_r21_init = 0;
        k = CreateDialogIndirectParamA(shell, dt, a2, r21_dlgp, 1);
        sprintf(what, "R26 a dialog a re-themed window owns: switch at WM_INITDIALOG %lx, alive %lu (want on)",
                (unsigned long)g_r21_init, (unsigned long)g_flags);
        check((g_r21_init & 0x101) == 0x101 && (g_flags & 1), what);
        ShowWindow(k, SW_SHOWNA);
        DestroyWindow(k);
        check(!(g_flags & 1) && g_rt_live == 0 && g_rt_in == 0, "R26 off once it is gone");
        w95_prop_set(a2, W95_FRAME_PROP, (void *)1);
        g_r21_init = 0;
        k = CreateDialogIndirectParamA(shell, dt, a2, r21_dlgp, 1);
        check((g_r21_init & 0x101) == 0x100, "R26 owned by a framed one (ours): off");
        DestroyWindow(k);
        w95_prop_del(a2, W95_FRAME_PROP);
        DestroyWindow(a2);
    }

    {   /* R22 */
        HANDLE t = CreateThread(NULL, 0, r22_thread, NULL, 0, NULL);
        if (t) { WaitForSingleObject(t, 10000); CloseHandle(t); }
        check(g_r22[0] && g_r22[1], "R22 a thread's first window, Windows' dialog: the switch on from its create event");
        check(!g_r22[2], "R22 off again when it is gone");
    }

    {   /* R23 */
        HWND w = make_dlg(shell, CAPDLG), o = make_dlg(GetModuleHandleA(NULL), CAPDLG),
             k = CreateWindowA("EDIT", "", WS_CHILD, 0, 0, 10, 10, w, NULL, NULL, NULL);
        check(w95_window_is_windows_own(w) && w95_window_is_windows_own(k),
              "R23 a Windows module's dialog, and a control in it: Windows' own");
        check(!w95_window_is_windows_own(o) && !w95_window_is_windows_own(NULL), "R23 this program's: not");
        w95_prop_set(w, W95_FRAME_PROP, (void *)1);
        check(!w95_window_is_windows_own(w), "R23 framed by us: not");
        w95_prop_del(w, W95_FRAME_PROP);
        DestroyWindow(w); DestroyWindow(o);
    }

    {   /* R19 */
        HWND o = make_dlg(GetModuleHandleA(NULL), CAPDLG), w = make_dlg(shell, CAPDLG),
             f = make_dlg(shell, CAPDLG), m = CreateWindowA("#32768", "", WS_POPUP, 0, 0, 1, 1, NULL, NULL, NULL, NULL);
        w95_prop_set(f, W95_FRAME_PROP, (void *)1);
        check(w95_window_is_setups(o), "R19 this program's dialog is setup's");
        check(!w95_window_is_setups(w), "R19 a Windows module's dialog is not");
        check(w95_window_is_setups(f), "R19 the same framed by us is");
        w95_prop_set(w, W95_RETHEME_PROP, (void *)1);
        check(!w95_window_is_setups(w), "R19 Windows' own re-themed is not");
        w95_prop_del(w, W95_RETHEME_PROP);
        check(!m || w95_window_is_setups(m), "R19 a menu window is");
        w95_prop_del(f, W95_FRAME_PROP);
        DestroyWindow(o); DestroyWindow(w); DestroyWindow(f); if (m) DestroyWindow(m);
    }

    {   /* R20, on a thread of its own (the tool's order: the mode, then the hooks) */
        HANDLE t;
        w95_menus_all_ours();
        t = CreateThread(NULL, 0, r20_thread, NULL, 0, NULL);
        if (t) { WaitForSingleObject(t, 10000); CloseHandle(t); }
        w95_on_foreign_thread = r21_on_thread;
        t = CreateThread(NULL, 0, r21_thread, NULL, 0, NULL);
        if (t) { WaitForSingleObject(t, 10000); CloseHandle(t); }
        w95_on_foreign_thread = NULL;
        check(!g_r21[0], "R21 a Windows dialog this program's window owns: the tool's");
        check(g_r21[1], "R21 one a Windows dialog owns: Windows' own");
        check(g_r21[6], "R21b one with no owner: Windows' own (Confirm File Replace)");
        check(g_r24[0], "R24 it is owned by the tool's front window from its show");
        check(g_r24[1], "R24 which is disabled while it is up");
        check(g_r24[2], "R24 and enabled before it is gone");
        t = CreateThread(NULL, 0, r24_copy, NULL, 0, NULL);
        WaitForSingleObject(t, 10000);
        CloseHandle(t);
        check(g_r24[5] && g_r24[3], "R24 Copying... owned by a hidden window of its thread");
        check(g_r24[4], "R24 another dialog there (Properties) is left unowned");
        check(g_r21[2], "R21 its WM_INITDIALOG with the switch on");
        check(!g_r21[3], "R21 not a setup window (the pointer's shadow)");
        check(!g_r21[4], "R21 the thread keeps the Windows 95 cursors");
        check(!g_r21[5], "R21 the switch off once it is gone");
        g_mn_convert_any = 0;
    }

    DestroyWindow(b);
    DestroyWindow(c);
    DestroyWindow(d);
    printf("%s (%d failure(s))\n", fails ? "FAILED" : "PASSED", fails);
    return fails ? 1 : 0;
}
