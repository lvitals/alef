/* Real C varargs (`va_list`/`va_start`/`va_arg`/`va_end`) - the
 * System V AMD64 ABI's own register-save-area convention, implemented
 * for the first time this session: `...` in a function's own
 * parameter list forces ALL SIX integer/pointer argument registers to
 * spill into a fixed 48-byte area at function entry (regardless of
 * how many are actually named), and va_start initializes `ap`'s own
 * 4 fields (gp_offset/fp_offset/overflow_arg_area/reg_save_area) from
 * that - see native.c's own curregsavebase/curgpoffset notes.
 *
 * sum3: exercises the REGISTER path only (fixed=1 register, a/b/c=3
 * more - all 4 fit in the 6 available, gp_offset never reaches 48).
 * manyargs: exercises the OVERFLOW (stack) path too - fixed(1) + 8
 * more va_args = 9 total registers' worth needed, only 6 exist, so
 * va_arg #6-8 (0-indexed) come from the STACK instead - this is also
 * what found docall()'s own pre-existing >6-argument gap (a call with
 * more than 6 total arguments needs real stack-passed arguments, a
 * separate, general fix this same session made along the way).
 *
 * Expected: (106==106) + (36==36)*2 = 3. */
#include <stdarg.h>
extern void exit(int);

int
sum3(int fixed, ...)
{
	va_list ap;
	int a, b, c;

	va_start(ap, fixed);
	a = va_arg(ap, int);
	b = va_arg(ap, int);
	c = va_arg(ap, int);
	va_end(ap);
	return fixed + a + b + c;
}

int
manyargs(int fixed, ...)
{
	va_list ap;
	int total, i, v;

	va_start(ap, fixed);
	total = fixed;
	for(i = 0; i < 8; i = i + 1){
		v = va_arg(ap, int);
		total = total + v;
	}
	va_end(ap);
	return total;
}

void main(void)
{
	int r1, r2;

	r1 = sum3(100, 1, 2, 3);
	r2 = manyargs(0, 1, 2, 3, 4, 5, 6, 7, 8);
	exit((r1==106) + (r2==36)*2);
}
