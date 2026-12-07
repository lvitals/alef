/*
 * decl.c: declarations and scope - redeclaration, undeclared names,
 * shadowing in nested blocks, typedefs, enums, adt methods and their
 * implicit receiver, function prototypes against definitions,
 * storage classes, unnamed parameters.
 */
#include "fe_harness.h"

static void
sizeof_arr(void)
{
	Sym *s;

	s = lookup("arr");
	fe_say("arr %d", s != nil && s->instance != nil ? s->instance->t->size : -1);
	s = lookup("g");
	fe_say("g %d", s != nil && s->instance != nil ? s->instance->t->size : -1);
}

static void
scopes(void)
{
	accepts("int x;\nvoid main(void) { int x; x = 1; { int x; x = 2; } }\n",
		"a local shadows a global, a nested block shadows the local");
	refuses("void main(void) { y = 1; }\n", "undefined", "an undeclared name");
	refuses("void main(void) { int x; int x; }\n", nil, "the same local declared twice");
	refuses("int f(void) { return 1; }\nint f(void) { return 2; }\n", nil, "a function defined twice");
	accepts("void main(void) { { int a; a = 1; } { int a; a = 2; } }\n",
		"sibling blocks reuse a name");
	refuses("void main(void) { { int a; a = 1; } a = 2; }\n", "undefined",
		"a block's local is gone after it");
}

static void
types(void)
{
	accepts("typedef int T;\ntypedef T *PT;\nvoid main(void) { T a; PT p; p = &a; }\n",
		"typedefs of typedefs");
	accepts("typedef int Fn(int);\nint f(int x) { return x; }\nvoid main(void) { Fn *p; p = f; }\n",
		"function typedef");
	reports("enum { A = 3, B, C = 10, D };\nint arr[D];\nvoid main(void) { }\n", sizeof_arr,
		"arr 44", "enum values count on from an explicit one (D == 11)");
	reports("aggr P { int x; lint y; };\nP g;\nvoid main(void) { }\n", sizeof_arr,
		"g 16", "an aggr's size includes alignment padding");
}

static void
functions(void)
{
	accepts("int f(int);\nint f(int a) { return a; }\nvoid main(void) { f(1); }\n",
		"a prototype then its definition");
	refuses("int f(int);\nint f(byte *a) { return 0; }\n", nil,
		"a definition that contradicts its prototype");
	accepts("int f(int, int b) { return b; }\nvoid main(void) { f(1, 2); }\n",
		"an unnamed parameter");
	accepts("adt C { extern int n; void inc(*C); int get(.C); };\n"
		"void C.inc(C *c) { c->n++; }\nint C.get(C c) { return c.n; }\n"
		"void main(void) { C c; c.n = 0; c.inc(); c.get(); }\n",
		"adt methods: pointer receiver and value receiver, both implicit");
	refuses("adt C { int n; };\nvoid main(void) { C c; c.n = 1; }\n", "hidden",
		"an adt member is private unless extern");
	refuses("adt C { int n; intern void f(*C); };\nvoid C.f(C *c) { c->n = 0; }\nvoid main(void) { C c; c.f(); }\n",
		nil, "an intern method is private to the adt");
	accepts("void main(int, byte**) { }\n", "main with unnamed parameters");
}

static void
classes(void)
{
	accepts("private int p;\nvoid main(void) { p = 1; }\n", "private global");
	refuses("private int p = 1;\nvoid main(void) { }\n", "private", "a private cannot be initialised");
	accepts("extern int e;\nint e;\nvoid main(void) { e = 1; }\n", "extern then definition");
	accepts("intern int i;\nvoid main(void) { i = 1; }\n", "intern global");
}

int
main(void)
{
	scopes();
	types();
	functions();
	classes();
	return fe_done("test_decl");
}
