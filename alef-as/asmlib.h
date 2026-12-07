/*
 * The assembler as a library (asmlib.c): assembles the text of ONE block
 * - what a GNU inline-asm statement expands to - with the target's
 * isa/tables encoder. Deliberately self-contained (no parse.h/encode.h)
 * so the compiler can include it without pulling the assembler's own
 * Stmt/Operand names in.
 */
#ifndef ALEF_AS_ASMLIB_H
#define ALEF_AS_ASMLIB_H

#include "tab_runtime.h"
#include "../objfmt/obj6.h"

/* Returns the number of code bytes written to `code`; `name` is only used
 * in diagnostics. Same syms/relocs outputs as as_encode(). */
long as_assemble_text(const TabArchitecture *arch, const char *name, const char *text,
	unsigned char *code, long codecap,
	Obj6Sym *syms, int maxsyms, int *nsyms,
	Obj6Reloc *relocs, int maxrelocs, int *nrelocs);

#endif
