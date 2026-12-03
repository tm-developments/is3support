/* stubhook.c -- user32's kernel-call stubs before win32u.dll (see
 * stubhook.h; re/FINDINGS.md "user32 before win32u.dll").
 *
 * The stub shapes seen in the six user32 builds read (XP SP0, XP x64
 * SP2 and Vista / 7 / 8.1 under WOW64, 10 1507 native x86):
 *   B8 imm32  BA 0003FE7F  FF D2             C2 nn 00   (XP SP0)
 *   B8 imm32  8D 54 24 04  B9 imm32  64 FF 15 C0000000  C2 nn 00
 *   B8 imm32  B9 imm32  8D 54 24 04  64 FF 15 C0000000  83 C4 04  C2 nn 00
 *   B8 imm32  64 FF 15 C0000000      C2 nn 00   (8.1)
 *   B8 imm32  E8 03000000  C2 nn 00  8B D4 0F 34 C3   (10 1507)
 * Every one begins with mov eax, service (5 bytes, position-free) and
 * goes on with code that does not care where it is called from, so a
 * jmp over those 5 bytes, with the original reached by "mov eax, service;
 * jmp stub+5", is the same in all of them. */
#include "stubhook.h"
#include <string.h>

static IMAGE_NT_HEADERS *nt_of(BYTE *base)
{
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)(void *)base;
    IMAGE_NT_HEADERS *nt;
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return NULL;
    nt = (IMAGE_NT_HEADERS *)(void *)(base + dos->e_lfanew);
    return nt->Signature == IMAGE_NT_SIGNATURE ? nt : NULL;
}

BYTE *stub_export(BYTE *base, const char *name)
{
    IMAGE_NT_HEADERS *nt = nt_of(base);
    IMAGE_DATA_DIRECTORY *dd;
    IMAGE_EXPORT_DIRECTORY *ex;
    DWORD *names, *funcs, i, rva;
    WORD *ords;

    if (!nt || !name) return NULL;
    dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dd->VirtualAddress || !dd->Size) return NULL;
    ex = (IMAGE_EXPORT_DIRECTORY *)(void *)(base + dd->VirtualAddress);
    names = (DWORD *)(void *)(base + ex->AddressOfNames);
    funcs = (DWORD *)(void *)(base + ex->AddressOfFunctions);
    ords  = (WORD *)(void *)(base + ex->AddressOfNameOrdinals);
    for (i = 0; i < ex->NumberOfNames; i++) {
        if (strcmp((const char *)base + names[i], name)) continue;
        if (ords[i] >= ex->NumberOfFunctions) return NULL;
        rva = funcs[ords[i]];
        if (rva >= dd->VirtualAddress && rva < dd->VirtualAddress + dd->Size)
            return NULL;                                   /* a forwarder */
        return base + rva;
    }
    return NULL;
}

int stub_is(const BYTE *p, int argbytes)
{
    int k;
    if (!p || p[0] != 0xB8) return 0;
    for (k = 5; k < 26; k++) {
        if (p[k] == 0xC2 && p[k + 2] == 0) return p[k + 1] == argbytes;
        if (p[k] == 0xC3) return argbytes == 0;
    }
    return 0;
}

/* A rel32 call / jmp at p: its target. */
static BYTE *rel_target(BYTE *p)
{
    LONG d;
    memcpy(&d, p + 1, 4);
    return p + 5 + d;
}

/* MessageBeep's body up to its call: [mov edi,edi; push ebp; mov ebp,esp;]
 * push routine; push type.  The call's first byte, or NULL. */
static BYTE *beep_call(BYTE *user32, DWORD *routine)
{
    static const BYTE hot[] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC };
    BYTE *p = stub_export(user32, "MessageBeep");
    DWORD r;

    if (!p) return NULL;
    if (!memcmp(p, hot, sizeof hot)) p += sizeof hot;      /* hot-patch prologue */
    if (p[0] == 0x6A) { r = p[1]; p += 2; }                /* push imm8 */
    else if (p[0] == 0x68) { memcpy(&r, p + 1, 4); p += 5; } /* push imm32 */
    else return NULL;
    if (p[0] == 0xFF && p[1] == 0x74 && p[2] == 0x24 && p[3] == 0x08) p += 4; /* [esp+8] */
    else if (p[0] == 0xFF && p[1] == 0x75 && p[2] == 0x08) p += 3;           /* [ebp+8] */
    else return NULL;
    *routine = r;
    return p;
}

BYTE *stub_import_slot(BYTE *base, const char *dll, const char *name)
{
    IMAGE_NT_HEADERS *nt = nt_of(base);
    IMAGE_DATA_DIRECTORY *dd;
    IMAGE_IMPORT_DESCRIPTOR *d;

    if (!nt || !dll || !name) return NULL;
    dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dd->VirtualAddress) return NULL;
    for (d = (IMAGE_IMPORT_DESCRIPTOR *)(void *)(base + dd->VirtualAddress); d->Name; d++) {
        DWORD *names, i;
        if (lstrcmpiA((const char *)base + d->Name, dll)) continue;
        if (!d->OriginalFirstThunk) return NULL;
        names = (DWORD *)(void *)(base + d->OriginalFirstThunk);
        for (i = 0; names[i]; i++) {
            if (names[i] & IMAGE_ORDINAL_FLAG32) continue;
            if (!strcmp((const char *)base + names[i] + 2, name))
                return base + d->FirstThunk + i * sizeof(DWORD);
        }
        return NULL;
    }
    return NULL;
}

BYTE *stub_beep_import(BYTE *user32, DWORD *routine)
{
    IMAGE_NT_HEADERS *nt = nt_of(user32);
    DWORD r = 0, va, image_base;
    BYTE *p = nt ? beep_call(user32, &r) : NULL, *slot;

    if (!p || p[0] != 0xFF || p[1] != 0x15) return NULL;   /* call [slot] */
    /* the code is relocated to the header's ImageBase: the module's own
     * once loaded, and a data mapping's too (seen 2026-11-25) */
    image_base = nt->OptionalHeader.ImageBase;
    memcpy(&va, p + 2, 4);
    if (va < image_base) return NULL;
    slot = stub_import_slot(user32, "win32u.dll", "NtUserCallOneParam");
    if (!slot || slot != user32 + (va - image_base)) return NULL;
    if (routine) *routine = r;
    return slot;
}

BYTE *stub_beep(BYTE *user32, DWORD *routine)
{
    BYTE *p, *stub;
    DWORD r = 0;

    if ((p = beep_call(user32, &r)) == NULL || p[0] != 0xE8) return NULL;
    stub = rel_target(p);
    if (!stub_is(stub, 8)) return NULL;
    if (routine) *routine = r;
    return stub;
}

BYTE *stub_setcursor(BYTE *user32)
{
    BYTE *p = stub_export(user32, "SetCursor");
    return stub_is(p, 4) ? p : NULL;
}

/* Counts the rel32 calls into each 7-argument stub of the code sections
 * (most stubs sit together; a small table of distinct targets is
 * enough: the builds read have about 20 such stubs). */
BYTE *stub_msgcall(BYTE *user32)
{
    enum { NT = 64 };
    BYTE *tgt[NT];
    int cnt[NT], nt = 0, i, best = -1, second = 0;
    IMAGE_NT_HEADERS *nth = nt_of(user32);
    IMAGE_SECTION_HEADER *s;
    WORD k;

    if (!nth) return NULL;
    s = IMAGE_FIRST_SECTION(nth);
    for (k = 0; k < nth->FileHeader.NumberOfSections; k++, s++) {
        BYTE *lo, *hi, *p;
        if (!(s->Characteristics & IMAGE_SCN_CNT_CODE)) continue;
        lo = user32 + s->VirtualAddress;
        hi = lo + (s->Misc.VirtualSize ? s->Misc.VirtualSize : s->SizeOfRawData);
        for (p = lo; p + 5 <= hi; p++) {
            BYTE *t;
            if (*p != 0xE8) continue;
            t = rel_target(p);
            if (t < lo || t + 32 > hi || *t != 0xB8 || !stub_is(t, 0x1C)) continue;
            for (i = 0; i < nt && tgt[i] != t; i++) ;
            if (i == nt) {
                if (nt == NT) continue;
                tgt[nt] = t; cnt[nt] = 0; nt++;
            }
            cnt[i]++;
        }
    }
    for (i = 0; i < nt; i++)
        if (best < 0 || cnt[i] > cnt[best]) best = i;
    if (best < 0) return NULL;
    for (i = 0; i < nt; i++)
        if (i != best && cnt[i] > second) second = cnt[i];
    return cnt[best] > second ? tgt[best] : NULL;
}

/* The slot's default from user32.dll on disk (the loaded image's slot
 * may already hold uxtheme's hook): the dword at the slot's RVA, against
 * the file's own ImageBase, moved to where base is loaded.  0 if none. */
static DWORD file_default(BYTE *base, DWORD rva)
{
    char path[MAX_PATH];
    BYTE hdr[4096];
    DWORD got = 0, v = 0, lfa, fbase, at = 0;
    IMAGE_NT_HEADERS *nt = nt_of(base);
    IMAGE_SECTION_HEADER *s;
    HANDLE f;
    WORD k;

    if (!nt || !GetModuleFileNameA((HMODULE)base, path, sizeof path)) return 0;
    f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    if (!ReadFile(f, hdr, sizeof hdr, &got, NULL) || got < 0x100) goto out;
    memcpy(&lfa, hdr + 0x3C, 4);
    if (lfa > got - 0x40 || memcmp(hdr + lfa, "PE\0\0", 4)) goto out;
    memcpy(&fbase, hdr + lfa + 24 + 28, 4);                /* OptionalHeader.ImageBase */
    s = IMAGE_FIRST_SECTION(nt);                           /* the same layout as the file's */
    for (k = 0; k < nt->FileHeader.NumberOfSections; k++, s++)
        if (rva >= s->VirtualAddress && rva + 4 <= s->VirtualAddress + s->SizeOfRawData) {
            at = rva - s->VirtualAddress + s->PointerToRawData;
            break;
        }
    if (!at || SetFilePointer(f, (LONG)at, NULL, FILE_BEGIN) != at ||
        !ReadFile(f, &v, 4, &got, NULL) || got != 4 || v < fbase)
        v = 0;
    else
        v = v - fbase + (DWORD)(ULONG_PTR)base;
out:
    CloseHandle(f);
    return v;
}

BYTE *stub_setscrollinfo(BYTE *user32, int from_file)
{
    IMAGE_NT_HEADERS *nt = nt_of(user32);
    BYTE *p = stub_export(user32, "SetScrollInfo"), *q;
    DWORD ib, size, slot = 0, v = 0;
    int i, hops;

    if (!nt || !p) return NULL;
    ib = nt->OptionalHeader.ImageBase;
    size = nt->OptionalHeader.SizeOfImage;
    for (i = 0; i + 6 <= 0x120 && !slot; i++)                /* mov esi, [slot] */
        if (p[i] == 0x8B && p[i + 1] == 0x35) memcpy(&slot, p + i + 2, 4);
    for (i = 0; i + 6 <= 0x120 && !slot; i++)                /* call [slot] */
        if (p[i] == 0xFF && p[i + 1] == 0x15) memcpy(&slot, p + i + 2, 4);
    if (slot < ib || slot - ib + 4 > size) return NULL;
    memcpy(&v, user32 + (slot - ib), 4);
    if ((v < ib || v - ib >= size) && from_file)            /* a hook's, not the default */
        v = file_default(user32, slot - ib);
    if (v < ib || v - ib >= size) return NULL;
    q = user32 + (v - ib);
    for (hops = 0; hops < 24; hops++) {
        static const BYTE thunk[] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC, 0x5D };
        LONG d;
        if (q < user32 || q + 32 > user32 + size) return NULL;
        if (q[0] == 0xB8) return stub_is(q, 0x10) ? q : NULL;
        if (!memcmp(q, thunk, sizeof thunk)) { q += sizeof thunk; continue; }
        if (q[0] == 0x90) { q++; continue; }
        if (q[0] == 0xEB) { q += 2 + (signed char)q[1]; continue; }
        if (q[0] == 0xE9) { memcpy(&d, q + 1, 4); q += 5 + d; continue; }
        return NULL;
    }
    return NULL;
}

BYTE *stub_showscrollbar(BYTE *user32)
{
    BYTE *p = stub_export(user32, "ShowScrollBar");
    return stub_is(p, 0x0C) ? p : NULL;
}

stub_fn stub_hook(BYTE *stub, stub_fn repl_fn)
{
    BYTE *repl;
    stub_fn out;
    BYTE *tr;
    BYTE now[8], want[8];
    LONG rel;
    DWORD old;
    unsigned long long o, n;

    memcpy(&repl, &repl_fn, sizeof repl);                  /* code address */
    if (!stub || stub[0] != 0xB8 || !repl) return NULL;
    tr = (BYTE *)VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) return NULL;
    memcpy(tr, stub, 5);                                   /* mov eax, service */
    tr[5] = 0xE9;
    rel = (LONG)((stub + 5) - (tr + 10));
    memcpy(tr + 6, &rel, 4);
    /* hardening (security review 2026-11-27): the trampoline is not left
     * writable and executable */
    {
        DWORD was;
        if (!VirtualProtect(tr, 16, PAGE_EXECUTE_READ, &was)) {
            VirtualFree(tr, 0, MEM_RELEASE);
            return NULL;
        }
    }
    FlushInstructionCache(GetCurrentProcess(), tr, 16);

    if (!VirtualProtect(stub, 8, PAGE_EXECUTE_READWRITE, &old)) {
        VirtualFree(tr, 0, MEM_RELEASE);
        return NULL;
    }
    memcpy(now, stub, 8);
    memcpy(want, now, 8);
    want[0] = 0xE9;
    rel = (LONG)(repl - (stub + 5));
    memcpy(want + 1, &rel, 4);
    memcpy(&o, now, 8);
    memcpy(&n, want, 8);
    /* lock cmpxchg8b: a thread running the stub sees all of the old
     * five bytes or all of the new ones */
    if (!__sync_bool_compare_and_swap((volatile unsigned long long *)(void *)stub, o, n)) {
        VirtualProtect(stub, 8, old, &old);
        VirtualFree(tr, 0, MEM_RELEASE);
        return NULL;
    }
    VirtualProtect(stub, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), stub, 8);
    memcpy(&out, &tr, sizeof out);
    return out;
}
