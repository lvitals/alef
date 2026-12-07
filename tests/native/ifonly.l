/* if with no else - the "endlabel only" path in gen_stmt()'s OIF
 * case. */
extern void exit(int);

void
main(void)
{
	int x;

	x = 10;
	if(x == 10)
		x = 99;
	exit(x);
}
