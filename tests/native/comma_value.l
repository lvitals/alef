/* The comma operator used as a VALUE (`y = ((void)0, x + 1);`), not
 * just a bare statement (comma.l already covers that separate shape -
 * gen_stmt()'s own OCOMMA case). gen_expr()'s own OCOMMA case: the
 * left side (`(void)0`) runs via gen_stmt() for side effects only,
 * the right side (`x + 1`) is the real result. Expected: 6. */
extern void exit(int);

int x;

void main(void)
{
	int y;

	x = 5;
	y = ((void)0, x + 1);
	exit(y);
}
