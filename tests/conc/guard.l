#include <alef.h>
/*
 * Guarded block `!{ … }` — mutual exclusion via ALEF_guard*.
 */
int g;

void
bump(void)
{
	!{
		g = g + 1;
	}
}

void
main(void)
{
	g = 0;
	bump();
	bump();
	print("%d\n", g);
}
