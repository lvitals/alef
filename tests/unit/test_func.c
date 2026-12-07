/*
 * func.c: function calls - argument counts and types against the
 * prototype, promotion of arguments, `...`, polymorphic parameters
 * (a value boxed on the way in), tuple arguments and results, returns
 * against the declared result, calls to undeclared functions.
 */
#include "fe_harness.h"

static void
calls(void)
{
	accepts("int f(int a, byte *s) { return a; }\nvoid main(void) { f(1, \"s\"); }\n", "matching call");
	refuses("int f(int a, int b) { return a; }\nvoid main(void) { f(1); }\n", nil, "too few arguments");
	refuses("int f(int a) { return a; }\nvoid main(void) { f(1, 2); }\n", nil, "too many arguments");
	refuses("int f(int *p) { return 0; }\nvoid main(void) { f(\"s\"); }\n", nil, "an argument of the wrong type");
	accepts("float f(float x) { return x; }\nvoid main(void) { f(1); }\n", "an int argument promoted to float");
	accepts("int f(int n, ...) { return n; }\nvoid main(void) { f(1); f(2, 3, \"x\", 4.5); }\n", "variadic calls");
	refuses("void main(void) { nosuch(1); }\n", nil, "calling an undeclared function");
	accepts("int f(tuple(int, int) t) { int a, b; (a, b) = t; return a + b; }\nvoid main(void) { f((1, 2)); }\n",
		"a tuple argument");
}

static void
returns(void)
{
	accepts("(int, byte*) f(void) { return (1, \"x\"); }\nvoid main(void) { int a; byte *s; (a, s) = f(); }\n",
		"a tuple result");
	refuses("int f(void) { return \"x\"; }\nvoid main(void) { }\n", nil, "returning the wrong type");
	refuses("int f(void) { return; }\nvoid main(void) { }\n", nil, "a missing return value");
	refuses("void f(void) { return 1; }\nvoid main(void) { }\n", nil, "a value from a void function");
}

static void
poly(void)
{
	accepts("typedef P;\nint f(P v) { typeof v { case int: return v; default: return 0; } }\nvoid main(void) { f((alloc P)3); }\n",
		"a polymorphic argument");
	accepts("adt S[T] { extern int n; extern T d[4]; void push(*S, T); };\n"
		"void S.push(S *s, T v) { s->d[s->n++] = v; }\n"
		"void main(void) { S[int] s; s.n = 0; s.push(3); }\n",
		"a bound T parameter boxes its argument");
	refuses("adt S[T] { extern T d; void set(*S, T); };\nvoid S.set(S *s, T v) { s->d = v; }\n"
		"void main(void) { S[int] s; s.set(\"x\"); }\n", nil,
		"a bound T parameter rejects another type");
}

int
main(void)
{
	calls();
	returns();
	poly();
	return fe_done("test_func");
}
