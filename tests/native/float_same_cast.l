/* `(double)doubleexpr` - a real, genuine SAME-type cast, entirely
 * ordinary real C (not something the front end optimizes away) -
 * lobject.c's own real trigger, unmodified Lua 5.4: `cast_num(va_arg
 * (argp, l_uacNumber))`, `cast_num` expanding to `(lua_Number)(...)`,
 * where `l_uacNumber` and `lua_Number` are the same real type.
 *
 * A real bug this session found testing this exact shape:
 * gen_fexpr()'s own OCONV case unconditionally treated its operand as
 * an INTEGER needing CVTSI2SD - when the operand is ALREADY TFLOAT
 * (as it always is for a same-type cast), handing it to gen_expr()
 * (which has no idea what to do with a float node) instead crashed
 * into gen_expr()'s own defensive "va_arg de ponto flutuante" guard,
 * since the operand here happens to be a float va_arg call. Fixed by
 * checking for this case first and simply recursing through
 * gen_fexpr() directly - a same-type cast is always a no-op.
 *
 * Uses the exact real shape (a same-type cast wrapping a float
 * va_arg, itself the argument to a function call - setval() below,
 * matching lobject.c's own `setfltvalue(&num, cast_num(va_arg(...)))`)
 * rather than a simpler standalone cast, since the bug only manifests
 * with va_arg specifically as the miscompiled operand.
 *
 * Expected: 1.5 + 2.5 + 3.0 = 7.0. */
#include <stdarg.h>
extern void exit(int);

void setval(double *dst, double v)
{
	*dst = v;
}

double sumcast(int n, ...)
{
	va_list ap;
	double total, tmp;
	int i;

	va_start(ap, n);
	total = 0.0;
	for(i = 0; i < n; i = i + 1){
		setval(&tmp, (double)va_arg(ap, double));
		total = total + tmp;
	}
	va_end(ap);
	return total;
}

void main(void)
{
	double r;

	r = sumcast(3, 1.5, 2.5, 3.0);
	exit((int)r);
}
