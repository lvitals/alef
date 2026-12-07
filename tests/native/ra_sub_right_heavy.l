/* Right-heavy OSUB with a promoted local on the left.
 *
 * Sethi-Ullman evaluates the heavier right operand first, then subtracts
 * into a temporary holding the left. That temporary must be a scratch
 * copy — never the local's own R12–R15 from gen_src(). ASUB mutates its
 * destination; pointing it at a promoted local corrupts the live value
 * (seen as broken feedkeys/:set in vix-alef).
 *
 * a must still be 100 after `a - (b+(c+(d+e)))`. Expected exit: 3. */
extern void exit(int);

void
main(void)
{
	int a, b, c, d, e, r;

	a = 100;
	b = 1;
	c = 2;
	d = 3;
	e = 4;
	r = a - (b + (c + (d + e)));
	exit((a == 100) + (r == 90) * 2);
}
