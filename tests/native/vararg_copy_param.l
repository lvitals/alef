/* Two more real varargs shapes vararg_basic.l doesn't cover:
 *
 *   - `va_list` used as a function PARAMETER (`int consume(va_list
 *     ap)`, real lapi.c's own `lua_pushvfstring`'s exact shape) -
 *     real C's array-decay rule (va_list is genuinely `typedef
 *     struct{...} va_list[1]`) means the parameter is REALLY an
 *     8-byte pointer, not the real 24-byte struct - a completely
 *     different failure ("tipo de 24 bytes ainda não suportado") from
 *     vararg_basic.l's own, found only once a va_list was actually
 *     passed BY VALUE like this (isvalisttype()'s own note in
 *     native.c has the full story).
 *   - `va_copy(dst, src)` - a real, independent snapshot: reading
 *     through the COPY must see the exact same next values the
 *     ORIGINAL would have, and must NOT be the same object (advancing
 *     one must not disturb the other - confirmed here by reading two
 *     values through `ap2` via consume(), then STILL correctly
 *     reading the ORIGINAL's own next value through `ap` afterward).
 *
 * Expected: a=10 (first va_arg via ap), b=30 (10+20, re-read via the
 * COPY, ap2), c=20 (SECOND va_arg via the ORIGINAL ap, ap2's own
 * reads never advanced it) - a+b+c = 60. */
#include <stdarg.h>
extern void exit(int);

int
consume(va_list ap)
{
	return va_arg(ap, int) + va_arg(ap, int);
}

int
tryit(int fixed, ...)
{
	va_list ap, ap2;
	int a, b, c;

	va_start(ap, fixed);
	va_copy(ap2, ap);
	a = va_arg(ap, int);
	b = consume(ap2);
	c = va_arg(ap, int);
	va_end(ap);
	va_end(ap2);
	return a + b + c;
}

void main(void)
{
	exit(tryit(0, 10, 20) == 60);
}
