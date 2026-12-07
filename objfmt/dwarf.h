/*
 * A minimal, real DWARF4 line-number generator - NOT full debug info
 * (no variable locations, no type encoding, no lexical scoping): just
 * enough for `gdb break file.c:123`, `addr2line`, and a real `file.c:
 * 123` in every backtrace frame instead of a bare hex address or
 * (with objfmt/elf64.h's own .symtab addition) a function name with no
 * line. Scoped this way deliberately - this session's own real
 * motivation (see  and this session's own history) was a vix
 * miscompilation investigation blocked on "which function" (solved by
 * elf64.h's own Elf64Sym), then stuck again on "which LINE of that
 * function" - full variable/type DWARF is a much larger, separate
 * undertaking this doesn't attempt.
 *
 * One DwarfCU (compilation unit) per real source FILE (matching how
 * alefc -6 already compiles one .c file at a time) - `funcs[]`' own
 * `lines[]` are (address, source line) pairs, one per statement
 * (native.c's own gen_stmt() granularity - not per-expression), PC-
 * sorted ascending within each function. Every address here is
 * already the FINAL, absolute virtual address (same as
 * objfmt/elf64.h's own Elf64Sym.value) - alef-ld resolves these the
 * identical way it already resolves Obj6Sym addresses before calling
 * into this.
 */
#ifndef ALEF_FMT_DWARF_H
#define ALEF_FMT_DWARF_H

typedef struct {
	unsigned long	pc;
	int		line;
} DwarfLine;

typedef struct {
	const char		*name;
	unsigned long		lowpc;
	unsigned long		highpc;	/* one past the last byte */
	const DwarfLine		*lines;
	int			nlines;
} DwarfFunc;

typedef struct {
	const char		*filename;	/* just the basename - DW_AT_name */
	const char		*compdir;	/* DW_AT_comp_dir */
	const DwarfFunc		*funcs;
	int			nfuncs;
} DwarfCU;

/*
 * Builds the four sections (.debug_info, .debug_abbrev, .debug_line,
 * .debug_str) covering every DwarfCU in `cus[0..ncu)`, with addresses of
 * `addrsize` bytes (8: ELF64, 4: an ELF32 such as the Z80 family's) - one real
 * DW_TAG_compile_unit + one line-number program per CU, concatenated
 * (exactly how a real linker merges per-object-file debug info -
 * alef-ld already merges Obj6Sym/Obj6Reloc the analogous way).
 * Returns 0 on success (each `*...out`/`*...sz` malloc'd, caller
 * frees) or -1 on allocation failure. `dwarf_free()` frees all four
 * in one call.
 */
int dwarf_build(const DwarfCU *cus, int ncu, int addrsize,
	unsigned char **infoout, long *infosz,
	unsigned char **abbrevout, long *abbrevsz,
	unsigned char **lineout, long *linesz,
	unsigned char **strout, long *strsz);

void dwarf_free(unsigned char *info, unsigned char *abbrev,
	unsigned char *line, unsigned char *str);

#endif
