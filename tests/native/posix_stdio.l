/* POSIX stdio surface used by unmodified Lua 5.4 liolib.c:
 * `#include <sys/types.h>` plus `off_t` against real system libc
 * headers (glibc or musl). Expected: off_t round-trip — 42. */
#include <sys/types.h>
#include <stdio.h>
extern void exit(int);

off_t getoff(void)
{
	off_t o;

	o = 42;
	return o;
}

void main(void)
{
	exit((int)getoff());
}
