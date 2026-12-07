/* chan(T*) carries a full 64-bit pointer (an mmap address, above 4GB):
 * pointers used the 32-bit ALEF_sndint and aborted with "channel element
 * size mismatch (4, expected 8)". */
#include <alef.h>
#include <sys/mman.h>
void
w(chan(byte*) c, byte *p)
{
	c <-= p;
}
void
main(void)
{
	chan(byte*) c;
	byte *p, *q;

	p = mmap(nil, 4096, 3, 0x22, -1, 0);
	p[0] = 'k';
	alloc c;
	proc w(c, p);
	q = <-c;
	print("%s %c\n", q == p ? "same" : "TRUNCATED", q == p ? q[0] : '?');
}
