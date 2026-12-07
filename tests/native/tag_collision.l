/* A struct TAG and an ordinary FUNCTION NAME sharing the same spelling
 * (`foo`) in the SAME file - legal, common real C (e.g. `struct stat`/
 * `stat()`, or this port's own real trigger, unmodified Lua 5.4's
 * `lua.c`: `struct sigaction`/`sigaction()`) but not something this
 * compiler's own symbol table can represent directly: unlike real C,
 * which keeps a separate "tag" namespace (struct/union/enum names)
 * from the "ordinary identifier" namespace (functions, variables,
 * typedefs), this port's own symbol table is UNIFIED - one Sym per
 * spelling, one `lexval` field. Once `struct foo {...}` sets `foo`'s
 * own Sym to `Ttypename`, ANY later use of the bare word `foo` -
 * including as a plain function name - lexes as `Ttypename` too,
 * producing "syntax error, near symbol 'foo'" at both the function's
 * own declaration AND every call site.
 *
 * Fixing this generally (separate tag/ordinary namespaces) would be a
 * real architectural change touching every symbol-table lookup in the
 * compiler; scoped instead (explicit user decision) to a narrow lexer-
 * level workaround: `lex.c`'s existing type-keyword lookahead block
 * (the same one housing the `check`-keyword-vs-identifier fix) now
 * also downgrades a `Ttypename` token to `Tid` - for that ONE
 * occurrence only, WITHOUT permanently mutating the Sym's own
 * `lexval` (unlike `check`'s fix, which reclassifies for the whole
 * file, since a real C identifier vs. Alef's own `check` keyword is a
 * one-way decision - this collision instead genuinely means a TYPE in
 * one spot and a FUNCTION NAME in another, repeatedly, in the same
 * file) - whenever it's immediately followed by `'('`, covering three
 * shapes: (1) a Ttypename immediately preceded by ANOTHER type
 * keyword and followed by `(` (`int foo(...)` - an implicit-return-
 * type-looking declaration using the colliding spelling as the
 * function's own name); (2) same shape but the PRECEDING token is
 * itself a Ttypename (`unsigned foo(...)`-style, still hits the
 * generic type-keyword block since `Ttypename` is one of its own
 * trigger tokens too); (3) a BARE Ttypename with NO preceding type
 * keyword at all, immediately followed by `(` - a plain CALL
 * (`foo(5, &f)`) or an implicit-int declarator using the collision
 * directly as the very first token of the statement.
 *
 * Expected: exit(foo(5, &f)) with foo(a,p){return a;} - exit(5). */
extern void exit(int);

struct foo { int x; };

int foo(int a, struct foo *p)
{
	return a;
}

void main(void)
{
	struct foo f;

	f.x = 1;
	exit(foo(5, &f));
}
