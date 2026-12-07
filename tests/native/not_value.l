/* `!x` used as a plain VALUE (`int r = !x;`), not directly as an
 * `if`/`while` condition (jumpfalse()/jumptrue() already handled that
 * shape via their own default "compare to zero" case, indirectly,
 * even before this). gen_expr()'s own ONOT case - same branch-to-
 * pick-an-immediate trick as a comparison used as a value, reusing
 * jumpfalse() instead of duplicating its logic. Expected: 1. */
extern void exit(int);

void main(void)
{
	int x;
	int r;

	x = 0;
	r = !x;
	exit(r);
}
