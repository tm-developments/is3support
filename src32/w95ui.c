/* w95ui.c -- Windows 95 sounds, cursors and no cursor shadow.
 *
 * PORT DEVIATION, cosmetic (owner decisions 2026-11-16 / 2026-11-17: "add
 * to the Win95 immersion factor").  In the port's own processes only:
 * setup32.exe, lzwserv.exe, the engine (is3x86.dll) and UNINST.EXE
 * (the look's version.dll).  Nothing the user has set is changed: not
 * the sound scheme, not the cursor scheme, and the cursor shadow only
 * while one of these processes has the foreground window, never saved.
 *
 * Sounds.  Every MessageBeep and every message box with an icon reaches
 * Windows through one call in user32: its import of win32u's
 * NtUserMessageBeep (checked 2026-11-17 on Windows 11: MessageBeep and
 * MessageBox with MB_ICONHAND / QUESTION / EXCLAMATION each call it once
 * with that type; a box without an icon, or MB_USERICON, not at all).
 * The sound itself is then played outside the process, from the user's
 * scheme.  So user32's import slot is pointed here: for the five message
 * types the Windows 95 sound plays instead (owner's Windows 95 default
 * scheme: Default Beep = DING.WAV; Asterisk, Exclamation, Critical Stop
 * and Question = CHORD.WAV), from this module's WAVE resources, with
 * winmm's PlaySound.  An event the user's scheme leaves silent stays
 * silent, except Question: today's default schemes leave it empty, and
 * Windows 95's played the Chord there, so a question box plays it unless
 * the scheme is "No Sounds" (owner, 2026-11-17).  With no scheme entry,
 * SoundSentry on (its visual signal comes with Windows' own beep), or
 * no resources, Windows plays its own.
 * A click on a window disabled by a modal box (Windows' beep from inside
 * the kernel) plays the Ding the same way: my_msgcall.
 * Windows 10 1607 on (win32u.dll).  Windows 10's user32 (22H2 read
 * 2026-11-25) has no NtUserMessageBeep import: its MessageBeep is
 * NtUserCallOneParam(type, 39h), so there that slot is hooked, filtered
 * on the routine read from MessageBeep (stub_beep_import), and
 * DefWindowProc's FNID is learned as below.  Before it (XP .. 10 1507; owner
 * 2026-11-22: "cover every Windows possible") user32 calls the kernel
 * through stubs of its own, which stubhook.c finds and hooks in place:
 * MessageBeep's NtUserCallOneParam stub, which every beep of user32
 * goes through (filtered on MessageBeep's routine number), SetCursor's
 * own stub, and NtUserMessageCall's, whose DefWindowProc FNID is
 * learned at start (re/FINDINGS.md "user32 before win32u.dll").
 *
 * Cursors.  The "(None)" scheme's cursors, which user32.dll itself
 * carries as cursor resources 100..114 (rendered and matched
 * 2026-11-17), stand in for Windows' standard cursors as the user's
 * scheme has them: in class cursors (the system classes of this process,
 * and classes registered through w95ui_RegisterClassA / ExA), and in
 * SetCursor calls (user32's import of win32u's NtUserSetCursor: the
 * engine's hourglass).  Window borders and other cursors Windows sets
 * inside the kernel keep the user's.  Not under High Contrast or with an
 * enlarged pointer (accessibility).
 *
 * Cursor shadow.  Windows 95 had none; the setting is desktop-wide
 * (SPI_SETCURSORSHADOW), so it is turned off only while a window of one
 * of our processes is in front and put back when another program's is,
 * without SPIF_UPDATEINIFILE: a sign-out always restores it.  The
 * processes share one record (a named mapping and mutex in the session):
 * which processes are ours, whether the shadow is off by us and whether
 * it was on before, so they agree whoever moves first; a process that
 * died is dropped from the record by the next one to look.
 * The setup tool alone (owner 2026-11-29, XP SP0: "only over setup
 * windows", for the tool) goes by the pointer instead
 * (w95ui_shadow_by_pointer, from the look DLL when its host exports
 * IS3LookOnly): it looks at the window under the pointer every 50 ms and
 * counts only while that is one of its own setup windows (the test the
 * frame code gives: framed by us, a menu, not Windows' own such as
 * Properties); in front or not does not matter for it, and a process
 * going by the front does not count it as "ours" in front.  The shadow is
 * off while either says so. */
#include "w95ui.h"
#include "stubhook.h"
#include "osver.h"
#include <mmsystem.h>
#include <stdlib.h>
#include <string.h>

typedef void (*w95ui_anyfn)(void);
typedef BOOL    (WINAPI *beep_t)(UINT);
typedef HCURSOR (WINAPI *setcur_t)(HCURSOR);
typedef BOOL    (WINAPI *PlaySoundA_t)(LPCSTR, HMODULE, DWORD);
typedef ATOM    (WINAPI *RegisterClassA_t)(const WNDCLASSA *);
typedef ATOM    (WINAPI *RegisterClassExA_t)(const WNDCLASSEXA *);

#ifndef SPI_GETCURSORSHADOW
#define SPI_GETCURSORSHADOW 0x101A
#define SPI_SETCURSORSHADOW 0x101B
#endif
#ifndef SND_RESOURCE
#define SND_ASYNC     0x0001
#define SND_NODEFAULT 0x0002
#define SND_RESOURCE  0x00040004L
#endif

static LONG     g_started;
static HMODULE  g_res, g_user32;
static beep_t   real_beep;
static setcur_t real_setcur;
static RegisterClassA_t   nx_RegisterClassA;
static RegisterClassExA_t nx_RegisterClassExA;
static HANDLE   g_ready_ev;
static w95ui_probe g_probe;
static char     g_scheme[128] = "AppEvents\\Schemes";
static int      g_noplay;

/* ---- import slots --------------------------------------------------- */

/* Every import slot of m that holds `want` now holds `repl`; the old value
 * in *orig.  Returns the number of slots changed. */
static int patch_slots(HMODULE m, FARPROC want, w95ui_anyfn repl, w95ui_anyfn *orig)
{
    BYTE *base = (BYTE *)m;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS *nt;
    IMAGE_IMPORT_DESCRIPTOR *d;
    IMAGE_DATA_DIRECTORY *dir;
    int n = 0;

    if (!m || !want || dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir->VirtualAddress) return 0;
    for (d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress); d->Name; d++) {
        IMAGE_THUNK_DATA *t = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; t->u1.Function; t++) {
            DWORD old;
            if ((FARPROC)t->u1.Function != want) continue;
            if (!VirtualProtect(&t->u1.Function, sizeof t->u1.Function, PAGE_READWRITE, &old))
                continue;
            if (orig && !*orig) *orig = (w95ui_anyfn)t->u1.Function;
            t->u1.Function = (DWORD_PTR)repl;
            VirtualProtect(&t->u1.Function, sizeof t->u1.Function, old, &old);
            n++;
        }
    }
    return n;
}

/* ---- sounds ----------------------------------------------------------- */

static PlaySoundA_t snd_play(void)
{
    static PlaySoundA_t p;
    static LONG tried;
    if (!p && !InterlockedExchange(&tried, 1)) {
        char path[MAX_PATH + 16];
        UINT n = GetSystemDirectoryA(path, MAX_PATH);
        if (n && n < MAX_PATH) {
            HMODULE w;
            lstrcatA(path, "\\winmm.dll");                /* System32 only */
            w = LoadLibraryA(path);
            if (w) p = (PlaySoundA_t)(w95ui_anyfn)GetProcAddress(w, "PlaySoundA");
        }
    }
    return p;
}

/* RC43 (owner, RC42 Sandbox 2, Barbie Print'n Play: "once a Win95 system
 * sound (chord or ding) plays, the background music (MYWAV) will stop"):
 * PlaySound is one sound per process, and the music is the script's own
 * looping sndPlaySound (x86redir.c MYWAV stand-in) in the same process,
 * so the Ding ended it.  Windows plays its own system sounds outside the
 * process, beside whatever a program plays; so do these now: each on a
 * waveOut stream of its own (a short thread opens the device, plays the
 * WAVE resource and closes it), which Windows mixes with the music.
 * PlaySound stays the fallback when the device or the data is not to be
 * had. */
typedef MMRESULT (WINAPI *woOpen_t)(LPHWAVEOUT, UINT, LPCWAVEFORMATEX, DWORD_PTR, DWORD_PTR, DWORD);
typedef MMRESULT (WINAPI *woHdr_t)(HWAVEOUT, LPWAVEHDR, UINT);
typedef MMRESULT (WINAPI *woClose_t)(HWAVEOUT);
static woOpen_t  wo_open;
static woHdr_t   wo_prep, wo_write, wo_unprep;
static woClose_t wo_close;
static woClose_t wo_reset;              /* waveOutReset: same shape as waveOutClose */
static volatile LONG g_wo_cut;          /* streams ended by a newer sound (harness) */

/* RC44 (owner, RC43 Sandbox 2R: "the ding sound plays with the asterisk
 * sound for the success message box", Abrams and Mr. Photo): two of these
 * sounds asked for together (the script's Ding, then the box's own) now
 * both played, mixed.  Windows 95 played one system sound at a time: a
 * new one cut the one playing (Windows 95 USER.EXE: MessageBeep is an
 * async PlaySound without SND_NOSTOP; re/FINDINGS.md "Windows 95
 * MessageBeep") (and PlaySound, before RC43, did the same
 * within the process).  So each new sound ends the one of ours still
 * playing; the program's own sounds (Barbie's music) still play beside. */
static volatile LONG g_wo_seq;          /* the latest sound; older streams stop */

typedef struct { const BYTE *fmt; DWORD fmt_len; const BYTE *data; DWORD data_len; LONG seq; } wo_job;

static int wo_load(void)
{
    static LONG state;                  /* 0 not tried, 1 ready, 2 none */
    if (InterlockedCompareExchange(&state, 3, 0) == 0) {
        char path[MAX_PATH + 16];
        UINT n = GetSystemDirectoryA(path, MAX_PATH);
        HMODULE w = NULL;
        if (n && n < MAX_PATH) {
            lstrcatA(path, "\\winmm.dll");                /* System32 only */
            w = LoadLibraryA(path);
        }
        if (w) {
            wo_open   = (woOpen_t)(w95ui_anyfn)GetProcAddress(w, "waveOutOpen");
            wo_prep   = (woHdr_t)(w95ui_anyfn)GetProcAddress(w, "waveOutPrepareHeader");
            wo_write  = (woHdr_t)(w95ui_anyfn)GetProcAddress(w, "waveOutWrite");
            wo_unprep = (woHdr_t)(w95ui_anyfn)GetProcAddress(w, "waveOutUnprepareHeader");
            wo_close  = (woClose_t)(w95ui_anyfn)GetProcAddress(w, "waveOutClose");
            wo_reset  = (woClose_t)(w95ui_anyfn)GetProcAddress(w, "waveOutReset");
        }
        InterlockedExchange(&state, wo_open && wo_prep && wo_write && wo_unprep && wo_close ? 1 : 2);
    }
    while (state == 3) Sleep(0);
    return state == 1;
}

/* The RIFF WAVE resource's "fmt " and "data" chunks. */
static int wo_parse(HMODULE m, int id, wo_job *j)
{
    HRSRC r = FindResourceA(m, MAKEINTRESOURCEA(id), "WAVE");
    HGLOBAL g = r ? LoadResource(m, r) : NULL;
    const BYTE *p = g ? (const BYTE *)LockResource(g) : NULL, *end;
    DWORD size = r ? SizeofResource(m, r) : 0;
    memset(j, 0, sizeof *j);
    if (!p || size < 12 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4)) return 0;
    end = p + size;
    for (p += 12; p + 8 <= end; ) {
        DWORD len = (DWORD)p[4] | ((DWORD)p[5] << 8) | ((DWORD)p[6] << 16) | ((DWORD)p[7] << 24);
        if (len > (DWORD)(end - p - 8)) return 0;
        if (!memcmp(p, "fmt ", 4)) { j->fmt = p + 8; j->fmt_len = len; }
        else if (!memcmp(p, "data", 4)) { j->data = p + 8; j->data_len = len; }
        p += 8 + len + (len & 1);
    }
    return j->fmt && j->fmt_len >= 16 && j->data && j->data_len;
}

static DWORD WINAPI wo_thread(LPVOID arg)
{
    wo_job *j = (wo_job *)arg;
    WAVEFORMATEX wf;
    WAVEHDR h;
    HWAVEOUT out = NULL;
    int t;
    memset(&wf, 0, sizeof wf);
    memcpy(&wf, j->fmt, 16);                          /* PCM: the first 16 bytes */
    wf.cbSize = 0;
    if (wo_open(&out, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
        memset(&h, 0, sizeof h);
        h.lpData = (LPSTR)j->data;                    /* the resource stays mapped */
        h.dwBufferLength = j->data_len;
        if (wo_prep(out, &h, sizeof h) == MMSYSERR_NOERROR) {
            if (j->seq == g_wo_seq && wo_write(out, &h, sizeof h) == MMSYSERR_NOERROR) {
                for (t = 0; t < 2000 && !(h.dwFlags & WHDR_DONE); t++) {    /* <= 10 s */
                    if (j->seq != g_wo_seq) {                   /* a newer sound: this one ends */
                        if (wo_reset) wo_reset(out);
                        g_wo_cut++;
                        break;
                    }
                    Sleep(5);
                }
                for (t = 0; t < 200 && !(h.dwFlags & WHDR_DONE); t++) Sleep(5);  /* reset hands it back */
            }
            wo_unprep(out, &h, sizeof h);
        }
        wo_close(out);
    }
    free(j);
    return 0;
}

/* Starts the sound and returns at once; 0 if it could not be started. */
static int wo_play(HMODULE m, int id)
{
    wo_job *j;
    HANDLE th;
    WAVEFORMATEX wf;
    if (!wo_load() || !(j = (wo_job *)malloc(sizeof *j))) return 0;
    if (!wo_parse(m, id, j)) { free(j); return 0; }
    memcpy(&wf, j->fmt, 16);
    if (wf.wFormatTag != WAVE_FORMAT_PCM) { free(j); return 0; }
    j->seq = InterlockedIncrement(&g_wo_seq);               /* older streams stop (RC44) */
    th = CreateThread(NULL, 0, wo_thread, j, 0, NULL);
    if (!th) { free(j); return 0; }
    CloseHandle(th);
    return 1;
}

/* The user's scheme for this event: 1 a sound, 0 silent, -1 no entry. */
static int scheme_sound(const char *event)
{
    char key[256], v[MAX_PATH];
    DWORD len = sizeof v, type = 0;
    HKEY k;
    LONG r;
    if (strlen(g_scheme) + strlen(event) + 32 > sizeof key) return -1;
    lstrcpyA(key, g_scheme);
    lstrcatA(key, "\\Apps\\.Default\\");
    lstrcatA(key, event);
    lstrcatA(key, "\\.Current");
    if (RegOpenKeyExA(HKEY_CURRENT_USER, key, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return -1;
    r = RegQueryValueExA(k, NULL, NULL, &type, (BYTE *)v, &len);
    RegCloseKey(k);
    if (r == ERROR_FILE_NOT_FOUND) return 0;
    if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return -1;
    return len > 1 && v[0] ? 1 : 0;
}

/* The user's scheme is "No Sounds" (HKCU\AppEvents\Schemes = ".None"). */
static int no_sounds(void)
{
    char v[64];
    DWORD len = sizeof v, type = 0;
    HKEY k;
    LONG r;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, g_scheme, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS)
        return 0;
    r = RegQueryValueExA(k, NULL, NULL, &type, (BYTE *)v, &len);
    RegCloseKey(k);
    return r == ERROR_SUCCESS && type == REG_SZ && len > 1 && !lstrcmpiA(v, ".None");
}

static int sentry_on(void)
{
    SOUNDSENTRYA ss;
    memset(&ss, 0, sizeof ss);
    ss.cbSize = sizeof ss;
    return SystemParametersInfoA(SPI_GETSOUNDSENTRY, sizeof ss, &ss, 0) &&
           (ss.dwFlags & SSF_SOUNDSENTRYON);
}

static int native_here(void);
static int (*g_native_test)(HWND);

/* (owner, 8.1 2026-12-01: "use the user's ding sound when Map Network
 * Drive is up") One of Windows' own windows in front of this process --
 * Map Network Drive, its Browse For Folder or Connecting box, the tool's
 * Properties -- has Windows' own sounds, as it has the user's cursors:
 * the beep goes to Windows untouched, and so does a click on a window it
 * has disabled (Windows' own beep and flash).  Foreground first (the
 * window the beep is for, when it is this process's), else the window
 * active on this thread. */
static int native_front(void)
{
    HWND w;
    DWORD pid = 0;
    if (native_here()) return 1;
    if (!g_native_test) return 0;
    w = GetForegroundWindow();
    if (w && GetWindowThreadProcessId(w, &pid) && pid == GetCurrentProcessId())
        return g_native_test(w);
    w = GetActiveWindow();
    return w && g_native_test(w);
}

static BOOL WINAPI my_beep(UINT type)
{
    const char *event;
    int id, s;
    PlaySoundA_t play;

    if (native_front()) {
        g_probe.last_sound = -1;
        g_probe.plays++;
        return real_beep(type);
    }
    switch (type) {
    case MB_OK:              event = ".Default";          id = W95_SND_DING;  break;
    case MB_ICONHAND:        event = "SystemHand";        id = W95_SND_CHORD; break;
    case MB_ICONQUESTION:    event = "SystemQuestion";    id = W95_SND_CHORD; break;
    case MB_ICONEXCLAMATION: event = "SystemExclamation"; id = W95_SND_CHORD; break;
    case MB_ICONASTERISK:    event = "SystemAsterisk";    id = W95_SND_CHORD; break;
    default:                 event = NULL;                id = 0;             break;
    }
    if (event && !sentry_on()) {
        s = scheme_sound(event);
        if (type == MB_ICONQUESTION && s <= 0) s = no_sounds() ? 0 : 1;
        if (s == 0) {                                      /* silent, as Windows would be */
            g_probe.last_sound = 0;
            g_probe.plays++;
            return TRUE;
        }
        if (s > 0) {
            play = g_noplay ? NULL : snd_play();
            if (g_noplay) InterlockedIncrement(&g_wo_seq);  /* as a sound would */
            if (g_noplay || wo_play(g_res, id) ||
                (InterlockedIncrement(&g_wo_seq), 0) ||     /* the fallback ends ours too */
                (play && play(MAKEINTRESOURCEA(id), g_res,
                              SND_RESOURCE | SND_ASYNC | SND_NODEFAULT))) {
                g_probe.last_sound = id;
                g_probe.plays++;
                return TRUE;
            }
        }
    }
    g_probe.last_sound = -1;
    g_probe.plays++;
    return real_beep(type);
}

/* A click on a disabled window (one with a modal box or dialog up: the
 * background or the wizard page behind Exit Setup) is answered by
 * DefWindowProc's WM_SETCURSOR, hit test HTERROR: Windows plays its
 * Default Beep there inside the kernel and flashes the box, so the beep
 * never reaches NtUserMessageBeep.  Measured 2026-11-17 (Windows 11,
 * System Sounds session meter): user32's DefWindowProc reaches the kernel
 * through its import of win32u!NtUserMessageCall (FNID_DEFWINDOWPROC,
 * 0x29E); a left click that brings an inactive box forward is silent and
 * one on a box already in front beeps and flashes it, a right / middle /
 * X click always beeps; rewriting the message drops the flash with the
 * beep, while the beep setting off around the one call keeps the flash
 * and silences the beep.  So: Windows' beep off for that call (the
 * desktop-wide SPI_SETBEEP, never saved, back on at once), then this
 * process's Default Beep, the Windows 95 Ding (my_beep), when Windows
 * would have beeped: not a left click that changed the foreground
 * window.  With the beep setting off nothing plays, as in Windows. */
typedef LRESULT (WINAPI *msgcall_t)(HWND, UINT, WPARAM, LPARAM, ULONG_PTR, DWORD, BOOL);
static msgcall_t real_msgcall;
/* win32u's 0x29E; before win32u learned by learn_fnid (none yet: ~0) */
static volatile DWORD g_fnid_dwp = 0x29E;
static volatile DWORD g_learn_tid;     /* the thread learning it */
static volatile DWORD g_learned = ~0u;

static int g_sounds;                   /* the beep slot is ours */
static HCURSOR nc_cursor(HWND h, int ht);
static int native_for(HWND h);
static HCURSOR user_cursor(HCURSOR c);

static volatile LONG g_cls_user;             /* cls_set, below: the classes carry the user's cursors */
static volatile DWORD g_ui_tid;              /* ui_thread, below */
static volatile LONG g_refront;              /* a W95UI_REFRONT posted, not yet handled */
#define W95UI_REFRONT (WM_APP + 0x195)       /* ui_thread: judge the front again */
static DWORD fg_pid(HWND h);

/* (owner, 10 x64 at 150 %, MSI5 round: Choose Directory's Path box showed
 * Windows 95's arrow for single frames among its I-beams until Map Network
 * Drive had been opened and closed.)  The classes carried the user's
 * cursors (g_cls_user) with setup's own window in front: the front was
 * judged Windows' own at a moment it was not yet framed.  So while the
 * classes carry the user's cursors, a WM_SETCURSOR in setup's own window
 * with setup's own window in front has the front judged again. */
static void refront_check(void)
{
    HWND fg = GetForegroundWindow();
    if (!g_ui_tid || !fg || fg_pid(fg) != GetCurrentProcessId() || (g_native_test && g_native_test(fg)))
        return;
    if (!InterlockedExchange(&g_refront, 1) && !PostThreadMessageA(g_ui_tid, W95UI_REFRONT, 0, 0))
        g_refront = 0;
}

static LRESULT WINAPI my_msgcall(HWND h, UINT m, WPARAM w, LPARAM l, ULONG_PTR res, DWORD fnid,
                                 BOOL ansi)
{
    WORD mm = HIWORD(l);
    int ht = (short)LOWORD(l);
    BOOL on = FALSE;
    HWND fg;
    HCURSOR c;
    LRESULT r;

    if (m == WM_SETCURSOR && g_learn_tid && g_learn_tid == GetCurrentThreadId()) {
        g_learned = fnid;
        return real_msgcall(h, m, w, l, res, fnid, ansi);
    }
    if (m == WM_SETCURSOR && fnid == g_fnid_dwp && native_for(h)) {
        /* (owner, XP SP0, CHK30: Properties still had the Windows 95 arrow)
         * DefWindowProc sets the class cursor inside the kernel, and the
         * system classes carry the Windows 95 ones: on a thread of Windows'
         * own the user's is put back right after.
         * (owner, 10 x64 at 150 %, 2026-12-02: over Map Network Drive the
         * pointer flipped between the user's arrow and Windows 95's: the
         * Windows 95 class cursor was on the screen for an instant at every
         * move, long enough at 150 %, where Windows scales each new cursor.)
         * So in the client area, where DefWindowProc's whole answer is "the
         * parent first, else the class cursor", that is done here with the
         * user's cursor straight away; the frame (sizing arrows, the user's
         * own) is still DefWindowProc's. */
        HCURSOR now, u;
        /* Asked by a child (wParam another window): Windows' DefWindowProc
         * only asks its own parent and sets nothing (host-checked
         * 2026-12-02), so neither do we -- no fix-up either, which would
         * put a cursor up before the child's own. */
        if ((HWND)w != h) return real_msgcall(h, m, w, l, res, fnid, ansi);
        if (ht == HTCLIENT) {
            HCURSOR cc = (HCURSOR)(ULONG_PTR)GetClassLongPtrA(h, GCLP_HCURSOR);
            u = user_cursor(cc);
            if (u != cc) {                               /* the class carries one of ours */
                HWND p = (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) ? GetParent(h) : NULL;
                if (p && SendMessageA(p, WM_SETCURSOR, w, l)) return TRUE;
                g_probe.native_direct++;
                real_setcur(u);
                return FALSE;
            }
        }
        r = real_msgcall(h, m, w, l, res, fnid, ansi);
        now = GetCursor();
        u = user_cursor(now);
        if (u != now) { g_probe.native_fixups++; real_setcur(u); }
        return r;
    }
    if (m != WM_SETCURSOR || fnid != g_fnid_dwp)
        return real_msgcall(h, m, w, l, res, fnid, ansi);
    /* (MSI5 round, the same report) Only for the window under the pointer:
     * asked by a child, this used to set the parent's class cursor (its
     * Windows 95 arrow) before the child set its own (the I-beam), which
     * at 150 % showed as the arrow flashing over the Path box. */
    if (ht == HTCLIENT && g_cls_user && (HWND)w == h) {
        /* (owner, 10 x64 at 150 %, MSI4 round: with Map Network Drive up,
         * setup's Choose Directory behind it showed the user's arrow; fine
         * again once it closed.)  While the system classes carry the user's
         * cursors (cls_set: one of Windows' own windows in front), setup's
         * own windows answer in their client area as DefWindowProc would --
         * the parent first, else the class cursor -- with the Windows 95
         * one, so they keep it. */
        HCURSOR cc = (HCURSOR)(ULONG_PTR)GetClassLongPtrA(h, GCLP_HCURSOR), mine = w95ui_cursor(cc);
        if (mine != cc) {                               /* a user's cursor ours stands for */
            HWND p = (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) ? GetParent(h) : NULL;
            refront_check();
            if (p && SendMessageA(p, WM_SETCURSOR, w, l)) return TRUE;
            g_probe.own_direct++;
            real_setcur(mine);
            return FALSE;
        }
    }
    c = nc_cursor(h, ht);
    if (ht == HTERROR && g_sounds && !native_front() &&
        (mm == WM_LBUTTONDOWN || mm == WM_RBUTTONDOWN || mm == WM_MBUTTONDOWN ||
         mm == WM_XBUTTONDOWN) &&
        SystemParametersInfoA(SPI_GETBEEP, 0, &on, 0) && on) {
        fg = GetForegroundWindow();
        SystemParametersInfoA(SPI_SETBEEP, FALSE, NULL, 0);
        r = real_msgcall(h, m, w, l, res, fnid, ansi);
        SystemParametersInfoA(SPI_SETBEEP, TRUE, NULL, 0);
        g_probe.clicks++;
        if (mm != WM_LBUTTONDOWN || GetForegroundWindow() == fg) my_beep(MB_OK);
        if (c) SetCursor(c);
        return r;
    }
    if (!c) return real_msgcall(h, m, w, l, res, fnid, ansi);
    /* The title bar, frame, menu bar, scroll bars and caption buttons:
     * DefWindowProc sets the user's cursor for them inside the kernel (no
     * NtUserSetCursor), so it is done here, as DefWindowProc would: a
     * child asks its parent first. */
    if ((GetWindowLongA(h, GWL_STYLE) & WS_CHILD) && GetParent(h) &&
        SendMessageA(GetParent(h), WM_SETCURSOR, w, l))
        return TRUE;
    SetCursor(c);
    g_probe.nc_cursors++;
    return TRUE;
}

/* ---- cursors ---------------------------------------------------------- */

/* IDC_* -> user32.dll's own cursor resource (the "(None)" scheme). */
static const struct { WORD idc, res; } k_cur[] = {
    { 32512, 100 }, { 32513, 101 }, { 32514, 102 }, { 32515, 103 }, { 32516, 104 },
    { 32642, 105 }, { 32643, 106 }, { 32644, 107 }, { 32645, 108 }, { 32646, 109 },
    { 32648, 110 }, { 32650, 111 }, { 32651, 112 }, { 32649, 114 } };
#define NCUR (sizeof k_cur / sizeof k_cur[0])
static HCURSOR g_sys[NCUR], g_mine[NCUR];
static volatile LONG g_map;            /* 0 not built, 1 building, 2 built */

static int cursors_ok(void)
{
    HIGHCONTRASTA hc;
    HKEY k;
    DWORD size = 0, len = sizeof size, type = 0;
    memset(&hc, 0, sizeof hc);
    hc.cbSize = sizeof hc;
    if (SystemParametersInfoA(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) &&
        (hc.dwFlags & HCF_HIGHCONTRASTON))
        return 0;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Control Panel\\Cursors", 0, KEY_QUERY_VALUE, &k) ==
        ERROR_SUCCESS) {
        if (RegQueryValueExA(k, "CursorBaseSize", NULL, &type, (BYTE *)&size, &len) !=
                ERROR_SUCCESS || type != REG_DWORD)
            size = 0;
        RegCloseKey(k);
        if (size > 32) return 0;                       /* an enlarged pointer */
    }
    return 1;
}

static void ensure_map(void)
{
    size_t i;
    if (g_map == 2) return;
    if (InterlockedCompareExchange(&g_map, 1, 0) != 0) {
        while (g_map != 2) Sleep(0);
        return;
    }
    if (g_user32 && cursors_ok())
        for (i = 0; i < NCUR; i++) {
            g_sys[i] = LoadCursorA(NULL, MAKEINTRESOURCEA(k_cur[i].idc));
            g_mine[i] = (HCURSOR)LoadImageA(g_user32, MAKEINTRESOURCEA(k_cur[i].res),
                                            IMAGE_CURSOR, 0, 0, LR_DEFAULTSIZE);
            if (!g_sys[i] || !g_mine[i]) g_sys[i] = NULL;
        }
    InterlockedExchange(&g_map, 2);
}

HCURSOR w95ui_cursor(HCURSOR c)
{
    size_t i;
    if (!c || !g_started) return c;
    ensure_map();
    for (i = 0; i < NCUR; i++)
        if (g_sys[i] && c == g_sys[i]) return g_mine[i];
    return c;
}

/* (owner, XP SP0 2026-11-29: the setup tool's Properties -- Windows' own
 * dialog -- showed the Windows 95 arrow, with no shadow, and the user's
 * own only over its Advanced button.)  The system classes of the process
 * carry the Windows 95 cursors (fix_system_classes), so a thread of
 * Windows' own (w95ui_native_cursors_here, from the frame code: the
 * shell's Properties thread) gets each of them back as the user's when it
 * sets it, and Windows' own non-client cursors. */
static DWORD g_native_tls = 0xFFFFFFFF;         /* TLS_OUT_OF_INDEXES */
static int native_here(void)
{
    return g_native_tls != 0xFFFFFFFF && TlsGetValue(g_native_tls) != NULL;
}

/* ... and, by window, on a thread of ours (Confirm File Delete over the
 * tool's Browse...; owner 2026-11-29). */
void w95ui_set_native_test(int (*fn)(HWND)) { g_native_test = fn; }
static int native_for(HWND h)
{
    return native_here() || (g_native_test && h && g_native_test(h));
}

static int native_pointer(void)            /* for a bare SetCursor: the pointer's window */
{
    POINT pt;
    HWND h;
    if (native_here()) return 1;
    if (!g_native_test || !GetCursorPos(&pt) || (h = WindowFromPoint(pt)) == NULL) return 0;
    return GetWindowThreadProcessId(h, NULL) == GetCurrentThreadId() && g_native_test(h);
}

void w95ui_native_cursors_here(void)
{
    if (g_native_tls == 0xFFFFFFFF) {
        DWORD t = TlsAlloc();
        if (t == 0xFFFFFFFF) return;
        if (InterlockedCompareExchange((volatile LONG *)&g_native_tls, (LONG)t, (LONG)0xFFFFFFFF) !=
            (LONG)0xFFFFFFFF)
            TlsFree(t);                                   /* another thread was first */
    }
    TlsSetValue(g_native_tls, (LPVOID)1);
}

static HCURSOR user_cursor(HCURSOR c)
{
    size_t i;
    if (!c || g_map != 2) return c;
    for (i = 0; i < NCUR; i++)
        if (g_sys[i] && c == g_mine[i]) return g_sys[i];
    return c;
}

/* The Windows 95 cursor for a non-client hit test, as DefWindowProc picks
 * Windows' own (sizing arrows on a sizable, unmaximized frame, else the
 * arrow); NULL for the client area or when the swap is off. */
static HCURSOR nc_cursor(HWND h, int ht)
{
    LPCSTR idc = IDC_ARROW;
    HCURSOR sys, mine;
    switch (ht) {
    case HTCLIENT: case HTTRANSPARENT:
        return NULL;
    case HTLEFT: case HTRIGHT:          idc = IDC_SIZEWE;   break;
    case HTTOP: case HTBOTTOM:          idc = IDC_SIZENS;   break;
    case HTTOPLEFT: case HTBOTTOMRIGHT: idc = IDC_SIZENWSE; break;
    case HTTOPRIGHT: case HTBOTTOMLEFT: idc = IDC_SIZENESW; break;
    default: break;
    }
    if (idc != IDC_ARROW && IsZoomed(h)) idc = IDC_ARROW;
    sys = LoadCursorA(NULL, idc);
    mine = w95ui_cursor(sys);
    return mine != sys ? mine : NULL;
}

static HCURSOR user_cursor(HCURSOR c);
static HCURSOR WINAPI my_setcur(HCURSOR c)
{
    if (native_pointer()) return real_setcur(user_cursor(c));   /* Windows' own thread / window */
    return real_setcur(w95ui_cursor(c));
}

ATOM WINAPI w95ui_RegisterClassA(const WNDCLASSA *wc)
{
    if (!nx_RegisterClassA && g_user32)
        nx_RegisterClassA = (RegisterClassA_t)(w95ui_anyfn)GetProcAddress(g_user32, "RegisterClassA");
    if (!nx_RegisterClassA) return 0;
    if (wc && wc->hCursor) {
        HCURSOR m = w95ui_cursor(wc->hCursor);
        if (m != wc->hCursor) {
            WNDCLASSA c = *wc;
            c.hCursor = m;
            return nx_RegisterClassA(&c);
        }
    }
    return nx_RegisterClassA(wc);
}

ATOM WINAPI w95ui_RegisterClassExA(const WNDCLASSEXA *wc)
{
    if (!nx_RegisterClassExA && g_user32)
        nx_RegisterClassExA = (RegisterClassExA_t)(w95ui_anyfn)GetProcAddress(g_user32, "RegisterClassExA");
    if (!nx_RegisterClassExA) return 0;
    if (wc && wc->cbSize == sizeof *wc && wc->hCursor) {
        HCURSOR m = w95ui_cursor(wc->hCursor);
        if (m != wc->hCursor) {
            WNDCLASSEXA c = *wc;
            c.hCursor = m;
            return nx_RegisterClassExA(&c);
        }
    }
    return nx_RegisterClassExA(wc);
}

void w95ui_set_next(FARPROC reg, FARPROC regex)
{
    if (reg) nx_RegisterClassA = (RegisterClassA_t)(w95ui_anyfn)reg;
    if (regex) nx_RegisterClassExA = (RegisterClassExA_t)(w95ui_anyfn)regex;
}

/* The system classes this process already has: their class cursor (an
 * arrow or I-beam from the user's scheme) swapped once, in this process
 * only (system classes are per process). */
/* (owner, 10 x64 at 150 %, 2026-12-02, twice: over Map Network Drive the
 * pointer still showed Windows 95's arrow for single frames among the
 * user's.)  Windows' own dialogs in setup's process are made of these same
 * system classes, and whatever road Windows takes to their cursor it may
 * find the class's.  So the classes carry the user's cursors again while
 * one of Windows' own windows of this process is in front, and Windows 95's
 * once a window of setup's is (on_foreground; cls_set).  Windows' own
 * windows then never meet a Windows 95 cursor; setup's windows under such a
 * dialog (disabled while it is up) show the user's arrow meanwhile. */
#define CLS_MAX 8
static struct { char name[16]; HCURSOR user, mine; } g_cls[CLS_MAX];
static int g_ncls;

static void fix_class_of(HWND h, const char *name)
{
    HCURSOR c, m;
    if (!h) return;
    c = (HCURSOR)(ULONG_PTR)GetClassLongPtrA(h, GCLP_HCURSOR);
    m = w95ui_cursor(c);
    if (m == c) return;
    SetClassLongPtrA(h, GCLP_HCURSOR, (LONG_PTR)(ULONG_PTR)m);
    if (g_ncls < CLS_MAX) {
        lstrcpynA(g_cls[g_ncls].name, name, sizeof g_cls[g_ncls].name);
        g_cls[g_ncls].user = c;
        g_cls[g_ncls].mine = m;
        g_ncls++;
    }
}

/* A bare window of the class (ComboLBox through a drop-down combo box);
 * *combo gets the combo box to destroy instead, if one was made. */
static HWND cls_window(const char *name, HWND *combo)
{
    COMBOBOXINFO ci;
    HWND h;
    *combo = NULL;
    if (!lstrcmpiA(name, "ComboLBox")) {
        h = CreateWindowExA(0, "ComboBox", "", WS_POPUP | CBS_DROPDOWNLIST, 0, 0, 100, 100,
                            NULL, NULL, NULL, NULL);
        if (!h) return NULL;
        *combo = h;
        memset(&ci, 0, sizeof ci);
        ci.cbSize = sizeof ci;
        return GetComboBoxInfo(h, &ci) ? ci.hwndList : NULL;
    }
    return CreateWindowExA(0, name, "", WS_POPUP, 0, 0, 0, 0, NULL, NULL, NULL, NULL);
}

/* Only classes whose window can be made bare: ComboLBox (a combo box's
 * drop-down list) and MDIClient fault without their parent's data, so
 * the list's class is reached through a real drop-down combo box. */
static void fix_system_classes(void)
{
    static const char *const cls[] = { "#32770", "Button", "Edit", "Static", "ListBox",
        "ScrollBar", "ComboBox", "ComboLBox" };
    HWND h, combo;
    size_t i;
    for (i = 0; i < sizeof cls / sizeof cls[0]; i++) {
        h = cls_window(cls[i], &combo);
        fix_class_of(h, cls[i]);
        if (combo) DestroyWindow(combo);
        else if (h) DestroyWindow(h);
    }
}

/* The system classes' cursors: the user's (1) or Windows 95's (0). */
static void cls_set(int user)
{
    HWND h, combo;
    int i;
    if (g_cls_user == user) return;
    g_cls_user = user;
    for (i = 0; i < g_ncls; i++) {
        h = cls_window(g_cls[i].name, &combo);
        if (h) SetClassLongPtrA(h, GCLP_HCURSOR,
                                (LONG_PTR)(ULONG_PTR)(user ? g_cls[i].user : g_cls[i].mine));
        if (combo) DestroyWindow(combo);
        else if (h) DestroyWindow(h);
    }
    g_probe.cls_user = user;
}

/* ---- cursor shadow ---------------------------------------------------- */

#define SH_PIDS 16
typedef struct {
    DWORD pid[SH_PIDS];     /* our processes (0: free) */
    LONG  pointer[SH_PIDS]; /* that process goes by the pointer (the setup tool) */
    LONG  over[SH_PIDS];    /* ... and the pointer is over one of its setup windows */
    LONG  fg_ours;          /* one of ours that goes by the front is in front */
    LONG  off;              /* the shadow is off by us */
    LONG  was_on;           /* it was on before */
} sh_rec;

static HANDLE  g_sh_map, g_sh_mx;
static sh_rec *g_sh;
static int   (*g_sh_ours)(HWND);          /* set: this process goes by the pointer */
static volatile LONG g_sh_manual;         /* the harness decides (w95ui_test_over) */

static BOOL sh_get_real(void)
{
    BOOL on = FALSE;
    if (!SystemParametersInfoA(SPI_GETCURSORSHADOW, 0, &on, 0)) on = FALSE;
    return on;
}
static void sh_set_real(BOOL on)
{
    SystemParametersInfoA(SPI_SETCURSORSHADOW, 0, (PVOID)(ULONG_PTR)(on ? 1 : 0), 0);
}
static BOOL (*sh_get)(void) = sh_get_real;
static void (*sh_set)(BOOL) = sh_set_real;

static int alive(DWORD pid)
{
    HANDLE p;
    DWORD code = 0;
    if (pid == GetCurrentProcessId()) return 1;
    p = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!p) return GetLastError() == ERROR_ACCESS_DENIED;   /* there, but not ours to open */
    if (!GetExitCodeProcess(p, &code)) code = STILL_ACTIVE;
    CloseHandle(p);
    return code == STILL_ACTIVE;
}

static int sh_open(void)
{
    if (g_sh) return 1;
    /* _2 (2026-11-29): the record with pointer[] / over[] / fg_ours */
    g_sh_mx = CreateMutexA(NULL, FALSE, "Local\\IS3_W95UI_SHADOW_MX_2");
    g_sh_map = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0,
                                  sizeof(sh_rec), "Local\\IS3_W95UI_SHADOW_2");
    if (g_sh_mx && g_sh_map)
        g_sh = (sh_rec *)MapViewOfFile(g_sh_map, FILE_MAP_WRITE, 0, 0, sizeof(sh_rec));
    if (g_sh) return 1;
    /* an elevated setup's record refuses a tool that is not: no handles
     * left behind by each try (security check 2026-11-29) */
    if (g_sh_mx) CloseHandle(g_sh_mx);
    if (g_sh_map) CloseHandle(g_sh_map);
    g_sh_mx = g_sh_map = NULL;
    return 0;
}

static int sh_lock(void)
{
    DWORD r = WaitForSingleObject(g_sh_mx, 5000);
    return r == WAIT_OBJECT_0 || r == WAIT_ABANDONED;
}

/* Under the lock: the dead dropped; this process's slot (added when add). */
static int sh_slot(int add)
{
    DWORD me = GetCurrentProcessId();
    int i, mine = -1, free_slot = -1;
    for (i = 0; i < SH_PIDS; i++) {
        if (g_sh->pid[i] && g_sh->pid[i] != me && !alive(g_sh->pid[i])) g_sh->pid[i] = 0;
        if (!g_sh->pid[i]) { g_sh->pointer[i] = 0; g_sh->over[i] = 0; }
        if (g_sh->pid[i] == me) mine = i;
        else if (!g_sh->pid[i] && free_slot < 0) free_slot = i;
    }
    if (mine < 0 && add && free_slot >= 0) {
        mine = free_slot;
        g_sh->pid[mine] = me;
        g_sh->over[mine] = 0;
    }
    if (mine >= 0) g_sh->pointer[mine] = g_sh_ours != NULL;
    return mine;
}

/* Under the lock: the shadow off while one of ours by the front is in
 * front or the pointer is over a setup window of one by the pointer. */
static void sh_apply(void)
{
    int i, ours = g_sh->fg_ours != 0;
    for (i = 0; i < SH_PIDS; i++)
        if (g_sh->pid[i] && g_sh->pointer[i] && g_sh->over[i]) ours = 1;
    if (ours && !g_sh->off) {
        g_sh->was_on = sh_get() ? 1 : 0;
        if (g_sh->was_on) sh_set(FALSE);
        g_sh->off = 1;
    } else if (!ours && g_sh->off) {
        if (g_sh->was_on) sh_set(TRUE);
        g_sh->off = 0;
        g_sh->was_on = 0;
    }
}

/* add 1: put this process in the record; add -1: take it out. */
static void sh_member(int add)
{
    int i;
    if (!sh_open() || !sh_lock()) return;
    i = sh_slot(add > 0);
    if (add < 0 && i >= 0) {
        g_sh->pid[i] = 0;
        g_sh->pointer[i] = 0;
        g_sh->over[i] = 0;
    }
    ReleaseMutex(g_sh_mx);
}

/* 1: pid is another process of ours that goes by the front. */
static int sh_member_of(DWORD pid)
{
    int i, hit = 0;
    if (!pid || !sh_open() || !sh_lock()) return 0;
    for (i = 0; i < SH_PIDS; i++)
        if (g_sh->pid[i] == pid && !g_sh->pointer[i]) hit = 1;
    ReleaseMutex(g_sh_mx);
    return hit;
}

/* A process by the front: the window in front is now process fg's. */
static void sh_decide(DWORD fg)
{
    int i, ours = 0;
    if (!sh_open() || !sh_lock()) return;
    sh_slot(0);
    for (i = 0; i < SH_PIDS; i++)
        if (fg && g_sh->pid[i] == fg && !g_sh->pointer[i]) ours = 1;
    g_sh->fg_ours = ours;
    sh_apply();
    ReleaseMutex(g_sh_mx);
}

/* A process by the pointer: over (1) or not (0) one of its setup windows;
 * -1: only decide again. */
static void sh_decide_over(int over, int from_poll)
{
    int i;
    if (!sh_open() || !sh_lock()) return;
    if (!(from_poll && g_sh_manual)) {                    /* not when the harness took over */
        i = sh_slot(over >= 0);
        if (over >= 0 && i >= 0) g_sh->over[i] = over;
        sh_apply();
    }
    ReleaseMutex(g_sh_mx);
}

static DWORD fg_pid(HWND h)
{
    DWORD pid = 0;
    if (h) GetWindowThreadProcessId(h, &pid);
    return pid;
}

static void CALLBACK on_foreground(HWINEVENTHOOK hk, DWORD ev, HWND h, LONG obj, LONG child,
                                   DWORD thread, DWORD time)
{
    DWORD pid = fg_pid(h);
    (void)hk; (void)ev; (void)obj; (void)child; (void)thread; (void)time;
    /* one of Windows' own dialogs of this process (Map Network Drive;
     * owner 2026-11-30): the user's pointer, its shadow too */
    if (pid == GetCurrentProcessId() && g_native_test && g_native_test(h)) {
        pid = 0;
        cls_set(1);                                       /* its classes: the user's cursors */
    }
    /* a window of another of ours: that process decides, it knows which */
    else if (pid != GetCurrentProcessId() && sh_member_of(pid)) return;
    else if (pid == GetCurrentProcessId()) cls_set(0);    /* setup's own in front again */
    sh_decide(pid);
}

/* The pointer, every 50 ms (a process by the pointer): over a top-level
 * window of this process that the frame code calls setup's? */
static int g_sh_last = -1;
static void CALLBACK sh_tick(HWND h, UINT m, UINT_PTR id, DWORD t)
{
    POINT pt;
    HWND w, root = NULL;
    DWORD pid = 0;
    int over = 0;
    (void)h; (void)m; (void)id; (void)t;
    if (g_sh_manual || !g_sh_ours) return;
    if (GetCursorPos(&pt) && (w = WindowFromPoint(pt)) != NULL) {
        root = GetAncestor(w, GA_ROOT);
        if (root) GetWindowThreadProcessId(root, &pid);
        over = pid == GetCurrentProcessId() && g_sh_ours(root);
    }
    if (over != g_sh_last) {
        g_sh_last = over;
        sh_decide_over(over, 1);
    }
}

void w95ui_shadow_by_pointer(int (*setup_window)(HWND)) { g_sh_ours = setup_window; }

/* ---- the thread and the start ----------------------------------------- */

/* ---- before win32u (XP .. 10 1507) ----------------------------------- */

typedef BOOL (WINAPI *callone_t)(DWORD, DWORD);
static callone_t real_callone;
static DWORD     g_beep_routine;

static BOOL WINAPI beep_old(UINT type)
{
    return real_callone(type, g_beep_routine);
}

/* Every beep user32 makes (MessageBeep, message boxes) is
 * NtUserCallOneParam(type, MessageBeep's routine). */
static BOOL WINAPI my_callone(DWORD param, DWORD routine)
{
    if (routine == g_beep_routine) return my_beep((UINT)param);
    return real_callone(param, routine);
}

static int g_old_msgcall;              /* the stub hooked, FNID still to learn */
static int g_w10_msgcall;              /* win32u without NtUserMessageBeep: learn it too
                                          (0x29E kept if nothing in range is seen) */

static void hook_old_stubs(BYTE *u, int sounds)
{
    BYTE *stub;
    stub_fn tr;
    /* Windows XP 64-Bit Edition and the Itanium servers (owner 2026-11-29):
     * user32's x86 stubs there have not been seen, and its code is run by
     * an emulator that may already have translated it, so no code is
     * changed: Windows' own sounds and pointers stay. */
    if (is3_native_arch() == PROCESSOR_ARCHITECTURE_IA64) return;
    if (sounds && (stub = stub_beep(u, &g_beep_routine)) != NULL &&
        (tr = stub_hook(stub, (stub_fn)my_callone)) != NULL) {
        real_callone = (callone_t)tr;
        real_beep = beep_old;
        g_sounds = 1;
    }
    if ((stub = stub_setcursor(u)) != NULL && (tr = stub_hook(stub, (stub_fn)my_setcur)) != NULL)
        real_setcur = (setcur_t)tr;
    if ((stub = stub_msgcall(u)) != NULL) {
        g_fnid_dwp = ~0u;                                  /* nothing matches yet */
        if ((tr = stub_hook(stub, (stub_fn)my_msgcall)) != NULL) {
            real_msgcall = (msgcall_t)tr;
            g_old_msgcall = 1;
        }
    }
}

/* DefWindowProc's FNID for this user32: one WM_SETCURSOR through it on a
 * window of this thread (client area, no button: a cursor and nothing
 * else).  Only an FNID in user32's range is taken; none seen (this
 * user32 answers WM_SETCURSOR without the kernel, or the stub guessed was
 * not NtUserMessageCall): the hook stays a pass-through, and the beep and
 * cursor hooks above take what user32 does itself. */
static void learn_fnid(void)
{
    HWND h;
    if (!g_old_msgcall && !(g_w10_msgcall && real_msgcall)) return;
    h = CreateWindowExA(0, "Static", "", WS_POPUP, 0, 0, 1, 1, NULL, NULL, NULL, NULL);
    if (!h) return;
    g_learned = ~0u;
    g_learn_tid = GetCurrentThreadId();
    DefWindowProcA(h, WM_SETCURSOR, (WPARAM)h, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    g_learn_tid = 0;
    DestroyWindow(h);
    if (g_learned >= 0x290 && g_learned < 0x2C0) g_fnid_dwp = g_learned;
    g_probe.fnid = g_fnid_dwp;
}

static DWORD WINAPI ui_thread(LPVOID unused)
{
    MSG m;
    (void)unused;
    ensure_map();
    fix_system_classes();
    learn_fnid();
    if (g_ready_ev) SetEvent(g_ready_ev);
    sh_member(1);
    if (g_sh_ours) {                                      /* the setup tool: by the pointer */
        sh_tick(NULL, 0, 0, 0);
        if (!SetTimer(NULL, 0, 50, sh_tick)) return 0;
    } else {
        sh_decide(fg_pid(GetForegroundWindow()));
        if (!SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, on_foreground,
                             0, 0, WINEVENT_OUTOFCONTEXT))
            return 0;
        g_ui_tid = GetCurrentThreadId();                  /* refront_check */
    }
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        if (!m.hwnd && m.message == W95UI_REFRONT) {      /* refront_check */
            g_refront = 0;
            g_probe.refronts++;
            on_foreground(NULL, EVENT_SYSTEM_FOREGROUND, GetForegroundWindow(), OBJID_WINDOW, 0, 0, 0);
            continue;
        }
        DispatchMessageA(&m);
    }
    return 0;
}

static void exit_hook(void) { w95ui_exit(); }

void w95ui_exit(void)
{
    static LONG done;
    if (!g_started || InterlockedExchange(&done, 1)) return;
    sh_member(-1);
    if (g_sh_ours) sh_decide_over(-1, 0);
    else sh_decide(fg_pid(GetForegroundWindow()));
}

void w95ui_init(HMODULE res, HMODULE patch)
{
    HMODULE w32u;
    HANDLE th;

    if (InterlockedExchange(&g_started, 1)) return;
    g_res = res;
    g_user32 = GetModuleHandleA("user32.dll");
    if (!g_user32) return;
    w32u = GetModuleHandleA("win32u.dll");                /* Windows 10 on */
    if (w32u) {
        int waves = res && FindResourceA(res, MAKEINTRESOURCEA(W95_SND_CHORD), "WAVE") &&
                    FindResourceA(res, MAKEINTRESOURCEA(W95_SND_DING), "WAVE");
        if (waves &&
            patch_slots(g_user32, GetProcAddress(w32u, "NtUserMessageBeep"),
                        (w95ui_anyfn)my_beep, (w95ui_anyfn *)&real_beep))
            g_sounds = 1;
        else if (waves) {                                 /* Windows 10 1607 .. 22H2 */
            DWORD r = 0;
            if (stub_beep_import((BYTE *)g_user32, &r)) {
                g_beep_routine = r;
                real_beep = beep_old;
                if (patch_slots(g_user32, GetProcAddress(w32u, "NtUserCallOneParam"),
                                (w95ui_anyfn)my_callone, (w95ui_anyfn *)&real_callone))
                    g_sounds = 1;
                else
                    real_beep = NULL;
            }
            g_w10_msgcall = 1;                            /* its FNID learned, not assumed */
        }
        patch_slots(g_user32, GetProcAddress(w32u, "NtUserMessageCall"),
                    (w95ui_anyfn)my_msgcall, (w95ui_anyfn *)&real_msgcall);
        patch_slots(g_user32, GetProcAddress(w32u, "NtUserSetCursor"),
                    (w95ui_anyfn)my_setcur, (w95ui_anyfn *)&real_setcur);
    } else {                                              /* XP .. 10 1507 */
        hook_old_stubs((BYTE *)g_user32,
                       res && FindResourceA(res, MAKEINTRESOURCEA(W95_SND_CHORD), "WAVE") &&
                       FindResourceA(res, MAKEINTRESOURCEA(W95_SND_DING), "WAVE"));
    }
    if (patch) {
        w95ui_anyfn o = NULL;
        patch_slots(patch, GetProcAddress(g_user32, "RegisterClassA"),
                    (w95ui_anyfn)w95ui_RegisterClassA, &o);
        if (o && !nx_RegisterClassA) nx_RegisterClassA = (RegisterClassA_t)o;
        o = NULL;
        patch_slots(patch, GetProcAddress(g_user32, "RegisterClassExA"),
                    (w95ui_anyfn)w95ui_RegisterClassExA, &o);
        if (o && !nx_RegisterClassExA) nx_RegisterClassExA = (RegisterClassExA_t)o;
    }
    g_ready_ev = CreateEventA(NULL, TRUE, FALSE, NULL);
    th = CreateThread(NULL, 0, ui_thread, NULL, 0, NULL);
    if (th) CloseHandle(th);
    atexit(exit_hook);
}

/* ---- harness ---------------------------------------------------------- */

const w95ui_probe *w95ui_test_probe(void) { return &g_probe; }

long w95ui_test_cuts(void) { return g_wo_cut; }

void w95ui_test_scheme(const char *root)
{
    if (root && strlen(root) < sizeof g_scheme) lstrcpyA(g_scheme, root);
    g_noplay = 1;
}

void w95ui_test_shadow(BOOL (*get)(void), void (*set)(BOOL))
{
    sh_get = get ? get : sh_get_real;
    sh_set = set ? set : sh_set_real;
}

void w95ui_test_decide(DWORD fg) { sh_decide(fg); }
void w95ui_test_front(HWND h) { on_foreground(NULL, 0, h, 0, 0, 0, 0); }

void w95ui_test_over(int over)
{
    InterlockedExchange(&g_sh_manual, 1);
    sh_decide_over(over, 0);
}

int w95ui_ready(DWORD ms)
{
    return g_ready_ev && WaitForSingleObject(g_ready_ev, ms) == WAIT_OBJECT_0;
}
