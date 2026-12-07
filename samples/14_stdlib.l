/*
 * Real Alef-language standard library functions, compiled by this
 * port's own alefc into build/libalefstd.a (src/lib/, not the vendored
 * reference copy in lib/ - see the corresponding component) and linked in here
 * like any other library. `extern` is deliberately NOT used for
 * abs/hypot/srand/lrand/nrand below: in this port, `extern` means "a
 * symbol from another, separately-compiled Alef unit" (not supported
 * yet), so it would produce no C prototype at all - see this file's
 * own build rule (the Makefile) and the corresponding component for why a bare
 * declaration, matching how <alef.h> itself declares `print`, is what
 * actually gets one.
 */
#include <alef.h>

int	abs(int);
float	hypot(float, float);
void	srand(uint);
int	nrand(int);

void
main(void)
{
	int i, bad;

	print("abs(-7)=%d abs(7)=%d\n", abs(-7), abs(7));
	print("hypot(3,4)=%d\n", (int)hypot(3.0, 4.0));

	srand(1);
	bad = 0;
	for(i = 0; i < 1000; i++)
		if(nrand(10) < 0 || nrand(10) >= 10)
			bad++;
	print("nrand always in range: %d\n", bad == 0);

	terminate(nil);
}
