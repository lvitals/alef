/*
 * Z80 block-search implementations of memchr and strlen.  The same
 * semantic checks also exercise the portable C fallback on the 8080.
 * expect: 0
 */
#include <stddef.h>
#include <string.h>

static unsigned char bytes[] = { 0x41, 0x00, 0x7f, 0x41, 0xff };
static char longstr[300];

int
main(void)
{
	size_t i;

	/* In particular, CPIR must not run with BC==0. */
	if(memchr(bytes, 0x41, 0) != NULL)
		return 1;
	if(memchr(bytes, 0x41, sizeof bytes) != bytes)
		return 2;
	if(memchr(bytes, 0xff, sizeof bytes) != bytes + 4)
		return 3;
	if(memchr(bytes, 0x22, sizeof bytes) != NULL)
		return 4;
	if(memchr(bytes, 0x141, sizeof bytes) != bytes)
		return 5;
	if(memchr(bytes, 0, sizeof bytes) != bytes + 1)
		return 6;

	if(strlen("") != 0 || strlen("Hello!") != 6)
		return 7;
	for(i = 0; i < 257; i++)
		longstr[i] = 'x';
	longstr[257] = 0;
	if(strlen(longstr) != 257)
		return 8;
	longstr[128] = 0;
	if(strlen(longstr) != 128)
		return 9;
	return 0;
}
