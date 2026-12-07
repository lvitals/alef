/*
 * The `...` formal parameter takes a variable number of arguments. It
 * must be the last parameter. <alef.h> includes <stdarg.h>, so the
 * portable way to read those arguments is the standard va_list/
 * va_start/va_arg/va_end, as in avg() below.
 *
 * The most common use doesn't read them at all: it hands them on to a
 * formatting function - vseprint, the original's doprint - which is how
 * wrappers around print are written; see logmsg(). User-installed
 * verbs (fmtinstall) work there too, reading their own argument with
 * va_arg(f->args, T).
 */
#include <alef.h>

int
avg(int n, ...)
{
	va_list ap;
	int i, tot;

	tot = 0;
	va_start(ap, n);
	for(i = 0; i < n; i++)
		tot += va_arg(ap, int);
	va_end(ap);
	return tot/n;
}

int
vsum(int n, ...)
{
	va_list ap;
	float tot;
	int i;

	tot = 0.0;
	va_start(ap, n);
	for(i = 0; i < n; i++)
		tot += va_arg(ap, float);
	va_end(ap);
	return (int)tot;
}

int
tagfmt(Fmt *f)
{
	return fmtprint(f, "<%s>", va_arg(f->args, byte*));
}

void
logmsg(byte *fmt, ...)
{
	va_list ap;
	byte buf[128], *p;

	va_start(ap, fmt);
	p = vseprint(buf, buf+sizeof(buf), fmt, ap);
	va_end(ap);
	*p = 0;
	print("log: %s\n", buf);
}

void
main(void)
{
	print("avg(1,2,3,4) = %d\n", avg(4, 1, 2, 3, 4));
	print("avg(10,20) = %d\n", avg(2, 10, 20));
	print("vsum(1.5,2.5,3.0) = %d\n", vsum(3, 1.5, 2.5, 3.0));

	fmtinstall('T', tagfmt);
	logmsg("%d + %d = %d %T", 2, 3, 5, "ok");
}
