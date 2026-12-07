/* a && b || c && d - nested &&/|| with real precedence from the
 * parser (&& binds tighter than ||) - exercises jumpfalse()'s OCOR
 * case allocating its own inner label around a nested OCAND. */
extern void exit(int);

void
main(void)
{
	int a;
	int b;
	int c;
	int d;

	a = 1;
	b = 1;
	c = 0;
	d = 1;
	if(a && b || c && d)
		exit(1);
	else
		exit(2);
}
