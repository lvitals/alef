/* do-while - body runs at least once, condition checked at the
 * bottom (gen_stmt()'s ODWHILE case, the jumptrue()-back-to-top
 * shape). */
extern void exit(int);

void
main(void)
{
	int i;
	int sum;

	i = 1;
	sum = 0;
	do {
		sum = sum + i;
		i = i + 1;
	} while(i <= 5);
	exit(sum);
}
