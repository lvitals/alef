/* The exact shape real, unmodified Lua 5.4's own `lopnames.h` uses -
 * `static const char *const opnames[] = {...}`, an ARRAY of STRING-
 * LITERAL addresses, `#include`d (and so independently compiled) by
 * more than one real .c file. Placed SECOND in this test's own link
 * order (agglist_a.l, defining nothing of its own in data[], comes
 * first) so THIS file's own data segment is NOT at 6l's merged offset
 * 0 - the exact condition that exposed a real native.c bug: each
 * string-literal ELEMENT's own address (`writeinit()`'s own
 * `globalinitval()`-driven aggregate-list path, not the plain scalar
 * `char *p = "text";` path tests/link/global_b.l already covers) used
 * to be baked as an immediate assuming `Elf64DataBase` was THIS file's
 * own final base - wrong for any file but the first one linked. */
static const char *const names[] = { "zero", "one", "two", 0 };

char*
lookup(int i)
{
	return (char*)names[i];
}
