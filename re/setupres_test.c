/* Harness for DIALOG 7500 taken from the package's own _SETUP.DLL
 * (src32 setupres.c + statusdlg.c).  2026-11-12.
 * For each "dir|AppName" argument: is3_status_show() as main.c calls it,
 * then prints control 101's text, the client size, whether the icon
 * control holds an icon, and the gauge.  Build (from src32/, after
 * `make win`):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -m32 -D_WIN32_WINNT=0x0501
 *     -I. -o ../re/dlgprobe.exe ../re/setupres_test.c statusdlg.c
 *     setupres.c ne2pe.c gauge.c tbar.c bgbitmap.c w95box.c is3util.c
 *     launcher.res -mwindows -lcomctl32
 * usage: dlgprobe <out.txt> "dir|AppName" ...   */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "statusdlg.h"

static BOOL CALLBACK find_dlg(HWND h, LPARAM lp)
{
    if (GetDlgItem(h, 101)) { *(HWND *)lp = h; return FALSE; }
    return TRUE;
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cl, int sh)
{
    FILE *out;
    int i;
    (void)hi; (void)hp; (void)cl; (void)sh;
    if (__argc < 3 || !(out = fopen(__argv[1], "w"))) return 2;
    for (i = 2; i < __argc; i++) {
        char dir[MAX_PATH], *bar, text[1024];
        HWND dlg = NULL;
        RECT rc;
        lstrcpynA(dir, __argv[i], sizeof dir);
        bar = strchr(dir, '|');
        if (bar) *bar++ = '\0';
        is3_status_show(1, 1, bar ? bar : "", dir, 0);
        EnumThreadWindows(GetCurrentThreadId(), find_dlg, (LPARAM)&dlg);
        fprintf(out, "=== %s  [AppName \"%s\"]\n", dir, bar ? bar : "");
        if (!dlg) { fprintf(out, "  no dialog\n"); fflush(out); continue; }
        GetDlgItemTextA(dlg, 101, text, sizeof text);
        GetClientRect(dlg, &rc);
        fprintf(out, "  text : %s\n  size : %ldx%ld  icon=%s  gauge=%s\n", text,
                rc.right, rc.bottom,
                SendDlgItemMessageA(dlg, 7001, STM_GETICON, 0, 0) ? "yes" : "no",
                GetDlgItem(dlg, 7301) ? "yes" : "no");
        fflush(out);
        is3_status_hide();
    }
    fclose(out);
    return 0;
}
