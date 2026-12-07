/* The real ternary used as a bare statement (`cond ? f() : g();` -
 * real C's everyday shape, neither branch's VALUE is ever needed,
 * unlike ternary.l's own gen_expr() case). gen_stmt()'s new OCOND
 * case - structurally identical to OIF (jump past the true branch on
 * a false condition, jump past the false branch after running the
 * true one), no spill/restore needed since a bare statement has no
 * "result must land in scratch[depth]" contract to protect. Expected:
 * 5 (x>0 is true, so set5() runs). */
extern void exit(int);

int g;

void set5(void)
{
	g = 5;
}

void set9(void)
{
	g = 9;
}

void main(void)
{
	int x;

	x = 1;
	x > 0 ? set5() : set9();
	exit(g);
}
