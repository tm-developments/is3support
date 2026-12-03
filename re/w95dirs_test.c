/* Harness for src32/w95dirs.c (2026-11-12): Windows 95 shell folders
 * mapped to the All Users folders for the engine's file calls.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o w95dirs.exe
 *     w95dirs_test.c ../src32/w95dirs.c
 * Run via PowerShell.  usage: w95dirs */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "w95dirs.h"

static int runs, fails;

static void m(const char *in, const char *want)
{
    char b[MAX_PATH];
    const char *got = w95dirs_map(in, b);
    runs++;
    if (strcmp(got, want)) { fails++; printf("FAIL %s\n  got  [%s]\n  want [%s]\n", in, got, want); }
    else printf("ok   %s\n", in);
}

int main(void)
{
    char longp[MAX_PATH + 40];
    int n;

    puts("-- real system");
    n = w95dirs_init();
    printf("     active entries: %d\n", n);
    /* 3 Windows 95 folders + the user's Start menu (+ its 8.3 form when it
     * differs; 8.3 names may be off on a disk). */
    runs++; if (n < 4 || n > 5) { fails++; puts("FAIL expected 4 or 5 active entries"); } else puts("ok   4-5 active");
    {
        char user[MAX_PATH], all[MAX_PATH], in[MAX_PATH], want[MAX_PATH], b[MAX_PATH];
        typedef BOOL (WINAPI *sp_t)(HWND, LPSTR, int, BOOL);
        sp_t sp = (sp_t)(void (*)(void))GetProcAddress(LoadLibraryA("shell32.dll"), "SHGetSpecialFolderPathA");
        if (sp && sp(NULL, user, 0x0B, FALSE) && sp(NULL, all, 0x16, FALSE)) {
            wsprintfA(in, "%s\\Programs\\iM1A2 Abrams", user);
            wsprintfA(want, "%s\\Programs\\iM1A2 Abrams", all);
            m(in, want);                                            /* the user's Start menu */
            runs++;
            if (strcmp(w95dirs_map_user(in, b), want)) { fails++; puts("FAIL map_user"); }
            else puts("ok   map_user");
            if (GetShortPathNameA(user, b, sizeof b) && lstrcmpiA(b, user)) {
                lstrcatA(b, "\\Programs");
                wsprintfA(want, "%s\\Programs", all);
                m(b, want);                                         /* its 8.3 form */
            }
        } else {
            runs++; fails++; puts("FAIL no shell folders");
        }
    }

    puts("-- mapping (fixed entries)");
    w95dirs_set(0, "C:\\Windows\\Desktop", "C:\\Users\\Public\\Desktop");
    w95dirs_set(1, "C:\\Windows\\Start Menu\\", "C:\\ProgramData\\Microsoft\\Windows\\Start Menu");
    w95dirs_set(2, "C:\\My Documents", "C:\\Users\\Public\\Documents");
    m("C:\\Windows\\Desktop", "C:\\Users\\Public\\Desktop");
    m("C:\\WINDOWS\\DESKTOP\\Reading Blaster Ages 9-12.lnk",
      "C:\\Users\\Public\\Desktop\\Reading Blaster Ages 9-12.lnk");
    m("c:\\windows\\start menu\\Programs\\.\\Davidson\\Reading Blaster Ages 9-12\\Reading Blaster Ages 9-12.lnk",
      "C:\\ProgramData\\Microsoft\\Windows\\Start Menu\\Programs\\.\\Davidson\\Reading Blaster Ages 9-12\\Reading Blaster Ages 9-12.lnk");
    m("C:\\Windows\\Start Menu", "C:\\ProgramData\\Microsoft\\Windows\\Start Menu");
    m("C:\\My Documents\\story.doc", "C:\\Users\\Public\\Documents\\story.doc");
    m("C:\\Windows\\Desktop2\\x", "C:\\Windows\\Desktop2\\x");           /* whole component */
    m("C:\\Windows\\Start Menus", "C:\\Windows\\Start Menus");
    m("C:\\Windows\\system32\\notepad.exe", "C:\\Windows\\system32\\notepad.exe");
    m("D:\\Windows\\Desktop\\x", "D:\\Windows\\Desktop\\x");
    m("Desktop\\x", "Desktop\\x");                                       /* relative */
    m("C:\\Windows\\Desktop/x.lnk", "C:\\Users\\Public\\Desktop/x.lnk");
    memset(longp, 'a', sizeof longp); memcpy(longp, "C:\\Windows\\Desktop\\", 19);
    longp[MAX_PATH - 1] = '\0';
    m(longp, longp);                                                     /* too long: unchanged */
    {
        char b[MAX_PATH];
        runs++;
        if (w95dirs_map(NULL, b) != NULL) { fails++; puts("FAIL NULL"); } else puts("ok   NULL");
    }
    puts("-- the user's Start menu (fixed entries)");
    w95dirs_set(3, "C:\\Users\\IS3\\AppData\\Roaming\\Microsoft\\Windows\\Start Menu",
                "C:\\ProgramData\\Microsoft\\Windows\\Start Menu");
    w95dirs_set(4, "C:\\Users\\IS3\\AppData\\Roaming\\MICROS~1\\Windows\\STARTM~1",
                "C:\\ProgramData\\Microsoft\\Windows\\Start Menu");
    m("C:\\Users\\IS3\\AppData\\Roaming\\Microsoft\\Windows\\Start Menu\\Programs\\iM1A2 Abrams\\Abrams.lnk",
      "C:\\ProgramData\\Microsoft\\Windows\\Start Menu\\Programs\\iM1A2 Abrams\\Abrams.lnk");
    m("c:\\users\\is3\\appdata\\roaming\\micros~1\\windows\\startm~1\\Programs",
      "C:\\ProgramData\\Microsoft\\Windows\\Start Menu\\Programs");
    m("C:\\Users\\IS3\\AppData\\Roaming\\Microsoft\\Windows\\Start Menu2\\x",
      "C:\\Users\\IS3\\AppData\\Roaming\\Microsoft\\Windows\\Start Menu2\\x");
    m("C:\\Users\\IS3\\Desktop\\x.lnk", "C:\\Users\\IS3\\Desktop\\x.lnk");      /* desktop stays */
    {
        char b[MAX_PATH];
        runs++;
        if (strcmp(w95dirs_map_user("C:\\Windows\\Start Menu\\Programs", b),
                   "C:\\Windows\\Start Menu\\Programs")) { fails++; puts("FAIL map_user took <WINDIR>"); }
        else puts("ok   map_user leaves <WINDIR>\\Start Menu");
    }

    puts("-- command lines");
    {
        static const char *const cases[][2] = {
            { "explorer.exe C:\\Users\\IS3\\AppData\\Roaming\\Microsoft\\Windows\\Start Menu\\Programs\\iM1A2 Abrams",
              "explorer.exe C:\\ProgramData\\Microsoft\\Windows\\Start Menu\\Programs\\iM1A2 Abrams" },
            { "explorer.exe \"C:\\Windows\\Start Menu\\Programs\\Davidson\"",
              "explorer.exe \"C:\\ProgramData\\Microsoft\\Windows\\Start Menu\\Programs\\Davidson\"" },
            { "explorer /e,C:\\Users\\IS3\\AppData\\Roaming\\MICROS~1\\Windows\\STARTM~1\\Programs",
              "explorer /e,C:\\ProgramData\\Microsoft\\Windows\\Start Menu\\Programs" },
            { "explorer.exe C:\\Windows\\Start Menus", NULL },          /* not a whole component */
            { "explorer.exe D:\\Games", NULL },
            { "", NULL },
        };
        size_t i;
        for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
            char out[1024];
            int r = w95dirs_map_args(cases[i][0], out, sizeof out);
            runs++;
            if (cases[i][1] ? (!r || strcmp(out, cases[i][1])) : r) {
                fails++;
                printf("FAIL args [%s]\n  got  %d [%s]\n  want [%s]\n", cases[i][0], r, r ? out : "",
                       cases[i][1] ? cases[i][1] : "(unchanged)");
            } else {
                printf("ok   args [%s]\n", cases[i][0]);
            }
        }
        {
            char tiny[20];
            runs++;
            if (w95dirs_map_args(cases[0][0], tiny, sizeof tiny)) { fails++; puts("FAIL args: too small"); }
            else puts("ok   args: too small -> unchanged");
        }
    }

    w95dirs_set(0, "C:\\X", "c:\\x\\");                                  /* same folder: off */
    m("C:\\X\\y", "C:\\X\\y");

    printf("%d/%d passed\n", runs - fails, runs);
    return fails != 0;
}
