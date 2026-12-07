/* Operator precedence (2+3*4, not (2+3)*4) has to come from the real
 * front-end parser - this program's expected exit code only comes out
 * right if it does. */
extern void exit(int);

void
main(void)
{
	int x;
	int y;

	x = 2 + 3 * 4;
	y = x - 5;
	exit(y);
}
