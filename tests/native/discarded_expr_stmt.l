/* A real bug found bisecting real lcode.c (not by inspection):
 * ltm.h's own `checkliveness(L,obj)` macro expands to
 * `((void)L, lua_longassert(...))`, and when `L` is itself a chained
 * pointer-member read (`fs->ls->L`, not a bare name) the front end
 * lowers it to nested OIND/OADD pointer arithmetic. Once OCOMMA/OCONV
 * unwrap the discard context, gen_stmt() had to handle a bare OIND
 * as a statement - fixed with a dedicated case - but ITS OWN operand
 * (OADD, the byte-offset computation `->` lowers to) had no case
 * either, and any other expression shape a real macro might discard
 * this way would have hit the identical gap one node type at a time.
 *
 * Replaced with a general fallback: any expression reaching the end
 * of gen_stmt()'s own switch (nothing else already claimed it) is
 * just evaluated via gen_expr() at depth 0 and its result discarded -
 * every side-effecting sub-expression it contains still runs
 * correctly, only the unused top-level VALUE is thrown away.
 *
 * `a + b;`/`a * b;`/`a < b;` as bare statements have no side effect
 * of their own (must compile without error, and must NOT accidentally
 * affect `calls`). `sideeffect(1) + sideeffect(2);` as a bare
 * statement - the ADDITION's own result is discarded, but BOTH calls
 * must still run.
 * Expected: calls == 2. */
extern void exit(int);

int calls;

int
sideeffect(int v)
{
	calls = calls + 1;
	return v;
}

void main(void)
{
	int a, b;

	calls = 0;
	a = 3;
	b = 4;

	a + b;
	sideeffect(1) + sideeffect(2);
	a * b;
	a < b;

	exit(calls);
}
