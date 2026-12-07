/* A LOCAL array-of-anonymous-struct declaration given a real C99
 * short-brace initializer (`{0}` - real ISO C 6.7.9p21, fewer
 * elements than the aggregate needs implicitly zero-fills the rest).
 * Two real, distinct bugs found and fixed together to get here, both
 * self-hosting this project's own compiler through itself compiling
 * vix/main.c's own real, unmodified `ka_selections_rotate()`:
 *
 *  1. `struct {...} rotations[1] = {0};` itself failed to compile at
 *     all ("incompatible types: AGGR (...) = INT") - `curdecltype`
 *     (globl.h's own note) was never set by THIS local declaration
 *     rule (`nlstmnt`'s own `sclass typespec vardecllist ';'`, parl.y
 *     - only its two siblings were), so the compiler never seeded the
 *     `{0}` initializer's own type before recursing into it.
 *
 *  2. Once that compiled, `rotations[0]`'s OWN trailing struct
 *     members (`count`, `capacity` - anything past the first) came
 *     back as whatever garbage already sat on the stack, not the 0
 *     real C guarantees - `expandinit()`'s (decl.c) struct/union
 *     branch only ever built an assignment for each EXPLICIT element,
 *     with no equivalent to the array branch's own trailing zero-fill
 *     loop.
 *
 * `poison()` deliberately fills this stack region with non-zero bytes
 * first so an uninitialised trailing member would almost certainly
 * NOT read back as 0 by accident.
 *
 * Expected: exit(0) - every field of every element is really 0. */
extern void exit(int);

typedef struct { int x; } Item;

void
poison(void)
{
	volatile long junk[64];
	int i;

	for (i = 0; i < 64; i++)
		junk[i] = 0x4141414141414141L;
}

void
check(void)
{
	struct {
		Item *data;
		int count;
		int capacity;
	} rotations[2] = {0};

	if (rotations[0].data != 0)
		exit(1);
	if (rotations[0].count != 0)
		exit(2);
	if (rotations[0].capacity != 0)
		exit(3);
	if (rotations[1].data != 0)
		exit(4);
	if (rotations[1].count != 0)
		exit(5);
	if (rotations[1].capacity != 0)
		exit(6);

	exit(0);
}

void
main(void)
{
	poison();
	check();
}
