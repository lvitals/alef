/*
 * fmtinstall(): user-defined print verbs reading their argument with
 * va_arg(f->args, T), honouring width/flags, and nesting print calls.
 */
#include <alef.h>

aggr Pt
{
	int	x;
	int	y;
};

int
Pfmt(Fmt *f)
{
	Pt *p;

	p = va_arg(f->args, Pt*);
	if(f->flags & FmtSharp)
		return fmtprint(f, "Pt{x=%d, y=%d}", p->x, p->y);
	return fmtprint(f, "(%d,%d)", p->x, p->y);
}

int
Bfmt(Fmt *f)
{
	int v, i;

	v = va_arg(f->args, int);
	for(i = 7; i >= 0; i--)
		fmtrune(f, v & (1<<i) ? '1' : '0');
	return 0;
}

void
main(void)
{
	Pt a, b;
	byte buf[64];

	a.x = 3; a.y = -4;
	b.x = 10; b.y = 20;
	fmtinstall('P', Pfmt);
	fmtinstall('B', Bfmt);
	print("%P and %P\n", &a, &b);
	print("%#P\n", &a);
	print("bits %B %B\n", 5, 255);
	snprint(buf, sizeof buf, "[%P|%s|%d]", &b, "mid", 7);
	print("%s\n", buf);
}
