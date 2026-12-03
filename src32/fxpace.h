/* fxpace.h -- bitmap transitions paced to the time they took on period
 * hardware.  PORT DEVIATION, cosmetic (owner decision 2026-11-14), part
 * of is3x86.dll.  See fxpace.c. */
#ifndef IS3_FXPACE_H
#define IS3_FXPACE_H

#include <windows.h>

/* Milliseconds per dissolve step: IS5's own per-step wait for its
 * stripe transitions (5.0.207 0x417F2E, 5.10.145 alike: timeGetTime
 * until 0x19 ms passed). */
#define FXPACE_STEP_MS 25

/* Wraps the GDI32 imports CreatePatternBrush and BitBlt of module m
 * (the engine image).  Returns the number of import slots patched. */
int fxpace_patch(HMODULE m);

/* fn runs just before each paced dissolve step is shown (x86redir.c:
 * removes a page-change cover, so a wizard page's bitmap dissolves in
 * view instead of under the cover).  NULL: none. */
void fxpace_on_step(void (*fn)(void));

#endif
