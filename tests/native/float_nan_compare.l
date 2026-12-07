/* NaN comparisons via OLT/OLEQ/OGT/OGEQ (`<`/`<=`/`>`/`>=`) -
 * jumpfalse()/jumptrue()'s own float branch already special-cased
 * OEQ/ONEQ to check UCOMISD's own parity flag (PF, set whenever the
 * comparison is UNORDERED - one operand NaN) alongside the real
 * condition flag, but OLT/OLEQ/OGT/OGEQ fell through to a bare
 * `sixjump(op, label)` with no parity check at all. UCOMISD sets CF
 * for BOTH "below" and "unordered" alike, so AJLO/AJLOS/AJHI/AJHIS
 * (these four operators' own negated-or-direct op, all CF-based)
 * can't tell "genuinely below/above" apart from "unordered" on their
 * own - real IEEE754 says EVERY relational comparison with a NaN
 * operand is false, but this bug silently treated it as true half
 * the time (whichever way UCOMISD's CF happened to land).
 *
 * Found via unmodified Lua 5.4's own math.lua: `NaN < 0`, `NaN > x`,
 * `NaN <= x` (0/0, a real division producing NaN) all need to be
 * false - the exact real-world trigger, not a synthetic corner case.
 *
 * Expected: exit(0) - every one of the four relational operators
 * correctly returns false against a real NaN operand. */
extern void exit(int);

void main(void)
{
	double zero, nan;

	zero = 0.0;
	nan = zero / zero;

	if(nan < 0.0)
		exit(1);
	if(nan <= 0.0)
		exit(2);
	if(nan > 0.0)
		exit(3);
	if(nan >= 0.0)
		exit(4);
	if(0.0 < nan)
		exit(5);
	if(0.0 > nan)
		exit(6);

	exit(0);
}
