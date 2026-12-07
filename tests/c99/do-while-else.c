/* `if(c) do{...}while(0); else ...`: the `;` ends the do-while, so the
 * `else` still belongs to the `if` (every do{}while(0) macro used as an
 * if-branch - Plan 9 fmt's FMTRUNE). It used to be a syntax error. */
#define SET(x, v) do { (x) = (v); } while(0)

static int
f(int c)
{
	int x = 0;

	if(c)
		SET(x, 1);
	else
		SET(x, 2);
	do x += 10; while(x < 30);
	return x;
}

int
main(void)
{
	return !(f(1) == 31 && f(0) == 32);
}
