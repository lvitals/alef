/* `x++`/`x--` as bare statements, against a real global AND a real
 * pointer dereference - gen_stmt()'s new OPINC/OPDEC case, same
 * read-modify-write shape as compound assignment (compound_asgn.l)
 * but with a constant 1 instead of evaluating a right-hand side.
 * Expected: (5+1)+(10-1) = 15. */
extern void exit(int);

int g;

void main(void)
{
	int x;
	int *p;

	g = 5;
	g++;
	x = 10;
	p = &x;
	(*p)--;
	exit(g + x);
}
