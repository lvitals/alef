/* compound assignment through a pointer whose expression has a side
 * effect: the pointer sub-expression is evaluated exactly once, also
 * for narrow (byte) targets that are promoted for the calculation. */
extern void exit(int);

int calls;
int ga[3];
byte gb[3];

int*
pa(int i)
{
	calls = calls + 1;
	return &ga[i];
}

byte*
pb(int i)
{
	calls = calls + 1;
	return &gb[i];
}

void
main(void)
{
	int r;

	ga[1] = 5;
	gb[2] = 250;
	*pa(1) += 3;
	*pb(2) += 10;
	r = 0;
	if(calls != 2)
		r = r | 1;
	if(ga[1] != 8)
		r = r | 2;
	if(gb[2] != 4)
		r = r | 4;
	if(ga[0] != 0 || ga[2] != 0)
		r = r | 8;
	exit(r);
}
