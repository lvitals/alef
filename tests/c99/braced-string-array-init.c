/* C99 6.7.9/14: char array initialized by a string literal optionally
 * enclosed in braces must copy the characters, not store a pointer. */
#include <stdio.h>
#include <string.h>

static const char xdigits[16] = { "0123456789ABCDEF" };
static const char plain[] = "0123456789ABCDEF";
static char rows[2][8] = { "hi", "there" };

int
main(void)
{
	int i;
	unsigned v = 0x3794ff;

	for(i = 0; i < 16; i++)
		if(xdigits[i] != plain[i])
			return 1;
	if(strcmp(rows[0], "hi") != 0 || strcmp(rows[1], "there") != 0)
		return 2;
	/* Also exercise printf %x which depends on xdigits in Alef libc. */
	{
		char buf[32];
		snprintf(buf, sizeof buf, "%x", v);
		if(strcmp(buf, "3794ff") != 0)
			return 3;
	}
	return 0;
}
