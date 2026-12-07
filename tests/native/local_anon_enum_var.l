/* A LOCAL anonymous enum given a trailing variable in the same
 * statement (real C's own trigger, unmodified: alef-cc/lex.c's own
 * `rawlex()` - `enum { Int, Hex, Frac, ... } state;`).
 *
 * `typespec`'s own enum actions (parl.y) always return a bare
 * `an(OSETDECL, nil, nil)` - `->t` is unconditionally nil for every
 * enum, tagged or anonymous (buildtype()'s own leading
 * `if(n->type == OSETDECL) return;`, type3.c - an enum needs no
 * separate Type of its own, it's always plain `int` underneath).
 * Without a real type synthesized for this specific "trailing
 * variable" case, decl.c's pushdcl()/atinfo() dereferenced a nil
 * `->t` and crashed the compiler outright instead of diagnosing
 * anything.
 *
 * Expected: exit(2) (C's own ordinal value). */
extern void exit(int);

void main(void)
{
	enum { A, B, C } state;

	state = C;
	exit((int)state);
}
