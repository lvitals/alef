/* Real ISO C's own ternary grammar (6.5.15) defines the TRUE branch
 * as a full comma-including `expression`, unlike the ELSE branch
 * (`conditional-expression`, no bare comma) - `a ? b, c : d` is legal
 * C, `a ? b : c, d` parses as `(a ? b : c), d` instead. vix/'s own
 * real, unmodified trigger (util.c's own `da_push()` macro):
 *
 *   #define da_push(vix, da) \
 *     ((da)->count == (da)->capacity \
 *       ? da_reserve(vix, da, 1), \
 *         (da)->data + (da)->count++ \
 *       : (da)->data + (da)->count++)
 *
 * - the TRUE branch is a real comma expression once macro-expanded,
 * never itself wrapped in its own parens. `expr` has no bare
 * (unparenthesized) comma alternative anywhere in this grammar (real
 * C's comma operator only reaches it through parens) - `forexprlist`
 * (`zfexpr`'s own rule, added for `for(;;)`'s own init/increment
 * clauses) is reused for the ternary's middle branch to fix this,
 * parl.y's own note (next to the grammar rule) has the full story.
 *
 * Expected: exit(1) - `a` incremented (side effect ran) and the
 * pointer written through correctly names `b`, not garbage. */
extern void exit(int);

void
main(void)
{
	int a, b, cond;
	int *p;

	a = 0;
	b = 5;
	cond = 1;

	p = cond ? a = a + 1, &b : &b;
	*p = 9;

	if (a != 1)
		exit(2);
	if (b != 9)
		exit(3);

	exit(1);
}
