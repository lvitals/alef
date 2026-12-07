/* outlined routines that end in a call: the routine jumps to the function
 * (the function returns for both), a call with a condition before it, a
 * routine whose whole body became another routine (its callers go to
 * that one), and the same sequences reached through both
 * expect: 0
 */
static int total;
static int calls;

static void bump(void) { calls++; }
static void add(int n) { total += n; }

static void
first(int a, int b)
{
	total = a * 3 + b;
	total ^= 0x55;
	add(b);
	bump();
}

static void
second(int a, int b)
{
	total = a * 3 + b;
	total ^= 0x55;
	add(b);
	bump();
}

static void
third(int a, int b)
{
	if(a > b)
		bump();
	total = a * 3 + b;
	total ^= 0x55;
	add(b);
	bump();
}

static void
fourth(int a, int b)
{
	if(a > b)
		bump();
	total = a * 3 + b;
	total ^= 0x55;
	add(b);
	bump();
}

int
main(void)
{
	int want = ((7 * 3 + 2) ^ 0x55) + 2;

	first(7, 2);
	if(total != want || calls != 1)
		return 1;
	second(7, 2);
	if(total != want || calls != 2)
		return 2;
	third(7, 2);
	if(total != want || calls != 4)
		return 3;
	fourth(2, 7);
	if(total != ((2 * 3 + 7) ^ 0x55) + 7 || calls != 5)
		return 4;
	return 0;
}
