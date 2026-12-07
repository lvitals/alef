/*
 * printf and friends from the C library (alef/libc) on the Z80 family:
 * integers of every length, flags (0 is past a 16-bit int's bits), width
 * and precision, strings, characters, pointers, the console (floating
 * point: printf-float.c). The exit code is the first wrong case, 0 when
 * all hold.
 * expect: 0
 */
#include <stdio.h>
#include <string.h>

static int n;

#define T(want, ...) do { \
	char b[96]; \
	n++; \
	snprintf(b, sizeof b, __VA_ARGS__); \
	if (strcmp(b, want) != 0) \
		return n; \
} while (0)

int main(void)
{
	char b[8];

	T("-7|    7|7    |00007|+7| 7", "%d|%5d|%-5d|%05d|%+d|% d", -7, 7, 7, 7, 7, 7);
	T("beef BEEF 0xbeef 777 0777", "%x %X %#x %o %#o", 0xbeef, 0xbeef, 0xbeef, 0777, 0777);
	T("-123456 4000000000", "%ld %lu", -123456L, 4000000000UL);
	T("-9000000000 18446744073709551615", "%lld %llu", -9000000000LL, 18446744073709551615ULL);
	T("-56 200 65535", "%hhd %hhu %hu", -56, 200, 65535);
	T("abc|     right|left      |tr", "%s|%10s|%-10s|%.2s", "abc", "right", "left", "trunc");
	T("x|  y", "%c|%3c", 'x', 'y');
	T("100%", "%d%%", 100);
	T("0x1234", "%p", (void *)0x1234);
	n++;
	if (snprintf(b, 4, "%d", 12345) != 5 || strcmp(b, "123") != 0)
		return n;
	n++;
	if (printf("printf on the console\n") != 22)
		return n;
	return 0;
}
