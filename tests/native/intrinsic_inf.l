/* `Inf(1)`/`Inf(-1)` - libc `<math.h>` `HUGE_VAL` macro
 * (`#define HUGE_VAL (Inf(1))`), lmathlib.c's own real trigger,
 * unmodified Lua 5.4. `Inf()` (libalef/rt/posix/nan.c) is a real function
 * only for the C99+cc backend (part of every program via
 * libalefrt.a) - the native backend links nothing from libalefrt.a at
 * all, so it has no real implementation to call here (confirmed by
 * lua/'s own real link: 6l correctly reports "Inf" as a genuinely
 * undefined symbol - no real libc function named "Inf" exists to
 * dynamically import either). Lowered directly to the real IEEE754
 * double bit pattern instead (native.c's own new intrinsic() branch)
 * - the sign of the literal argument chooses which infinity, matching
 * real nan.c's own semantics.
 *
 * Expected: exit(7) - Inf(1) > 1e300 (true, +infinity) and
 * Inf(-1) < -1e300 (true, -infinity) both hold. */
extern double Inf(int);
extern void exit(int);

void main(void)
{
	double pos, neg;

	pos = Inf(1);
	neg = Inf(-1);
	if(pos > 1e300 && neg < -1e300)
		exit(7);
	exit(0);
}
