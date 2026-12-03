#include "holders.h"

#include <windows.h>
#include <string.h>
#include <stdio.h>

#define IS3_CCH_SESSION_KEY  32
#define IS3_CCH_APP_NAME    255
#define IS3_CCH_SVC_NAME     63

typedef struct {
    DWORD    dwProcessId;
    FILETIME ProcessStartTime;
} IS3_RM_UNIQUE_PROCESS;

typedef struct {
    IS3_RM_UNIQUE_PROCESS Process;
    WCHAR  strAppName[IS3_CCH_APP_NAME + 1];
    WCHAR  strServiceShortName[IS3_CCH_SVC_NAME + 1];
    int    ApplicationType;
    ULONG  AppStatus;
    DWORD  TSSessionId;
    BOOL   bRestartable;
} IS3_RM_PROCESS_INFO;

typedef DWORD (WINAPI *PFN_RmStartSession)(DWORD *, DWORD, WCHAR *);
typedef DWORD (WINAPI *PFN_RmRegisterResources)(DWORD, UINT, LPCWSTR *,
                                                UINT, IS3_RM_UNIQUE_PROCESS *,
                                                UINT, LPCWSTR *);
typedef DWORD (WINAPI *PFN_RmGetList)(DWORD, UINT *, UINT *,
                                      IS3_RM_PROCESS_INFO *, LPDWORD);
typedef DWORD (WINAPI *PFN_RmEndSession)(DWORD);

int is3_describe_holders(const char *path, unsigned long exclude_pid, char *out, size_t cap)
{
    HMODULE rm;
    PFN_RmStartSession      pStart;
    PFN_RmRegisterResources pReg;
    PFN_RmGetList           pList;
    PFN_RmEndSession        pEnd;
    DWORD session = 0, reasons = 0;
    WCHAR key[IS3_CCH_SESSION_KEY + 1];
    WCHAR wpath[MAX_PATH];
    LPCWSTR files[1];
    IS3_RM_PROCESS_INFO info[16];
    UINT needed = 0, got = (UINT)(sizeof info / sizeof info[0]);
    int found = 0;
    UINT i;

    if (!path || !out || cap == 0) return 0;

    {   /* from the system folder only: no DLL planting (security, 2026-11-14) */
        char sys[MAX_PATH + 16];
        UINT n = GetSystemDirectoryA(sys, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return 0;
        strcat(sys, "\\rstrtmgr.dll");
        rm = LoadLibraryA(sys);
    }
    if (!rm) return 0;                      /* XP: no Restart Manager */

    pStart = (PFN_RmStartSession)GetProcAddress(rm, "RmStartSession");
    pReg   = (PFN_RmRegisterResources)GetProcAddress(rm, "RmRegisterResources");
    pList  = (PFN_RmGetList)GetProcAddress(rm, "RmGetList");
    pEnd   = (PFN_RmEndSession)GetProcAddress(rm, "RmEndSession");
    if (!pStart || !pReg || !pList || !pEnd) { FreeLibrary(rm); return 0; }

    memset(key, 0, sizeof key);
    if (pStart(&session, 0, key) != ERROR_SUCCESS) { FreeLibrary(rm); return 0; }

    if (MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, MAX_PATH) == 0) {
        pEnd(session); FreeLibrary(rm); return 0;
    }
    files[0] = wpath;

    if (pReg(session, 1, files, 0, NULL, 0, NULL) == ERROR_SUCCESS) {
        DWORD rc = pList(session, &needed, &got, info, &reasons);
        if ((rc == ERROR_SUCCESS || rc == ERROR_MORE_DATA) && got > 0) {
            size_t n = strlen(out);
            for (i = 0; i < got; i++) {
                char name[IS3_CCH_APP_NAME + 1];
                char line[IS3_CCH_APP_NAME + 64];
                int len;
                if (exclude_pid && info[i].Process.dwProcessId == exclude_pid)
                    continue;                   /* the engine itself */
                if (WideCharToMultiByte(CP_ACP, 0, info[i].strAppName, -1,
                                        name, sizeof name, NULL, NULL) == 0)
                    lstrcpynA(name, "(unknown)", sizeof name);
                len = sprintf(line, "    %s  (pid %lu)\r\n",
                              name, (unsigned long)info[i].Process.dwProcessId);
                if (len > 0 && n + (size_t)len + 1 < cap) {
                    memcpy(out + n, line, (size_t)len + 1);
                    n += (size_t)len;
                }
                found++;
            }
        }
    }
    pEnd(session);
    FreeLibrary(rm);
    return found;
}

int is3_wait_for_file(const char *path, unsigned long timeout_ms)
{
    unsigned long waited = 0;
    const unsigned long step = 100;

    for (;;) {
        HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ,
                               NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); return 1; }
        {
            DWORD e = GetLastError();
            if (e != ERROR_SHARING_VIOLATION && e != ERROR_LOCK_VIOLATION)
                return 0;                   /* a different problem */
        }
        if (waited >= timeout_ms) return 0;
        Sleep(step);
        waited += step;
    }
}
