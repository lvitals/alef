/* `__builtin_va_list` - a GCC/Clang compiler builtin TYPE, not a real
 * declaration - musl's own real <bits/alltypes.h>: `typedef
 * __builtin_va_list va_list;` (real trigger for <stdarg.h>/
 * <stdio.h>/<wchar.h>). `builtinvalisttype()` (decl.c) builds the
 * exact same TAGGED 24-byte aggregate `system <stdarg.h>`'s own
 * real, already-tested `aggr va_list { lint b[3]; }` does, directly
 * in C (`buildtype()`, the same function a real `aggr Tag {...}`
 * body goes through) rather than needing any actual parsing.
 *
 * TAGGED "va_list" from the start, not anonymous-then-typedef'd - a
 * real, confirmed mistake an earlier version of this fix made
 * (`builtinvalisttype()`'s own header note has the full story):
 * `agunshape()`/`newtype()` never retroactively assign a tag to an
 * anonymous type just because a LATER, separate `typedef` aliases it
 * - `native.c`'s own varargs codegen (`isvalisttype()`) recognizes a
 * `va_list` purely by `t->tag->name == "va_list"`, so an anonymous
 * version parsed fine but FAILED AT COMPILE TIME with "tipo de 24
 * bytes ainda não suportado" the moment a real `va_start`/`va_arg`
 * sequence tried to use it - caught by this exact functional test,
 * not by parsing alone.
 *
 * Expected: 106 (100+1+2+3) - the same real register-save-area
 * varargs path `vararg_basic.l` (this same directory) already
 * exercises via `system <stdarg.h>`'s own `aggr va_list`, but through
 * `__builtin_va_list` instead. */
typedef __builtin_va_list va_list;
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

void main(void)
{
	exit(sum3(100, 1, 2, 3));
}
