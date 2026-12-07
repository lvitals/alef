/*
 * `IsaTarget` is the loaded ISA description of one architecture:
 * `TabArchInfo`/`TabReg`/`TabAbiList` (what a .tab declares) for the
 * `march` a resolved compilation Target names (target/target.h, which
 * owns Arch/ABI/Platform resolution; this layer knows only the ISA).
 * Backends consult it for register, ABI-list and encoding decisions. `target_load()` is the ONLY function that ever
 * needs isa/build/architectures.h (the generated `tab_architectures[]`
 * table) - callers only ever see this header, never that one, so
 * `native.c` doesn't need `-I$(ISABUILDDIR)` at all, only `-Iisa`
 * (this file + tab_runtime.h, both hand-written, no generated-vs-
 * runtime skew possible - same reasoning tab_runtime.h's own header
 * already gives).
 */
#ifndef ALEF_ISA_TARGET_H
#define ALEF_ISA_TARGET_H

#include <stddef.h>
#include "tab_runtime.h"

typedef struct {
	const char		*name;
	const TabArchInfo	*info;
	const TabReg		*regs;
	int			nregs;
	const TabAbiList	*abilists;
	int			nabilists;
	const TabArchitecture	*arch;	/* full table, for the assembler library */
} IsaTarget;

/*
 * Resolves `march` (e.g. "x86_64", "riscv64" - same spelling every
 * -march=/TabArchitecture.name already uses) against the compiled-in
 * architecture table. Returns NULL if `march` names no known
 * architecture - the caller's own `march` string ultimately traces
 * back to a real user-facing flag (alefc/main.c's TargetSpec),
 * so an unrecognized name is a normal, recoverable condition, not an
 * internal error (unlike target_abi_reg()'s own fatal() below, where
 * every argument is compiler-internal, never user-supplied).
 */
const IsaTarget *target_load(const char *march);

/*
 * Looks up ABI list `name` (e.g. "CALL_INT", "SYSCALL", "RET_INT" -
 * a real isa/tables/ .tab file's own .ABI names) and returns register
 * `idx`'s
 * OWN value from that list - a real TabReg[] index (`TabAbiList.regs`'s
 * own documented meaning, fmt/tab_runtime.h), which for every 64-bit
 * GPR this project's .tab files declare is numerically IDENTICAL to
 * that register's real x86-64 ModRM/REX encoding number (0=RAX,
 * 1=RCX, ..., 7=RDI, 8=R8, ...) - not a coincidence of THIS codebase's
 * own declaration order, but the actual, real ISA encoding both
 * `six.h`'s own `Rax..R15` enum (alef-cc/amd64/six.h) and
 * `x86_64.tab`'s own `.REG ... enc` fields independently describe.
 * That's what makes it safe for `native.c` to use this return value
 * directly as a `six.h` register operand with zero translation layer -
 * verified against `x86_64.tab` by inspection (isa/tables/x86_64.tab's
 * own `.REG rax GPR 0 8`../`.REG rdi GPR 7 8`/`.REG r8 GPR 8 8`, in
 * declaration order 0-15, exactly `Rax..R15`'s own enum order) rather
 * than assumed - a real invariant, not a guess, but a real one that
 * breaks silently if either side's declaration order/enc value is
 * ever changed without updating the other, so this note exists to
 * flag it for whoever touches either file next.
 *
 * fatal()s (native.c's own diagnostic convention) if `name` is
 * undeclared or `idx` is out of range for it - both are real
 * compiler-internal-error conditions (a real .tab always declares
 * whatever ABI list native.c's own generic code asks for by a fixed,
 * hardcoded name), never a user-facing situation to recover from.
 */
int target_abi_reg(const IsaTarget *t, const char *name, int idx);

/* Same lookup, without the index - `TabAbiList.nregs` for `name`,
 * needed wherever native.c has to know an ABI list's OWN length (e.g.
 * "are there 6 or fewer integer args, or does the 7th spill to the
 * stack") rather than just index into it. Same fatal()-on-unknown-name
 * convention as target_abi_reg(). */
int target_abi_nreg(const IsaTarget *t, const char *name);

/*
 * The table's .CPU entry called `name`, or its default one when name is
 * NULL; NULL when there is no such cpu (or the table declares none).
 */
const TabCpu *target_cpu(const IsaTarget *t, const char *name);
/* Space-separated .CPU names, for diagnostics; "" when none. */
const char *target_cpu_names(const IsaTarget *t);

/* Bytes required by target_asm_name(), including the terminator.  The
 * `.alefsym.` namespace is reserved for this mapping; an input already in
 * it is rejected with size 0 so a synthetic IR name cannot alias an escaped
 * source identifier. */
size_t target_asm_name_size(const IsaTarget *t, const char *name);
/* Map a logical symbol to spelling that cannot be parsed as one of this
 * target's registers. `out` may alias neither `name` nor the target tables. */
int target_asm_name(const IsaTarget *t, const char *name, char *out, size_t n);
/* Cached form for emitters that need a stable spelling through the current
 * compilation unit. Returns NULL for invalid/reserved names or allocation
 * failure. */
char *target_asm_name_cached(const IsaTarget *t, const char *name);
/* End that lifetime and release cached spellings for `t` (NULL: all). */
void target_asm_name_cache_clear(const IsaTarget *t);

#endif
