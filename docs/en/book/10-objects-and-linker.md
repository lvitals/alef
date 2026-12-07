# Chapter 10. Object files, relocation and the linker

## 10.1 The `Obj6` object format

The compilers and the assembler write, and the linker reads, a project-specific relocatable format called `Obj6` (`objfmt/obj6.[ch]`). It plays the role of ELF `ET_REL`, in the manner of the Plan 9 toolchain, where the linker reads the toolchain's own object format and only emits a real executable format at the far end. Choosing a private format keeps the compiler and linker in agreement on exactly the information they need, without the generality (or the dependence on a system `<elf.h>`) of ELF.

An object holds:

* a **code** image and a **data** image (each a byte array);
* a **code model** (version 6: none, PIC or PIE) and, from version 7, a **size** per symbol;
* a **symbol table**: name, section (code or data), offset, a **visibility** (default, hidden, protected), and a **`global`** flag. Only `global = 1` symbols participate in resolution *between files*; local symbols are visible only within their own object. A **weak** attribute is recorded for weak definitions;
* a **relocation table**: for each fixup, the section and offset of the patched field, the kind of relocation, the target symbol, and an **addend** (equivalent to `r_addend` of an ELF RELA entry). The addend is zero except when the reference is to an *element* of a global array (`&arr[i]`): the byte offset must survive from compile time to the moment the linker fixes the final address of the symbol.

`obj6write()`/`obj6read()` implement a complete round trip, tested by a unit test including the empty file and an invalid magic number.

## 10.2 Relocation kinds

`objfmt/reloc.h` enumerates the kinds. New kinds are always appended so that the values of existing ones never change.

| Kind | Meaning | Used for |
|---|---|---|
| `RelAbs32` | 32-bit absolute address | (reserved; the mechanism exists, no table record exercises it) |
| `RelPC32` | 32-bit displacement from the end of the field | calls, jumps, RIP-relative operands |
| `RelAbs64` | 64-bit absolute address | address of a symbol loaded into a register; a function address in a data slot |
| `RelAbs16` | 16-bit absolute address | Z80 `JP nn`, `CALL nn`, `LD (nn),rr` — the native pointer width of that ISA |
| RISC-V `HI20`/`LO12` | the two halves of `lui`/`addi` | address of a global; the pair carries the rounding rule |
| RISC-V `Jal` | 20-bit jump offset | external `jal` |
| `RelTpoff32` | offset of a TLS variable from the thread pointer | local-exec TLS in an executable |
| `RelPCRel32` | `S + A − P` (like `R_X86_64_PC32`) | `sym(%rip)` data references in PIC/PIE code |
| `RelGotPCRel32` | `S + A − P`, `S` a GOT entry (`R_X86_64_GOTPCREL`) | address of a symbol that may live in another module; relaxed to `lea` when it does not |
| `RelPlt32` | `S + A − P`, `S` a PLT entry (`R_X86_64_PLT32`) | calls out of a PIC/PIE object |
| `RelGotTpoff32` | `S + A − P`, `S` the GOT entry holding a TLS offset (`R_X86_64_GOTTPOFF`) | initial-exec TLS; relaxed to local-exec inside the executable |
| RISC-V `PcrelHi20`/`PcrelLo12I` | the two halves of `auipc`/`addi`, one PC-relative value | address of a global in PIC/PIE code |

**Placeholder contract.** The encoder writes zero into the patched field; the linker adds the resolved value. A non-zero placeholder or an out-of-range fixup is a defect (checked when comparing objects).

## 10.3 The linker `alef-ld`

The linker is a separate binary (`alef-ld/link.c`, ~1700 lines) because it has its own `main`, colliding with the compiler's if linked in.

**Inputs.** Objects passed directly, and `ar(1)` archives — the system `ar` and `ranlib` are acceptable since packaging compiled objects is not code generation. Archive members with long names are read through the extended-name table (`/123` referring to the `//` table). Members remain pending and are selected by symbol: an unresolved relocation pulls the member that provides its global definition. The search repeats to a fixed point, so dependencies between members of the same archive are extracted as well; unreferenced members do not enter the image.

**Algorithm.**

1. Concatenate each object's code and data into one buffer each; each object is shifted by the accumulated size of the previous ones.
2. Resolve each relocation's symbol: first against the symbol table of the *object that generated the relocation* (this covers a self-reference to a non-`global` symbol, for instance a `static` function whose address is in a table in the same file), then against the *global* table across all objects. A duplicate `global` definition in two objects is an error; so is an undefined symbol (except as described for dynamic linking below). A strong definition wins over a weak one *in any order*.
3. Apply each relocation using the final post-merge offsets. `RelPC32` is `target − (final base of the object + offset + 4)`; the absolute kinds add the final address.
4. Find `main` among the exported symbols (or the symbol named by `-e`) and write the executable.

**Options.** `-march=<arch>` selects the ELF machine tag through the architecture table (never a name test); `-e <symbol>` chooses the entry symbol (used by the C library's `_start`); `-d`/`-extralib` select dynamic linking; `--format=bin` and `--org=<addr>` select the raw image.

## 10.4 The ELF64 writer

`objfmt/elf64.c` writes ELF64 executables. A standalone executable has a first `PT_LOAD` segment for code and a second, read+write and non-executable `PT_LOAD` at a fixed base for data; there are no section headers required to run. `elf64hdrsize()` exposes the header size computation so that code addresses embedded at compile time (function addresses in data) agree with the layout. The four writer functions take an explicit `machine` parameter (62 for x86-64, 243 for RISC-V); a defect where the machine was hard-coded produced binaries claiming to be x86-64 that contained RISC-V code, and any change to this writer must go through the architecture table.

**Debug information.** DWARF is produced by `objfmt/dwarf.c`; the driver option `-g` (default) emits it, `-g0` disables it, `-s` strips symbols.

**Raw image.** `--format=bin` writes code followed by data with no header and no padding, loaded at `--org`. It is deliberately not built on the symbol-resolution, PLT and DWARF machinery of the ELF path; it is a small merge-resolve-patch-write of its own.

## 10.5 Linkage semantics of the source language

The linker decides what is exported from the object's `global` flag, and the compiler decides that flag from the declaration:

* `intern` — and C `static` — produce `global = 0`. It matters: two unrelated files may each define a private `static` array of the same name (a real header included by two files did exactly this).
* Global and `extern` *definitions* produce `global = 1`. An `extern` on a definition is redundant in C but common (`extern int api_push(…) {…}` by macro expansion) and must still export; the compiler tests exportedness as "global or external", only `intern` being private. The same rule applies to a variable declared `extern int x = 5;`: an initialiser is the unambiguous sign that it is a definition.
* Symbols named by the C `weak_alias` are recorded weak.

## 10.6 Static and dynamic linking

**Static.** `alefc -static` (and the freestanding modes) link objects and archives with no interpreter, no shared libraries and no dynamic segment. Symbols undefined at the end are errors. A statically linked hosted program uses the toolchain's own libc and start-up code (Chapter 12).

**Dynamic (`-d`).** The linker implements real ELF dynamic linking against the system's shared objects: `PT_INTERP`, `PT_DYNAMIC` with `DT_NEEDED` entries, a GOT and a PLT. A *call* to an undefined function becomes a PLT stub (`JMP [rip+disp32]` through its own GOT slot, relocation `R_X86_64_JUMP_SLOT`); a *data* reference becomes a GOT slot (`R_X86_64_GLOB_DAT`; see "Data from other modules" below). In an executable, `DF_1_NOW` forces the loader to resolve everything before the program's entry runs; a shared object binds lazily (Section 10.6a). Library search reads the `.dynsym` of any real ELF64 shared object, seeding `libc.so.6` first and falling back to everything `ldconfig -p` lists. Weak library symbols (such as glibc's `signal`) resolve. Dynamic linking is opt-in (`-d`): without the flag, resolution against a system libc is not even attempted, by design.

Against musl the resulting `DT_NEEDED` name is `libc.so`, which is musl's own self-reference (its loader hard-codes its soname); a glibc `ldd` reports a false "invalid ELF header" for any musl binary. Executing the binary works.

**Static lifecycle.** Obj6 v3 carries `.init_array` and `.fini_array` separately, including their relocations. The linker concatenates the payloads and synthesizes `__init_array_start/end` and `__fini_array_start/end`; libc walks those ranges during startup and exit, and a dynamic image also names them in `DT_INIT_ARRAY`/`DT_FINI_ARRAY`. `__attribute__((constructor))`/`((destructor))` fill them. `dlopen` in a statically linked image answers "Dynamic loading not supported", as in static musl.

**Data from other modules.** Every reference to a variable the object does not define goes through the GOT, in every amd64 code model (the encoder loads its address into a register dead at that point): the linker relaxes the load to `lea` when the variable is linked in, and points it at a GOT slot bound by `R_X86_64_GLOB_DAT` when it lives in a shared library. This replaced a fixed list of known imports (`stdin`, `stdout`, …); any other library variable (`optind`) used to be read at the wrong address.

## 10.6a Position-independent code, PIE and shared objects

**Code.** Under `-fPIE`/`-fPIC` the amd64 encoder addresses a global `[rip+disp32]` and takes its address with `lea sym(%rip)`; a form with no position-independent encoding is an error naming the symbol. RISC-V uses `auipc`+`addi`. Thread-local variables of another module, or of a shared object, use initial-exec (`add sym@gottpoff(%rip)`), which the linker turns back into local-exec when the variable ends up in the executable.

**PIE.** `alef-ld -pie` writes `ET_DYN` linked at address 0, with `PT_PHDR` first (the loader derives the load bias from it). Every pointer stored in writable data becomes an `R_X86_64_RELATIVE` (or `R_X86_64_64` with a symbol, for another module's symbol); any other absolute relocation — a pointer in code or `.rodata`, or an object compiled without `-fPIE` — is refused naming the source file and symbol. `DT_FLAGS_1` carries `DF_1_PIE`.

**Static PIE.** Without an interpreter, the linker lays the relative relocations out in `.data` between `__alef_rela_start` and `__alef_rela_end`, after a word `__alef_rela_base` holding its own link-time address; the start-up code compares it with where it finds the word and applies the table before anything else (amd64: `crt1.o`; RISC-V: the first instructions of `main`). A minimal `.dynamic` (`DT_FLAGS_1 = DF_1_PIE`) and `PT_DYNAMIC` let tools recognise the file and let the C library find its load address through `_DYNAMIC`, which the linker defines.

**Shared objects.** `alef-ld -shared` writes `ET_DYN` without an interpreter. Every global definition that is not hidden is exported (`.dynsym`, SysV `.hash`), with its type, size and real section. Functions bind lazily (PLT0 calling the loader's resolver), as the standard linker does. A variable of default visibility that the code reaches through the GOT keeps a GOT slot bound against its own export, so an executable's copy (copy relocation) is the one both use; a call to a default-visibility function goes through the PLT, so a definition in the executable or a preloaded library interposes. Hidden and protected symbols bind inside the object. Thread-local variables get a GOT entry filled by `R_X86_64_TPOFF64` and `DF_STATIC_TLS`. A shared object depends only on the libraries its link line names (and libc); a symbol defined nowhere is left to the loader. `DT_RUNPATH` holds only requested paths, plus the Alef runtime's directory when the object depends on it.

## 10.7 How the linker is tested

The linker is tested by file pairs that link a call across files, a global variable across files, a function-pointer table across files, and real `.a` archives. Archive tests cover simple extraction, exclusion of an unreferenced member that would cause a duplicate definition if selected, and a transitive `main` → `first` → `second` dependency across three objects. Object-mode tests compile a file containing only `extern` references, check its magic, and confirm that the *same* source with `main` is refused as a standalone executable. At scale, the linker joins the self-hosted compiler's own objects and the objects of the C library's POSIX layer. Two defects that only existed once more than one file was linked are instructive: `static` had been mapped to an ignored qualifier (so every file's private globals were exported and collided), and the address of same-file data written as an immediate was wrong for any file that was not first in the link, with no diagnostic — the program linked and read the wrong address at run time. Both are now covered by permanent link tests.

Position independence has two test programs of its own. `tests/unit/test_pcrel.c` links hand-encoded objects carrying each new relocation, compiles C with every code model and checks that no absolute code reference survives, and runs PIE and static PIE (twice, to see the load address change) on amd64 and, under `qemu-riscv64`, RISC-V. `tests/unit/test_shared.c` builds shared objects with `alefc` and loads them through `dlopen` and from programs built by the host compiler and by `alefc`: exported data and function pointers, copy relocation of a variable the library changes, interposition of a default-visibility function (not of a protected one, and through `LD_PRELOAD`), visibility attributes and `-fvisibility=hidden`, version scripts, constructors, thread-local variables across threads and through `dlopen`, a library written in Alef, lazy binding, and the refusals. The self-hosted compiler is itself built as a PIE, so every test run exercises position-independent code at full scale.
