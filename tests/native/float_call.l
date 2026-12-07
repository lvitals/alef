/* Float function call ABI (second slice of native-backend float
 * support) - parameters and arguments via XMM0-7 (classified
 * INDEPENDENTLY from integer/pointer arguments, real SysV rule -
 * `mixed(int, double, int)` below is exactly `lua_pushnumber(L, x)`'s
 * own real shape, a non-float arg surrounding a float one), and
 * return values via Xmm0 (the float "RAX").
 *
 * A real, separate bug this session found testing THIS exact shape:
 * `r = r + mixed(...);` - `r` (a float local) sits in Xmm0 at the
 * point the nested call to `mixed()` runs, and docall()'s own
 * argument/return traffic through Xmm0-7 clobbered it, since
 * gen_fexpr() (native.c) had no spillbelow()/restorebelow()
 * equivalent protecting an enclosing float operator's own live
 * registers the way gen_expr()'s OCALL case already does for the
 * integer side. Fixed with fspillbelow()/frestorebelow() (native.c,
 * new - the same idea, just SUB RSP+MOVSD instead of PUSH/POP, since
 * there's no such instruction for an XMM register).
 *
 * Expected: add2(3.0, 4.5) = 7.5; mixed(2, 1.5, 3) = 1.5+2+3 = 6.5;
 * r = 7.5 + 6.5 = 14.0. */
extern void exit(int);

double add2(double a, double b)
{
	return a + b;
}

double mixed(int n, double x, int m)
{
	return x + n + m;
}

void main(void)
{
	double r;

	r = add2(3.0, 4.5);
	r = r + mixed(2, 1.5, 3);

	exit((int)r);
}
