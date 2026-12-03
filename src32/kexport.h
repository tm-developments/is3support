/* kexport.h -- a function's address read from a module's own export table
 * (PORT ADDITION, 2026-11-29, owner's XP x64 CM1 run: setup32.exe under
 * the Compatibility tab's "Windows 95" mode aborted once the engine
 * started).
 *
 * The injection (x86inject.c, and x86redir.c for a chained script) starts
 * LoadLibraryA in the engine at the address this process sees, which
 * holds because kernel32 is mapped at the same place in every 32-bit
 * process of a session.  Under a compatibility layer the shim engine
 * hooks GetProcAddress and may hand back its own thunk in a shim DLL
 * (AcGenral.dll / AcLayers.dll) loaded only here: the engine, which runs
 * without the version layer (osver.h), has nothing at that address, so
 * the remote thread faults and takes the engine with it.  The export
 * table cannot be shimmed: it is read directly.  A forwarded export
 * ("DLL.Name") is followed once through a module already loaded.
 * Header-only (static inline), for the launcher and is3x86.dll. */
#ifndef IS3_KEXPORT_H
#define IS3_KEXPORT_H

#include <windows.h>

static __inline FARPROC is3_export_addr_n(HMODULE mod, const char *name, int depth)
{
    const BYTE *b = (const BYTE *)mod;
    const IMAGE_DOS_HEADER *dos;
    const IMAGE_NT_HEADERS32 *nt;
    const IMAGE_EXPORT_DIRECTORY *e;
    const DWORD *names, *funcs;
    const WORD *ords;
    DWORD dir, size, i, rva;

    if (!b || !name) return NULL;
    dos = (const IMAGE_DOS_HEADER *)b;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return NULL;
    nt = (const IMAGE_NT_HEADERS32 *)(b + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        nt->OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXPORT)
        return NULL;
    dir  = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    size = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].Size;
    if (!dir || !size) return NULL;
    e = (const IMAGE_EXPORT_DIRECTORY *)(b + dir);
    names = (const DWORD *)(b + e->AddressOfNames);
    ords  = (const WORD *)(b + e->AddressOfNameOrdinals);
    funcs = (const DWORD *)(b + e->AddressOfFunctions);
    for (i = 0; i < e->NumberOfNames; i++) {
        if (lstrcmpA((const char *)(b + names[i]), name)) continue;
        if (ords[i] >= e->NumberOfFunctions) return NULL;
        rva = funcs[ords[i]];
        if (!rva) return NULL;
        if (rva >= dir && rva < dir + size) {         /* forwarded: "DLL.Name" */
            char mod2[MAX_PATH];
            const char *fwd = (const char *)(b + rva), *dot = strrchr(fwd, '.');
            HMODULE m2;
            int n;
            if (depth > 0 || !dot || dot[1] == '#') return NULL;
            n = (int)(dot - fwd);
            if (n <= 0 || n + 5 > (int)sizeof mod2) return NULL;
            memcpy(mod2, fwd, (size_t)n);
            lstrcpyA(mod2 + n, ".dll");
            m2 = GetModuleHandleA(mod2);
            return m2 ? is3_export_addr_n(m2, dot + 1, depth + 1) : NULL;
        }
        return (FARPROC)(ULONG_PTR)(b + rva);
    }
    return NULL;
}

/* name's address in mod, from mod's export table; a forward this cannot
 * follow (an API-set name) falls back to GetProcAddress. */
static __inline FARPROC is3_export_addr(HMODULE mod, const char *name)
{
    FARPROC f = is3_export_addr_n(mod, name, 0);
    return f ? f : (mod ? GetProcAddress(mod, name) : NULL);
}

#endif
