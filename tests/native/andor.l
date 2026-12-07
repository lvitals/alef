/* && / || - jumpfalse()/jumptrue()'s mutual recursion in native.c,
 * including a case where && must short-circuit (x>100 is false, so
 * y>0 must never even be tested for the result to come out right if
 * short-circuit evaluation were broken and evaluated as a plain
 * nonzero-test on some wrongly-computed intermediate instead). */
extern void exit(int);

void
main(void)
{
	int x;
	int y;
	int r;

	x = 5;
	y = 10;
	r = 0;
	if(x > 0 && y > 0)
		r = r + 1;
	if(x > 100 && y > 0)
		r = r + 10;
	if(x > 100 || y > 0)
		r = r + 100;
	if(x > 100 || y > 100)
		r = r + 1000;
	exit(r);
}
