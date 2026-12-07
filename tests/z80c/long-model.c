/* expect: 63 */
/* The Z80 family's data model: int 16, long 32, long long 64. */
#include <limits.h>
#include <stdint.h>

int
main(void)
{
	return (sizeof(long) == 4) + 2 * (sizeof(long long) == 8) +
		4 * (sizeof(int32_t) == 4) + 8 * (sizeof(uint32_t) == 4) +
		16 * (LONG_MAX == 2147483647L) + 32 * (sizeof(int) == 2);
}
