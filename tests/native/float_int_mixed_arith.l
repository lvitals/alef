/* `float`/`long`/`ulong` mixed arithmetic - two related, genuinely
 * pre-existing bugs (both found chasing the SAME real trigger,
 * unmodified Lua 5.4's lmathlib.c: `#define scaleFIG (l_mathop(0.5) /
 * ((Rand64)1 << (FIGS - 1)))`, `Rand64` an unsigned long, `FIGS` 52).
 *
 * 1) `tcom.h`'s `moptype`/`logtype` arithmetic-conversion tables
 * (ported from Plan9-Archive/alef, indexed by type) had a genuinely
 * ASYMMETRIC gap: `TLINT`/`TLUINT`'s own `TFLOAT` column was already
 * correctly filled in (promotes to `TFLOAT`), but `TFLOAT`'s own
 * `TLINT`/`TLUINT` columns were left at 0 (invalid) - so `long_expr +
 * float_expr` worked, but `float_expr + long_expr` failed with "bad
 * pointer math FLOAT <op> ULINT" (real C requires both orderings to
 * work identically). Fixed by filling in the missing entries the same
 * way every other arithmetic-type column in that row already is.
 *
 * 2) tree.c's own constant-folding locals - `foldop()`'s `li`/`ri`
 * and `convop()`'s `v` - were declared `int` (32 bits), silently
 * truncating any REAL 64-bit constant (`Node.ival` itself is already
 * `long`) the moment it was read into them. `(1UL << 52)`'s own
 * constant-folded VALUE has all-zero LOW 32 bits (52 >= 32), so it
 * silently became 0 when read into `convop()`'s own truncated `v` for
 * an enclosing cast, or `foldop()`'s own `rf = r->ival` for the
 * division right above it - "division by zero constant" fired on a
 * divisor that was never actually zero. Fixed by widening both to
 * `long`.
 *
 * Expected: `0.5 / (1UL << 52)` (a tiny, correctly non-zero double,
 * 2^-53) times `1UL << 53` gives back `1.0` exactly - both the
 * reversed-operand-order arithmetic AND the correct (non-truncated)
 * 64-bit shift constant are exercised together. `r > 0.99 && r <
 * 1.01` -> 1. */
extern void exit(int);

void main(void)
{
	double lo;
	double r;

	lo = 0.5 / ((unsigned long)1 << 52);
	r = lo * ((unsigned long)1 << 53);
	if(r > 0.99 && r < 1.01)
		exit(1);
	exit(0);
}
