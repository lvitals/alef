/* Octal escapes in string literals are base 8, max three digits. */
#include <stdio.h>
#include <string.h>

int
main(void)
{
	const char *frac = "\100\040\040";
	unsigned char want[3] = { 0x40, 0x20, 0x20 };

	if(strlen(frac) != 3)
		return 1;
	if(memcmp(frac, want, 3) != 0)
		return 2;
	if((unsigned char)"\377"[0] != 255)
		return 3;
	if((unsigned char)"\7"[0] != 7)
		return 4;
	return 0;
}
