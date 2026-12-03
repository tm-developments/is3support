/* rt586win.c -- the main -> WinMain wrapper, Pentium-safe (see rt586.c).
 * The runtime's own (libmingw32.a crtexewin.o) is built for the Pentium
 * Pro (CMOV).  This one does the same: WinMain gets the module, no
 * previous instance, the command line after the program's name, and
 * the show state from STARTUPINFO (SW_SHOWDEFAULT when none is given).
 * Linked into the programs that have WinMain (lzwserv.exe, _isdel.exe). */
#include <windows.h>

int main(void)
{
    STARTUPINFOA si;
    char *p = GetCommandLineA();
    int show = SW_SHOWDEFAULT;
    if (*p == '"') {                                   /* the program's name */
        p++;
        while (*p && *p != '"') p++;
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t') p++;
    }
    while (*p == ' ' || *p == '\t') p++;
    GetStartupInfoA(&si);
    if (si.dwFlags & STARTF_USESHOWWINDOW) show = si.wShowWindow;
    return WinMain(GetModuleHandleA(NULL), NULL, p, show);
}
