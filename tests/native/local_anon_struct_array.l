/* A LOCAL variable declared with an inline, anonymous struct type and
 * an array initializer, all in one statement (real C's own
 * `static const struct { ... } priority[] = {...};` idiom,
 * lparser.c) - self-hosting this project's own compiler through
 * itself (Makefile.alef) found this crashing alefc outright:
 * alef-cc/codegen_c.c's own `static struct { char *name; Node **p; }
 * rt[] = {...};`.
 *
 * Root cause: parl.y's own local-declaration grammar action
 * (`nlstmnt: sclass typespec vardecllist ';'`) never called
 * applytype() on the vardecllist at all, unlike its top-level sibling
 * (`decl: sclass typespec vardecllist ';'`, routed through
 * simpledecl(), which does) - so `tab`'s own Node never got a real
 * `->t`, and decl.c's pushdcl()/atinfo() dereferenced that nil type
 * and segfaulted the compiler itself instead of diagnosing anything.
 *
 * Expected: exit(7) (tab[1].a=3, tab[1].b=4). */
extern void exit(int);

void main(void)
{
	static struct {
		int a;
		int b;
	} tab[] = {
		{1, 2},
		{3, 4},
	};

	exit(tab[1].a + tab[1].b);
}
