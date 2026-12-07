/* libc `<math.h>` `isfinite(x)` macro - `#define isfinite(x)
 * ((x) - (x) == 0)`. Self-hosting this project's own compiler
 * through itself (Makefile.alef) needed this: mpatof.c's own
 * `!isfinite(g)`.
 *
 * Not `isNaN`/`isInf` (this project's own runtime, libalefrt) - the
 * native backend (`-6`) links nothing from libalefrt.a at all
 * (native.c's own `Inf()`-intrinsic note), so this has to be fully
 * self-contained: finite-minus-itself is always exactly `0.0`,
 * `Inf - Inf` and `NaN - NaN` both produce NaN, and NaN compares
 * unequal to everything (including itself) under this project's own
 * NaN-safe float comparisons.
 *
 * Expected: exit(42) (1.5 is finite; Inf(1) isn't; 0.0/0.0 (NaN)
 * isn't). */
extern void exit(int);
extern double Inf(int);

void main(void)
{
	double a, b, c, zero;

	a = 1.5;
	b = Inf(1);
	zero = 0.0;
	c = zero / zero;

	if(!((a) - (a) == 0))
		exit(1);
	if((b) - (b) == 0)
		exit(2);
	if((c) - (c) == 0)
		exit(3);
	exit(42);
}
