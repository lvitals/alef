/* The real C/Alef ternary as a value (`x > 0 ? 1 : 0`) - gen_expr()'s
 * own OCOND case, no SETcc in this encoder so it branches (reusing
 * jumpfalse()) to pick which of the two full sub-expressions to
 * evaluate into the same register, rather than computing both.
 * Expected: 1. */
extern void exit(int);

void main(void)
{
	int x;
	int y;

	x = 5;
	y = x > 0 ? 1 : 0;
	exit(y);
}
