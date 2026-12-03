/* ntvdmprobe.c -- field probe (owner, 2026-11-18: an external "bridge"
 * for 16-bit EXE Builder SFXes such as WorldNet's CD32.EXE, which carry
 * no version resource).  Question: does an NtVdm64 key whose
 * InternalName, ProductName and ProductVersion are all "*" catch a
 * 16-bit program that has no version resource, so Windows starts a
 * 32-bit program in its place?  This exe stands in for that program: it
 * appends its own command line (what Windows passed: the key's
 * CommandLine with %m and %c filled in) to Desktop\ntvdmprobe.log and
 * shows it.  Nothing else.  Pair with dist\sfxprobe\probe.reg.
 * Build (from re/): i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -mwindows
 *   -o ntvdmprobe.exe ntvdmprobe.c */
#include <windows.h>
#include <stdio.h>

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR args, int show)
{
    char path[MAX_PATH + 40], msg[1400];
    const char *cmd = GetCommandLineA();
    DWORD n = GetEnvironmentVariableA("USERPROFILE", path, MAX_PATH);
    FILE *f;
    SYSTEMTIME t;
    (void)inst; (void)prev; (void)args; (void)show;
    GetLocalTime(&t);
    if (n && n < MAX_PATH) {
        lstrcatA(path, "\\Desktop\\ntvdmprobe.log");
        if ((f = fopen(path, "a")) != NULL) {
            fprintf(f, "%02d:%02d:%02d  %s\n", t.wHour, t.wMinute, t.wSecond, cmd);
            fclose(f);
        }
    }
    _snprintf(msg, sizeof msg - 1, "Started by Windows in place of a 16-bit program.\n\n"
              "Command line:\n%s", cmd);
    msg[sizeof msg - 1] = '\0';
    MessageBoxA(NULL, msg, "NtVdm64 probe", MB_OK | MB_ICONINFORMATION);
    return 0;
}
