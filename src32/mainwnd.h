/* mainwnd.h -- the launcher's hidden main window and its side of the
 * deleter protocol (setup.exe v116 seg1).
 *
 *   is3_proto_init            sub_1EA 0x044C-0x04C2: register the six
 *                             messages; broadcast LZW_IS_CLIENT_ALIVE_SE,
 *                             ISMSG16_TERMINATE, ISMSG32_TERMINATE
 *   is3_proto_hold_deleter    sub_768 0x0886: DELENABLE(0) broadcast
 *   is3_proto_create_window   sub_A12: class/window "InstallShieldSetup30"
 *                             (WS_POPUP, never shown), then
 *                             DELEXISTS(hMain, 0xA4D23F78) broadcast
 *   is3_proto_wait_marker     sub_1EBC: up to 10 s while
 *                             <tempdir>\_INS33IS._MP exists
 *   is3_proto_release_deleter sub_196 0x01D3: DELENABLE(1) broadcast
 *
 * The window procedure (0x00B5) records a live deleter's DELEXISTS
 * answer (lParam 0x0832FBC3 -> [0x131C]) and ISDEL_MSG_DELDONE (which
 * ends the original's message loop when it runs with -SMS, [0x1A]).
 */
#ifndef IS3_MAINWND_H
#define IS3_MAINWND_H

void is3_proto_init(void);
void is3_proto_hold_deleter(void);
void is3_proto_release_deleter(void);
int  is3_proto_create_window(void);
void is3_proto_destroy_window(void);
void is3_proto_wait_marker(const char *tempdir);

/* [0x131C]: a deleter answered DELEXISTS, or its marker went away while
 * we waited.  The launcher then starts no deleter of its own. */
int  is3_proto_deleter_alive(void);

/* ISDEL_MSG_DELDONE has been received. */
int  is3_proto_deldone(void);

/* Pump messages (dispatching the status dialog's too) for up to ms
 * milliseconds, or until a message arrives. */
void is3_proto_pump(unsigned long ms);

#endif /* IS3_MAINWND_H */
