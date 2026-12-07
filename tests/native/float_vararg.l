/* `va_arg` of a float type (`double`) - lobject.c's own real trigger,
 * unmodified Lua 5.4 (`va_arg` of `lua_Number`). Real SysV rule:
 * fp_offset/gp_offset advance INDEPENDENTLY (each FLOAT register-save
 * slot is 16 bytes, not 8, even though a `double` only ever uses the
 * low 8 - six_func()'s own note on why), and a variadic function's own
 * prologue now spills BOTH the GP (48 bytes) and FP (128 bytes) parts
 * of the real register-save area unconditionally, not just GP.
 *
 * A real, separate bug this session found testing `mixedvar()`'s own
 * shape (int and float va_arg CALLS used directly as sub-expressions,
 * not first stored to a plain local): gen_fexpr()'s own OVAARG case
 * does its own internal GP-register address arithmetic (ap/t0/t1) at
 * FIXED scratch[0..2], with no idea it might be nested inside a larger
 * int expression that already has something live there (`total`'s own
 * running sum, clobbered by va_arg's own bookkeeping mid-loop). Fixed
 * by wrapping gen_expr()'s own float-to-int OCONV case (the one place
 * a nested `(int)va_arg(ap, double)` reaches gen_fexpr() from an
 * enclosing int expression) with spillbelow()/restorebelow(), the same
 * "needs the whole scratch[] array to itself" protection OCALL/OCOND/
 * ... already get elsewhere in this file.
 *
 * Expected: sumvar(3, 1.5, 2.5, 3.0) = 7.0 (float-only varargs);
 * mixedvar(2, 10, 1.5, 20, 2.5) = (10+1)+(20+2) = 33 (int/float
 * alternating, each va_arg() call used directly inline, the shape
 * that found the bug above). (int)7.0 + 33 = 40. */
#include <stdarg.h>
extern void exit(int);

double sumvar(int n, ...)
{
	va_list ap;
	double total;
	int i;

	va_start(ap, n);
	total = 0.0;
	for(i = 0; i < n; i = i + 1)
		total = total + va_arg(ap, double);
	va_end(ap);
	return total;
}

int mixedvar(int n, ...)
{
	va_list ap;
	int total;
	int i;

	va_start(ap, n);
	total = 0;
	for(i = 0; i < n; i = i + 1){
		total = total + va_arg(ap, int);
		total = total + (int)va_arg(ap, double);
	}
	va_end(ap);
	return total;
}

void main(void)
{
	double r;
	int r2;

	r = sumvar(3, 1.5, 2.5, 3.0);
	r2 = mixedvar(2, 10, 1.5, 20, 2.5);

	exit((int)r + r2);
}
