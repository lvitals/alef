#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mpatof.h"

/*
 * Comparison tolerance for expect_ok(): mpatof() does its own
 * fixed-point-to-double reduction (see alef-cc/mpatof.c), so results can
 * differ from the literal's mathematical value by a few ULPs. A
 * relative tolerance covers ordinary magnitudes; the absolute term
 * only matters for the want==0 cases, where a relative tolerance is
 * meaningless.
 */
static const double RelTolerance = 1e-9;
static const double AbsTolerance = 1e-300;

/*
 * Digit count that overflows the mpatof() raw accumulator, which is
 * Mpprec*Mpscale = 36*29 = 1044 bits wide (see alef-cc/mpatof.c): any
 * string with more than 1044/log2(10) =~ 314 decimal digits overflows
 * it. Comfortably over that threshold, still small enough to keep the
 * test fast.
 */
static const int OverflowDigitCount = 400;

static int failures = 0;
static int checks = 0;

static void
expect_ok(const char *s, double want)
{
	double got;
	int rc;

	checks++;
	rc = mpatof((char*)s, &got);
	if(rc != 0) {
		fprintf(stderr, "FAIL: mpatof(%-20s) expected ok, got overflow\n", s);
		failures++;
		return;
	}
	if(fabs(got - want) > fabs(want) * RelTolerance + AbsTolerance) {
		fprintf(stderr, "FAIL: mpatof(%-20s) = %.17g, want %.17g\n", s, got, want);
		failures++;
	}
}

static void
expect_bad(const char *s)
{
	double got;
	int rc;

	checks++;
	rc = mpatof((char*)s, &got);
	if(rc == 0) {
		fprintf(stderr, "FAIL: mpatof(%-20s) expected overflow/bad, got %.17g\n", s, got);
		failures++;
	}
}

/* build a string of n copies of c; caller frees the result */
static char *
repeat(char c, int n)
{
	char *s;

	s = malloc((size_t)n + 1);
	memset(s, c, (size_t)n);
	s[n] = 0;
	return s;
}

int
main(void)
{
	char *big;

	/* plain integers and zero */
	expect_ok("0", 0.0);
	expect_ok("000", 0.0);
	expect_ok("1", 1.0);
	expect_ok("123", 123.0);

	/* an empty literal is zero digits, which this grammar accepts as 0 */
	expect_ok("", 0.0);

	/* sign, and whitespace tolerated between the sign and the digits */
	expect_ok("-123", -123.0);
	expect_ok(" 123", 123.0);
	expect_ok("\t123", 123.0);
	expect_ok("+123", 123.0);
	expect_ok("- 1", -1.0);
	/* repeating '-' just re-sets the same sign flag, it doesn't toggle */
	expect_ok("--1", -1.0);

	/* decimal point, with and without fractional digits */
	expect_ok("123.456", 123.456);
	expect_ok("0.5", 0.5);
	expect_ok(".5", 0.5);
	expect_ok("5.", 5.0);
	expect_ok("0.000", 0.0);
	expect_ok("-0.5", -0.5);

	/*
	 * A second '.' restarts the fractional-digit counter (dp) instead
	 * of erroring, so only digits after the *last* '.' count as
	 * fractional: "1.2.3" parses all of "123" into the accumulator,
	 * then divides by 10^1 (one digit, "3", after the final '.').
	 */
	expect_ok("1.2.3", 12.3);

	/* exponent notation: 'e'/'E', explicit '+', '-', bare digits */
	expect_ok("1e3", 1000.0);
	expect_ok("1E3", 1000.0);
	expect_ok("1.5e3", 1500.0);
	expect_ok("1e+3", 1000.0);
	expect_ok("1e-3", 0.001);
	/* space/tab inside the exponent is skipped, not a terminator */
	expect_ok("1e 3", 1000.0);
	expect_ok("1e\t3", 1000.0);
	/* 'e' with no digits at all: exponent stays 0 */
	expect_ok("1e", 1.0);
	/* a non-digit, non-sign, non-space byte ends the exponent scan */
	expect_ok("1ex", 1.0);

	/* malformed input -> bad */
	expect_bad("abc");
	expect_bad("x1");

	/* raw-accumulator overflow (see OverflowDigitCount) */
	big = repeat('9', OverflowDigitCount);
	expect_bad(big);
	free(big);

	/*
	 * Underflow to zero: a huge negative exponent drives the dp>0
	 * branch's ldexp() scale factor far below the smallest double,
	 * hitting the `d2 == 0` guard. Only 2 raw digits are parsed, so
	 * the raw-accumulator overflow above never fires first.
	 */
	expect_bad("1.5e-500");

	/*
	 * Multiply-path overflow: a huge positive exponent with dp<=0
	 * drives mppow(&a, 10, -dp) past the raw-accumulator overflow
	 * threshold, hit via mptof() failing in the dp<=0 `else` branch.
	 */
	expect_bad("1e400");

	/*
	 * mptof() reads its Mp limbs 29 bits at a time (Mpscale): a
	 * magnitude under ~2^29 (~9-10 decimal digits) only ever
	 * populates the first limb, so the loop that folds in the
	 * remaining limbs (and its own overflow check) never runs above.
	 * A raw value spanning multiple limbs, but still well inside
	 * double range, exercises that loop's ordinary (non-overflow)
	 * path.
	 */
	expect_ok("123456789012.5", 123456789012.5);

	/*
	 * dp>0 branch, first mptof(&a, &d1) call: the *raw* parsed value
	 * (integer + fractional digits together, before any dp scaling)
	 * exceeds DBL_MAX (~1.7977e308, i.e. ~309 decimal digits) while
	 * staying under the raw-accumulator's own ~314-digit overflow
	 * threshold, and dp>0 requires at least one fractional digit —
	 * so this hits mptof()'s overflow *return*, not mpatof's earlier
	 * `a.ovf` guard. Verified empirically (see the bisection probe
	 * notes): 308 digits alone is still finite, 309 overflows.
	 */
	big = repeat('9', 308);
	{
		char *lit = malloc(strlen(big) + 3);
		sprintf(lit, "%s.9", big);
		expect_bad(lit);
		free(lit);
	}
	free(big);

	/*
	 * dp>0 branch, second mptof(&a, &d2) call (the 5**dp fixed-point
	 * conversion): dp>~440 overflows 5**dp itself. Getting there
	 * without tripping the `d2==0` underflow guard on the *previous*
	 * line needs the raw value's own magnitude (ex, from frexp(d1))
	 * to keep `ex - 3*dp` inside the representable range, so the
	 * literal needs many integer digits pushing ex up. Found by
	 * bisection, verified against this exact binary (see probe notes
	 * next to this test): 250 integer digits, dp=455 (via a fixed
	 * "e-450" exponent) lands past the 5**dp overflow threshold while
	 * the first mptof/d2 checks above it still succeed.
	 */
	big = repeat('9', 250);
	{
		char *lit = malloc(strlen(big) + sizeof(".00000e-450"));
		sprintf(lit, "%s.00000e-450", big);
		expect_bad(lit);
		free(lit);
	}
	free(big);

	/*
	 * dp>0 branch, final `d1 == 0` check: the combined result
	 * (raw-value / 10**dp, via the 5**dp/2**dp decomposition) itself
	 * underflows to zero, while 5**dp stays finite (dp<440) and the
	 * earlier d2 check also stays finite. Found by bisection: a
	 * single-digit mantissa keeps ex small, so dp=340 is already past
	 * where the division underflows but nowhere near the 5**dp
	 * overflow threshold.
	 */
	expect_bad("9.0e-340");

	printf("%d/%d checks passed\n", checks - failures, checks);
	return failures != 0;
}
