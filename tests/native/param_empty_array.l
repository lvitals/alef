/* A function PARAMETER declared with EMPTY array brackets (`T name[]`,
 * the OUTERMOST dimension only) - lauxlib.h's own real trigger,
 * unmodified Lua 5.4:
 *   LUALIB_API int (luaL_checkoption) (lua_State *L, int arg,
 *                                      const char *def,
 *                                      const char *const lst[]);
 * Real C always allows an empty-bracket array as a parameter's own
 * outermost dimension, regardless of any initializer or `extern` -
 * it's ALWAYS really just a pointer in the end (`argproto()`/`arg:
 * xtname vardecl`'s own action already convert the built `TARRAY`
 * type to a plain `TIND` right afterward, once it's built).
 *
 * `applyarray()` (type3.c), reused for both real array DECLARATIONS
 * (locals/globals/members - where an empty-bracket array genuinely
 * DOES need either a real initializer or `extern` linkage, real C's
 * own rule there too) and, until this fix, EVERY parameter shape as
 * well, unconditionally rejected `sz == 0` unless one of those two
 * applied - never true for an ordinary parameter, which has neither.
 * `lst[]` (no initializer, not `extern`, inside a parameter list) hit
 * this unconditionally, and `lst[0] must be positive constant` fired
 * even though the declaration is perfectly ordinary, working C.
 *
 * Fixed with a new `isparam` argument threaded through `applyarray()`
 * AND `applytype()` (its own caller in `arg: xtname vardecl`/
 * `tuplearg: tname vardecl` - the shape `char *const lst[]` actually
 * reduces through, not `arg: xtname indsp arrayspec`/`argproto()`'s
 * simpler path, confirmed via gdb), relaxing the `sz == 0` check ONLY
 * for the OUTERMOST dimension of a genuine parameter declarator -
 * every other caller (a real local/global/member declaration) still
 * passes `isparam = 0`, unchanged, and a LATER dimension of a
 * multi-dimensional parameter array still needs a real size, same as
 * real C (`int m[][5]` - only the first dimension may ever be empty).
 *
 * Uses `int *` elements rather than `char *`/strings deliberately: a
 * SEPARATE, pre-existing bug (confirmed unrelated to this fix by
 * reproducing it identically against the pre-fix compiler, and with
 * no function parameter involved at all - a bare local `char *p =
 * "x"; p[0]` already misreads the byte) makes indexing through a
 * `char *` give the wrong value; out of scope here, left for the next
 * real trigger that needs it.
 *
 * Expected: sumall() dereferences each element of a genuine
 * empty-bracket-array parameter (`int *vals[]`, decaying to `int
 * **vals`) and sums the pointees - 10 + 20 + 30 = 60. */
extern void exit(int);

int sumall(int *vals[], int n)
{
	int i;
	int total;

	total = 0;
	i = 0;
	while(i < n) {
		total = total + *vals[i];
		i = i + 1;
	}
	return total;
}

void main(void)
{
	int a;
	int b;
	int c;
	int *ptrs[3];

	a = 10;
	b = 20;
	c = 30;
	ptrs[0] = &a;
	ptrs[1] = &b;
	ptrs[2] = &c;
	exit(sumall(ptrs, 3));
}
