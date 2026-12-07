/* Real pointers: &x (OADDR - a global's address is a compile-time
 * constant, ALEA for a local's - see native.c's own note), passed as
 * an ordinary int* argument, written through with *p = ... (OASGN's
 * own OIND case) inside a DIFFERENT function than the one that took
 * the address, then read back as a plain global (gen_expr()'s own
 * ONAME case, unrelated to any of this) - a real round trip through
 * every piece added this session: OADDR, OIND as both an rvalue and
 * an lvalue, and asm6.c's encmem() honoring an arbitrary base
 * register instead of only ever RBP. Expected: 99. */
extern void exit(int);

int x;

void set_via_ptr(int *p)
{
	*p = 99;
}

void main(void)
{
	int *p;

	x = 1;
	p = &x;
	set_via_ptr(p);
	exit(x);
}
