/* Harness for src32/w95ui.c's sounds beside a looping one (RC43, owner's
 * RC42 Sandbox 2: Barbie Print'n Play's music, MYWAV's looping
 * sndPlaySound in the engine's process, stopped for good at the first
 * Windows 95 Chord / Ding, which w95ui.c played with PlaySound -- one
 * sound per process).  This exe plays the engine: w95ui_init, a looping
 * sndPlaySound (SND_ASYNC | SND_LOOP, as MYWAV's StartWav), then a
 * question box's MessageBeep (the Chord, unless the scheme is "No
 * Sounds").  3 s later, once the Chord is over, sndPlaySound with
 * SND_NOSTOP must still be refused: the loop plays on.  With the old
 * w95ui.c (PlaySound) it is accepted: nothing was playing any more.
 * Plays real sounds (host harness).
 * Build (from re/, after make win in src32 with the sounds):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -D_WIN32_WINNT=0x0600 -I../src32
 *     -o w95snd.exe w95snd_test.c ../src32/w95ui.c ../src32/stubhook.c ../src32/w95icons.res -lwinmm
 * usage: w95snd [looping .wav]   (default C:\Windows\Media\Alarm01.wav) */
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include "w95ui.h"

static int fails;

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

int main(int argc, char **argv)
{
    HMODULE me = GetModuleHandleA(NULL);
    const char *loop = argc > 1 ? argv[1] : "C:\\Windows\\Media\\Alarm01.wav";
    const w95ui_probe *pr;
    int before;

    w95ui_init(me, me);
    check(w95ui_ready(5000), "w95ui ready");
    check(sndPlaySoundA(loop, SND_ASYNC | SND_LOOP | SND_NODEFAULT), "looping sound started");
    Sleep(500);
    check(!sndPlaySoundA(loop, SND_ASYNC | SND_NOSTOP | SND_NODEFAULT),
          "the loop is playing (SND_NOSTOP refused)");
    pr = w95ui_test_probe();
    before = pr->plays;
    MessageBeep(MB_ICONQUESTION);
    check(pr->plays == before + 1 && pr->last_sound == W95_SND_CHORD,
          "MessageBeep(question) played the Windows 95 Chord");
    Sleep(3000);
    check(!sndPlaySoundA(loop, SND_ASYNC | SND_NOSTOP | SND_NODEFAULT),
          "3 s later the loop still plays");
    /* RC44 (owner's RC43 Sandbox 2R: a Ding and the success box's sound
     * played together): two sounds at once, as a script's MessageBeep(0)
     * followed by an information box's own -- the first is cut, the loop
     * plays on (Windows 95: one system sound at a time). */
    {
        long cuts = w95ui_test_cuts();
        before = pr->plays;
        MessageBeep(MB_OK);
        Sleep(30);
        MessageBeep(MB_ICONASTERISK);
        Sleep(1500);
        check(pr->plays == before + 2, "Ding then the information box's sound: both handled");
        check(w95ui_test_cuts() == cuts + 1, "the Ding was cut by the box's sound (one at a time)");
        check(!sndPlaySoundA(loop, SND_ASYNC | SND_NOSTOP | SND_NODEFAULT),
              "the loop still plays after both");
    }
    sndPlaySoundA(NULL, SND_ASYNC);
    printf("%s (%d failures)\n", fails ? "FAILED" : "PASSED", fails);
    return fails;
}
