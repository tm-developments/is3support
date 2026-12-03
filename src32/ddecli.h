/* ddecli.h -- a DDE client that does not wait on windows that do not
 * answer.  PORT DEVIATION (owner field report 2026-11-14 / 2026-11-15,
 * part of is3x86.dll).
 *
 * The IS3 engines and InstallShield Express's UNINST.EXE talk to Program
 * Manager (Explorer's PROGMAN DDE server) through DDEML: one DdeConnect
 * per command (engine v116 execute helper 0x4831C6, request helper
 * 0x483251; FINDINGS "DDE").  DdeConnect sends WM_DDE_INITIATE to every
 * top-level window in the session from inside user32, and waits; with
 * one window of another process not answering (nvcontainer.exe while
 * ShadowPlay records, or any other program), each connect takes 15 s
 * (measured, Windows 11; 60-94 ms otherwise).  Setup then stalls with
 * the wait chain "_INS0432._MP is waiting for <that program>".
 *
 * This file implements the DDEML client calls those programs import
 * with the DDE message protocol itself, for a module whose every DDEML
 * import is one of them (ddecli_module_ok), so its handles are all ours:
 *   - WM_DDE_INITIATE goes to one top-level window at a time, in the
 *     broadcast's order (z-order), with SendMessageTimeout and
 *     SMTO_ABORTIFHUNG: a window Windows calls hung is skipped at once,
 *     any other gets DDECLI_FIRST_MS; the first server to answer is the
 *     conversation, as with DdeConnect;
 *   - a window that did not answer in time is remembered for the rest
 *     of the process and skipped by later connects;
 *   - if no server answered, the windows that timed out (now and
 *     before) get one more chance with DDECLI_RETRY_MS each, within
 *     DDECLI_RETRY_TOTAL_MS, so a busy Explorer is not lost;
 *   - XTYP_EXECUTE, XTYP_REQUEST and XTYP_POKE, synchronous (the
 *     engines' 10 s timeout); TIMEOUT_ASYNC and advise loops are refused
 *     with DMLERR_INVALIDPARAMETER (no caller found uses them).
 * Same commands, same answers, same server; only the waiting differs.
 * Windows Vista and later only (x86redir.c g_nt6; owner 2026-11-15: the
 * stall never happens on XP), so XP keeps Windows' own DDEML. */
#ifndef IS3_DDECLI_H
#define IS3_DDECLI_H

#include <windows.h>

#define DDECLI_FIRST_MS        250
#define DDECLI_RETRY_MS        2000
#define DDECLI_RETRY_TOTAL_MS  5000

/* 1 when module m imports DdeConnect and every DDEML function it
 * imports from user32 is one ddecli implements. */
int ddecli_module_ok(HMODULE m);

/* ddecli's replacement for the user32 export `name`, or NULL. */
FARPROC ddecli_hook_for(const char *name);

/* ---- harness only ---- */
/* Forget the remembered slow windows. */
void ddecli_reset(void);
/* Windows skipped as slow so far (remembered set size). */
int ddecli_slow_count(void);

#endif
