/*
 * type.c: the core of the type checker - expressions and assignments.
 * Operand types for each operator, pointer arithmetic, lvalues, member
 * access, nil, casts, conversions between integer widths and floats,
 * compound assignment, function calls through pointers.
 */
#include "fe_harness.h"

static void
operators(void)
{
	accepts("void main(void) { int a; float f; a = 3; f = a * 2.5 + 1; a = f; }\n",
		"integer/float mixing converts");
	accepts("void main(void) { int a[4], *p, *q; lint n; p = &a[0]; q = p + 2; n = q - p; n++; }\n",
		"pointer arithmetic");
	refuses("void main(void) { int *p, *q, *r; r = p + q; }\n", nil, "pointer + pointer");
	refuses("void main(void) { float f; f = 1.5; f = f % 2.0; }\n", nil, "% on floats");
	refuses("void main(void) { float f; f = 1.5; f = f << 1; }\n", nil, "<< on a float");
	refuses("aggr P { int x; };\nvoid main(void) { P a, b; a = a + b; }\n", nil, "+ on aggregates");
	accepts("void main(void) { byte b; sint s; uint u; lint l; b = 200; s = b; u = s; l = u; b = l; }\n",
		"conversions between every integer width");
	accepts("void main(void) { int a; a = 1; a += 2.5; a <<= 1; }\n", "compound assignments");
	accepts("void main(void) { int a, b; a = 1; b = !a + ~a + -a; }\n", "unary operators");
}

static void
lvalues(void)
{
	refuses("void main(void) { 1 = 2; }\n", "l-value", "a constant is no lvalue");
	refuses("void main(void) { int a; (a + 1) = 2; }\n", "l-value", "an expression is no lvalue");
	refuses("void main(void) { int a; &(a + 1); }\n", nil, "no address of an rvalue");
	accepts("void main(void) { int a, *p; p = &a; *p = 2; p[0] = 3; }\n", "indirection is an lvalue");
}

static void
members(void)
{
	accepts("aggr P { int x; int y; };\naggr Q { P; int z; };\nvoid main(void) { Q q; q.x = 1; q.z = 2; q.P.y = 3; }\n",
		"members, promoted members, member by type name");
	refuses("aggr P { int x; };\nvoid main(void) { P p; p.nope = 1; }\n", nil, "no such member");
	refuses("void main(void) { int a; a.x = 1; }\n", nil, "member of a non-aggregate");
	refuses("aggr P { int x; };\nvoid main(void) { P p; p->x = 1; }\n", nil, "-> on a non-pointer");
}

static void
misc(void)
{
	accepts("void main(void) { int *p; chan(int) c; p = nil; c = nil; if(p == nil && c == nil) p = nil; }\n",
		"nil for pointers and channels");
	accepts("void main(void) { byte *s; void *v; s = \"x\"; v = s; s = (byte*)v; }\n",
		"void* converts, casts back");
	refuses("void main(void) { int a; a = \"str\"; }\n", nil, "a string is no int");
	accepts("int f(int x) { return x; }\nvoid main(void) { int (*p)(int); p = f; (*p)(3); p(4); }\n",
		"calls through a function pointer");
	refuses("void main(void) { int a; a = 1; a(); }\n", nil, "calling an int");
	accepts("void main(void) { int n; n = sizeof(lint) + sizeof n; }\n", "sizeof type and expression");
}

int
main(void)
{
	operators();
	lvalues();
	members();
	misc();
	return fe_done("test_type");
}
