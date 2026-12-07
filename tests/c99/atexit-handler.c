#include <stdlib.h>

static int called;

static void
done(void)
{
	called = 1;
	_Exit(called ? 0 : 2);
}

int
main(void)
{
	if(atexit(done) != 0)
		return 3;
	exit(1);
}
