/* stubhook.h -- user32's kernel-call stubs before win32u.dll.
 * Windows XP .. 10 1507 have no win32u.dll: user32 calls the kernel
 * through small stubs of its own (mov eax, service; ...; ret n), so the
 * import-slot hooks w95ui.c uses on Windows 10 1607 and later have
 * nothing to patch there.  These helpers find three of those stubs in a
 * user32 image and hook a stub in place (re/FINDINGS.md "user32 before
 * win32u.dll", the six builds read 2026-11-22). */
#ifndef STUBHOOK_H
#define STUBHOOK_H

#include <windows.h>

/* An export of the image at base (a loaded module, or one mapped with
 * LOAD_LIBRARY_AS_IMAGE_RESOURCE, low bits cleared); NULL if none. */
BYTE *stub_export(BYTE *base, const char *name);

/* p is a stub taking argbytes of arguments: B8 imm32 at p, then a
 * ret argbytes within the next 21 bytes. */
int   stub_is(const BYTE *p, int argbytes);

/* NtUserCallOneParam's stub, read from MessageBeep's own body
 * ([mov edi,edi; push ebp; mov ebp,esp;] push routine; push type;
 * call stub), and MessageBeep's routine number in *routine. */
BYTE *stub_beep(BYTE *user32, DWORD *routine);

/* The import slot of dll!name in the image at base (by the import's
 * name, so a mapped image works too); NULL if none. */
BYTE *stub_import_slot(BYTE *base, const char *dll, const char *name);

/* Windows 10 1607 .. 22H2 (win32u.dll, but no NtUserMessageBeep, which
 * Windows 11 added): MessageBeep is push routine; push type;
 * call [win32u!NtUserCallOneParam] (22H2 read 2026-11-25: routine 39h).
 * That import slot, and the routine in *routine; NULL for any other
 * shape.  The call's absolute address is read against the header's
 * ImageBase (a loaded module's, or a data mapping's, both relocated). */
BYTE *stub_beep_import(BYTE *user32, DWORD *routine);

/* NtUserSetCursor's stub: SetCursor's export itself. */
BYTE *stub_setcursor(BYTE *user32);

/* NtUserMessageCall's stub (seven arguments): the 7-argument stub that
 * user32's code calls most often (27-38 call sites against the next
 * one's 24-25 in the builds read); NULL on a tie.  A guess confirmed at
 * run time: w95ui.c learns DefWindowProc's FNID through it, and a wrong
 * stub only passes its calls on. */
BYTE *stub_msgcall(BYTE *user32);

/* NtUserSetScrollInfo's stub (four arguments).  SetScrollInfo calls
 * through user32's UserApiHook table (mov esi, [slot] / call [slot]:
 * uxtheme may put its own there); the slot's default goes, through
 * [mov edi,edi; push ebp; mov ebp,esp; pop ebp], nops and jmps, to the
 * stub (re/FINDINGS.md "SetScrollInfo before win32u.dll", the seven
 * builds read 2026-12-01).  With from_file, a slot that holds another
 * module's pointer is read from user32.dll on disk (a loaded module
 * only).  NULL for any other shape. */
BYTE *stub_setscrollinfo(BYTE *user32, int from_file);

/* NtUserShowScrollBar's stub: ShowScrollBar's export itself. */
BYTE *stub_showscrollbar(BYTE *user32);

/* Point the stub at repl (a jmp over its first five bytes, written in
 * one locked 8-byte exchange) and return the way to the original: a
 * copy of the stub's mov eax, service followed by a jmp back to the
 * stub's sixth byte.  NULL when the stub does not begin B8 imm32 or the
 * memory cannot be had; the stub is then untouched. */
typedef void (*stub_fn)(void);
stub_fn stub_hook(BYTE *stub, stub_fn repl);

#endif
