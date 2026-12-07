/* `typedef unsigned short u_short, ushort;` - real C's multi-name
 * `typedef` (musl's own real <sys/types.h>: `u_short`/`ushort`,
 * `u_int`/`uint`, `u_long`/`ulong`). `decl`'s own `Tnewtype ztname
 * vardecl zargs ';'` rule used to accept only ONE declarator, no
 * comma list at all - confirmed with the simplest possible repro,
 * `typedef int a, b;`, failing identically even with a plain single-
 * keyword base type. Fixed with a new `typedeflist` nonterminal
 * (`parl.y`) and a dedicated `curtypedef` global (`globl.h`'s own
 * note) carrying the shared base type across the whole list, mirror
 * of `curdecltype`'s own existing role for ordinary declarations.
 *
 * `uint` (this file's own second name below) is ALSO Alef's own
 * native fused type keyword (`Tuint`) - the exact real-world
 * collision `typedef unsigned u_int, uint;` hits. Fixed separately,
 * in `lex.c`'s own pre-existing type-keyword lookahead block (the
 * SAME one `check`'s own fix already lives in): a fused keyword
 * immediately followed by `,`/`;` is unambiguously being used as a
 * plain declarator name, one-shot reclassified to `Tid`. A first,
 * standalone version of this fix (its own separate peek, not
 * integrated into that shared block) caused a REAL regression this
 * same file's own fix session found via `make test`
 * (`libalef/std/rand.l`'s real `intern uint rng_vec[LEN];` - lost its own
 * declarator name entirely, `pushtok[0]` clobbered by two independent
 * `nextraw()` calls racing over the same buffer slot) - `lex.c`'s own
 * note on the final fix has the full story.
 *
 * Expected: 7 - both typedef'd names, and the fused-keyword one used
 * as an ordinary declarator afterward, all work correctly together. */
typedef unsigned short u_short, ushort;
typedef unsigned u_int, uint;

extern void exit(int);

void main(void)
{
	u_short a;
	ushort b;
	u_int c;
	uint rng_vec;

	a = 3;
	b = 4;
	c = 0;
	rng_vec = 0;
	exit(a + b);
}
