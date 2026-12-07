# Appendices

# Appendix A. Driver command-line reference

```
alefc [-6] [-c] [-static] [-ffreestanding] [-fstaticlibc] [-nostdlib]
      [-fPIC|-fpic|-fPIE|-fpie|-fno-pic|-fno-pie] [-fvisibility=v]
      [-fsanitize=checks] [-fno-sanitize=checks] [-f[no-]sanitize-recover[=checks]]
      [-pie|-no-pie|-static-pie|-shared] [-rdynamic]
      [-e entry] [-mstack=addr] [--format=bin] [--org=addr]
      [-o file[.c]] [-march=arch] [-mcpu=cpu] [-mabi=abi] [--target=triple]
      [-std=std] [-g] [-g0] [-s] [-I dir] [-D def] input ...
```

| Option | Meaning |
|---|---|
| `-6` | Native code generation (default: emit C99 for the system compiler). |
| `-c` | *Alef semantics*: turns off channel and type checks. Not "compile without linking". An output name ending in `.o` requests an object. |
| `-o file` | Output file. A name ending in `.c` requests the C99 intermediate form; `.o` an object; otherwise an executable. |
| `-S` (with `-6`) | Emit assembly text and stop (the assembly route of the amd64 back-end). |
| `-static` | Static link, no interpreter and no shared libraries; passes `-f staticlibc`. |
| `-fstaticlibc` | The C library is the toolchain's own static one (no host-libc imports; `exit()` is a library function). |
| `-ffreestanding` | Bare metal: no OS-specific entry/exit, static link, no implicit libraries. Implied by a target triple whose OS is `none` or `elf` and by `-mabi=bare`. |
| `-nostdlib` | No implicit runtime libraries at link. |
| `-fPIE`, `-fpie` | Position-independent code for an executable: globals `rip`-relative, calls out of the file through the PLT. **Default on hosted amd64 Linux** (`__PIC__`/`__PIE__` = 2). |
| `-fPIC`, `-fpic` | Position-independent code for a shared object: in addition, an exported variable of default visibility and a call to a default-visibility function of the same file go through the GOT/PLT (interposable). Default when the command line has `-shared`. |
| `-fno-pie`, `-fno-pic` | Fixed-address code. Such an object cannot be linked `-pie`/`-shared`; combine with `-no-pie`. |
| `-fvisibility=v` | Default visibility (`default`, `hidden`, `protected`, `internal`) of every global the file defines; `__attribute__((visibility("…")))` on a declaration overrides it. |
| `-fsanitize=checks` | Undefined-behavior checks in C sources: `undefined` (all of them), `signed-integer-overflow` (`+ - *`, unary `-`, `INT_MIN / -1`), `integer-divide-by-zero`, `shift` (= `shift-exponent`, `shift-base`), `null` (load/store through a null pointer), `alignment` (through a misaligned one; packed members excepted), `bool` (a `_Bool` byte other than 0/1), `bounds` (index of an array of known size; `&a[n]` valid, a trailing struct member array treated as flexible), `float-cast-overflow`, `pointer-overflow` (wrap-around, non-zero offset on a null pointer), `vla-bound`, `unreachable` (`__builtin_unreachable()` reached), `builtin` (`__builtin_ctz`/`clz` of zero), `enum` (accepted; nothing to check in C). A failing check calls the common UBSan ABI (`__ubsan_handle_*`), which the link takes from `libalefubsan6.a`: one `file:line:column: runtime error: …` report per location on stderr (the column is omitted when the construct comes from a macro expansion), then the program continues; `UBSAN_OPTIONS=halt_on_error=1:exitcode=N` stops it. Other sanitizers (`address`, `thread`, …) and `-fsanitize-trap` are refused. |
| `-fno-sanitize=checks` | Removes checks (unknown names are ignored). |
| `-fno-sanitize-recover[=checks]` | Those checks end the program (`exitcode`, default 1) after reporting; `-fsanitize-recover` restores the default. |
| `-pie` | Link a position-independent executable (`ET_DYN`, loaded at a random address). **Default on hosted amd64 Linux.** |
| `-no-pie` | Link a fixed-address executable (`ET_EXEC`). |
| `-static-pie` | Static, position-independent executable: no interpreter; the start-up code applies its relocations itself (amd64 through `crt1.o`, RISC-V from `main`). |
| `-shared` | Link a shared object (`.so`); `-Wl,-soname,name`, `-Wl,--version-script=file` (`global:`/`local:` lists, no symbol versions) apply. |
| `-rdynamic`, `-Wl,-E` | A dynamic executable exports its own globals, for the shared objects it loads to call back. |
| `-e entry` | Entry symbol (default `main`; a C library start-up uses `_start`). |
| `-mstack=addr` | Initial stack pointer set by the entry code of a freestanding image. |
| `--format=bin` | Raw binary image instead of ELF (the default for Z80). |
| `--org=addr` | Load address of a raw image (`0` for bare Z80, `0x100` for CP/M). |
| `-march=arch` | Target architecture (`x86_64`, `riscv64`, `z80`, or any architecture with a table). |
| `-mcpu=cpu`, `-mabi=abi` | Forwarded to assembler and linker; not interpreted. |
| `--target=arch-vendor-os-abi` | LLVM/GCC-style triple: an alternative spelling of the previous three; vendor and OS parsed and discarded (except `none`/`elf` ⇒ freestanding). |
| `-std=std` | C dialect of a `.c` source: `c89`, `c99`, `c11`, `c17`, `c23`, `gnuNN` (Section 4.6a). |
| `-g` / `-g0` | Emit (default) / do not emit DWARF. |
| `-s` | Strip symbols. |
| `-I dir`, `-D def` | Include path and macro definitions for the preprocessor. |

**Environment.**

| Variable | Meaning |
|---|---|
| `ALEFINC` | Directory of Alef's own headers (`alef.h`). |
| `ALEF_SYSINC` | Directory of system headers (glibc, musl, or the toolchain's libc). |
| `ALEFC_CSTD` | The `-std=` passed to the preprocessor (default `gnu17`). |

**Related programs.** `alef-as -march=<arch> [-x<mask>] file.s` assembles; `alef-ld [-march=<arch>] [-d] [-pie] [-shared] [-soname name] [-version-script file] [-E] [-extralib lib] [-runpath dirs] [-e sym] [--format=bin] [--org=addr] objects… -o out` links; `tab2c` compiles an architecture table into a C header (run by the build).

**Make targets.** `make` (stage 1), `make selfhost` (stage 2), `make install` / `make install-alef-libc`, `make test` and its components (`test-samples`, `test-native`, `test-pipeline-parity`, `test-object`, `test-link`, `test-c99`, `test-libm`, `test-libposix`, `test-libc-asm`, `test-alef-libc`, `test-bare`, `test-data-model`, `test-native-diag`, and the opt-in `test-z80-native`, `test-riscv64-native`), the focused `test-runtime-sanitize` and `valgrind-runtime`, the informational `make measure-process-overhead`, and `make coverage`.

# Appendix B. Reserved words and mode-dependent behaviour

Reserved words of Alef:

```
adt aggr alloc alt become break byte case chan check continue default do else enum
extern float for goto if int intern lint nil par proc raise rescue return sint
sizeof switch task tuple typedef typeof uint ulint unalloc union usint void while zerox
```

C keywords accepted in both modes (mapped or ignored): `struct union enum typedef static extern const volatile register restrict inline signed unsigned short long char double _Bool _Complex _Noreturn __attribute__ __extension__ typeof __typeof__ __builtin_va_list va_start va_arg va_end va_copy sizeof`.

In *C mode* the following Alef-only words are ordinary identifiers: `alt proc task par become rescue alloc unalloc zerox tuple chan private` and the fused integer names `uint sint lint ulint usint` where the context shows an identifier; `check` is an identifier after a type name; `raise` is an identifier when followed by `(`.

# Appendix C. Glossary

| Term | Meaning |
|---|---|
| **ABI** | Application binary interface: calling convention, data layout, register roles. The implementation follows System V AMD64 for amd64. |
| **ADT** | Abstract data type: aggregate storage plus member functions and access control (`adt`). |
| **alt** | Alef's fair, multi-way select over channel operations. |
| **AST** | Abstract syntax tree. |
| **`Adres`** | The addressing-form record of the amd64 instruction encoder. |
| **Bootstrap / self-host** | Building the compiler with the system compiler (stage 1) and then with itself (stage 2). |
| **`cmode`** | The internal flag that selects C rules for a `.c` source. |
| **Complex-type promotion** | Implicit conversion of an unnamed member of a complex type to the destination's type. |
| **`detuple()`** | Retagging of a misguessed tuple as a comma expression, recursively. |
| **Eightbyte** | A unit of eight bytes of an aggregate, classified INTEGER/SSE/MEMORY by the System V ABI. |
| **Fat pointer** | A tag plus a pointer: the representation of a polymorphic value. |
| **Freestanding** | Execution without an operating system or implicit runtime. |
| **Lexer feedback** | Reclassification or merging of tokens by the lexer, using lookahead, before the parser sees them. |
| **`Obj6`** | The project's relocatable object format. |
| **Proc / task** | A preemptive process / a non-preemptive coroutine within a process. |
| **Reloc** | A relocation record: a fixup to be applied by the linker. |
| **Retargeting boundary** | The line between front-end/shared modules and per-architecture back-ends (Chapter 5). |
| **Spill** | Saving a live register on the stack around an operation that needs it. |
| **`Target`** | The compiler's in-memory view of an architecture table. |
| **`.tab`** | An architecture description table compiled ahead of time by `tab2c`. |
| **`Tinfo`** | The per-declaration record of a variable or function in a scope. |
| **Tuple** | A collection of types forming one object; constructor and destructor. |
| **Variant protocol** | A channel carrying several message types, demultiplexed by `alt`. |
