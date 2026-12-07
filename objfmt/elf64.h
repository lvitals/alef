/*
 * This project's own file - no Plan9-Archive/alef equivalent (the
 * original never wrote a final executable itself; see this
 * directory's own the corresponding component and the current implementation's native-backend section
 * for why). Minimal ELF64 (x86-64, System V ABI) executable writer:
 * given one flat block of already-assembled machine code (and,
 * optionally, one flat block of initial global-variable data), plus
 * an entry offset into the code, produces a complete, directly-
 * runnable ET_EXEC file - no section headers, no dynamic linking, no
 * relocations. Deliberately still the simplest valid ELF64 an amd64
 * Linux kernel will execve(): one PT_LOAD (headers+code, read+exec) at
 * a fixed address, plus - only when there's real global-variable data
 * to place - a SECOND PT_LOAD (read+write, no-exec) at a second fixed
 * address (see Elf64DataBase in elf64.c). No relocations still means
 * this only works for ONE compilation unit's own globals, addressed
 * directly by their own known-in-advance absolute address (native.c's
 * own globaloff()) - real, multi-file relocations are later, separate
 * work (assembler/linker half of the native backend, the current implementation's "Falta fazer").
 */
#ifndef ALEF_ELF64_H
#define ALEF_ELF64_H

#include <stdint.h>

/*
 * Elf64DataBase: the data (RW) segment's fixed load address - shared
 * here (not just a private elf64.c constant) because native.c's own
 * globaloff() has to bake a global variable's real, final absolute
 * address (this plus that global's own offset within the segment)
 * directly into a Dabs instruction operand at code-generation time,
 * well before elf64write() itself ever runs - see elf64.c's own note
 * on why that's correct without any relocation.
 *
 * Elf64Base (the code segment's own address) used to have no matching
 * need to be shared ("nothing outside elf64.c ever computes a raw
 * code address itself") - no longer true: a global initializer
 * holding a real FUNCTION's address (`{"__gc", boxgc}`, an
 * `luaL_Reg`-shaped table - lauxlib.c's own real trigger, unmodified
 * Lua 5.4) needs that SAME real, final absolute address baked into
 * `data[]` too, for exactly the same "no relocation needed, single
 * compilation unit, already-known-in-advance" reason - just a CODE
 * address instead of a data one, and only knowable after
 * six_encode()'s own two-pass label resolution (unlike a global's own
 * offset, decided immediately). `elf64hdrsize()` (elf64.c) is the
 * other half of that address (`Elf64Base + elf64hdrsize(...) +
 * labeloff[...]`, mirroring `entry`'s own computation inside
 * elf64write() itself) - exposed for the exact same reason.
 */
enum
{
	Elf64Base	= 0x400000,
	Elf64RodataBase	= 0x500000,	/* preferred R-- VA when .text fits under it */
	Elf64DataBase	= 0x600000,	/* preferred RW VA when segments do not collide */
};

/*
 * Choose non-overlapping load addresses for .rodata / .data given the
 * RX image size `codefilesz` (ELF headers + .text). Prefers the classic
 * 0x500000 / 0x600000 bases when .text still fits beneath them; otherwise
 * packs each segment on the next page after the previous so a multi-MB
 * .text cannot be overwritten by the RW mapping at Elf64DataBase.
 */
void elf64seglayout(uint64_t codefilesz, long rodatalen, int hasrw,
	uint64_t *rodataaddr, uint64_t *dataaddr);

/*
 * Real ELF spec e_machine values - EM_X86_64=62, EM_RISCV=243 (same
 * constant real readelf/binutils use). Every elf64write*() function
 * below takes one of these explicitly; they used to hardcode EM_X86_64, the only
 * thing this file's own header-writing code assumed about the target
 * architecture - discovered as a real blocker once alef-as/alef-ld
 * needed to produce a genuine RISC-V executable (qemu-riscv64 refuses
 * to run an ELF claiming to be x86-64, regardless of what the code[]
 * bytes actually are).
 */
enum
{
	Elf64MachineX86_64	= 62,
	Elf64MachineRiscv	= 243,
};

/*
 * The ELF64 header + program header(s)' own total byte size - every
 * real CODE offset (`labeloff[]`, six_encode()'s own two-pass output)
 * is relative to the FIRST byte of `code[]`, which elf64write() places
 * right after this fixed-size preamble (`p_offset: whole file from
 * byte 0`, elf64.c's own note) - the SAME `Elf64Base + hdrsz +
 * <code-relative offset>` sum `entry`'s own computation already uses
 * internally. `hasdata`: whether a RW PT_LOAD (data/BSS) is present;
 * `hasrodata`: whether a R PT_LOAD (.rodata at Elf64RodataBase) sits
 * between the RX and RW loads. Each adds one program header beyond the
 * base pair (RX + GNU_STACK).
 */
long elf64hdrsize(int hasdata, int hasrodata);

/*
 * Thread-local storage (__thread / _Thread_local): when elf64tlsmemsz >
 * 0, the elf64writesyms()/elf64writedynsyms() executables get a PT_TLS
 * header (and elf64hdrsize()/elf64hdrsizedyn() count it) describing the
 * TLS initialization image at data[elf64tlsoff] - elf64tlsfilesz bytes
 * of .tdata, then .tbss up to elf64tlsmemsz. alef-ld sets these before
 * computing the header size.
 */
extern long	elf64tlsoff, elf64tlsfilesz, elf64tlsmemsz, elf64tlsalign;

/*
 * Nonzero: elf64writedyn()/elf64writedynsyms() (and elf64hdrsizedyn(),
 * which must agree) write an ET_DYN position-independent executable,
 * with a leading PT_PHDR. alef-ld sets it before computing the header
 * size; the caller supplies an R_X86_64_RELATIVE for every absolute
 * address in the image.
 */
extern int	elf64pie;

/*
 * The load addresses the writers and alef-ld lay an image out at:
 * Elf64Base/Elf64RodataBase/Elf64DataBase for a fixed-address
 * executable; a position-independent image (PIE, static PIE, shared
 * object) links at 0 with its segments on consecutive pages
 * (elf64rodatabase = elf64database = 0: "right after the previous").
 */
extern uint64_t	elf64base, elf64rodatabase, elf64database;

/*
 * A static PIE's minimal .dynamic (just DT_FLAGS_1 = DF_1_PIE, so tools
 * know it for a PIE, and a PT_DYNAMIC for the C library's start-up to
 * find its load address by): its offset within `data` and its size;
 * 0 size for none. elf64writesyms() / elf64hdrsize() honour it.
 */
extern long	elf64staticdynoff, elf64staticdynsz;

/*
 * Nonzero: the image binds its functions lazily - ld.so writes .got.plt
 * while the program runs, so it cannot be made read-only after start-up
 * (the PT_GNU_RELRO header becomes PT_NULL).
 */
extern int	elf64lazy;

/*
 * Writes `path` (mode 0755) as a static ET_EXEC ELF64 executable.
 * code[0..codelen) is the RX segment, loaded at Elf64Base; entryoff is
 * the byte offset within it where execution starts (usually 0).
 * data[0..datalen) - pass nil/0 for a program with no global
 * variables at all, the common case today - is the RW segment's
 * file-backed content. Zero-initialized globals belong in BSS
 * (`elf64writesyms`/`elf64writedynsyms` with initsz/bsslen) so
 * p_memsz can exceed p_filesz; the loader maps the tail as zeros.
 * Returns 0 on success, -1 on any I/O failure.
 */
int elf64write(char *path, unsigned char *code, long codelen, long entryoff,
	unsigned char *data, long datalen, int machine);

/*
 * elf64writedyn(): the DYNAMICALLY-linked counterpart of elf64write()
 * - alef-ld's own real answer to real system libc (the current implementation's "Falta
 * fazer" #1, the dynamic-vs-static decision it left open): a real
 * `.dynamic`-driven ET_EXEC (still a FIXED, non-PIE base address, same
 * Elf64Base/Elf64DataBase as every other executable this project
 * writes - a real `-no-pie` dynamically-linked binary is exactly this
 * shape, confirmed against a real `cc -no-pie` reference build on this
 * same system) that the REAL system dynamic linker (`interp`, e.g.
 * `/lib64/ld-linux-x86-64.so.2`) loads and resolves before `_start`
 * (this project's own hand-written one, entryoff - see alef-ld's own
 * note) ever runs - zero gcc/clang/binutils anywhere in producing the
 * FILE itself; the REAL libc.so.6 at runtime is the whole point of
 * this function existing at all.
 *
 * Unlike elf64write(), `code`/`data` here are the FULLY-ASSEMBLED
 * blobs alef-ld itself already built - `code` includes this project's own
 * real machine code PLUS every PLT-style stub alef-ld generated for a
 * dynamically-imported function (`JMP [rip+disp32]` through its own
 * GOT slot - six.h's own note on why no lazy-binding trampoline/
 * resolver is needed at all, `DF_1_NOW` forces `ld.so` to resolve
 * every slot eagerly before `_start` even runs) and the hand-written
 * `_start` stub itself (entryoff points at it - NOT at `main`
 * directly: `_start` is what actually sets up argc/argv/envp and
 * calls the real `__libc_start_main`, itself just another dynamic
 * import, which is what finally calls this project's own `main` -
 * see alef-ld's own note for the exact, real crt1.o-derived sequence);
 * `data` includes this project's own real global data PLUS the
 * complete `.dynamic`-driven structure set alef-ld built (GOT, `.dynsym`,
 * `.dynstr`, a SysV `.hash`, `.rela.plt`, `.rela.dyn`, and the
 * `.dynamic` array itself, in that order - `dynoff`: the byte offset
 * within `data` where the `.dynamic` array itself starts, needed for
 * `PT_DYNAMIC`'s own `p_offset`/`p_vaddr`/`p_filesz` - everything
 * from `dynoff` to the end of `data` IS the `.dynamic` array, DT_NULL-
 * terminated).
 *
 * The `...syms` variant also describes these same bytes with section
 * headers for linkers, debuggers and inspection tools. `ld.so` itself
 * only reads PROGRAM headers plus whatever `PT_DYNAMIC` points at.
 * Six program headers, always (no `hasdata`
 * branch - a dynamic executable always has real data-segment content,
 * the `.dynamic` structures themselves, even for a program with no
 * real global variables of its own): `PT_INTERP` (points at `interp`,
 * a real, nul-terminated path string this function places itself,
 * right after the program headers - `elf64hdrsizedyn()`'s own note),
 * `PT_LOAD` R+E (headers + interp string + `code` - same simplicity
 * tradeoff elf64write() already documents accepting: real hardened
 * toolchains split this further for W^X reasons, this project
 * doesn't), `PT_LOAD` RW (`data`, page-aligned same as elf64write()'s
 * own second segment), `PT_DYNAMIC` (pointing at the exact `.dynamic`
 * array), `PT_GNU_RELRO` (the page-aligned dynamic blob after
 * relocations), and non-executable `PT_GNU_STACK`.
 */
/* hasrodata: extra PT_LOAD R when .rodata is present (7 phdrs vs 6). */
long elf64hdrsizedyn(char *interp, int hasrodata);

int elf64writedyn(char *path, unsigned char *code, long codelen, long entryoff,
	unsigned char *rodata, long rodatalen,
	unsigned char *data, long datalen, long dynoff, char *interp, int machine);

/*
 * One function symbol: `name`, its absolute virtual address (already
 * computed the same way `entry`/every `Dabs`/`ALEAPC` target already
 * is - `Elf64Base + hdrsz + <code-relative offset>`), and its size in
 * bytes. Purely for postmortem tools (gdb/nm/addr2line) - the kernel
 * and `ld.so` never read section headers (this project's own
 * elf64write()/elf64writedyn() note on why still applies to loading);
 * the `...syms` variants below append a real `.symtab`/`.strtab`/
 * `.shstrtab` + a minimal section-header table nobody but a debugger
 * ever looks at, letting `alef-ld`'s own linked output actually name
 * a crash instead of "n/a" - see this session's own note on why: a
 * real native-backend miscompilation investigation (vix, a genuine
 * third-party program) hit exactly this wall, unable to tell which
 * function a `SIGSEGV` even landed in.
 */
typedef struct {
	const char	*name;
	unsigned long	value;
	unsigned long	size;
} Elf64Sym;

/*
 * `dwarf...`/`dwarf...sz`: the four blobs dwarf_build() (objfmt/dwarf.h)
 * produces (.debug_info/.debug_abbrev/.debug_line/.debug_str, in that
 * order) - pass all four NULL/0 for a build with no DWARF data at all
 * (identical output to omitting them entirely; every existing caller
 * keeps working unchanged). Appended as four more sections in the
 * same trailer Elf64Sym's own note describes - 9 section headers
 * total (NULL, .text, .symtab, .strtab, .shstrtab, .debug_info,
 * .debug_abbrev, .debug_line, .debug_str) instead of 5 when present.
 */
int elf64writesyms(char *path, unsigned char *code, long codelen, long entryoff,
	unsigned char *rodata, long rodatalen,
	unsigned char *data, long datalen, long initsz, long bsslen,
	const Elf64Sym *syms, int nsyms,
	const unsigned char *dwarfinfo, long dwarfinfosz,
	const unsigned char *dwarfabbrev, long dwarfabbrevsz,
	const unsigned char *dwarfline, long dwarflinesz,
	const unsigned char *dwarfstr, long dwarfstrsz, int machine);

/* initsz: PROGBITS .data size; bsslen extends RW p_memsz past datalen (NOBITS). */
int elf64writedynsyms(char *path, unsigned char *code, long codelen, long entryoff,
	unsigned char *rodata, long rodatalen,
	unsigned char *data, long datalen, long initsz, long bsslen,
	long dynoff, char *interp,
	const Elf64Sym *syms, int nsyms,
	const unsigned char *dwarfinfo, long dwarfinfosz,
	const unsigned char *dwarfabbrev, long dwarfabbrevsz,
	const unsigned char *dwarfline, long dwarflinesz,
	const unsigned char *dwarfstr, long dwarfstrsz, int machine);

#endif
