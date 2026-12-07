/*
 * Alef has no USED() pseudo-op: a formal parameter a function doesn't
 * use is simply left unnamed in its definition, which keeps the
 * "declared but not used" warning (-w) quiet. main(int, byte**) is the
 * usual case - a program that ignores its command line - and so is a
 * function that must fit a common signature, like the handlers below,
 * called through one function-pointer type.
 *
 * The guide's other miscellaneous features, ALEF_stack and ALEF_rflags,
 * are in samples/31_procs.l.
 */
#include <alef.h>

typedef int Handler(int, int);

int
add(int a, int b)
{
	return a + b;
}

int
first(int a, int)		/* the second operand is ignored */
{
	return a;
}

int
zero(int, int)			/* both are */
{
	return 0;
}

void
main(int, byte**)
{
	Handler *h[3];
	byte *name[3];
	int i;

	h[0] = add;	name[0] = "add";
	h[1] = first;	name[1] = "first";
	h[2] = zero;	name[2] = "zero";
	for(i = 0; i < 3; i++)
		print("%s(7, 5) = %d\n", name[i], (*h[i])(7, 5));
}
