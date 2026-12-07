/* A compound assignment used as a VALUE, not just a bare statement -
 * ldump.c's own real trigger (unmodified Lua 5.4), `while((x >>= 7)
 * != 0)`. No compound-assignment operator (OADDEQ/.../ORSHEQ/OLSHEQ/
 * ODIVEQ/OMODEQ) had a value-producing case in gen_expr() at all
 * before this - only gen_stmt()'s own bare-statement ones existed.
 *
 * Refactored the three gen_stmt() implementations (docompoundarith()/
 * docompoundshift()/docompounddiv(), native.c) into shared functions
 * that return the final register, called from BOTH gen_stmt() (which
 * discards it) and gen_expr()'s own new cases (which move it into
 * scratch[depth] via compoundvalue() - matching real C's own rule
 * that a compound-assignment EXPRESSION's type is the lvalue's own
 * narrow type, not the wider one the operation actually ran at).
 *
 * Covers all three families: `>>=` inside a `while` condition (the
 * real trigger shape), `+=` as a plain sub-expression, and `*=`
 * through a pointer lvalue (`*p *= n`) as a sub-expression.
 *
 * Expected (by hand): x=200, `x >>= 1` in the loop condition runs
 * until x reaches 0 - 7 iterations where the body still executes
 * (200->100->50->25->12->6->3->1, the 8th shift making x 0 stops the
 * loop before its own body runs) -> n=7. r=n=7; r=r*100+(y+=3)
 * (y=5->8) = 708; r=r*100+(*p*=4) (*p=10->40) = 70840; 70840 mod 256
 * = 184. */
extern void exit(int);

void main(void)
{
	unsigned int x;
	int y, n, r;
	int arr[1];
	int *p;

	x = 200;
	n = 0;
	while((x >>= 1) != 0)
		n = n + 1;
	r = n;

	y = 5;
	r = r*100 + (y += 3);

	arr[0] = 10;
	p = &arr[0];
	r = r*100 + (*p *= 4);

	exit(r % 256);
}
