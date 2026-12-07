/* `isatty`/`close`/`mkstemp` against real <unistd.h>/<stdlib.h>
 * (glibc or musl). Objmode only: compile to Obj6, do not run. */
#include <unistd.h>
#include <stdlib.h>
extern void exit(int);

void main(void)
{
	int r;
	int tty;
	char buf[32];

	r = 0;
	tty = isatty(0);
	if(tty == 0 || tty == 1)
		r = r + 1;
	if(close(-1) < 0)
		r = r + 2;
	if(mkstemp(buf) < 0)
		r = r + 4;
	exit(r);
}
