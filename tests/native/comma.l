/* Real C's comma operator used as a bare statement - `((void)0,
 * real_expr);`, the everyday shape a disabled-assertion macro expands
 * to (lua/llimits.h's `lua_assert`, lopcodes.h's `GETARG_B` & co. when
 * checks are compiled out) - gen_stmt()'s own OCOMMA case (walks both
 * sides for side effects only, exactly like OLIST already does for an
 * ordinary statement list) and its OCONST case (`(void)0` itself has
 * none - always safe to just drop). Expected: 42. */
extern void exit(int);

int x;

void main(void)
{
	((void)0, (x = 42));
	exit(x);
}
