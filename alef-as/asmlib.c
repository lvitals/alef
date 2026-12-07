/*
 * The assembler as a library: alef-cc's GNU inline-asm lowering
 * (alef-cc/backend/<arch>/native.c) substitutes operands into the asm
 * template and hands the resulting text here, so the bytes come from the
 * very same isa/tables encoder alef-as uses for whole .s files - one
 * instruction table per architecture, no second, hand-written encoder
 * for asm text. Everything is file-local to one call: the text is
 * parsed, encoded and returned as position-independent bytes plus the
 * relocations for any symbol the block references but does not define.
 */
#include <stdio.h>

#include "parse.h"
#include "encode.h"
#include "asmlib.h"

enum { LibMaxStmts = 512, LibMaxData = 4096 };

long
as_assemble_text(const TabArchitecture *arch, const char *name, const char *text,
	unsigned char *code, long codecap,
	Obj6Sym *syms, int maxsyms, int *nsyms,
	Obj6Reloc *relocs, int maxrelocs, int *nrelocs)
{
	static Stmt stmts[LibMaxStmts];
	static unsigned char data[LibMaxData];
	static unsigned char init[1], fini[1], rodata[1];
	long datalen, bsslen, initlen, finilen, rodatalen;
	int n;

	n = as_parse_text(name, text, arch->regs, arch->nregs, stmts, LibMaxStmts, NULL, 0);
	return as_encode(stmts, n, arch, code, codecap, data, LibMaxData, &datalen, &bsslen,
		init, 0, &initlen, fini, 0, &finilen, rodata, 0, &rodatalen,
		syms, maxsyms, nsyms, relocs, maxrelocs, nrelocs, NULL, 0, NULL);
}
