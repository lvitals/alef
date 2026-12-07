/* Unnamed array function parameter whose base type is a bare STRUCT
 * TAG REFERENCE, not a scalar keyword or typedef name - musl's own
 * real <sys/stat.h>: `int futimens(int, const struct timespec [2]);`.
 * Sibling gap to `unnamed_array_param.l`/`empty_array_param.l` (this
 * same directory): those two already fixed the `Tarraylb`/
 * `Tarrayelb` lexer-feedback disambiguation for a scalar/typedef base
 * type, but `struct Tag [N]` reaches the parser through a COMPLETELY
 * SEPARATE call site (`lex.c`'s own bare-struct-tag-reference
 * collapse - the mechanism that lets `struct Tag *p` parse as a
 * parameter at all, turning `Taggregate`+`Ttypename` into just
 * `Ttypename` when Tag is already known) - confirmed with a real gdb
 * token trace, not by inspection: that collapse's own final fallback
 * returned the tag reference immediately and queued whatever came
 * right after it (here, `[`) for a later call that goes through
 * `yylex_()`'s own `npush > 0` fast path, skipping the ENTIRE later
 * `t == Ttypename || ...` lookahead block (where the scalar/typedef
 * fix lives) - so a `[` sitting there needed the exact same
 * disambiguation duplicated at THIS call site too, not shared.
 *
 * Expected: 13, from an ordinary function defined and called right
 * after, proving the parser recovered correctly and kept going. */
struct timespec { long tv_sec; long tv_nsec; };

extern int futimens(int, const struct timespec [2]);
extern int f(struct timespec [1]);
extern int g(struct timespec []);

int addup(int a, int b)
{
	return a + b;
}

extern void exit(int);

void main(void)
{
	exit(addup(6, 7));
}
