/* A 16-byte INTEGER-class struct that does not fit in the remaining
 * integer argument registers is passed entirely on the stack, first
 * eightbyte at the lower address. The caller once pushed the two
 * eightbytes in the register order, so the callee saw them swapped
 * (vix's `cmd->cmd(vix, win, cmd, argv, sel, range)` dispatch). */
typedef struct { unsigned long start, end; } R;
static R mk(void) { R r = {3, 9}; return r; }
static int ok3(R r) { return r.start == 3 && r.end == 9; }
static int f4(void *a, void *b, void *c, void *d, R r) { return ok3(r); }
static int f5(void *a, void *b, void *c, void *d, void *e, R r) { return ok3(r); }
static int f6(void *a, void *b, void *c, void *d, void *e, void *f, R r) { return ok3(r); }
static int f7(void *a, void *b, void *c, void *d, void *e, void *f, R r, int tail) { return ok3(r) && tail == 42; }
int main(void)
{
	R r = {3, 9};
	void *p = 0;
	int (*fp)(void *, void *, void *, void *, void *, R) = f5;
	int ok = 1;

	ok &= f4(p, p, p, p, r);
	ok &= f5(p, p, p, p, p, r);
	ok &= f6(p, p, p, p, p, p, r);
	ok &= f7(p, p, p, p, p, p, r, 42);
	ok &= fp(p, p, p, p, p, r);
	ok &= f5(p, p, p, p, p, mk());
	ok &= f6(p, p, p, p, p, p, mk());
	ok &= f5(p, p, p, p, p, (R){3, 9});
	return !ok;
}
