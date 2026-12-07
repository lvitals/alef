/* A bare string literal used as a plain expression VALUE inside a
 * function body (`p = "bb";`, assigning it to a LOCAL variable) -
 * NOT a global initializer (`six_global()`'s own `strinit()`/
 * `globalinitval()`, the only two existing callers of `stringaddr()`,
 * never run for this at all).
 *
 * Found testing `param_empty_array.l`'s own fix (empty-bracket array
 * parameters): a genuine, separate, pre-existing bug, confirmed
 * unrelated by reproducing it identically against the compiler BEFORE
 * that fix, and with no function parameter involved at all.
 *
 * `gen_expr()`'s own `OADDR` case (native.c) - real C's array-to-
 * pointer decay wraps a string literal's own synthesized `ONAME`
 * (decl.c's strnode()) in exactly this shape - fell into the GENERIC
 * "named global's address" branch (`globaladdr()`), same as any
 * ordinary `int`/pointer global. `globaladdr()` reserves a
 * correctly-SIZED slot (by symbol, the same `globals[]` table
 * `stringaddr()` itself uses) but has no actual BYTES to give it - an
 * ordinary global gets its real value from its own SEPARATE
 * `six_global()` call, but a string literal used this way has no such
 * call at all. Confirmed by reading the compiled ELF's own data
 * segment bytes directly: the slot's ADDRESS came back right, but
 * every byte in it stayed zero - `p[0]` silently read back `0`
 * instead of `'b'`, no diagnostic at all.
 *
 * Fixed by checking `findstring(n->left->sym)` FIRST (the same lookup
 * `strinit()` already uses) and using `stringaddr()` instead whenever
 * it matches - the same idea as `globaladdr()`, just passing the real
 * bytes through to `globaloff()` right away, like every OTHER
 * `stringaddr()` call site already does.
 *
 * Expected: p[0] reads the string literal's own real first byte,
 * 'b' (98). */
extern void exit(int);

void main(void)
{
	char *p;
	char c;

	p = "bb";
	c = p[0];
	exit(c);
}
