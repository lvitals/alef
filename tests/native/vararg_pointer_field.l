/* `va_arg`/`va_start` through a POINTER to a struct containing a
 * va_list field (`f->args`, not just `f.args` - vararg_struct_field.l's
 * own sibling test) - alef-cc/main.c's own real trigger, self-hosting this
 * project's own compiler through itself (Makefile.alef): VBconv(Fmt
 * *f), reading `va_arg(f->args, int)`. Confirms gen_expr()'s own
 * OVAARG/OVASTART cases (which used to reject anything but a bare
 * ONAME va_list operand outright) work correctly once relaxed to reuse
 * gen_expr()'s own general address computation for ANY expression
 * shape - `f->args` needs one more real pointer dereference (reaching
 * the struct through `f` itself) than `f.args` does, on top of the
 * same OIND-over-a-va_list-typed-member address computation
 * vararg_struct_field.l already covers on its own.
 *
 * Expected: exit(60) - 10+20+30, read back through the pointer. */
#include <stdarg.h>
extern void exit(int);

typedef struct Fmt {
	int nfmt;
	va_list args;
} Fmt;

int consume(Fmt *f)
{
	int a, b, c;

	a = va_arg(f->args, int);
	b = va_arg(f->args, int);
	c = va_arg(f->args, int);
	return a + b + c;
}

int caller(int dummy, ...)
{
	Fmt f;
	int r;

	va_start(f.args, dummy);
	r = consume(&f);
	va_end(f.args);
	return r;
}

void main(void)
{
	int r;

	r = caller(0, 10, 20, 30);
	exit(r);
}
