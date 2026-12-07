/* A va_list embedded as a STRUCT FIELD (Plan9-style `Fmt { ...
 * va_list args; }`, include/compat/fmt.h's own real shape - alef-cc/
 * main.c's own real trigger, self-hosting this project's own compiler
 * through itself, Makefile.alef: VBconv()'s `va_arg(f->args, int)`) -
 * two real, confirmed bugs stacked here, both now fixed:
 *
 * 1. system <stdarg.h>'s own `va_list` aggr used to be `{ byte
 *    b[24]; }` - byte-aligned (1), not the real ABI's own 8-byte
 *    alignment (its internal fields include two pointers) - a struct
 *    placing a va_list field right after a narrower one got no
 *    padding at all, landing the va_list 4 bytes short of where
 *    OVASTART/OVAARG's own hand-written machine code (fixed 0/4/8/16
 *    byte offsets within whatever address they're given) needed it.
 *    `lint b[3]` (same 24-byte size, correct 8-byte alignment) fixes
 *    the byte count this project's own type checker computes.
 *
 * 2. gen_expr()'s own OIND case always did a real dereference through
 *    whatever address it was given - correct for `*p` in general, but
 *    wrong specifically when the POINTEE is va_list-typed
 *    (isvalisttype()'s own by-tag-name check, since this project's own
 *    va_list is a tagged STRUCT, not literally a TARRAY the way real
 *    gcc/clang's ABI type is): a struct-member read like `f.args`
 *    lowers to a real OIND over the member's own already-correct
 *    computed address, and OVASTART/OVAARG need exactly THAT address,
 *    not one more level of indirection through it (which would read
 *    raw va_list payload bytes and misuse them as a pointer).
 *
 * Expected: exit(60) - 10+20+30, va_start/va_arg both operating on a
 * va_list living inside a struct, read back correctly. */
#include <stdarg.h>
extern void exit(int);

typedef struct Fmt {
	int nfmt;
	va_list args;
} Fmt;

int caller(int dummy, ...)
{
	Fmt f;
	int a, b, c;

	va_start(f.args, dummy);
	a = va_arg(f.args, int);
	b = va_arg(f.args, int);
	c = va_arg(f.args, int);
	va_end(f.args);
	return a + b + c;
}

void main(void)
{
	int r;

	r = caller(0, 10, 20, 30);
	exit(r);
}
