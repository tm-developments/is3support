/* mainwnd.c -- the launcher's hidden main window and its side of the
 * deleter protocol.  See mainwnd.h for the address map.
 *
 * Deviation, deliberate: every broadcast goes out with
 * SendMessageTimeout(SMTO_ABORTIFHUNG) instead of SendMessage(-1, ...).
 * On a modern desktop one hung top-level window would otherwise hang the
 * launcher; on 16-bit Windows a broadcast could not hang that way.
 */
#include "mainwnd.h"
#include "statusdlg.h"
#include "is3util.h"

#include <windows.h>
#include <string.h>

#define MAIN_CLASS  "InstallShieldSetup30"     /* ds:0x24B */
#define MAIN_TITLE  "InstallShieldSetup30"     /* ds:0x260 */
#define DELIS_MARK  "_INS33IS._MP"             /* ds:0x3E4 */
#define EXISTS_ASK  0xA4D23F78UL
#define EXISTS_ACK  0x0832FBC3UL
#define MARKER_WAIT_MS 10000UL                 /* 0x2710 */

static UINT m_alive;     /* [0x32] LZW_IS_CLIENT_ALIVE_SE */
static UINT m_enable;    /* [0x34] ISDEL_MSG_DELENABLE */
static UINT m_exists;    /* [0x36] ISDEL_MSG_DELEXISTS */
static UINT m_done;      /* [0x38] ISDEL_MSG_DELDONE */
static UINT m_term16;    /* [0x3A] ISMSG16_TERMINATE */
static UINT m_term32;    /* [0x3C] ISMSG32_TERMINATE */
static HWND g_main;      /* [0x12EA] */
static int  g_alive;     /* [0x131C] */
static int  g_done;

static void broadcast(UINT msg, WPARAM wp, LPARAM lp)
{
    DWORD_PTR r;
    if (!msg) return;
    SendMessageTimeoutA(HWND_BROADCAST, msg, wp, lp, SMTO_ABORTIFHUNG,
                        2000, &r);
}

void is3_proto_init(void)
{
    m_alive  = RegisterWindowMessageA("LZW_IS_CLIENT_ALIVE_SE");
    m_enable = RegisterWindowMessageA("ISDEL_MSG_DELENABLE");
    m_exists = RegisterWindowMessageA("ISDEL_MSG_DELEXISTS");
    m_done   = RegisterWindowMessageA("ISDEL_MSG_DELDONE");
    m_term16 = RegisterWindowMessageA("ISMSG16_TERMINATE");
    m_term32 = RegisterWindowMessageA("ISMSG32_TERMINATE");
    broadcast(m_alive, 0, 0);
    broadcast(m_term16, 0, 0);
    broadcast(m_term32, 0, 0);
}

void is3_proto_hold_deleter(void)    { broadcast(m_enable, 0, 0); }
void is3_proto_release_deleter(void) { broadcast(m_enable, 1, 0); }

static LRESULT CALLBACK main_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (m_exists && msg == m_exists) {
        if ((DWORD)lp == EXISTS_ACK) g_alive = 1;
        return 0;
    }
    if (m_done && msg == m_done) {
        g_done = 1;
        return 0;
    }
    return DefWindowProcA(h, msg, wp, lp);
}

int is3_proto_create_window(void)
{
    HINSTANCE inst = GetModuleHandleA(NULL);
    WNDCLASSA wc;

    memset(&wc, 0, sizeof wc);
    wc.style         = CS_VREDRAW | CS_HREDRAW;
    wc.lpfnWndProc   = main_proc;
    wc.hInstance     = inst;
    wc.hIcon         = LoadIconA(inst, MAIN_CLASS);
    wc.hCursor       = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    /* The original passes GetStockObject(BLACK_BRUSH).  The window is
     * never shown, so no brush is used; leaving it NULL keeps GDI32 out
     * of the import table. */
    wc.hbrBackground = NULL;
    wc.lpszClassName = MAIN_CLASS;
    if (!RegisterClassA(&wc)) return 0;

    g_main = CreateWindowA(MAIN_CLASS, MAIN_TITLE, WS_POPUP, 0, 0, 0, 0,
                           NULL, NULL, inst, NULL);
    if (!g_main) return 0;

    /* 0x0B27: ask any live deleter to identify itself.  Its answer is a
     * SendMessage to g_main, delivered while we wait in the broadcast. */
    broadcast(m_exists, (WPARAM)g_main, (LPARAM)EXISTS_ASK);
    return 1;
}

void is3_proto_destroy_window(void)
{
    if (g_main) { DestroyWindow(g_main); g_main = NULL; }
}

int is3_proto_deleter_alive(void) { return g_alive; }
int is3_proto_deldone(void)       { return g_done; }

void is3_proto_pump(unsigned long ms)
{
    MsgWaitForMultipleObjects(0, NULL, FALSE, ms, QS_ALLINPUT);
    is3_status_pump();
}

void is3_proto_wait_marker(const char *tempdir)
{
    char p[MAX_PATH];
    DWORD t0;
    int existed;

    if (!is3_path_join(p, sizeof p, tempdir, DELIS_MARK)) return;
    t0 = GetTickCount();           /* elapsed, not a deadline: wrap-safe */
    existed = GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
    while (GetTickCount() - t0 < MARKER_WAIT_MS &&
           GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES)
        is3_proto_pump(500);                 /* sub_1A2E(0): 500 ms */
    if (existed) g_alive = GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES;
}
