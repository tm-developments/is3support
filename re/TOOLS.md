# re/ — reverse engineering tools

Python 3, no dependencies. Run from inside `re/`.

| tool | usage | what it does |
|---|---|---|
| `ne.py` | `python3 ne.py <file.exe>` | NE header, segments, resident/nonresident names, entry table, relocations, resources |
| `xref.py` | `python3 xref.py <file.exe> [symbol...]` | Resolves NE relocation **chains** into the real fixup-site map. Optional args filter by symbol substring |
| `dis.py` | `python3 dis.py <file.exe> <start> <stop>` | 16-bit disassembly via objdump with imported far calls annotated. Hex addresses |
| `ordmap.py` | imported by the above | KERNEL/USER/GDI/KEYBOARD ordinal → name tables, from Wine `.spec` files |
| `blast.py` | `python3 blast.py <stream>` | PKWare DCL implode decompressor, Python reference for `src32/blast.c` |
| `is3pack.py` | `python3 is3pack.py <_INST32I.EX_> [outdir]` | Parse/split the engine container; documents the format in its docstring |
| `resextract.py` | `python3 resextract.py <ne-file> <outdir>` | NE resources → `.ico` files + an `.rc` script (dialogs, string tables) |
| `lzwbrute.py` | — | Dead end, kept for the record: brute-forced the LZW parameter space before the codec was identified as DCL. Found nothing, correctly |

## Gotchas

- **`dis.py` writes and reads `/tmp/seg1.asm`**, which does not survive a
  container restart. Regenerate with:
  ```python
  import dis as D
  n,seg,blob,tmp,site = D.build('../setup.exe')
  open('/tmp/seg1.asm','w').write(D.dis(tmp,site,blob,0,seg['length']))
  ```
- **`xref.py`, not record counts.** NE relocation records are chain
  heads: the word stored at each fixup site points to the next site
  needing the same symbol, terminating at `0xFFFF`. `setup.exe` seg1 has
  138 records covering 566 actual call sites.
- `ordmap.py`'s tables are partial — populated as ordinals were needed.
  Unresolved ordinals print as `MODULE.nnn <unresolved>`. Authoritative
  source is Wine's `dlls/krnl386.exe16/krnl386.exe16.spec` and
  `dlls/user.exe16/user.exe16.spec`.
- `dis.py` output for data regions is garbage, as expected — objdump has
  no way to know where code ends. Jump tables in particular disassemble
  as nonsense; read them with `struct.unpack_from` instead.

## Subdirectories

| dir | contents |
|---|---|
| `members/` | raw **compressed** members split out of `_INST32I.EX_` |
| `extracted/` | decompressed members: `INSTALL.EXE` (the 32-bit engine), `LZWSERV.EXE`, `WUTL95i.DLL`, `BOOT16.EXE`. `make check` in `src32/` byte-compares against these |
| `resources/` | `_setup.dll` resources: `SETUP_ICON1.ico`, `SETUP_ICON2.ico`, `_setup_dll.rc` (dialog 7500 + string tables 442/445/697) |
| `resources_setupexe/` | `setup.exe` resources: `icon_7001.ico`, `setup_exe.rc` |

## Analyzing the 32-bit engine

`extracted/INSTALL.EXE` is a PE32, ImageBase `0x400000`, `.text` at
VA `0x1000` / raw `0x400`, strings in `.data` at VA `0x96000` / raw
`0x93800`. Convert a file offset to a VA with:

```
VA = 0x400000 + 0x96000 + (file_offset - 0x93800)
```

To find code referencing a string, search `.text` for the packed
little-endian VA, then disassemble:

```sh
dd if=extracted/INSTALL.EXE of=/tmp/text.bin bs=1 skip=1024 count=602624
objdump -D -b binary -m i386 --adjust-vma=0x401000 \
        --start-address=0x401F80 --stop-address=0x402030 /tmp/text.bin
```

Key addresses already mapped:

| address | what |
|---|---|
| `0x00401F8E` | reads `_INS0432.INI` → `GetPrivateProfileStringA("CommandLine","CmdLine",…)`, 783-byte buffer, deletes the INI after |
| `0x0040303A` | resolves `_SETUP.LIB` / `_SETUP32.LIB` against a directory from the command line |
| `0x9C670` (file) | the "requires _SETUP.DLL and _ISRES.DLL" message, UTF-16LE |
| `0x93A9C` (file) | the `_SETUP*.LIB` name table |
