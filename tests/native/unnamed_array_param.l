/* Unnamed array function parameter with NO pointer at all (`Type
 * [N]`) - musl's own real <stdlib.h>: `double erand48(unsigned short
 * [3]);` and 3 siblings (`nrand48`/`jrand48`/`seed48`). `arg`'s own
 * pre-existing array-parameter alternative (`xtname indsp arrayspec`,
 * parl.y) always required `indsp` - at least one `*` - so a bare
 * `[...]` right after the type with no indirection at all had no
 * alternative to reduce through.
 *
 * Fixing this collided with Alef's OWN native polymorphic ADT
 * variant-instantiation syntax (`xtname`'s own `Ttypename '['
 * variant ']'`, e.g. `Stack[int] s;`) - a real LALR(1) ambiguity
 * (confirmed with `bison -Wcounterexamples`), resolved with lexer
 * feedback (`lex.c`'s `yylex_()`, the `t2 == '['` branch and its
 * `unsigned short`-shaped sibling just after it): a `[` immediately
 * followed by a raw `Tconst` can never be `variant` (always a type),
 * so it's unambiguously an array size, reclassified to a dedicated
 * `Tarraylb` token before the parser ever sees it - the SAME
 * technique already used for `struct Tag`/`Typename check`/`enum
 * Tag`, not a grammar-level `%expect` bump.
 *
 * Only the shapes real headers have actually needed: a single
 * constant dimension, with 1 or 2 base-type keywords ahead of it
 * (`unsigned short [3]`, the real musl trigger, needs BOTH the plain
 * single-keyword case AND the two-keyword-combination case to work).
 *
 * These declarations are never called (no real definition exists to
 * link against) - this test is purely about the PARSE succeeding
 * without corrupting anything else afterward. Expected: 9, from an
 * ordinary function defined and called right after, proving the
 * parser recovered correctly and kept going. */
extern double erand48(unsigned short [3]);
extern long jrand48(unsigned short [3]);
extern void seed48(unsigned short [3]);
extern int f(int [4]);
extern int g(short [2]);

int addup(int a, int b)
{
	return a + b;
}

extern void exit(int);

void main(void)
{
	exit(addup(4, 5));
}
