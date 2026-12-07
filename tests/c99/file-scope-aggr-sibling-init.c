/* `struct S {...} st, *sp = &st;` at file scope: a later declarator's
 * initializer names an earlier one of the same anonymous-body decl.
 * Used to fail "undefined variable st" and then crash alefc. */
#include <stdio.h>

struct S { int a; } st, *sp = &st;
static union { int i; char c[4]; } u, *up = &u;
enum { A = 1, B } e = B, *ep = &e;

int main(void)
{
	sp->a = 3;
	up->i = 5;
	if (st.a != 3 || u.i != 5 || *ep != 2) {
		printf("bad: %d %d %d\n", st.a, u.i, *ep);
		return 1;
	}
	printf("ok\n");
	return 0;
}
