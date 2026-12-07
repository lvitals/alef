/* A parenthesized comma expression NESTING another already-mis-
 * guessed comma expression as one of its own elements, used as a
 * BARE STATEMENT - lvm.c's own real trigger, unmodified Lua 5.4:
 *   #define savepc(ci)      (ci->u.l.savedpc = pc)
 *   #define savestate(L,ci) (savepc(ci), L->top.p = ci->top.p)
 *   #define updatetrap(ci)  (trap = ci->u.l.trap)
 *   #define Protect(exp)    (savestate(L,ci), (exp), updatetrap(ci))
 *   ...
 *   Protect(luaV_finishget(L, upval, rc, ra, tag));
 * `savestate(L,ci)` is ITSELF a parenthesized 2-element list
 * (`savepc(ci)`, an assignment - never void-typed at parse time - and
 * `L->top.p = ci->top.p`, another assignment) - term's `'(' telist
 * ')'` rule (parl.y) mis-guesses IT as its own tuple first, exactly
 * like every other comma-as-value fix this session. `Protect(exp)`'s
 * OUTER 3-element list then has THIS already-mis-guessed OILIST as
 * its own first element - term's rule, walking to the deepest LEFT
 * leaf to check "is it void", finds `savestate(L,ci)`'s own placeholder
 * `AGGR` type (set, but never `TVOID`) instead of "unknown" (nil) or
 * "void" - so the OUTER list ALSO gets mis-guessed as a tuple.
 *
 * `nlstmnt: zexpr ';'` (parl.y) already retags a top-level mis-guessed
 * tuple used as a bare statement, since its value is PROVABLY always
 * discarded - but its OWN one-level-only loop only retagged the
 * OUTER list's spine (`OLIST` -> `OCOMMA`), leaving `savestate(L,ci)`'s
 * inner `OILIST` wrapper - now sitting as a plain LEAF of that spine -
 * completely untouched. When the retagged `OCOMMA` chain is later
 * evaluated and that leaf's value is discarded, `gen_stmt()`'s generic
 * fallback reaches `gen_expr()` with a node of type `OILIST`, whose
 * placeholder `AGGR` type has a fixed, meaningless size (16, never
 * the real thing) - `instwidth()` fatals: "tipo de 16 bytes ainda não
 * suportado".
 *
 * Fixed by making `detuple()` (type.c, already shared by OCOND's two
 * branches, OCAND/OCOR's two operands, and OASGN's rhs) recurse into
 * BOTH children of every node it retags, not just walk the outer
 * spine once - unconditionally, since once an enclosing context has
 * already proven a tuple impossible there, the same proof
 * transitively covers anything nested inside it, at any depth.
 * `nlstmnt` (parl.y) now calls this SAME shared `detuple()` instead of
 * its own separate, one-level-only loop.
 *
 * Expected: every clause of the OUTER 3-element list runs for its
 * side effect - the NESTED 2-element list's own two assignments
 * (`*a = 5`, `*b = 9`) and the outer discarded call `helper(*a)` - all
 * as ONE bare statement whose entire value is thrown away. `*a` == 5
 * (+1), `*b` == 9 (+2) -> 3. */
extern void exit(int);

int helper(int x)
{
	return x + 100;
}

void g(int *a, int *b)
{
	((*a = 5, *b = 9), helper(*a), (*b = *b));
}

void main(void)
{
	int a;
	int b;
	int r;

	a = 0;
	b = 0;
	r = 0;
	g(&a, &b);
	if(a == 5)
		r = r + 1;
	if(b == 9)
		r = r + 2;
	exit(r);
}
