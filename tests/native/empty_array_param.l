/* Unnamed, EMPTY-bracket array function parameter, no `*` at all
 * (`gid_t []`) - musl's own real <unistd.h>: `int getgroups(int,
 * gid_t []);`. Sibling gap/fix to `unnamed_array_param.l` (this same
 * directory, CONSTANT-dimension case, `Tarraylb`) - this one is the
 * completely empty dimension instead (`Tarrayelb`, a separate token:
 * `lex.c`'s own `t2 == '['`/`t3 == ']'` branch and `parl.y`'s own
 * `arg: xtname Tarrayelb ']'` alternative have the full story,
 * including the SECOND real conflict this one found -
 * `Ttypename '[' variant ']'` again, plus `Tchannel '(' variant ')'
 * bufdim`'s own bracket form this time too).
 *
 * `typedef unsigned int gid_t;` - a single `Ttypename` token, the
 * real trigger's own exact shape (a COMBINED base type before the
 * brackets, `unsigned int []`, is a separate, still-unsupported case
 * - `the current implementation`'s own note on this fix has the details on why).
 *
 * Never called (no real definition exists to link against) - purely
 * about the parse succeeding without corrupting anything else
 * afterward. Expected: 11, from an ordinary function defined and
 * called right after, proving the parser recovered correctly. */
typedef unsigned int gid_t;

extern int getgroups(int, gid_t []);
extern int f(int []);
extern int g(short []);

int addup(int a, int b)
{
	return a + b;
}

extern void exit(int);

void main(void)
{
	exit(addup(5, 6));
}
