/*
 * alef-as's encoder: matches a parsed Stmt (parse.h) against the
 * target TabArchitecture's own TabInstr[] (isa/tab_runtime.h, compiled
 * from a .tab file by tab2c) and emits real machine code. Two engines,
 * dispatched per matched record by TabInstr.style (the table-format contract's
 * own "two encoding styles"): x86-64's "bytes" style (walk()) and
 * RISC-V's fixed-width "fields" style (walkfields()). The token/field
 * grammar for what each shape means - this file is the "hand-written
 * engine" that grammar's own doc says has to exist independent of
 * tab2c (the S/B/J immediate bit-shuffle in particular: real, fixed,
 * spec-defined per RISC-V format, deliberately NOT table data).
 *
 * REX/ModRM bit arithmetic (walk()) follows the exact same rules
 * alef-cc/amd64/asm6.c's own rex()/modrm() already implement (real
 * x86-64 ISA semantics, defined by Intel/AMD, not a choice either file
 * makes) - written independently here, not shared code, since alef-as
 * is deliberately decoupled from alef-cc (the shared pipeline design).
 *
 * Two-pass, same shape as six_encode()'s own documented scheme
 * (six.h): pass 1 matches every instruction and computes its length
 * (fixed once a TabInstr record is chosen - bytes-style records have
 * no variable-length "short vs near" choice, and fields-style records
 * are always exactly one .FORMAT's fixed width), resolving every
 * label's offset along the way; pass 2 re-emits with every cb/cd
 * token's (bytes) or label-bound field's (fields) real, now-known
 * relative displacement.
 */
#ifndef ALEF_AS_ENCODE_H
#define ALEF_AS_ENCODE_H

#include "parse.h"
#include "tab_runtime.h"
#include "../objfmt/obj6.h"

/*
 * Encodes `stmts[0..nstmts)` for `arch` into the caller-supplied code,
 * data, init-array, and fini-array buffers. `.bss` advances its
 * memory-only size without writing payload. Each Stmt's `section`, set
 * by parse.c, selects the destination. Returns the number of CODE bytes
 * written; the other section sizes are returned through out-parameters,
 * mirroring `obj6write()`.
 *
 * Every label DEFINED in this file becomes an `Obj6Sym` (`syms`,
 * caller-supplied `maxsyms` capacity, count in `*nsyms`) - `.globl
 * name` marks one exported; a label never `.globl`'d is file-local
 * (`Obj6Sym.global == 0`), real assembler convention (v1 used to make
 * every label global unconditionally - see the corresponding component's own History).
 * `.globl` on a name never defined in this file is diagnosed (nothing
 * to export).
 *
 * Every label a `cb`/`cd` token references but this file never
 * defines becomes an `Obj6Reloc` (`relocs`/`maxrelocs`/`*nrelocs`,
 * type `RelPC32` - every `TOK_REL` token is pc-relative by
 * construction, so no per-table reloc-type lookup is needed here)
 * instead of the compile-time error an unresolved label used to be -
 * that's the actual point of this session's switch to object-file
 * output: an external reference is now `alef-ld`'s job to resolve,
 * not a reason for `alef-as` to refuse. A label used as an `imm64`
 * operand (loading its own ADDRESS, not a literal) ALWAYS becomes an
 * `Obj6Reloc` too (`RelAbs32`/`RelAbs64`, per the token's own size) -
 * unlike `cb`/`cd`, this is true even when the symbol IS defined in
 * this same file, since an absolute address is never known until
 * `alef-ld` places sections, not just when the symbol lives elsewhere.
 *
 * Exits the process via a diagnostic on any unmatched instruction,
 * undersized buffer, `.globl` of an undefined name, or more STMT_LOC
 * directives than `maxlines` holds - same "never partial/silent"
 * convention as parse.c/tab2c, and the same reason `nsyms`/`nrelocs`
 * are never silently capped at `maxsyms`/`maxrelocs` above either: a
 * quietly truncated line table is a WRONG one (later lines reported
 * against the last offset that fit, or missing DWARF for the tail of
 * a large file), never a merely incomplete one - exactly the kind of
 * bug real `-g` users would never notice until a debugger already
 * showed them the wrong source line.
 *
 * `lines`/`maxlines`/`nlines`: each STMT_LOC (parse.h's own note has
 * the DWARF story) becomes one Obj6Line here, `offset` set to the
 * CODE offset of whatever comes right after it - safe to record
 * during pass 1 already (not just pass 2, once labels are resolved):
 * unlike a real relaxing assembler, every TabInstr match here has a
 * single FIXED length (encode.h's own header note - "bytes" records
 * have no short/near choice, "fields" records are always exactly one
 * .FORMAT's width), so pass 1's `codeoff` at any point is already
 * final, never provisional. Pass NULL/0/NULL to skip collecting them
 * entirely (the GNU inline-asm caller below has no compile-unit of
 * its own to attribute lines to) - `maxlines` is then never consulted.
 */
/* Accept only `cpu`'s instruction classes from now on (NULL: all of them). */
void as_setcpu(const TabCpu *cpu);

long as_encode(Stmt *stmts, int nstmts, const TabArchitecture *arch,
	unsigned char *codebuf, long codecap,
	unsigned char *databuf, long datacap, long *datalen, long *bsslen,
	unsigned char *initbuf, long initcap, long *initlen,
	unsigned char *finibuf, long finicap, long *finilen,
	unsigned char *rodatabuf, long rodatacap, long *rodatalen,
	Obj6Sym *syms, int maxsyms, int *nsyms,
	Obj6Reloc *relocs, int maxrelocs, int *nrelocs,
	Obj6Line *lines, int maxlines, int *nlines);

#endif
