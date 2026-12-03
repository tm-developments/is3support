/* enginejob.h -- the engine ends with a force-closed launcher (see
 * enginejob.c).  PORT DEVIATION, owner report 2026-11-14. */
#ifndef ENGINEJOB_H
#define ENGINEJOB_H

#include <windows.h>

/* Puts the (still suspended) engine in a kill-on-close job, and, in the
 * elevated copy started by elevate_self, watches the waiting unelevated
 * copy.  Silent no-op where jobs cannot be used. */
void is3_job_arm(HANDLE engine);
/* Extra CreateProcess flags for the engine: CREATE_BREAKAWAY_FROM_JOB
 * before Windows 8 when this launcher is in a job (RC52z8), else 0. */
DWORD is3_job_create_flags(void);
/* The handoff is done: from now on the engine outlives the launcher. */
void is3_job_disarm(void);
/* This launcher asked to end after the engine at a shut down (RC52m). */
void is3_job_shutdown_last(void);

#endif
