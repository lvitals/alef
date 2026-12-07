/* `_Noreturn` (C11 function specifier) - musl's own real <stdlib.h>
 * trigger: `_Noreturn void abort(void);` and 3 others (`exit`,
 * `_Exit`, `quick_exit`), all before the real base-type keyword
 * (`void`), not after a typedef name - lex.c's own reserved-word
 * table maps it straight to `Tcqual`, same accepted-and-ignored
 * treatment as `inline`/`register`/`const`/`volatile`/`restrict`
 * already get (this port never diagnoses or optimizes based on
 * "never returns" either way).
 *
 * Expected: 7 - both a `_Noreturn`-qualified prototype AND a
 * `_Noreturn`-qualified real definition compile and run correctly. */
extern void exit(int);

_Noreturn void never(void);

_Noreturn void stop(int code)
{
	exit(code);
}

void main(void)
{
	stop(7);
}
