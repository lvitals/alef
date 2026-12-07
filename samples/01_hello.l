/*
 * The simplest Alef program: one task (the implicit one every
 * process starts with), no processes, no channels. `print` is an
 * ordinary library function, declared by <alef.h> (include/alef/
 * alef.h in this tree - see the corresponding component for what it covers).
 */
#include <alef.h>

void
main(void)
{
	print("hello world\n");
}
