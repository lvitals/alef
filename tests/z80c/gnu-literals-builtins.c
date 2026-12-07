/* GNU C: binary literals (`0b1010`, with suffixes) and the library
 * builtins (`__builtin_memcpy` is memcpy).
 * expect: 0
 */
#include <string.h>

int main(void)
{
	char a[4] = "abc", b[4];
	unsigned long big = 0b10000000000000000000000000000001UL;

	if(0b1010 != 10 || 0B11u != 3 || 0b0 != 0)
		return 1;
	if(big != 0x80000001UL)
		return 2;
	__builtin_memcpy(b, a, 4);
	if(__builtin_strcmp(a, b) != 0 || __builtin_strlen(b) != 3)
		return 3;
	__builtin_memset(b, 'x', 3);
	if(__builtin_memcmp(b, "xxx", 3) != 0)
		return 4;
	return 0;
}
