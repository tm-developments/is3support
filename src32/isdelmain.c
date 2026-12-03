/* isdelmain.c -- _isdel.exe, the standalone 32-bit deferred-delete agent.
 *
 * Owner decision 2026-11-17: the agent is its own small program again, as
 * the original's 16-bit _ISDEL.EXE was, instead of setup32.exe started in
 * deleter mode.  It ships beside setup32.exe (MSI folder, manual ZIP),
 * never in a package: every IS3 package carries a 16-bit _ISDEL.EXE of
 * its own, which the launcher never runs (see is3_isdel_start_agent).
 * The agent itself is isdel.c, unchanged; setup32.exe starts it and runs
 * nothing when this file is missing (the "-isdel" fallback went 2026-11-17).
 *
 * Like the original (2.20.900.0, "InstallShield Deleter."): no icon, no
 * command line, its window never shown.
 */
#include <windows.h>
#include "isdel.h"

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    (void)inst;
    (void)prev;
    (void)cmd;
    (void)show;
    return is3_isdel_agent_main();
}
