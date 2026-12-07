/* Real C's comma operator used directly as a `while`/`do...while`/`if`
 * controlling expression - llex.c's own real trigger (unmodified Lua
 * 5.4), `next(ls)`'s own macro (`(ls->current = ...)`) combined with a
 * loop like `while (cast_void(save_and_next(ls)), lisxdigit(ls->current))`.
 *
 * A previous fix (parl.y's own `forexprlist`, for `for(;;)`'s init/
 * increment clauses - lapi.c's own `for(; from < to; from++, to--)`)
 * deliberately left `while`/`if`'s own controlling expression as a
 * plain `expr` (which excludes the comma operator - that's `telist`'s
 * own job, only reachable inside an EXTRA, dedicated pair of parens),
 * reasoning a comma-chained condition was "legal C but vanishingly
 * rare". llex.c proves that wrong for `while` specifically. Fixed by
 * using `forexprlist` (already built, already producing a correct
 * OCOMMA chain) for `while`/`do...while`/`if`'s own condition too -
 * no new backend code needed at all: jumpfalse()/jumptrue()'s own
 * existing `default` case already falls back to gen_expr()'s own
 * OCOMMA-as-a-value case (added earlier for an unrelated reason),
 * which already runs the left side for its side effect and evaluates
 * the right side as the real condition.
 *
 * Expected (by hand): the `while` loop increments i then tests i<5,
 * summing i itself each pass through the body FIRST (0+1+2+3+4=10,
 * since the body's own `r = r + i` always sees i BEFORE that pass's
 * own increment - the classic `next()`-then-test order) -> r=10; the
 * `do...while` sums i BEFORE each increment (0+1+2=3) -> r=3; the
 * `if` adds 100 then +1 -> r=104. Combined into one program: 10, then
 * a fresh r=0 for the do-while+if part giving 104 - reported as
 * 10*1000+104 = 10104, truncated mod 256 by exit() = 120. */
extern void exit(int);

void main(void)
{
	int i, r, r2;

	i = 0;
	r = 0;
	while(((void)(i = i + 1)), (i < 5))
		r = r + i;

	i = 0;
	r2 = 0;
	do {
		r2 = r2 + i;
	} while((i = i + 1), (i < 3));

	if((r2 = r2 + 100), (r2 > 0))
		r2 = r2 + 1;

	exit((r*1000 + r2) % 256);
}
