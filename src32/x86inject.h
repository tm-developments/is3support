/* x86inject.h -- start the engine with is3x86.dll injected (x86redir.c).
 *
 * PORT ADDITION.  On 64-bit Windows the engine's dialog text has
 * "C:\Program Files" rewritten to the (x86) folder, so a 32-bit
 * program's default destination is Program Files (x86).  (The x64-target
 * build setup32x64.exe that left this out was removed, owner decision
 * 2026-11-13.)
 */
#ifndef IS3_X86INJECT_H
#define IS3_X86INJECT_H

#include <windows.h>

/* 1 if the hook applies here.  Writes the
 * embedded DLL to <tempdir>\_IS3X86.DLL into dllpath.  0 otherwise
 * (the DLL could not be written);
 * *why says which, for the log. */
int is3_x86_prepare(const char *tempdir, char *dllpath, size_t cap,
                    const char **why);

/* HANDOFF item 9: if UNINST.EXE (InstallShield Express 2.12's unInstaller,
 * owner decision 2026-11-14; was IsUninst.exe, unInstallShield 5) sits
 * beside this executable, put its path in IS3_X86_UNINST
 * for is3x86.dll, which then hands it to the engine in place of the
 * package's uninst.exe.  Clears the variable otherwise.  1 if set; path
 * receives the file's path when set.
 * Security (owner 2026-11-27): set only when UNINST.EXE, its manifest and
 * IS3.UninstLook\version.dll + manifest are all there, none a link or
 * reached through a junction, each with the SHA-256 `make` built in
 * (uninsthash.h); the four stay held open, sharing read only, until this
 * process ends, so they cannot change before the engine copies them. */
int is3_x86_uninst(char *path, size_t cap);

/* Load dllpath into the (suspended) process.  1 on success. */
int is3_x86_inject(HANDLE process, const char *dllpath);

/* Names this process to the engine (IS3_X86_LAUNCHER) as the one whose
 * windows its LOGO_MSG_LOGOCLOSE_30 waits for, as the original's
 * synchronous broadcast did. */
int is3_x86_launcher_env(void);

#endif /* IS3_X86INJECT_H */
