/* A real C comma-operator expression, `(check_call(...), value)`,
 * assigned directly to a plain (non-tuple) lvalue - lundump.c's own
 * real trigger, unmodified Lua 5.4:
 *   #define luaM_newvectorchecked(L,n,t) \
 *     (luaM_checksize(L,n,sizeof(t)), luaM_newvector(L,n,t))
 *   ...
 *   f->code = luaM_newvectorchecked(S->L, n, Instruction);
 * `luaM_checksize` (lmem.h) is itself a ternary of two void-returning
 * branches - genuinely void-typed - but `term`'s own `'(' telist ')'`
 * rule (parl.y) can only see a first element's type at PARSE time
 * when it's syntactically obvious right there (a literal, a cast);
 * a function call/ternary's real type only exists once typechk() has
 * run, which parse time hasn't done yet (the SAME gap the OCONV
 * void-cast fix already documents for a bare function call) - so it
 * guessed "real Alef tuple" (OILIST, AGGR type) instead, and OASGN
 * then failed with "incompatible types: *T = AGGR (VOID, *T))" trying
 * to assign a tuple value to an ordinary pointer lvalue.
 *
 * Since OASGN only ever reaches its own tuple-destructuring path
 * (`tupleasgn()`) when the LHS ITSELF is an `OILIST` pattern - proven
 * NOT the case here before this point ever runs - a genuine Alef
 * tuple value on the rhs could never correctly assign to a plain
 * scalar/pointer lvalue anyway. Exactly like OCOND's two branches and
 * OCAND/OCOR's two operands (this session's own earlier fixes, same
 * `detuple()` helper), OASGN now un-guesses its own rhs
 * unconditionally before typechecking it: `n->right = detuple(r);`.
 *
 * Expected: p is assigned newvector(4)'s real (non-null) address as
 * its side effect runs through the comma operator, `checksize`'s own
 * call discarded - p != 0 (+1) -> 1. */
extern void exit(int);

int checksize(int n, int limit)
{
	return n > limit ? 0 : 0;
}

int *newvector(int n)
{
	static int buf[16];

	return buf;
}

void main(void)
{
	int *p;
	int r;

	r = 0;
	p = (checksize(4, 100), newvector(4));
	if(p != 0)
		r = r + 1;
	exit(r);
}
