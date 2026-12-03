/* Harness: the unInstaller's -f log path quoted (x86redir.c uninst_quote,
 * hook_WinExec / hook_CreateProcessA; owner field round 2026-11-16, AT&T
 * WorldNet's deinstaller removed nothing: "<Deinstall Exe> -a -f<log>",
 * log under Program Files (x86), and uninst.exe cuts an unquoted -f at
 * the first space).  This exe plays the engine image (is3x86.dll patches
 * its IAT at load).  A copy of itself named uninst.exe (and one named
 * other.exe) only writes the command line it got to <scratch>\cmd.txt.
 *   1  WinExec("<s>\uninst.exe -a -f<log with blanks> -c\"<dll>\""):
 *      the child sees -f"<log>" -c"<dll>"
 *   2  CreateProcessA(NULL, "<s>\uninst.exe -a -f<log>"): -f"<log>"
 *   3  CreateProcessA(app = "<s>\uninst.exe", same): -f"<log>"
 *   4  already quoted: unchanged
 *   5  log path without blanks: unchanged
 *   6  missing log with blanks: since RC43 quoted when it is a *.isu
 *      (6), unchanged for any other missing file (6b)
 *   7  other.exe with the same arguments: unchanged
 *   8  /F upper-case switch: quoted
 *   9  RC43 (Mr. Photo's uninstall shortcut): Wgrp95AddItemEx of a
 *      stand-in _wutl95.dll (uq_wutl.c, beside uquote.exe) gets the -f
 *      log quoted, existing (9a) or not yet written (9b); a quoted
 *      target with no -f is unchanged (9c)
 *  10  RC44 (Mr. Photo's program folder opened again and again): the
 *      stand-in's Wgrp95Show (FindWindowA("CabinetWClass", <name>), else
 *      WinExec("explorer.exe <folder>"), as WUTL95i) finds a folder
 *      window titled "<name> - File Explorer" (10a, a window of this
 *      process); two Shows of a new folder in a row open ONE real
 *      Explorer window (10b); a Show 6 s later finds it (10c).  Opens
 *      and closes one Explorer window on <scratch>\Fold B.
 *      RC46 (owner: keep the folder window, setup's NEXT window gets the
 *      front): 10d the folder window keeps the front (RC44 gave it back:
 *      FAIL there); 10f a copy dialog (a #32770 holding an ISBarCls)
 *      opening after the folder, and its closing, leave the folder in
 *      front (owner: the folder may open during the copy); 10e the next
 *      dialog of "setup", shown without activation, is given the front
 *      (stock and RC44: FAIL, it stays behind), 10g with the fake
 *      InstallShield_Win background raised over the folder window.
 *  11  RC46 (owner): a shortcut to WINHELP.EXE points at
 *      %WINDIR%\winhlp32.exe on 64-bit Windows, arguments kept, and its
 *      WINHELP.EXE icon too (11a full path, 11b bare name); another
 *      program unchanged (11c).  Stock: 11a, 11b FAIL.
 *      RC47 (owner): the help file in a rewritten shortcut is quoted
 *      (11a, 11b; 11d an existing path with blanks, after a switch); one
 *      quoted already stays as it is (11e).  RC46's DLL: 11a, 11b, 11d FAIL.
 *      10h (RC47, IS332 TWO's late hand-back): setup's next dialog BEFORE
 *      the folder window; once the folder takes the front the dialog gets
 *      it back within 150 ms (RC46: 300 ms sleep + 50 ms poll: FAIL) and
 *      keeps it.  Opens and closes one Explorer window on <scratch>\Fold C.
 *      RC46's DLL: 10h (back after ~340 ms, then Explorer's second grab
 *      keeps the front), 11a, 11b, 11d FAIL.  Stock: 10h too.
 *  12  RC52z18 (owner 2026-11-26, "Use write.exe"): 12a a missing bare
 *      WRITE.EXE becomes <Windows>\write.exe "<readme>", its icon the same
 *      path (RC52z16-RC52z17: the readme itself: 12a FAIL).
 *      RC52z16 (owner, Sandbox F C5): a shortcut starting a missing Write /
 *      WordPad on an existing file points at the file itself, quoted, and
 *      an icon from Write is dropped (12a bare WRITE.EXE, 12b wordpad.exe
 *      on a quoted file); on a missing file it is unchanged (12c).  Where
 *      write.exe exists all three stay as written.  RC52z15: 12a, 12b FAIL.
 * Run it ~10 s after any earlier run: a stock run leaves Explorer windows
 * on Fold B closing, and a run started over them fails 10d / 10e / 10g /
 * 10c (the old window is found, nothing opens).
 * With "none" in place of the DLL (stock): 1-3, 6, 8, 9a, 9b, 10a-10c,
 * 10e, 10g, 11a and 11b FAIL (the child gets the unquoted path, the fault), the rest pass.
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -shared -Wl,--kill-at -o _wutl95.dll uq_wutl.c
 * Build (the manifest keeps UAC installer detection off the uninst.exe
 * copy):
 *   i686-w64-mingw32-windres uquote.rc -O coff -o uquote.res
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o uquote.exe uquote_test.c uquote.res
 * usage: uquote <is3x86.dll | none> <scratch dir, no blanks>   (project folder) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
static char g_dir[MAX_PATH], g_log[1024];

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static void put(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

/* Runs one launch and returns what the child wrote (its command line). */
static int got(int how, const char *app, const char *cmd, char *out, size_t cap)
{
    char buf[1024];
    FILE *f;
    int t;
    size_t n;
    DeleteFileA(g_log);
    lstrcpynA(buf, cmd, sizeof buf);
    if (how == 0) {
        if (WinExec(buf, SW_HIDE) < 32) return 0;
    } else {
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        memset(&si, 0, sizeof si);
        si.cb = sizeof si;
        if (!CreateProcessA(app, buf, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 0;
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    for (t = 0; t < 100; t++) {
        Sleep(50);
        f = fopen(g_log, "rb");
        if (f) {
            n = fread(out, 1, cap - 1, f);
            fclose(f);
            out[n] = '\0';
            if (n) return 1;
        }
    }
    return 0;
}

/* The command line's arguments (after the program token). */
static const char *args_of(const char *c)
{
    while (*c == ' ') c++;
    if (*c == '"') { c++; while (*c && *c != '"') c++; if (*c) c++; }
    else while (*c && *c != ' ') c++;
    while (*c == ' ') c++;
    return c;
}

int main(int argc, char **argv)
{
    char self[MAX_PATH], un[1024], other[1024], sp[1024], log[2048],
         nsp[1024], miss[2048], miss2[2048], cmd[4096], out[4096], want[4096];
    const char *leaf;
    int stock;

    GetModuleFileNameA(NULL, self, sizeof self);
    leaf = strrchr(self, '\\');
    leaf = leaf ? leaf + 1 : self;
    if (!lstrcmpiA(leaf, "uninst.exe") || !lstrcmpiA(leaf, "other.exe")) {
        char p[MAX_PATH];
        lstrcpynA(p, self, sizeof p);
        strcpy(strrchr(p, '\\') + 1, "cmd.txt");
        put(p, GetCommandLineA());
        return 0;
    }
    if (argc != 3) { printf("usage: uquote <is3x86.dll | none> <scratch dir>\n"); return 2; }
    stock = !lstrcmpiA(argv[1], "none");
    GetFullPathNameA(argv[2], sizeof g_dir, g_dir, NULL);
    CreateDirectoryA(g_dir, NULL);
    sprintf(g_log, "%s\\cmd.txt", g_dir);
    sprintf(un, "%s\\uninst.exe", g_dir);
    sprintf(other, "%s\\other.exe", g_dir);
    CopyFileA(self, un, FALSE);
    CopyFileA(self, other, FALSE);
    sprintf(sp, "%s\\Program Files (x86)", g_dir);
    CreateDirectoryA(sp, NULL);
    sprintf(sp, "%s\\Program Files (x86)\\Net scape", g_dir);
    CreateDirectoryA(sp, NULL);
    sprintf(log, "%s\\DeIsL1.isu", sp);
    put(log, "log");
    sprintf(nsp, "%s\\DeIsL2.isu", g_dir);
    put(nsp, "log");
    sprintf(miss, "%s\\Missing.isu", sp);
    DeleteFileA(miss);

    if (!stock && !LoadLibraryA(argv[1])) { printf("FAIL load %s: %lu\n", argv[1], GetLastError()); return 2; }
    printf("%s\n", stock ? "stock (no DLL)" : argv[1]);
    {   /* SEC1c (2026-11-28): the engine's background takes the front at its
         * FIRST show (tbar.c tk_*), which in a real setup comes at the start,
         * long before any folder window.  Spend that first show here, as the
         * engine does, so case 10's late "uquote background" is a later show
         * (left alone), not a takeover that steals the folder's front. */
        WNDCLASSA tc;
        HWND t;
        MSG tm;
        int k;
        memset(&tc, 0, sizeof tc);
        tc.lpfnWndProc = DefWindowProcA;
        tc.hInstance = GetModuleHandleA(NULL);
        tc.lpszClassName = "InstallShield_Win";
        RegisterClassA(&tc);
        t = CreateWindowExA(0, "InstallShield_Win", "uquote first show", WS_POPUP,
                            -2000, -2000, 1, 1, NULL, NULL, tc.hInstance, NULL);
        ShowWindow(t, SW_SHOWNOACTIVATE);
        DestroyWindow(t);
        for (k = 0; k < 4; k++) {               /* the takeover's timer sees it gone */
            while (PeekMessageA(&tm, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&tm);
            Sleep(60);
        }
    }

    sprintf(cmd, "%s -a -f%s -c\"%s\\uninst.dll\"", un, log, g_dir);
    sprintf(want, "-a -f\"%s\" -c\"%s\\uninst.dll\"", log, g_dir);
    check(got(0, NULL, cmd, out, sizeof out) && strcmp(args_of(out), want) == 0,
          "1 WinExec: -f path quoted, -c kept");
    if (fails) printf("     got  [%s]\n     want [%s]\n", args_of(out), want);

    sprintf(cmd, "%s -a -f%s", un, log);
    sprintf(want, "-a -f\"%s\"", log);
    check(got(1, NULL, cmd, out, sizeof out) && strcmp(args_of(out), want) == 0,
          "2 CreateProcessA(NULL, cmd): -f path quoted");
    check(got(1, un, cmd, out, sizeof out) && strcmp(args_of(out), want) == 0,
          "3 CreateProcessA(app, cmd): -f path quoted");

    sprintf(cmd, "%s -a -f\"%s\"", un, log);
    check(got(0, NULL, cmd, out, sizeof out) && !strcmp(args_of(out), args_of(cmd)),
          "4 already quoted: unchanged");
    sprintf(cmd, "%s -a -f%s", un, nsp);
    check(got(0, NULL, cmd, out, sizeof out) && !strcmp(args_of(out), args_of(cmd)),
          "5 no blank in the log path: unchanged");
    sprintf(cmd, "%s -a -f%s", un, miss);
    sprintf(want, "-a -f\"%s\"", miss);
    check(got(0, NULL, cmd, out, sizeof out) && strcmp(args_of(out), want) == 0,
          "6 missing *.isu log: quoted (RC43)");
    sprintf(miss2, "%s\\Missing.txt", sp);
    DeleteFileA(miss2);
    sprintf(cmd, "%s -a -f%s", un, miss2);
    check(got(0, NULL, cmd, out, sizeof out) && !strcmp(args_of(out), args_of(cmd)),
          "6b missing other file: unchanged");
    sprintf(cmd, "%s -a -f%s", other, log);
    check(got(0, NULL, cmd, out, sizeof out) && !strcmp(args_of(out), args_of(cmd)),
          "7 other program: unchanged");
    sprintf(cmd, "%s /F%s", un, log);
    sprintf(want, "/F\"%s\"", log);
    check(got(0, NULL, cmd, out, sizeof out) && strcmp(args_of(out), want) == 0,
          "8 /F: quoted");

    {   /* 9: the shortcut maker (RC43) */
        typedef INT (WINAPI *AddItemEx_t)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR,
                                          DWORD, LPCSTR, DWORD, DWORD);
        char wp[MAX_PATH], wlog[MAX_PATH], c9[3][4096], w9[3][4096], what[64];
        HMODULE w;
        AddItemEx_t add;
        FILE *f;
        size_t n;
        int k;
        lstrcpynA(wp, self, sizeof wp);
        strcpy(strrchr(wp, '\\') + 1, "_wutl95.dll");
        lstrcpynA(wlog, self, sizeof wlog);
        strcpy(strrchr(wlog, '\\') + 1, "cmd.txt");
        w = LoadLibraryA(wp);
        add = w ? (AddItemEx_t)(void (*)(void))GetProcAddress(w, "Wgrp95AddItemEx") : NULL;
        check(add != NULL, "9 stand-in _wutl95.dll loaded");
        sprintf(c9[0], "%s -f%s", un, log);
        sprintf(w9[0], "%s -f\"%s\"", un, log);
        sprintf(c9[1], "%s -f%s", un, miss);
        sprintf(w9[1], "%s -f\"%s\"", un, miss);
        sprintf(c9[2], "\"%s\"", un);
        strcpy(w9[2], c9[2]);
        for (k = 0; add && k < 3; k++) {
            DeleteFileA(wlog);
            add(0, "Grp", "Item", c9[k], g_dir, "", 0, "", 1, 0);
            out[0] = '\0';
            f = fopen(wlog, "rb");
            if (f) { n = fread(out, 1, sizeof out - 1, f); out[n] = '\0'; fclose(f); }
            sprintf(what, "9%c shortcut: %s", 'a' + k,
                    k == 0 ? "-f log quoted" : k == 1 ? "-f log not yet written, quoted"
                           : "no -f: unchanged");
            check(!strcmp(out, w9[k]), what);
            if (strcmp(out, w9[k])) printf("     got  [%s]\n     want [%s]\n", out, w9[k]);
        }
    }

    {   /* 10: the program folder's window */
        typedef INT (WINAPI *Show_t)(DWORD, LPCSTR, DWORD);
        char wp[MAX_PATH], sl[MAX_PATH], fa[MAX_PATH + 16], fb[MAX_PATH + 16];
        HMODULE w;
        Show_t show;
        WNDCLASSA wc;
        HWND fake;
        FILE *f;
        size_t n;
        lstrcpynA(wp, self, sizeof wp);
        strcpy(strrchr(wp, '\\') + 1, "_wutl95.dll");
        lstrcpynA(sl, self, sizeof sl);
        strcpy(strrchr(sl, '\\') + 1, "show.txt");
        w = LoadLibraryA(wp);
        show = w ? (Show_t)(void (*)(void))GetProcAddress(w, "Wgrp95Show") : NULL;
        check(show != NULL, "10 stand-in Wgrp95Show");
        sprintf(fa, "%s\\Fold A", g_dir);
        sprintf(fb, "%s\\Fold B", g_dir);
        CreateDirectoryA(fa, NULL);
        CreateDirectoryA(fb, NULL);
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = DefWindowProcA;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.lpszClassName = "CabinetWClass";
        RegisterClassA(&wc);
        fake = CreateWindowExA(0, "CabinetWClass", "Fold A - File Explorer", WS_OVERLAPPED,
                               0, 0, 10, 10, NULL, NULL, wc.hInstance, NULL);
        if (show) {
            const char *b;
            int execs = 0, found = 0, wins = 0, i;
            HWND h = NULL, page, fgw;
            MSG msg;
            /* 10d (RC44, owner: setup back in front once its folder window is
             * up): a window of "setup" in front while the folder opens */
            page = CreateWindowExA(0, "Static", "uquote page", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                                   200, 200, 300, 200, NULL, NULL, NULL, NULL);
            for (i = 0; i < 20 && GetForegroundWindow() != page; i++) {
                HWND fg = GetForegroundWindow();
                DWORD ft = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
                if (!SetForegroundWindow(page) && ft && AttachThreadInput(GetCurrentThreadId(), ft, TRUE)) {
                    SetForegroundWindow(page);
                    AttachThreadInput(GetCurrentThreadId(), ft, FALSE);
                }
                Sleep(50);
            }
            if (GetForegroundWindow() != page) printf("     (10d: the page did not get the front first: host)\n");
            DeleteFileA(sl);
            show(0, fa, 1);                         /* 10a */
            show(0, fb, 1);                         /* 10b */
            show(0, fb, 1);
            for (i = 0; i < 120; i++) {             /* 6 s, the page's messages served */
                while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                Sleep(50);
            }
            fgw = GetForegroundWindow();
            {
                char ft[64] = "", fc[64] = "";
                DWORD fp = 0;
                int keeps;
                if (fgw) { GetWindowTextA(fgw, ft, sizeof ft); GetClassNameA(fgw, fc, sizeof fc);
                           GetWindowThreadProcessId(fgw, &fp); }
                keeps = fgw && fp != GetCurrentProcessId() && !lstrcmpiA(fc, "CabinetWClass");
                check(keeps, "10d the folder window opened and keeps the front (RC46)");
                if (!keeps) printf("     in front: \"%s\" class %s pid %lu\n", ft, fc, (unsigned long)fp);
            }
            {   /* 10f / 10e / 10g: the copy dialog, then setup's next dialog */
                WNDCLASSA gc, bc;
                HWND bg, copy, next, z, folder = fgw;
                int bg_first = 0;
                memset(&gc, 0, sizeof gc);
                gc.lpfnWndProc = DefWindowProcA;
                gc.hInstance = GetModuleHandleA(NULL);
                gc.lpszClassName = "ISBarCls";             /* the engine's gauge */
                RegisterClassA(&gc);
                bc = gc;
                bc.lpszClassName = "InstallShield_Win";    /* the engine's background */
                RegisterClassA(&bc);
                bg = CreateWindowExA(0, "InstallShield_Win", "uquote background", WS_POPUP,
                                     0, 0, 640, 480, NULL, NULL, gc.hInstance, NULL);
                ShowWindow(bg, SW_SHOWNOACTIVATE);
                SetWindowPos(bg, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                copy = CreateWindowExA(0, "#32770", "uquote copy", WS_POPUP | WS_CAPTION,
                                       260, 260, 300, 120, bg, NULL, gc.hInstance, NULL);
                CreateWindowExA(0, "ISBarCls", "", WS_CHILD | WS_VISIBLE, 10, 40, 260, 20,
                                copy, NULL, gc.hInstance, NULL);
                ShowWindow(copy, SW_SHOWNOACTIVATE);
                for (i = 0; i < 30; i++) {          /* 1.5 s */
                    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                    Sleep(50);
                }
                check(GetForegroundWindow() == folder,
                      "10f a copy dialog (gauge) opening after the folder: the folder keeps the front");
                DestroyWindow(copy);                /* the copy is done: counts for nothing */
                for (i = 0; i < 10; i++) {
                    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                    Sleep(50);
                }
                check(GetForegroundWindow() == folder, "10f ... and its closing counts for nothing");
                next = CreateWindowExA(0, "#32770", "uquote next", WS_POPUP | WS_CAPTION,
                                       240, 240, 300, 200, bg, NULL, gc.hInstance, NULL);
                ShowWindow(next, SW_SHOWNOACTIVATE);
                for (i = 0; i < 30; i++) {          /* 1.5 s */
                    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                    Sleep(50);
                }
                check(GetForegroundWindow() == next, "10e setup's next dialog given the front (RC46)");
                for (z = GetTopWindow(NULL); z; z = GetWindow(z, GW_HWNDNEXT)) {
                    if (z == bg) { bg_first = 1; break; }
                    if (z == folder) break;
                }
                check(bg_first, "10g ... with setup's background raised over the folder window");
                DestroyWindow(next);
                DestroyWindow(bg);
            }
            {   /* 10h (RC47, owner: IS332 TWO's late hand-back): setup's next dialog
                 * comes BEFORE the folder window; once the folder takes the front,
                 * the dialog gets it back at once (RC46: 300 ms + a 50 ms poll) */
                char fc[MAX_PATH + 16];
                HWND d, fg = NULL, h2 = NULL;
                DWORD t_fold = 0, t_back = 0, t0;
                int lost = 0;
                for (i = 0; i < 110; i++) {         /* 5.5 s: the 10e watch's late wait ends */
                    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                    Sleep(50);
                }
                for (i = 0; i < 20 && GetForegroundWindow() != page; i++) {
                    HWND f2 = GetForegroundWindow();
                    DWORD ft = f2 ? GetWindowThreadProcessId(f2, NULL) : 0;
                    if (!SetForegroundWindow(page) && ft && AttachThreadInput(GetCurrentThreadId(), ft, TRUE)) {
                        SetForegroundWindow(page);
                        AttachThreadInput(GetCurrentThreadId(), ft, FALSE);
                    }
                    Sleep(50);
                }
                sprintf(fc, "%s\\Fold C", g_dir);
                CreateDirectoryA(fc, NULL);
                show(0, fc, 1);                     /* the folder starts opening */
                d = CreateWindowExA(0, "#32770", "uquote finish", WS_POPUP | WS_CAPTION | WS_VISIBLE,
                                    260, 260, 300, 160, NULL, NULL, GetModuleHandleA(NULL), NULL);
                SetForegroundWindow(d);             /* setup's last dialog, in front */
                /* Watched every 2 ms until 2.5 s after the folder window exists:
                 * the longest stretch the dialog was not in front.  The new code
                 * often answers before a poll sees the folder at all. */
                t0 = GetTickCount();
                {
                    DWORD t_open = 0, away_at = 0, away_max = 0, now;
                    int seen = 0;
                    while ((now = GetTickCount()) - t0 < 10000 && !(t_open && now - t_open > 2500)) {
                        DWORD pid = 0;
                        char cls[32] = "";
                        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                        if (!t_open) {
                            HWND h3 = NULL;
                            while ((h3 = FindWindowExA(NULL, h3, "CabinetWClass", NULL)) != NULL) {
                                char tt[MAX_PATH + 32];
                                tt[0] = '\0';
                                GetWindowTextA(h3, tt, sizeof tt);
                                if (!_strnicmp(tt, "Fold C", 6)) { t_open = now; break; }
                            }
                        }
                        fg = GetForegroundWindow();
                        if (fg) { GetWindowThreadProcessId(fg, &pid); GetClassNameA(fg, cls, sizeof cls); }
                        if (fg && pid != GetCurrentProcessId() && !lstrcmpiA(cls, "CabinetWClass")) {
                            if (!seen) t_fold = now;
                            seen++;
                        }
                        if (fg != d) { if (!away_at) away_at = now; }
                        else if (away_at) {
                            if (now - away_at > away_max) away_max = now - away_at;
                            if (t_fold && !t_back) t_back = now;
                            away_at = 0;
                        }
                        Sleep(2);
                    }
                    if (away_at && GetTickCount() - away_at > away_max) away_max = GetTickCount() - away_at;
                    lost = GetForegroundWindow() != d;
                    printf("     10h: folder window %s%lu ms after the dialog; seen in front %d polls"
                           " (first at %lu ms, back %lu ms later); longest away %lu ms\n",
                           t_open ? "up " : "NOT up, ", (unsigned long)(t_open ? t_open - t0 : 0), seen,
                           (unsigned long)(t_fold ? t_fold - t0 : 0),
                           (unsigned long)(t_back ? t_back - t_fold : 0), (unsigned long)away_max);
                    if (!t_open) {
                        printf("skip 10h: the folder window did not open here\n");
                    } else {
                        check(away_max < 150,
                              "10h the dialog before the folder: never away from the front 150 ms (RC47)");
                        check(!lost, "10h ... and in front 2.5 s after the folder opened");
                    }
                }
                DestroyWindow(d);
                while ((h2 = FindWindowExA(NULL, h2, "CabinetWClass", NULL)) != NULL) {
                    char tt[MAX_PATH + 32];
                    tt[0] = '\0';
                    GetWindowTextA(h2, tt, sizeof tt);
                    if (!_strnicmp(tt, "Fold C", 6)) PostMessageA(h2, WM_CLOSE, 0, 0);
                }
            }
            DestroyWindow(page);
            show(0, fb, 1);                         /* 10c */
            out[0] = '\0';
            f = fopen(sl, "rb");
            if (f) { n = fread(out, 1, sizeof out - 1, f); out[n] = '\0'; fclose(f); }
            check(!strncmp(out, "found\n", 6), "10a \"<name> - File Explorer\" found");
            b = strchr(out, '\n');
            for (b = b ? b + 1 : out; *b; ) {
                if (!strncmp(b, "exec ", 5)) execs++;
                if (!strncmp(b, "found", 5)) found++;
                b = strchr(b, '\n') ? strchr(b, '\n') + 1 : b + strlen(b);
            }
            while ((h = FindWindowExA(NULL, h, "CabinetWClass", NULL)) != NULL) {
                char tt[MAX_PATH + 32];
                tt[0] = '\0';
                GetWindowTextA(h, tt, sizeof tt);
                if (!lstrcmpiA(tt, "Fold B - File Explorer") || !lstrcmpiA(tt, "Fold B")) {
                    wins++;
                    PostMessageA(h, WM_CLOSE, 0, 0);
                }
            }
            check(wins == 1, "10b two Shows in a row: one Explorer window");
            if (wins != 1) printf("     windows: %d\n", wins);
            /* three launches: Fold B (10b, once) and Fold C (10h) */
            check(found == 1 && execs == 3, "10c a Show 6 s later finds that window");
            if (!(found == 1 && execs == 3)) printf("     log: [%s]\n", out);
        }
        if (fake) DestroyWindow(fake);
        Sleep(2000);
    }

    {   /* 11: WinHelp shortcuts (RC46) */
        typedef INT (WINAPI *AddItemEx_t)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR,
                                          DWORD, LPCSTR, DWORD, DWORD);
        char wp[MAX_PATH], wlog[MAX_PATH], ilog[MAX_PATH], win[MAX_PATH], c11[5][3 * MAX_PATH],
             w11[5][3 * MAX_PATH], ic[5][MAX_PATH + 32], wi[5][MAX_PATH + 32], hd[MAX_PATH + 32], icon[MAX_PATH + 32], what[96];
        HMODULE w;
        AddItemEx_t add;
        FILE *f;
        size_t n;
        int k;
        BOOL wow = FALSE;
        IsWow64Process(GetCurrentProcess(), &wow);
        GetWindowsDirectoryA(win, sizeof win);
        lstrcpynA(wp, self, sizeof wp);
        strcpy(strrchr(wp, '\\') + 1, "_wutl95.dll");
        lstrcpynA(wlog, self, sizeof wlog);
        strcpy(strrchr(wlog, '\\') + 1, "cmd.txt");
        lstrcpynA(ilog, self, sizeof ilog);
        strcpy(strrchr(ilog, '\\') + 1, "icon.txt");
        w = LoadLibraryA(wp);
        add = w ? (AddItemEx_t)(void (*)(void))GetProcAddress(w, "Wgrp95AddItemEx") : NULL;
        if (!wow) printf("     (11: 32-bit Windows keeps WINHELP.EXE: no change expected)\n");
        sprintf(c11[0], "%s\\WINHELP.EXE C:\\Help Files\\a.hlp", win);
        sprintf(ic[0], "%s\\WINHELP.EXE", win);
        strcpy(c11[1], "winhelp.exe -n 3 a.hlp");
        strcpy(ic[1], "");
        sprintf(c11[2], "\"%s\\notepad.exe\" a.txt", win);
        sprintf(ic[2], "%s\\notepad.exe", win);
        sprintf(hd, "%s\\Help Dir", g_dir);       /* 11d: an existing help file, blanks */
        CreateDirectoryA(hd, NULL);
        strcat(hd, "\\b c.hlp");
        put(hd, "x");
        sprintf(c11[3], "WINHELP.EXE -n 2 %s", hd);
        strcpy(ic[3], "");
        strcpy(c11[4], "winhelp.exe \"C:\\x y\\a.hlp\"");  /* 11e: quoted already */
        strcpy(ic[4], "");
        if (wow) {                                  /* RC47: the help file quoted */
            sprintf(w11[0], "\"%s\\winhlp32.exe\" \"C:\\Help Files\\a.hlp\"", win);
            sprintf(wi[0], "%s\\winhlp32.exe", win);
            sprintf(w11[1], "\"%s\\winhlp32.exe\" -n 3 \"a.hlp\"", win);
            sprintf(w11[3], "\"%s\\winhlp32.exe\" -n 2 \"%s\"", win, hd);
            sprintf(w11[4], "\"%s\\winhlp32.exe\" \"C:\\x y\\a.hlp\"", win);
        } else {
            strcpy(w11[0], c11[0]); strcpy(wi[0], ic[0]); strcpy(w11[1], c11[1]);
            strcpy(w11[3], c11[3]); strcpy(w11[4], c11[4]);
        }
        strcpy(wi[1], "");
        strcpy(w11[2], c11[2]);
        strcpy(wi[2], ic[2]);
        strcpy(wi[3], "");
        strcpy(wi[4], "");
        if (!add) check(0, "11 stand-in _wutl95.dll loaded");
        for (k = 0; add && k < 5; k++) {
            DeleteFileA(wlog);
            DeleteFileA(ilog);
            add(0, "Grp", "Help", c11[k], g_dir, ic[k], 0, "", 1, 0);
            out[0] = '\0';
            f = fopen(wlog, "rb");
            if (f) { n = fread(out, 1, sizeof out - 1, f); out[n] = '\0'; fclose(f); }
            icon[0] = '\0';
            f = fopen(ilog, "rb");
            if (f) { n = fread(icon, 1, sizeof icon - 1, f); icon[n] = '\0'; fclose(f); }
            sprintf(what, "11%c %s", 'a' + k,
                    k == 0 ? "WINHELP.EXE by path: winhlp32.exe, icon, help file quoted (RC47)"
                  : k == 1 ? "bare winhelp.exe: winhlp32.exe, switches kept, help file quoted"
                  : k == 2 ? "another program: unchanged"
                  : k == 3 ? "an existing help file with blanks: quoted whole (RC47)"
                           : "a help file quoted already: unchanged");
            check(!strcmp(out, w11[k]) && !lstrcmpiA(icon, wi[k]), what);
            if (strcmp(out, w11[k]) || lstrcmpiA(icon, wi[k]))
                printf("     got  [%s] icon [%s]\n     want [%s] icon [%s]\n", out, icon, w11[k], wi[k]);
        }
    }

    {   /* 12: a shortcut to a missing Write (RC52z16, QuickTime 3.0's ReadMe) */
        typedef INT (WINAPI *AddItemEx_t)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR,
                                          DWORD, LPCSTR, DWORD, DWORD);
        char wp[MAX_PATH], wlog[MAX_PATH], ilog[MAX_PATH], found[MAX_PATH], doc[MAX_PATH + 32],
             c12[3][3 * MAX_PATH], w12[3][3 * MAX_PATH], ic12[3][64], wi12[3][MAX_PATH], icon[MAX_PATH + 32];
        HMODULE w;
        AddItemEx_t add;
        FILE *f;
        size_t n;
        int k;
        lstrcpynA(wp, self, sizeof wp);
        strcpy(strrchr(wp, '\\') + 1, "_wutl95.dll");
        lstrcpynA(wlog, self, sizeof wlog);
        strcpy(strrchr(wlog, '\\') + 1, "cmd.txt");
        lstrcpynA(ilog, self, sizeof ilog);
        strcpy(strrchr(ilog, '\\') + 1, "icon.txt");
        w = LoadLibraryA(wp);
        add = w ? (AddItemEx_t)(void (*)(void))GetProcAddress(w, "Wgrp95AddItemEx") : NULL;
        sprintf(doc, "%s\\Help Dir\\read me.wri", g_dir);   /* blanks in the path */
        put(doc, "x");
        sprintf(c12[0], "WRITE.EXE %s", doc);                       /* 12a */
        strcpy(ic12[0], "WRITE.EXE");
        {   /* RC52z18: Write kept, in full, the document quoted after it */
            char wd[MAX_PATH];
            UINT k = GetSystemWindowsDirectoryA(wd, sizeof wd);   /* %SystemRoot% */
            if (k && wd[k - 1] == '\\') wd[k - 1] = '\0';
            sprintf(wi12[0], "%.200s\\write.exe", wd);
            sprintf(w12[0], strchr(wi12[0], ' ') ? "\"%s\" \"%s\"" : "%s \"%s\"", wi12[0], doc);
        }
        sprintf(c12[1], "wordpad.exe \"%s\"", doc);                 /* 12b */
        strcpy(ic12[1], "");
        sprintf(w12[1], "\"%s\"", doc);
        strcpy(wi12[1], "");
        sprintf(c12[2], "WRITE.EXE %s\\Help Dir\\gone.wri", g_dir);  /* 12c */
        strcpy(ic12[2], "WRITE.EXE");
        strcpy(w12[2], c12[2]);
        strcpy(wi12[2], "WRITE.EXE");
        if (SearchPathA(NULL, "write.exe", NULL, sizeof found, found, NULL)) {
            printf("     (12: this Windows has write.exe: the shortcut stays as written)\n");
            strcpy(w12[0], c12[0]); strcpy(wi12[0], ic12[0]); strcpy(w12[1], c12[1]);
        }
        if (!add) check(0, "12 stand-in _wutl95.dll loaded");
        for (k = 0; add && k < 3; k++) {
            DeleteFileA(wlog);
            DeleteFileA(ilog);
            add(0, "Grp", "ReadMe", c12[k], g_dir, ic12[k], 0, "", 1, 0);
            out[0] = '\0';
            f = fopen(wlog, "rb");
            if (f) { n = fread(out, 1, sizeof out - 1, f); out[n] = '\0'; fclose(f); }
            icon[0] = '\0';
            f = fopen(ilog, "rb");
            if (f) { n = fread(icon, 1, sizeof icon - 1, f); icon[n] = '\0'; fclose(f); }
            check(!strcmp(out, w12[k]) && !lstrcmpiA(icon, wi12[k]),
                  k == 0 ? "12a WRITE.EXE <readme>: <Windows>\\write.exe \"<readme>\", icon the same path"
                : k == 1 ? "12b wordpad.exe \"<readme>\": the readme itself"
                         : "12c WRITE.EXE on a missing file: unchanged");
            if (strcmp(out, w12[k]) || lstrcmpiA(icon, wi12[k]))
                printf("     got  [%s] icon [%s]\n     want [%s] icon [%s]\n", out, icon, w12[k], wi12[k]);
        }
    }

    printf("%s (%d failures)\n", fails ? "FAILED" : "PASSED", fails);
    return fails ? 1 : 0;
}
