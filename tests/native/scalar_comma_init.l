/* A SCALAR local variable initialized from a real C comma expression
 * (`T x = macro_expanding_to(a, b);`) - ltablib.c's own real trigger,
 * unmodified Lua 5.4:
 *   #define aux_getn(L,n,w) (checktab(L,n,(w)|TAB_L), luaL_len(L,n))
 *   ...
 *   lua_Integer e = aux_getn(L, 1, TAB_RW);
 * `checktab()`'s own return type isn't known to be void SYNTACTICALLY
 * at parse time (the same gap every other comma-as-value fix this
 * session shares), so term's `'(' telist ')'` rule (parl.y) mis-
 * guesses `aux_getn(...)`'s own expansion as a real Alef tuple
 * (`OILIST`, a generic `AGGR` type) instead of real C's comma
 * operator.
 *
 * `ivardecl`'s own grammar action (parl.y) "seeds" the initializer's
 * `->t` with the declared variable's own type before typechecking it
 * - but that seed is `nil` for a SCALAR target (`vardecl`'s own
 * action never sets `->t` at all - confirmed via gdb), the SAME nil
 * either way, whether the initializer is a genuine mis-guessed tuple
 * or a real `{...}` list - so type.c's own `case OILIST` always falls
 * through to the generic "guess tuple" path, leaving the node itself
 * still untyped. `decl.c`'s own `expandinit()` (localinit()'s own
 * helper, walks the initializer against the variable's REAL, now
 * fully-resolved type) used to wrap that raw, still-broken node in
 * `OTCHKED` (bypassing re-typecheck) unconditionally for any non-
 * aggregate/array target - the synthesized assignment then failed
 * with "incompatible types: <scalar> = TZ" once the whole function
 * body's own later `typechk()` pass walked back over it.
 *
 * Fixed the same way as every other such site this session (OCOND's
 * branches, OCAND/OCOR's operands, OASGN's own rhs, nlstmnt's whole
 * statement): since this path only ever runs when the declared
 * variable's type is scalar (not a real aggregate/array), a genuine
 * Alef tuple value could never correctly initialize it anyway - safe
 * to unconditionally `detuple()` an `OILIST` initializer here too,
 * followed by a real `typechk()` call (detuple() only fixes the tree
 * SHAPE, `OLIST` -> `OCOMMA` - it never computes a type on its own).
 *
 * Expected: `checktab(5)`'s own value (500) is computed and thrown
 * away (the comma operator's left side, side-effect only), and `e`
 * ends up holding the comma expression's real, right-hand value -
 * `len(5)` = 6. */
extern void exit(int);

int checktab(int x)
{
	return x * 100;
}

int len(int n)
{
	return n + 1;
}

#define aux_getn(n) (checktab(n), len(n))

void main(void)
{
	int e;

	e = aux_getn(5);
	exit(e);
}
