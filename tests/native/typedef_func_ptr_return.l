/* `typedef char *Fn(int, char*);` - a real, unmodified C function-
 * TYPE typedef (not a function-POINTER one, `typedef char
 * *(*Fn)(int, char*);` - that shape already worked). vix/'s own real,
 * unmodified trigger (vix.h's own `KEY_ACTION_FN` macro, `#define
 * KEY_ACTION_FN(name) const char *name(Vix*, const char*, const
 * Arg*)`, used both as `typedef KEY_ACTION_FN(KeyActionFunction);`
 * and as a real function's own definition, vix-lua.c's own
 * `keymapping()`).
 *
 * decl.c's own newtype() - reached for exactly this shape via
 * `Tnewtype ztname vardecl zargs ';'` (parl.y) - had a real bug in
 * its own function-typedef branch (`farg != 0`): it assigned
 * `name->t = tspec` directly, skipping the declarator's OWN
 * indirection chain (`name->right`, the OIND chain from `Fn`'s
 * leading `*`) that the sibling, non-function branch (`farg == 0`)
 * already applies via applytype(). The registered typedef's own
 * return type silently lost its pointer-ness (`*BYTE` came back
 * plain `BYTE`), corrupting every later use - confirmed the hard way
 * compiling vix/ unmodified: `vix_action_new(..., keymapping, ...)`
 * failed "prototype mismatch" against its own declared parameter
 * type.
 *
 * Expected: exit(0) - the function pointer round-trips through the
 * typedef and the call returns the real value unchanged. */
extern void exit(int);

typedef char *Fn(int, char*);

char *myfunc(int a, char *b) {
	(void)a;
	return b;
}

void main(void)
{
	Fn *p = myfunc;
	char *r = p(1, "ok");

	if(r[0] != 'o' || r[1] != 'k')
		exit(1);

	exit(0);
}
