/* dllbox_dll.c -- re/dllbox_test.c's stand-in for a script DLL's own dialog
 * (Let's Start Learning's PRG_REQ.DLL: DialogBoxParamA with its own
 * procedure, owner = the active window).  Red, so it can be told from the
 * gray page; after it shows it is busy for DLLBOX_BUSY_MS (PRG_REQ checks
 * the sound and MIDI hardware), then closes itself after DLLBOX_OPEN_MS.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -shared -o dllbox.dll dllbox_dll.c -lgdi32 */
#include <windows.h>

#define DLLBOX_BUSY_MS 250
#define DLLBOX_OPEN_MS 900

static WORD g_tpl[256];
static HBRUSH g_red;
static volatile DWORD *g_shown_at;
static int g_cx, g_cy;

static WORD *put_str(WORD *p, const char *s) { while (*s) *p++ = (WORD)*s++; *p++ = 0; return p; }

static INT_PTR CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)l;
    switch (m) {
    case WM_INITDIALOG: {
        RECT r;                                   /* centered by SetWindowPos, as PRG_REQ */
        GetWindowRect(h, &r);
        SetWindowPos(h, NULL, g_cx - (r.right - r.left) / 2, g_cy - (r.bottom - r.top) / 2, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        PostMessageA(h, WM_APP, 0, 0);            /* the busy step, before anything else */
        SetTimer(h, 1, DLLBOX_OPEN_MS, NULL);
        return TRUE;
    }
    case WM_SHOWWINDOW:
        if (w && g_shown_at && !*g_shown_at) {   /* the performance counter: is3x86 shifts GetTickCount */
            LARGE_INTEGER c, f;
            QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f);
            *g_shown_at = (DWORD)(c.QuadPart * 1000 / f.QuadPart);
        }
        return FALSE;
    case WM_APP:
        Sleep(DLLBOX_BUSY_MS);                    /* nothing pumped meanwhile */
        return TRUE;
    case WM_CTLCOLORDLG:
        return (INT_PTR)g_red;
    case WM_TIMER:
        KillTimer(h, 1);
        EndDialog(h, 1);
        return TRUE;
    }
    return FALSE;
}

/* Opens the box centered on (cx, cy) in screen pixels, w x h dialog units;
 * *shown gets the tick it showed.  Returns when it has closed. */
__declspec(dllexport) INT_PTR dllbox_run(HWND owner, int cx, int cy, volatile DWORD *shown)
{
    DLGTEMPLATE *t = (DLGTEMPLATE *)g_tpl;
    WORD *p;
    LONG base = GetDialogBaseUnits();
    int wpx, hpx;
    if (!g_red) g_red = CreateSolidBrush(RGB(0xFF, 0, 0));
    g_shown_at = shown;
    g_cx = cx; g_cy = cy;
    memset(g_tpl, 0, sizeof g_tpl);
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    t->cdit = 0;
    t->cx = 200; t->cy = 120;
    wpx = t->cx * LOWORD(base) / 4;
    hpx = t->cy * HIWORD(base) / 8;
    t->x = (short)((cx - wpx / 2) * 4 / LOWORD(base));
    t->y = (short)((cy - hpx / 2) * 8 / HIWORD(base));
    p = (WORD *)(t + 1);
    *p++ = 0; *p++ = 0;
    p = put_str(p, "Program Requirements");
    (void)p;
    return DialogBoxIndirectParamA(GetModuleHandleA("dllbox.dll"), t, owner, box_proc, 0);
}

/* dllbox_race (re/dllbox_test.c R): DLLBOX_THREADS threads of this "script
 * DLL" each open DLLBOX_ROUNDS dialogs at once through DialogBoxIndirectParamA
 * (is3x86.dll's nd_* wrapper).  Each thread has its own procedure; the
 * dialog's lParam names the thread's slot.  A dialog run by another thread's
 * procedure counts as a mix-up; one that gets no procedure never ends
 * (the caller's wait times out). */
#define DLLBOX_THREADS 4
#define DLLBOX_ROUNDS  60
static WORD g_rtpl[64];
static volatile LONG g_mixups, g_done;

static INT_PTR race_proc(int me, HWND h, UINT m, LPARAM l)
{
    if (m != WM_INITDIALOG) return FALSE;
    if ((int)l != me) InterlockedIncrement(&g_mixups);
    InterlockedIncrement(&g_done);
    EndDialog(h, 1);
    return TRUE;
}
static INT_PTR CALLBACK rp0(HWND h, UINT m, WPARAM w, LPARAM l) { (void)w; return race_proc(0, h, m, l); }
static INT_PTR CALLBACK rp1(HWND h, UINT m, WPARAM w, LPARAM l) { (void)w; return race_proc(1, h, m, l); }
static INT_PTR CALLBACK rp2(HWND h, UINT m, WPARAM w, LPARAM l) { (void)w; return race_proc(2, h, m, l); }
static INT_PTR CALLBACK rp3(HWND h, UINT m, WPARAM w, LPARAM l) { (void)w; return race_proc(3, h, m, l); }
static DLGPROC const g_rp[DLLBOX_THREADS] = { rp0, rp1, rp2, rp3 };

static DWORD WINAPI race_thread(LPVOID p)
{
    int me = (int)(INT_PTR)p, i;
    for (i = 0; i < DLLBOX_ROUNDS; i++)
        DialogBoxIndirectParamA(GetModuleHandleA("dllbox.dll"), (LPCDLGTEMPLATEA)g_rtpl, NULL,
                                g_rp[me], (LPARAM)me);
    return 0;
}

/* Returns the mix-ups, or -1 when the dialogs did not all end in time. */
__declspec(dllexport) LONG dllbox_race(LONG *done)
{
    DLGTEMPLATE *t = (DLGTEMPLATE *)g_rtpl;
    HANDLE th[DLLBOX_THREADS];
    int i;
    DWORD w;
    memset(g_rtpl, 0, sizeof g_rtpl);
    t->style = WS_POPUP | WS_CAPTION;
    t->cx = 60; t->cy = 30;
    for (i = 0; i < DLLBOX_THREADS; i++)
        th[i] = CreateThread(NULL, 0, race_thread, (LPVOID)(INT_PTR)i, 0, NULL);
    w = WaitForMultipleObjects(DLLBOX_THREADS, th, TRUE, 20000);
    *done = g_done;
    return w == WAIT_TIMEOUT ? -1 : g_mixups;
}
