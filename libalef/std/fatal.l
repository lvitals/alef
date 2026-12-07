#include <alef.h>
#include <stdarg.h>
#include <unistd.h>

/*
 * Plan 9's port/fatal.l on the runtime's fmt: vseprint() stands in for
 * upstream's doprint(). The program name comes from the Arg that
 * arginit() last returned (arg.l), as upstream's global `arg` did.
 */

Arg	*arg;

enum
{
	SIZE=	256,
	NAMELEN=	28,
};

byte*	vseprint(byte*, byte*, byte*, va_list);

void
fatal(byte *fmt, ...)
{
	byte buf[SIZE], buf2[NAMELEN+SIZE+4], *out;
	int n;
	va_list ap;

	va_start(ap, fmt);
	out = vseprint(buf, buf+SIZE, fmt, ap);
	va_end(ap);
	*out = 0;
	if(arg != nil && arg->arg0 != nil)
		n = snprint(buf2, sizeof(buf2), "%s: %s\n", arg->arg0, buf);
	else
		n = snprint(buf2, sizeof(buf2), "fatal: %s\n", buf);
	write(2, buf2, n);
	exits(buf);
}
