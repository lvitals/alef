/* Alef's own `check` keyword (Tcheck) colliding with real C's
 * unrestricted identifier space, broadened past the first fix
 * (tests/native/check_identifier.l, only "right after a Ttypename")
 * - lparser.c's own real trigger (unmodified Lua 5.4), `static void
 * check (LexState *ls, int c) {...}`, a real FUNCTION named `check`.
 * The token right before it is `Tvoid`, a BUILTIN type keyword, not a
 * typedef'd Ttypename at all - the original fix's own peek only
 * checked for the latter.
 *
 * lex.c's own yylex() now peeks past EVERY base type keyword (Tint/
 * Tvoid/Tchar/... - not just Ttypename) for a following `check`, same
 * override/permanent-reclassification mechanism as before.
 *
 * Expected: check(3, 4) = 7, a real function named `check`. */
extern void exit(int);

static int check(int a, int b)
{
	return a + b;
}

void main(void)
{
	int r;

	r = check(3, 4);
	exit(r);
}
