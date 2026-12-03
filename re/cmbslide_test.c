/* Harness: no slide-open drop-down lists in is3x86.dll's gray windows
 * (owner 2026-11-28: Windows 95's lists dropped at once; the slide came
 * with Windows 98).
 *
 * This exe plays the engine image like txtcol: it loads the DLL, shows a
 * gray wizard-shaped dialog with a drop-down list (CBS_DROPDOWNLIST, eight
 * items), turns the session's combo-box animation ON for the run
 * (SPI_SETCOMBOBOXANIMATION, not saved; put back as it was at exit), and
 * times CB_SHOWDROPDOWN: user32 slides the list inside that call, so a
 * slide takes its whole length (~150 ms and more), an instant drop a few
 * ms.  It also checks that the setting reads on again after each drop,
 * and, where user32 imports GetTickCount and Sleep (all but XP SP0), that
 * a watcher thread polling it throughout the drops never saw it off: the
 * DLL cuts the slide short with a clock jump on the dropping thread only
 * (x86redir.c drop_hooks), not with the session-wide switch.
 * "none" skips the DLL (the stock control: the slide is seen).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o cmbslide.exe cmbslide_test.c
 * usage: cmbslide <is3x86.dll | none>   (run on the desktop) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
static volatile LONG g_watch, g_seen_off;

static DWORD WINAPI watcher(LPVOID unused)
{
    BOOL on;
    (void)unused;
    while (g_watch) {
        on = TRUE;
        if (SystemParametersInfoA(SPI_GETCOMBOBOXANIMATION, 0, &on, 0) && !on) InterlockedExchange(&g_seen_off, 1);
    }
    return 0;
}

/* 1 when user32 imports GetTickCount (the clock jump applies). */
static int u32_has_gtc(void)
{
    BYTE *base = (BYTE *)GetModuleHandleA("user32.dll");
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dd->VirtualAddress);
    for (; d->Name; d++) {
        IMAGE_THUNK_DATA *nm;
        if (!d->OriginalFirstThunk) continue;
        for (nm = (IMAGE_THUNK_DATA *)(base + d->OriginalFirstThunk); nm->u1.AddressOfData; nm++)
            if (!(nm->u1.Ordinal & IMAGE_ORDINAL_FLAG32) &&
                !strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(base + nm->u1.AddressOfData))->Name, "GetTickCount"))
                return 1;
    }
    return 0;
}
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static INT_PTR CALLBACK dproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)h; (void)w; (void)l;
    return m == WM_INITDIALOG;
}

static WORD *put_str(WORD *p, const char *s)
{
    while (*s) *p++ = (WORD)(unsigned char)*s++;
    *p++ = 0;
    return p;
}

static LPCDLGTEMPLATEA make(void)
{
    static WORD buf[512];
    WORD *p;
    DLGTEMPLATE *t = (DLGTEMPLATE *)buf;
    DLGITEMTEMPLATE *it;
    memset(buf, 0, sizeof buf);
    t->style = WS_POPUP | WS_CAPTION | DS_MODALFRAME | WS_VISIBLE;
    t->cdit = 1;
    t->x = 140; t->y = 40; t->cx = 200; t->cy = 120;
    p = (WORD *)(t + 1);
    *p++ = 0;
    *p++ = 0;
    p = put_str(p, "Choose Directory");
    p = (WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
    it = (DLGITEMTEMPLATE *)p;
    it->style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST;
    it->x = 20; it->y = 20; it->cx = 120; it->cy = 90;
    it->id = 101;
    p = (WORD *)(it + 1);
    *p++ = 0xFFFF; *p++ = 0x0085;
    p = put_str(p, "");
    *p++ = 0;
    return (LPCDLGTEMPLATEA)buf;
}

static void pump(void)
{
    MSG msg;
    int i;
    for (i = 0; i < 10; i++) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        Sleep(20);
    }
}

int main(int argc, char **argv)
{
    static const char *const items[] = { "a:", "c:", "d:", "e:", "f:", "g:", "h:", "i:" };
    BOOL was = FALSE, now = FALSE;
    HWND d, cb;
    LARGE_INTEGER f, t0, t1;
    double ms, worst = 0;
    int use_dll, i, run;
    char what[160];

    if (argc < 2) return 2;
    use_dll = lstrcmpiA(argv[1], "none") != 0;
    if (use_dll && !LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }
    SystemParametersInfoA(SPI_GETCOMBOBOXANIMATION, 0, &was, 0);
    SystemParametersInfoA(SPI_SETCOMBOBOXANIMATION, 0, (PVOID)(ULONG_PTR)TRUE, 0);
    QueryPerformanceFrequency(&f);

    d = CreateDialogIndirectParamA(GetModuleHandleA(NULL), make(), NULL, dproc, 0);
    cb = GetDlgItem(d, 101);
    for (i = 0; i < 8; i++) SendMessageA(cb, CB_ADDSTRING, 0, (LPARAM)items[i]);
    SendMessageA(cb, CB_SETCURSEL, 1, 0);
    SetForegroundWindow(d);
    pump();
    g_watch = 1;
    CloseHandle(CreateThread(NULL, 0, watcher, NULL, 0, NULL));
    for (run = 0; run < 3; run++) {
        QueryPerformanceCounter(&t0);
        SendMessageA(cb, CB_SHOWDROPDOWN, TRUE, 0);
        QueryPerformanceCounter(&t1);
        ms = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)f.QuadPart;
        if (ms > worst) worst = ms;
        now = FALSE;
        SystemParametersInfoA(SPI_GETCOMBOBOXANIMATION, 0, &now, 0);
        printf("     drop %d: %.1f ms, setting after: %d\n", run + 1, ms, now ? 1 : 0);
        SendMessageA(cb, CB_SHOWDROPDOWN, FALSE, 0);
        pump();
    }
    sprintf(what, "the list drops at once (slowest %.1f ms; a slide takes ~150 ms and more)", worst);
    if (use_dll) check(worst < 60.0, what);
    else         check(worst >= 60.0, "stock: the list slides (this machine animates combo boxes)");
    check(now, "the session's combo animation is on again after the drop");
    g_watch = 0;
    Sleep(50);
    if (use_dll && u32_has_gtc())
        check(!g_seen_off, "the session's setting never off during the drops (clock jump, this thread only)");
    else if (use_dll)
        printf("     (user32 has no GetTickCount import: the session-wide fallback; %s)\n",
               g_seen_off ? "seen off, as expected" : "never seen off");
    DestroyWindow(d);
    SystemParametersInfoA(SPI_SETCOMBOBOXANIMATION, 0, (PVOID)(ULONG_PTR)was, 0);
    printf("%s: %d failure(s)\n", use_dll ? "with is3x86.dll" : "stock", fails);
    return fails ? 1 : 0;
}
