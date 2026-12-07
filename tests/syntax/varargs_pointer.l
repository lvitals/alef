/*
 * Grammar coverage (reference manual, section 8): `...` used as a pointer to the variable arguments (term: . . .): int, float and uncast slots.
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
int
avg(int n, ...)
{
	int i, tot;

	tot = 0;
	for(i = 0; i < n; i++)
		tot += ((int*)...)[i];
	return tot/n;
}
float
fsum(int n, ...)
{
	float *f, t;
	int i;

	f = (float*)...;
	t = 0.0;
	for(i = 0; i < n; i++)
		t += f[i];
	return t;
}
void
strs(int n, ...)
{
	void **p;
	int i;

	p = ...;		/* uncast: 8-byte words */
	for(i = 0; i < n; i++)
		print("%s ", (byte*)p[i]);
	print("\n");
}
void
main(void)
{
	print("%d %g\n", avg(3, 1, 2, 3), fsum(3, 0.5, 1.5, 2.25));
	strs(3, "a", "bc", "def");
}
