/* A real C comma-operator expression, `(assign_expr, value)`, used
 * directly as a &&/|| operand - llimits.h's own real trigger,
 * unmodified Lua 5.4: `lua_numbertointeger`'s
 *   (n) >= (LUA_NUMBER)(LUA_MININTEGER) &&
 *   (n) <  -(LUA_NUMBER)(LUA_MININTEGER) &&
 *      (*(p) = (LUA_INTEGER)(n), 1)
 * (ltable.c's `l_intfitsf`, itself gated on `#if !defined(l_intfitsf)`
 * so only compiled when the target's mantissa can't hold every int
 * exactly - genuinely reached on amd64 since `int` and `lua_Number`
 * both being properly sized here still leaves this branch enabled by
 * ltable.c's own feature test, not an artifact of a wrong build
 * config).
 *
 * `term`'s own `'(' telist ')'` rule (parl.y) disambiguates a
 * parenthesized comma-list from a real Alef tuple literal at PARSE
 * time by checking whether the FIRST element is void-typed (the
 * `(void)0, real_expr` disabled-assertion-macro shape) - but here the
 * first element is a plain assignment (`*(p) = ...`), never
 * void-typed, so that narrow heuristic can't catch it: it guessed
 * "real Alef tuple" (OILIST, AGGR type) instead, and type.c's OCAND/
 * OCOR case (this session's own earlier `ci->func.p && something_int`
 * fix) then correctly rejected an AGGR type as a &&/|| operand -
 * "right side of && has non boolean type AGGR (LINT, INT)".
 *
 * A tuple value can never sensibly be a &&/|| operand anyway (there's
 * no MBOOL aggregate type), so, exactly like OCOND's own two branches
 * (type.c's `detuple()`, already used there for the same reason),
 * it's safe to unconditionally un-guess an OILIST operand here too:
 * OCAND/OCOR now run `n->left = detuple(l); n->right = detuple(r);`
 * before typechecking either side, retagging a mis-guessed tuple's
 * OLIST chain to OCOMMA in place - real C's comma operator, value and
 * type from the rightmost element alone - instead of ever reaching
 * the AGGR-type diagnostic.
 *
 * Expected: f(&x, 5) evaluates `n>=0 && n<100 && (*p=n, 1)` - the
 * comma-operand runs the assignment as a side effect and yields `1`
 * as the whole expression's value/type (int, not tuple) - so f
 * returns 1 AND x is left set to 5; main confirms both. */
extern void exit(int);

int f(int *p, int n)
{
	return n >= 0 && n < 100 && (*p = n, 1);
}

void main(void)
{
	int x;
	int r;

	r = f(&x, 5);
	if(r && x == 5)
		exit(1);
	exit(0);
}
