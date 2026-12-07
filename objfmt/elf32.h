/*
 * An ELF32 file for a debugger beside a raw image (alef-ld --debug=): the
 * image's code at its run-time addresses, its symbols and the DWARF line
 * tables (objfmt/dwarf.h, with 4-byte addresses). Nothing in it is loaded or
 * run - the raw image is the program; gdb reads this one for `break
 * file.c:N`, function names and the lines of a backtrace. Byte layout
 * written by hand, little-endian, as elf64.c's.
 */
#ifndef ALEF_ELF32_H
#define ALEF_ELF32_H

enum
{
	Elf32EmZ80	= 220,	/* EM_Z80 */
	/* the Z80 family's e_flags: the processor */
	Elf32Z80	= 0x01,
	Elf32Z180	= 0x02,
	Elf32R800	= 0x03,
	Elf32Ez80	= 0x04
};

/* A section: code at its address (alloc), or a debugging one (not) */
typedef struct
{
	const char		*name;
	unsigned long		addr;
	const unsigned char	*data;
	long			size;
	int			alloc;
} Elf32Section;

/* A symbol: in one of the sections (its index in them), or absolute (-1:
 * the data's, which the file has no section for) */
typedef struct
{
	const char		*name;
	unsigned long		value;
	unsigned long		size;
	int			section;
	int			func;
	int			global;
} Elf32Symbol;

/*
 * Writes path: an ET_EXEC for machine/flags with entry, secs[0..nsecs)
 * and syms[0..nsyms). Returns 0, or -1 on an I/O failure (errno set).
 */
int elf32write(const char *path, int machine, unsigned long flags, unsigned long entry,
	const Elf32Section *secs, int nsecs, const Elf32Symbol *syms, int nsyms);

#endif
