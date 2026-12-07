/* Type-name spellings musl uses: keyword order (`char unsigned`), three-keyword
 * array compound literals, casts to pointer-returning function pointers and to
 * inline-defined struct pointers, and a variable reusing a union tag's name. */
typedef long T;
struct A { union sa { int x; long y; } sa; };

static void *ident(void *p) { return p; }
static const char unsigned *first(const char unsigned *s) { return s; }

int
main(void)
{
	static const char unsigned s[2] = { 200, 1 };
	void *(*fp)(void *) = (void *(*)(void *))ident;
	int v = 7;
	unsigned long long *p = (unsigned long long *)(const unsigned long long [2]){ -1, 5 };
	union { int a; long b; } sa = { 0 }, ns[2] = { { 0 } };
	struct A q;

	q.sa.x = 3;
	if (*first(s) != 200)
		return 1;
	if (*(int *)fp(&v) != 7)
		return 2;
	if (p[1] != 5)
		return 3;
	if ((long)&((struct { char c; T x; } *)0)->x != 8)
		return 4;
	if (sizeof(struct { char c; } *) != sizeof(void *))
		return 5;
	if (sa.a + ns[1].a + q.sa.x != 3)
		return 6;
	return 0;
}
