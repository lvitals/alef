/* Real for loop - OFOR's init/cond/incr/body, all four positions
 * exercised (gen_stmt()'s OFOR case in native.c). */
extern void exit(int);

void
main(void)
{
	int sum;
	int i;

	sum = 0;
	for(i = 1; i <= 5; i = i + 1)
		sum = sum + i;
	exit(sum);
}
