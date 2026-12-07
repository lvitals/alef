/*
 * init.c: initializers of globals - scalars, arrays (sized from the
 * list, sparse), aggregates with nested braces, strings into byte
 * arrays, and the errors: too many initializers, non-constant values,
 * a designator where there is no array.
 */
#include "fe_harness.h"

static void
sizes(void)
{
	Sym *s;

	s = lookup("a");
	fe_say("a %d", s != nil && s->instance != nil ? s->instance->t->size : -1);
	s = lookup("str");
	fe_say("str %d", s != nil && s->instance != nil ? s->instance->t->size : -1);
}

static void
good(void)
{
	accepts("int x = 3;\nfloat f = 2.5e-1;\nbyte *s = \"hi\";\nvoid main(void) { }\n", "scalar initializers");
	reports("int a[] = { 1, 2, 3, 4, 5 };\nbyte str[] = \"four\";\nvoid main(void) { }\n", sizes,
		"a 20", "an array sized by its initializer");
	reports("int a[] = { 1, 2, 3, 4, 5 };\nbyte str[] = \"four\";\nvoid main(void) { }\n", sizes,
		"str 5", "a byte array sized by a string, NUL included");
	accepts("aggr P { int x; int y; };\naggr R { P min; P max; };\nR r = { { 1, 2 }, { 3, 4 } };\nvoid main(void) { }\n",
		"nested braces for nested aggregates");
	accepts("byte up[256] = { ['a'] 'A', ['b'] 'B', 'C' };\nvoid main(void) { }\n", "sparse array initializer");
	accepts("aggr P { int x; int y; };\nP p = { .y 7, .x 3 };\nvoid main(void) { }\n", "member designators");
	accepts("int g[2][2] = { { 1, 2 }, { 3, 4 } };\nvoid main(void) { }\n", "two-dimensional array");
	accepts("adt C { extern int n; void f(*C); };\nvoid C.f(C *c) { c->n = 0; }\nC c = { 5 };\nvoid main(void) { }\n",
		"an adt initialised past its methods");
}

static void
bad(void)
{
	refuses("int a[2] = { 1, 2, 3 };\nvoid main(void) { }\n", "too many", "too many array initializers");
	refuses("aggr P { int x; };\nP p = { 1, 2 };\nvoid main(void) { }\n", nil, "too many aggr initializers");
	refuses("int y;\nint x = y;\nvoid main(void) { }\n", nil, "a non-constant global initializer");
	refuses("int x = { [2] 1 };\nvoid main(void) { }\n", nil, "an array index on a scalar");
	refuses("int a[3] = 5;\nvoid main(void) { }\n", nil, "an array needs braces");
}

int
main(void)
{
	good();
	bad();
	return fe_done("test_init");
}
