#ifndef IS3_FGTRACE_H
#define IS3_FGTRACE_H
/* Scratch takeover trace (fgtrace.c), TB_DIAG builds only. */
#include <windows.h>
#ifdef TB_DIAG
void is3_fgtrace_start(DWORD engine_pid);
void is3_fgtrace_note(const char *what);
#define FT_NOTE(s) is3_fgtrace_note(s)
#else
#define FT_NOTE(s) ((void)0)
#endif
#endif
