/* Real integer division and modulo (17/5=3 rem 2) - gen_expr()'s new
 * ODIV/OMOD case. amd64's IDIV needs the dividend/remainder pinned to
 * RAX/RDX (six.h's own ACWD/AIDIV note) - only correct here because
 * this runs at expression depth 0, where scratch[0]/scratch[1]
 * already ARE Rax/Rcx (this case's own note in native.c). Expected:
 * 3*10+2 = 32. */
extern void exit(int);

void main(void)
{
	int a;
	int b;
	int q;
	int m;

	a = 17;
	b = 5;
	q = a / b;
	m = a % b;
	exit(q * 10 + m);
}
