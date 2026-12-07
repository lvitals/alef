/* `(void)(a, b)` - real C's everyday disabled-assertion-macro shape -
 * llex.c's own real trigger (unmodified Lua 5.4), `cast_void
 * (save_and_next(ls))` expanding to `(void)((save(ls,ls->current),
 * next(ls)))`, itself inside a larger comma-condition (this session's
 * own forexprlist fix).
 *
 * Term's own `'(' telist ')'` rule (parl.y) already disambiguates a
 * parenthesized comma-list from a real Alef tuple literal by checking
 * whether its first element is void-typed - but that check runs at
 * PARSE time, before typechk() has run, so it only catches a first
 * element whose type is known SYNTACTICALLY right there (a literal, a
 * cast) - never a plain function call (`bump()` below, genuinely
 * `void`-returning, but only knowable once its declaration has been
 * typechecked). Term's own heuristic guessed "real Alef tuple" instead
 * (OILIST) - reaching type.c's OCONV case wrapped in a cast to
 * `void`, which used to unconditionally treat ANY OILIST operand as a
 * compound-literal-style initializer, seeding the CAST's own target
 * type (void) onto it and failing with "initialiser type must be
 * complex VOID" (void isn't TADT/TUNION/TAGGREGATE).
 *
 * Fixed by recognizing this specific case (OILIST operand + a VOID
 * cast, together - nothing sensibly casts a real tuple's value away,
 * so this combination PROVES term's own guess was wrong) and
 * retagging the mis-tagged OILIST's own chain back to a real OCOMMA,
 * the same retagging term's own rule already does for the case it DOES
 * catch at parse time.
 *
 * Expected: the loop runs bump()+getcount() as its own condition's
 * side effect each pass (the getcount() result itself is unused -
 * cast to void - only `counter < 5` decides), incrementing counter to
 * 5. */
extern void exit(int);

static int counter;

static void bump(void)
{
	counter = counter + 1;
}

int getcount(void)
{
	return counter;
}

void main(void)
{
	int r;

	counter = 0;
	while(((void)((bump(), getcount()))), (counter < 5))
		;
	r = counter;
	exit(r);
}
