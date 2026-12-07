/* Whole-struct assignment (`a = b;`, both sides real aggregates) -
 * lcode.c's own real `swapexps()` trigger: `expdesc temp = *e1; *e1 =
 * *e2; *e2 = temp;`. addrof()/copystruct() (new) compute both sides'
 * REAL addresses and copy the struct's own bytes in 8/4/2/1-byte
 * chunks, whatever fits - no per-field knowledge needed.
 *
 * A second, real bug found only by actually RUNNING this (not by
 * inspection, and not caught by compiling alone - this test had to
 * work around a genuinely unrelated-looking "buffer insuficiente"
 * failure in EXECUTABLE mode before it could even be verified):
 * `n->t->class` (Global/Internal/External/...) is unreliable for an
 * AGGREGATE-typed NAME specifically - a plain local `struct S x;`
 * came back class==External (confirmed with gdb), even though
 * `n->ti->class` correctly said Automatic. Every place this file
 * checks `t->class` to decide "local or not" (gen_expr()'s ONAME
 * case, storeto(), OADDR, and this session's own new addrof()) now
 * checks `ti->class` FIRST via a shared islocalvar() helper - a real
 * local always wins outright.
 *
 * swapS swaps two whole structs (including a byte field, `c`) through
 * pointers - matches swapexps()'s own exact shape.
 * Expected: all six fields swapped correctly -> 63. */
extern void exit(int);

typedef struct S S;
struct S {
	int a;
	int b;
	byte c;
};

void
swapS(S *e1, S *e2)
{
	S temp;

	temp = *e1;
	*e1 = *e2;
	*e2 = temp;
}

void main(void)
{
	S x, y;

	x.a = 1; x.b = 2; x.c = 3;
	y.a = 10; y.b = 20; y.c = 30;
	swapS(&x, &y);
	exit((x.a==10) + (x.b==20)*2 + (x.c==30)*4 + (y.a==1)*8 + (y.b==2)*16 + (y.c==3)*32);
}
