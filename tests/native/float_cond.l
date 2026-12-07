/* The real C/Alef ternary (`cond ? a : b`) used as a float VALUE -
 * lobject.c's own real trigger, unmodified Lua 5.4 (real C code
 * choosing between two `lua_Number` expressions). gen_fexpr()'s own
 * new OCOND case mirrors gen_expr()'s existing one exactly, one
 * register file over - no SETcc, branch instead, both branches target
 * the same register since only one ever actually runs.
 * fspillbelow()/frestorebelow() (not spillbelow()/restorebelow()) is
 * the right pair here: jumpfalse()'s own evaluation of the condition
 * can itself be a FLOAT comparison, using fscratch[0]/[1] internally.
 *
 * Expected: pick(1,3.5,9.5)=3.5; +pick(0,100.0,6.5)=6.5 -> r=10.0;
 * the condition `r > 5.0` is itself a float comparison, true -> +1.5
 * -> r=11.5; (int)11.5=11. */
extern void exit(int);

double pick(int flag, double a, double b)
{
	return flag ? a : b;
}

void main(void)
{
	double r;

	r = pick(1, 3.5, 9.5);
	r = r + pick(0, 100.0, 6.5);
	r = r + (r > 5.0 ? 1.5 : 2.5);

	exit((int)r);
}
