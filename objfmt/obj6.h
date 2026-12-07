/*
 * This project's own file - no Plan9-Archive/alef equivalent (see
 * elf64.h's own note on why: the original never wrote its own final
 * executable at all, so it never needed an INTERMEDIATE one either).
 *
 * A relocatable object file for exactly one alefc -6 compilation unit
 * - the on-disk form of everything native.c accumulates while
 * compiling one .c file (its code, its data, every symbol it DEFINES,
 * every fixup it couldn't finish because the target lives in some
 * OTHER file - objfmt/reloc.h's own Reloc, which six.h now also includes). link.c reads N of these, merges
 * their code/data into one image, resolves every symbol by name
 * across all of them, patches every relocation, and hands the result
 * to elf64write() - the exact same real ELF64 writer a single-file
 * `-6` compile already uses today, unchanged.
 *
 * Deliberately its OWN simple format, not a real ELF ET_REL (section
 * headers, a real .symtab/.strtab/.rela.text - all of which exist to
 * let THIRD-PARTY tools like readelf/objdump/real ld interoperate).
 * Nothing outside this project's own toolchain ever needs to read an
 * alefc .o - link.c is its only real consumer - so a format exactly
 * as complicated as THIS project's own needs, matching the current implementation's
 * own citation of 8a/8l (their own Plan 9 object format, not ELF
 * ET_REL, is what 8l reads - real ELF only ever comes out the OTHER
 * end), is the honest choice, not a shortcut.
 *
 * Byte layout is written/read by hand (put32/get32 etc. - see
 * obj6.c), same reasoning as elf64.c's own note on why: a stable
 * on-disk format of this project's OWN devising has no "real" format
 * to match in the first place, and hand-rolling it keeps this file
 * dependency-free the same way elf64.c already is.
 */
#ifndef ALEF_OBJ6_H
#define ALEF_OBJ6_H

#include "reloc.h"

enum
{
	Obj6NameMax	= 64,	/* real Sym names in this codebase are always far shorter */
	Obj6Code	= 0,
	Obj6Data	= 1,
	Obj6Bss		= 2,
	Obj6Init	= 3,
	Obj6Fini	= 4,
	Obj6Rodata	= 5,	/* read-only PROGBITS (string literals, safe const) */
	Obj6Tdata	= 6,	/* thread-local, initialized (__thread int x = 1) */
	Obj6Tbss	= 7,	/* thread-local, zero */
};

/*
 * Thread-local sections ride beside the obj6write()/obj6read() argument
 * lists: a writer sets these before obj6write() (all zero: no TLS, and
 * the file is the same version-4 object as before); obj6read() sets
 * them for each file it reads (version 5 carries them). A symbol in
 * Obj6Tdata/Obj6Tbss has its offset within that section; a relocation
 * against one is RelTpoff32 (objfmt/reloc.h).
 */
extern unsigned char	*obj6tdata;
extern long		obj6tdatalen, obj6tbsslen;

/*
 * The code model a file was compiled with (alef-cc -f pic|PIC|pie|PIE),
 * same side-channel convention as obj6tdata: set before obj6write()
 * (0 keeps the file a version 4/5 object, byte-identical to before);
 * obj6read() sets it for each file read (version 6 carries it; older
 * versions read as Obj6Nopic). A PIE/.so link refuses Obj6Nopic input.
 */
enum { Obj6Nopic, Obj6Pic, Obj6Pie };
extern int		obj6picmode;

/*
 * The alignment the file's .bss needs from its start (the largest
 * `.align` alef-as saw there): the file lays its .bss out from offset 0,
 * so the linker must place it on that boundary. Same side channel: set
 * before obj6write() (0 or 1 keeps the older version); obj6read() sets
 * it per file (version 8 carries it; older versions read as 0).
 */
extern long		obj6bssalign;

/*
 * One symbol this object file DEFINES (has real bytes for, somewhere
 * in its own code[]/data[]/rodata[]) - native.c's funcs[] (defined==1 entries
 * only - see its own note on why an undefined one never reaches here)
 * and globals[] (see six_object()'s own note on class/`global`).
 * `global`: 1 if another object file is allowed to reference this by
 * name (C's ordinary, non-`static` linkage) - link.c only ever
 * resolves a Reloc against a `global` symbol, matching real linkage
 * rules (a `static` symbol was already fully resolved within its own
 * file at encode time, never needing a cross-file relocation in the
 * first place - see native.c's own class-based Dabs/Dlabel handling).
 */
typedef struct Obj6Sym Obj6Sym;
struct Obj6Sym
{
	char	name[Obj6NameMax];
	int	section;	/* Obj6Code, Obj6Data, Obj6Bss, Obj6Init, Obj6Fini, or Obj6Rodata */
	int	global;
	int	weak;		/* 1: a weak definition - any strong definition of
				 * the same name in another object wins (GNU
				 * `weak`/`weak_alias`); stored in the record's
				 * own padding byte, 0 = strong, so older
				 * objects read back unchanged */
	long	size;		/* bytes, 0 when unknown (version 7; older objects
				 * read back 0) */
	int	visibility;	/* Obj6Default/Hidden/Protected (-fvisibility=);
				 * the record's second padding byte, so objects
				 * written before it existed read back as
				 * Obj6Default */
	long	offset;		/* within that section */
};

enum { Obj6Default, Obj6Hidden, Obj6Protected };

/*
 * One fixup this object file could NOT finish on its own - reloc.h's
 * own Reloc (also included by six.h - see its own note), unchanged in meaning (type: RelAbs32/RelPC32, same
 * values), just given a section (Obj6Code/Obj6Data/Obj6Init/Obj6Fini/
 * Obj6Rodata: which byte buffer `offset` is measured into; Obj6Bss cannot
 * contain relocations - six_encode() only ever fills in CODE
 * relocs today, but six_global()'s own future aggregate-initializer
 * work will need DATA ones too, so this format already carries the
 * distinction rather than assuming code).
 *
 * `addend`: a constant added to `name`'s own resolved address once
 * link.c finally knows it - vix/'s own real, unmodified trigger
 * (vix-modes.c's own self-referencing static table, `Mode vix_modes[]
 * = { ..., .parent = &vix_modes[VIX_MODE_VISUAL], ... };` - the
 * ADDRESS OF AN ELEMENT within a global array, not the whole array's
 * own address). 0 for every OTHER real reloc this file already
 * needed (a plain named global's or function's own address, offset
 * 0) - real ELF's own `Elf64_Rela.r_addend` is the identical idea,
 * this format's own equivalent.
 */
typedef struct Obj6Reloc Obj6Reloc;
struct Obj6Reloc
{
	char	name[Obj6NameMax];
	int	section;
	int	type;
	long	offset;
	long	addend;
};

/*
 * One (code offset, source line) pair - objfmt/dwarf.h's own DWARF line-
 * number info, in transit: native.c's own recordline() (amd64/
 * native.c) records these against a LABEL, translated to a real
 * offset the same way every other label already is (labeloff[],
 * six_object()'s own pattern) before landing here. `filename` (this
 * object file's own real source file, e.g. "main.c") is what a
 * DwarfCU built from these needs for DW_AT_name/the line table's own
 * file_names entry - link.c merges every input file's own `lines[]`
 * (translating `offset` by that file's own final codebase, exactly
 * like it already does for Obj6Sym.offset) into one DwarfCU per
 * source file.
 */
typedef struct Obj6Line Obj6Line;
struct Obj6Line
{
	long	offset;
	int	srcline;
};

enum { Obj6FileNameMax = 256 };

/*
 * Writes `path` as one object file: code[0..codelen), data[0..datalen),
 * rodata[0..rodatalen), init[0..initlen), fini[0..finilen), and bsslen
 * bytes of memory-only zero storage (no payload). Any payload section
 * may be empty. The symbol/relocation tables native.c accumulated while
 * compiling this file, and (also optional - pass nil/nil/0 for none,
 * e.g. alef-as's own not-yet-DWARF-aware caller) `filename`/`lines`/
 * `nlines` (this file's own DWARF line data, see Obj6Line's own note).
 * Returns 0 on success, -1 on any I/O failure (errno set).
 */
int obj6write(char *path, unsigned char *code, long codelen,
	unsigned char *data, long datalen, long bsslen,
	unsigned char *rodata, long rodatalen,
	unsigned char *init, long initlen, unsigned char *fini, long finilen,
	Obj6Sym *syms, int nsyms, Obj6Reloc *relocs, int nrelocs,
	char *filename, Obj6Line *lines, int nlines);

/*
 * Reads an object file obj6write() produced back in - link.c's own
 * input half. On success, returns 0 and sets every out-param below
 * (code, codelen, data, datalen, bsslen, rodata, rodatalen, init,
 * initlen, fini, finilen, syms, nsyms, relocs, nrelocs, filename,
 * lines, nlines); code/data/rodata/init/fini/syms/relocs/filename/lines
 * are malloc'd buffers the caller owns (free() when done) - `filename`
 * is always a real, nul-terminated malloc'd string, "" (not nil) when
 * the writer passed none. Returns -1 on any I/O failure or
 * malformed-file condition (bad magic, truncated - never trusts a
 * partially-read file's own header-declared counts without also
 * checking the file was actually long enough to back them).
 * Version 1–3 objects read as rodatalen=0.
 */
int obj6read(char *path, unsigned char **code, long *codelen,
	unsigned char **data, long *datalen, long *bsslen,
	unsigned char **rodata, long *rodatalen,
	unsigned char **init, long *initlen, unsigned char **fini, long *finilen,
	Obj6Sym **syms, int *nsyms, Obj6Reloc **relocs, int *nrelocs,
	char **filename, Obj6Line **lines, int *nlines);

#endif
