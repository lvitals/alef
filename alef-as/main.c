/*
 * alef-as: a real, working (if deliberately v1-scoped) table-driven
 * assembler - see the shared pipeline design for the full picture.
 * Reads one .s file (parse.c's own small syntax - see parse.h),
 * matches every instruction against the target architecture's own
 * TabInstr[] (isa/tables/<arch>.tab, compiled by tab2c), encodes real
 * machine code (encode.c), and writes a relocatable object file via
 * obj6write() (objfmt/obj6.c - genuinely shared, architecture-neutral
 * object-format infrastructure; also used by alefc's -6 backend and
 * read back by alef-ld). Deliberately does NOT link against fmt/
 * elf64.c at all anymore, nor know anything about ELF, PT_LOAD, or a
 * load address (Elf64Base) - that used to be a real layering bug this
 * session's own earlier version had (alef-as writing a standalone
 * executable directly, doing part of alef-ld's job). Producing an
 * object and handing it to alef-ld is the actual as/ld split:
 *
 *   alef-as -march=x86_64 -o prog.o prog.s
 *   alef-ld -o prog prog.o
 *   ./prog
 *
 * The assembler accepts one input file. Both encoding styles are wired
 * into encode.c: x86-64's "bytes"
 * style (walk()) and RISC-V's "fields" style (walkfields()); dispatch is per-matched-record
 * (TabInstr.style), so a single .s only ever targets one -march at a
 * time (whatever TabInstr[] the chosen architecture's table exposes),
 * never a mix. A label is file-local unless explicitly `.globl`'d (real assembler
 * convention - see parse.h's own note on the small directive set:
 * `.data`/`.text`/`.globl`/`.byte`/`.ascii`). An undefined label
 * becomes a real relocation (`alef-ld` resolves it against another
 * object/archive, exactly the same way it already resolves one from
 * alefc -6 -o *.o) rather than a compile-time error. See
 * the corresponding component for how this was verified end to end.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "architectures.h"
#include "encode.h"
#include "parse.h"

static const TabArchitecture *
findarch(const char *name)
{
	int i;

	for (i = 0; i < TAB_NARCHITECTURES; i++)
		if (!strcmp(tab_architectures[i].name, name))
			return &tab_architectures[i];
	return NULL;
}

static void
usage(void)
{
	int i;

	fprintf(stderr, "usage: alef-as -march=<name> [-mcpu=<cpu>] -o <output.o> <input.s>\n");
	fprintf(stderr, "architectures:");
	for (i = 0; i < TAB_NARCHITECTURES; i++)
		fprintf(stderr, " %s", tab_architectures[i].name);
	fprintf(stderr, "\n");
	exit(2);
}

enum { MaxCode = 1 << 20, MaxData = 1 << 20, MaxSyms = 65536, MaxRelocs = 65536, MaxLines = 65536 };

int
main(int argc, char **argv)
{
	const char *march = NULL, *mcpu = NULL, *output = NULL, *input = NULL;
	const TabArchitecture *arch;
	static Stmt stmts[MaxStmts];
	static unsigned char code[MaxCode];
	static unsigned char data[MaxData];
	static unsigned char init[MaxData];
	static unsigned char fini[MaxData];
	static unsigned char rodata[MaxData];
	static Obj6Sym syms[MaxSyms];
	static Obj6Reloc relocs[MaxRelocs];
	static Obj6Line lines[MaxLines];
	static char srcfile[4096];
	int nstmts, nsyms, nrelocs, nlines;
	long codelen, datalen, bsslen, initlen, finilen, rodatalen;
	int i;

	for (i = 1; i < argc; i++) {
		if (!strncmp(argv[i], "-march=", 7))
			march = argv[i] + 7;
		/* the table's .CPU entries; no .tab declares ABI variants yet */
		else if (!strncmp(argv[i], "-mcpu=", 6))
			mcpu = argv[i] + 6;
		else if (!strncmp(argv[i], "-mabi=", 6))
			;
		else if (!strcmp(argv[i], "-o") && i + 1 < argc)
			output = argv[++i];
		/* a directory where .include looks for its files */
		else if (!strcmp(argv[i], "-I") && i + 1 < argc)
			as_include_dir(argv[++i]);
		else if (!strncmp(argv[i], "-I", 2))
			as_include_dir(argv[i] + 2);
		else if (argv[i][0] != '-' && !input)
			input = argv[i];
		else
			usage();
	}
	if (!march || !output || !input)
		usage();

	arch = findarch(march);
	if (!arch) {
		fprintf(stderr, "alef-as: unknown architecture '%s'\n", march);
		usage();
	}
	if (mcpu) {
		for (i = 0; i < arch->ncpus; i++)
			if (!strcmp(arch->cpus[i].name, mcpu))
				break;
		if (i == arch->ncpus) {
			fprintf(stderr, "alef-as: unknown cpu '%s' for %s; available:", mcpu, march);
			for (i = 0; i < arch->ncpus; i++)
				fprintf(stderr, " %s", arch->cpus[i].name);
			fprintf(stderr, "%s\n", arch->ncpus ? "" : " (none)");
			return 2;
		}
		as_setcpu(&arch->cpus[i]);
	}
	as_setparsearch(arch->name);
	nstmts = as_parse_file(input, arch->regs, arch->nregs, stmts, MaxStmts,
		srcfile, sizeof srcfile);
	codelen = as_encode(stmts, nstmts, arch, code, MaxCode, data, MaxData, &datalen, &bsslen,
		init, MaxData, &initlen, fini, MaxData, &finilen, rodata, MaxData, &rodatalen,
		syms, MaxSyms, &nsyms, relocs, MaxRelocs, &nrelocs,
		lines, MaxLines, &nlines);

	/* .bss is laid out from offset 0, so its largest .align is the
	 * boundary the linker must start it on (obj6.h: obj6bssalign). */
	for (i = 0; i < nstmts; i++)
		if (stmts[i].kind == STMT_ALIGN && stmts[i].section == Obj6Bss &&
		    stmts[i].amount > obj6bssalign)
			obj6bssalign = stmts[i].amount;

	/* `srcfile[0] == 0` (no `.file` directive in the input - z80's own
	 * backend, or any hand-written .s) means exactly what a NULL
	 * filename already means to obj6write()/builddwarfcus(): no debug
	 * data, not an empty compile unit - same protocol -g0 established
	 * at the alef-cc/obj6write() boundary (globl.h's own `debuginfo`
	 * note). */
	if (obj6write((char *)output, code, codelen, data, datalen, bsslen,
		rodata, rodatalen, init, initlen, fini, finilen, syms, nsyms, relocs, nrelocs,
		srcfile[0] ? srcfile : NULL, lines, nlines) != 0) {
		fprintf(stderr, "alef-as: failed writing '%s'\n", output);
		return 1;
	}
	return 0;
}
