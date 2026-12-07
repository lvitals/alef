/* `/=`/`%=` (ODIVEQ/OMODEQ) - lcode.c's own real trigger (a genuine
 * `%=` on an `int` local). IDIV's own fixed-RAX/RDX dance (see
 * gen_expr()'s ODIV/OMOD case) composed with the read-modify-write
 * shape every other compound-assignment operator already had - see
 * native.c's own ODIVEQ/OMODEQ case, just after ORSHEQ/OLSHEQ.
 *
 * Covers: `int %=`/`int /=`, a `long` (wider width) `%=`, and `%=`
 * through a pointer lvalue (`p->v %= n`, exercising the OIND branch,
 * whose pointer must survive CWD/IDIV clobbering Rax/Rcx/Rdx - kept
 * in Rbx/scratch[3] instead, one register further out than `<<=`'s
 * own OIND branch needs, since IDIV eats one more fixed register than
 * a shift does).
 *
 * Expected (by hand, then truncated to a byte the same way exit()
 * always does): 17%5=2, then 17/5=3 -> r=203; 1000000007%97=41 ->
 * r=2030041; struct field 23%6=5 via pointer -> r=2030046, truncated
 * mod 256 = 222. */
extern void exit(int);

struct S { int v; };

void main(void)
{
	int a, b, r;
	long la, lb;
	struct S s;
	struct S *p;

	a = 17; b = 5;
	a %= b;
	r = a;

	a = 17; b = 5;
	a /= b;
	r = r*100 + a;

	la = 1000000007; lb = 97;
	la %= lb;
	r = r*10000 + (int)la;

	s.v = 23;
	p = &s;
	p->v %= 6;
	r = r + p->v;

	exit(r);
}
