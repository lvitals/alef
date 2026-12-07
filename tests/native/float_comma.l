/* The comma operator used as a float VALUE (`y = ((void)(side = 1),
 * 3.5);`) - lobject.c's own real trigger, unmodified Lua 5.4 (real C
 * comma-expression code whose right side happens to be `lua_Number`-
 * typed). gen_fexpr()'s own new OCOMMA case mirrors gen_expr()'s
 * exactly, one register file over: the left side runs purely for its
 * side effect (gen_stmt()), the right side is the real (float) result.
 *
 * Expected: side=0 initially; the comma expression sets side=1 (its
 * own side effect) and evaluates to 3.5; y=3.5; x=y+side=4.5;
 * (int)(x*2)=9. */
extern void exit(int);

int side;

void main(void)
{
	double x, y;

	side = 0;
	y = ((void)(side = 1), 3.5);
	x = y + side;

	exit((int)(x*2));
}
