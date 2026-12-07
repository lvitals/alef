/*
 * parl.y: the grammar. Every statement, declaration and expression
 * form of the reference manual's section 8 is accepted in context, and
 * malformed programs are refused with a syntax error rather than
 * mis-parsed or crashing the parser.
 */
#include "fe_harness.h"

static void
declarations(void)
{
	accepts("int a, b, *c, d[3];\nvoid main(void) { }\n", "variable lists, pointers, arrays");
	accepts("typedef aggr N;\naggr N { int v; N *next; };\nvoid main(void) { }\n",
		"forward typedef of an aggr");
	accepts("aggr P { int x; int y; } P;\nvoid main(void) { }\n", "trailing tag");
	accepts("union U { int i; float f; };\nvoid main(void) { }\n", "union");
	accepts("enum E { A, B = 5, C, };\nvoid main(void) { E e; e = C; }\n", "enum with values and trailing comma");
	accepts("adt S[T] { extern T v; T get(*S); };\nT S.get(S *s) { return s->v; }\nvoid main(void) { S[int] s; }\n",
		"parameterized adt and a method");
	accepts("int (*fp)(int);\nint *(*gp)(int*);\nvoid main(void) { }\n", "function-pointer declarators");
	accepts("(int, byte*) f(void) { return (1, \"a\"); }\nvoid main(void) { }\n", "tuple return type");
	accepts("tuple(int, byte*) f(void) { return (1, \"a\"); }\nvoid main(void) { }\n", "tuple keyword return type");
	accepts("void f(int, ...);\nvoid main(void) { }\n", "variadic prototype");
	accepts("typedef Poly;\nvoid main(void) { Poly p; p = (alloc Poly)1; }\n", "polymorphic typedef");
	accepts("private int x;\nextern int y;\nintern int z;\nvoid main(void) { }\n", "storage classes");
	accepts("chan(int)[4] c;\nchan(int, byte*) v;\nvoid main(void) { }\n", "buffered and variant channels");
}

static void
statements(void)
{
	accepts("void main(void) { int i; for(i = 0; i < 3; i++) { if(i) continue; else break; } }\n",
		"for, if/else, continue, break");
	accepts("void main(void) { int i; i = 0; while(i < 3) i++; do i--; while(i > 0); }\n",
		"while and do-while");
	accepts("void main(void) { int i; i = 1; switch(i) { case 1: i = 2; break; default: break; } }\n",
		"switch");
	accepts("void main(void) { int i; i = 0; top: i++; if(i < 3) goto top; }\n", "labels and goto");
	accepts("void main(void) { int i; while(1) { while(1) { break 2; } } i = 0; }\n", "break with a count");
	accepts("void main(void) { int i; for(i = 0; i < 2; i++) { while(1) continue 2; } }\n", "continue with a count");
	accepts("void main(void) { int x; !{ x = 1; } }\n", "guarded block");
	accepts("void main(void) { int x; rescue { x = 0; return; } x = 1; raise; }\n", "rescue and raise");
	accepts("void main(void) { int x; rescue e { return; } x = 1; raise e; }\n", "named rescue");
	accepts("void main(void) { int x; x = 1; check x == 1, \"msg\"; }\n", "check with a message");
	accepts("void main(void) { int a, b; par { a = 1; b = 2; } }\n", "par");
	accepts("void f(int x) { x++; }\nvoid main(void) { f(1); }\n", "a call statement");
	accepts("void main(void) { chan(int) c; int v; alloc c; alt { case v = <-c: break; case c <-= 1: break; } unalloc c; }\n",
		"alt with receive and send cases");
	accepts("typedef P;\nvoid main(void) { P v; v = (alloc P)1; typeof v { case int: break; default: break; } }\n",
		"typeof");
	accepts("int f(int n) { if(n == 0) become 0; become f(n-1); }\nvoid main(void) { }\n", "become");
	accepts("void g(chan(int) c) { c <-= 1; }\nvoid main(void) { chan(int) c; alloc c; proc g(c), g(c); task g(c); <-c; <-c; <-c; }\n",
		"proc and task lists");
}

static void
expressions(void)
{
	accepts("void main(void) { int a, b; a = 3; b = ((a + 1) * 2 - a / 3 % 2) << 1 >> 1 & 7 | 1 ^ 2; b = ~a; b = !a; b = -a; b = +a; }\n",
		"arithmetic, shifts, bitwise and unary operators");
	accepts("void main(void) { int a, b; a = 1; b = a < 2 && a > 0 || a <= 1 && a >= 1 && a == 1 && a != 2; }\n",
		"comparisons and logical operators");
	accepts("void main(void) { int a; a = 1; a += 1; a -= 1; a *= 2; a /= 2; a %= 3; a <<= 1; a >>= 1; a &= 7; a |= 8; a ^= 1; }\n",
		"compound assignments");
	accepts("void main(void) { int a[10], i; a[i=0::10] = i; }\n", "the iterator operator");
	accepts("aggr P { int x; };\nvoid main(void) { P p, *q; q = &p; p.x = 1; q->x = 2; }\n", "member access");
	accepts("void main(void) { int x; x = sizeof(int) + sizeof x; }\n", "sizeof");
	accepts("void main(void) { byte *s; s = \"abc\"; s = (byte*)s; }\n", "string and cast");
	accepts("typedef P;\nvoid main(void) { P a, b; a = (alloc P)1; b = zerox a; b := a; }\n", "zerox and :=");
	accepts("void main(void) { chan(int)[1] c; int ok; alloc c; ok = c?; ok = ?c; }\n", "can-send and can-receive");
	accepts("void main(void) { int a, b; (a, b) = (1, 2); }\n", "tuple construction and destructuring");
}

static void
errors(void)
{
	refuses("void main(void) { int x x; }\n", nil, "two names without a comma");
	refuses("void main(void) { if x { } }\n", nil, "if without parentheses");
	refuses("void main(void) { int x; x = ; }\n", nil, "missing expression");
	refuses("void main(void) { for(;;) }\n", nil, "missing loop body");
	refuses("aggr { int x; ;\n", nil, "unclosed aggr");
	refuses("void main(void) { alt { case 1: break; } }\n", "send or receive",
		"alt case without a channel operation (used to crash the C back end)");
	refuses("void main(void) { chan(int) c; alloc c; alt { case <-c: break; default: break; } }\n",
		"no default", "alt with a default (used to be dropped silently)");
	refuses("void main(void) { int a; a = (1, ; }\n", nil, "unclosed tuple");
	refuses("int f(int) { return 1 }\n", nil, "missing semicolon");
}

int
main(void)
{
	declarations();
	statements();
	expressions();
	errors();
	return fe_done("test_parl");
}
