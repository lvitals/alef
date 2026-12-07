/* Real if/else - the forward-jump path in gen_cond()/gen_stmt()'s
 * OIF case (native.c). */
extern void exit(int);

void
main(void)
{
	int x;
	int y;

	x = 5;
	y = 3;
	if(x > y)
		exit(1);
	else
		exit(2);
}
