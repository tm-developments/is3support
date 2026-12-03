/* setupdll.c -- a 32-bit _SETUP.DLL.
 *
 * The original _setup.dll is a 16-bit NE resource DLL: no functional
 * API, just WEP and ___EXPORTEDSTUB (Microsoft C boilerplate), with
 * everything of value in its resources.  A 32-bit process cannot
 * LoadLibrary it at all, so this is the same thing rebuilt as a PE:
 * resource-only, same resource IDs, loadable by a 32-bit engine or
 * launcher.
 *
 * Resource IDs are preserved exactly (icon 7001/7002, dialog 7500,
 * strings 7110/7111/7112/11146) so anything referring to them by number
 * keeps working.  See launcher.rc.
 *
 * This is the same technique Path B needs at a larger scale for
 * _ISRES.DLL -- 50 dialogs and 23 bitmaps instead of one dialog -- so
 * treat it as the proof of method.
 */
#include <windows.h>

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)inst; (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        /* Nothing to initialize; a resource DLL needs no thread
         * notifications, and declining them is cheaper for every
         * process that loads us. */
        DisableThreadLibraryCalls(inst);
    }
    return TRUE;
}
