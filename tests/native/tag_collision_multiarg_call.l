/* A second, real-world twist on `tests/native/tag_collision.l`
 * (struct TAG vs. FUNCTION-NAME collision, same session): a call to
 * the colliding function whose FIRST argument is itself a bare Tid -
 * lua.c's own real trigger, unmodified Lua 5.4:
 *   sigaction(sig, &sa, NULL);
 *
 * The one-token-lookahead version of the tag_collision.l fix (peek
 * past `Ttypename '('`, and if the very next token is a bare Tid,
 * assume the `Type (name)(arglist)` redundant-parens idiom and leave
 * the token as Ttypename) is NOT enough here: `sig` is a bare Tid, so
 * it wrongly matched that idiom too, even though the very next token
 * after `sig` is `,`, not the closing `)` - proving this is a real
 * multi-argument CALL, not a declarator name in parens. Fixed by
 * peeking one token further still (four total): only `Tid` DIRECTLY
 * followed by `)` (nothing else inside the parens at all) keeps the
 * declaration reading; `Tid` followed by anything else (`,` here)
 * downgrades to a real call, same as a non-Tid first token already
 * did.
 *
 * Expected: exit(12) - foo(a, &f, 0) with foo(a,p,z){return a+p->x+z;},
 * a=5, f.x=7, z=0 -> 12. */
extern void exit(int);

struct foo { int x; };

int foo(int a, struct foo *p, int z)
{
	return a + p->x + z;
}

void main(void)
{
	struct foo f;
	int a;

	a = 5;
	f.x = 7;
	exit(foo(a, &f, 0));
}
