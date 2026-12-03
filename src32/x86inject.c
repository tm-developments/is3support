#include "x86inject.h"
#include "is3util.h"
#include "ansipath.h"
#include "kexport.h"
#include "osver.h"

#include <string.h>

#define IS3_RES_X86HOOK 7900          /* RCDATA, launcher.rc */
#define X86_DLL_NAME    "_IS3X86.DLL"

int is3_x86_prepare(const char *tempdir, char *dllpath, size_t cap,
                    const char **why)
{
    HINSTANCE inst = GetModuleHandleA(NULL);
    HRSRC rs;
    HGLOBAL hg;
    const void *data;
    DWORD size, wrote = 0;
    HANDLE h;
    int ok;

    /* Injected on every Windows (2026-11-12): the script-query version
     * lie and the dsetup.dll stub apply everywhere; the DLL itself turns
     * the Program Files rewrite on only under WOW64. */
    rs = FindResourceA(inst, MAKEINTRESOURCEA(IS3_RES_X86HOOK),
                       (LPCSTR)RT_RCDATA);
    if (!rs || !(hg = LoadResource(inst, rs)) ||
        !(data = LockResource(hg)) || !(size = SizeofResource(inst, rs))) {
        *why = "hook DLL resource missing";
        return 0;
    }
    if (!is3_path_join(dllpath, cap, tempdir, X86_DLL_NAME)) {
        *why = "path too long";
        return 0;
    }
    h = CreateFileA(dllpath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        *why = "could not write hook DLL";
        return 0;
    }
    ok = WriteFile(h, data, size, &wrote, NULL) && wrote == size;
    CloseHandle(h);
    if (!ok) {
        DeleteFileA(dllpath);
        *why = "could not write hook DLL";
        return 0;
    }
    *why = is3_on_wow64()
         ? "WOW64: Program Files -> Program Files (x86) in engine dialogs;"
           " script version lie; dsetup stub"
         : "32-bit Windows: script version lie; dsetup stub";
    return 1;
}

#define X86_UNINST_ENV  "IS3_X86_UNINST"
/* Owner decision 2026-11-14: the uninstaller that stands in is
 * InstallShield Express 2.12's UNINST.EXE (unInstaller 2.20.924, the last
 * IS3-line uninstaller), with an external UNINST.EXE.manifest beside it;
 * it replaces unInstallShield 5.51's IsUninst.exe. */
#define X86_UNINST_NAME "UNINST.EXE"

/* SECURITY (owner 2026-11-27, "Yes, add it"): the elevated engine copies
 * the uninstaller set from beside the launcher into %WINDIR% (x86redir.c
 * uninst_manifest / uninst_look), where every later elevated UNINST.EXE
 * loads it.  Beside the launcher can be a folder the user writes (the
 * manual ZIP in Downloads).  So the launcher holds each of the four files
 * open for the whole run, sharing read only -- no program can change,
 * rename or replace it, nor rename a folder above it, until the launcher
 * exits after the engine -- and checks through that handle that it is no
 * link, that it is the file at its own real path (Vista on), and that its
 * SHA-256 is the one `make` built in (uninsthash.h, from the files it
 * ships).  Any file missing or different: no swap at all, the package's
 * own uninstaller is installed, as the original does. */
#include "sha256.h"
#include "uninsthash.h"

static const char *const uh_name[4] = {
    X86_UNINST_NAME, X86_UNINST_NAME ".manifest",
    "IS3.UninstLook\\version.dll", "IS3.UninstLook\\IS3.UninstLook.manifest"
};
static const char *const uh_want[4] = {
    UH_UNINST, UH_UNINST_MANIFEST, UH_LOOK_DLL, UH_LOOK_MANIFEST
};
static HANDLE uh_held[4] = {
    INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE
};

static void uh_release(void)
{
    int i;
    for (i = 0; i < 4; i++)
        if (uh_held[i] != INVALID_HANDLE_VALUE) {
            CloseHandle(uh_held[i]);
            uh_held[i] = INVALID_HANDLE_VALUE;
        }
}

/* path held (share read only) and matching want; else INVALID. */
static HANDLE uh_hold(const char *path, const char *want)
{
    typedef DWORD (WINAPI *gfpnbh_t)(HANDLE, LPSTR, DWORD, DWORD);
    gfpnbh_t gf = (gfpnbh_t)(void (*)(void))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                           "GetFinalPathNameByHandleA");
    BY_HANDLE_FILE_INFORMATION bi;
    static unsigned char buf[16384];
    unsigned char dg[32];
    char hx[65], fin[MAX_PATH + 16], lng[MAX_PATH];
    const char *f;
    sha256_ctx c;
    DWORD got, n;
    HANDLE h;

    if (!want[0]) return INVALID_HANDLE_VALUE;          /* built without the set */
    h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                    FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (h == INVALID_HANDLE_VALUE) return h;
    if (!GetFileInformationByHandle(h, &bi) ||
        (bi.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)))
        goto bad;
    if (gf) {                                           /* no junction on the way */
        n = gf(h, fin, sizeof fin, 0);
        if (!n || n >= sizeof fin) goto bad;
        f = fin;
        if (!strncmp(f, "\\\\?\\UNC\\", 8)) { f += 6; fin[6] = '\\'; }
        else if (!strncmp(f, "\\\\?\\", 4)) f += 4;
        n = GetLongPathNameA(path, lng, sizeof lng);
        if (!n || n >= sizeof lng) lstrcpynA(lng, path, sizeof lng);
        if (lstrcmpiA(f, lng)) goto bad;
    }
    sha256_init(&c);
    while (ReadFile(h, buf, sizeof buf, &got, NULL) && got) sha256_update(&c, buf, got);
    sha256_final(&c, dg);
    sha256_hex(dg, hx);
    if (lstrcmpiA(hx, want)) goto bad;
    return h;
bad:
    CloseHandle(h);
    return INVALID_HANDLE_VALUE;
}

int is3_x86_uninst(char *path, size_t cap)
{
    char self[MAX_PATH], p[MAX_PATH];
    char *slash;
    DWORD n;
    int i;

    SetEnvironmentVariableA(X86_UNINST_ENV, NULL);
    uh_release();
    if (cap) path[0] = '\0';
    n = is3_self_path(self, sizeof self) ? (DWORD)strlen(self) : 0;   /* ansipath.c */
    if (n == 0 || n >= sizeof self) return 0;
    slash = strrchr(self, '\\');
    if (!slash) return 0;
    *slash = '\0';
    for (i = 0; i < 4; i++) {
        if (!is3_path_join(p, sizeof p, self, uh_name[i]) ||
            (uh_held[i] = uh_hold(p, uh_want[i])) == INVALID_HANDLE_VALUE) {
            uh_release();
            return 0;
        }
    }
    if (!is3_path_join(path, cap, self, X86_UNINST_NAME)) { uh_release(); return 0; }
    if (!SetEnvironmentVariableA(X86_UNINST_ENV, path)) { uh_release(); path[0] = '\0'; return 0; }
    return 1;                              /* held until this process ends */
}

/* The engine's LOGO_MSG_LOGOCLOSE_30 waits for this process's windows
 * only (x86redir.c logo_broadcast); this names the process. */
#define X86_LAUNCHER_ENV "IS3_X86_LAUNCHER"

int is3_x86_launcher_env(void)
{
    char buf[16];
    wsprintfA(buf, "%lu", (unsigned long)GetCurrentProcessId());
    return SetEnvironmentVariableA(X86_LAUNCHER_ENV, buf) ? 1 : 0;
}

int is3_x86_inject(HANDLE process, const char *dllpath)
{
    SIZE_T len = strlen(dllpath) + 1, put = 0;
    LPVOID remote;
    HANDLE th;
    DWORD code = 0;
    /* kexport.h: from kernel32's export table, not GetProcAddress, which
     * a compatibility layer's shim answers with a thunk only this process
     * has (XP x64, "Windows 95" mode: the engine faulted at start). */
    FARPROC ll = is3_export_addr(GetModuleHandleA("kernel32.dll"), "LoadLibraryA");
    int ok = 0;

    if (!ll) return 0;
    remote = VirtualAllocEx(process, NULL, len, MEM_COMMIT | MEM_RESERVE,
                            PAGE_READWRITE);
    if (!remote) return 0;
    if (WriteProcessMemory(process, remote, dllpath, len, &put) &&
        put == len) {
        /* kernel32 sits at the same address in every 32-bit process of
         * this session, so our LoadLibraryA is theirs. */
        th = CreateRemoteThread(process, NULL, 0,
                                (LPTHREAD_START_ROUTINE)ll,
                                remote, 0, NULL);
        if (th) {
            if (WaitForSingleObject(th, 10000) != WAIT_OBJECT_0) {
                /* Still running: leave the path buffer to it. */
                CloseHandle(th);
                return 0;
            }
            if (GetExitCodeThread(th, &code) && code != 0)
                ok = 1;
            CloseHandle(th);
        }
    }
    VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    return ok;
}
