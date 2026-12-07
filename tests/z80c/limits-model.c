/*
 * <limits.h> and <stdint.h> follow the family's data model: int, size_t,
 * pointers and their differences are 16 bits (not the 32 a hosted C
 * library assumes); long is 32 and long long 64.
 * expect: 0
 */
#include <limits.h>
#include <stdint.h>
#include <signal.h>

char a[INT_MAX == 32767 && INT_MIN == -32768 ? 1 : -1];
char b[UINT_MAX == 65535U ? 1 : -1];
char c[SIZE_MAX == 65535U && INTPTR_MAX == 32767 && UINTPTR_MAX == 65535U ? 1 : -1];
char d[PTRDIFF_MAX == 32767 && PTRDIFF_MIN == -32768 ? 1 : -1];
char e[WINT_MAX == 65535U && SIG_ATOMIC_MAX == 32767 ? 1 : -1];
char f[LONG_MAX == 2147483647L && ULLONG_MAX == 18446744073709551615ULL ? 1 : -1];
char g[WORD_BIT == 16 && SSIZE_MAX == 32767 ? 1 : -1];
char h[sizeof(int_fast16_t) == 2 && sizeof(int_fast32_t) == 4 ? 1 : -1];

int main(void)
{
	unsigned u = UINT_MAX;

	return u + 1 == 0 ? 0 : 1;
}
