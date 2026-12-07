/* Same as local_anon_enum_var.l, but with a real tag - `enum Color
 * { RED, GREEN, BLUE } c;` - a LOCAL declaration, unlike this
 * project's own enum_tag_and_typedef_vars.l (top-level). The tagged
 * path and the anonymous one share the same `->t`-synthesis fix in
 * parl.y's own local-declaration action.
 *
 * Expected: exit(2) (BLUE's own ordinal value). */
extern void exit(int);

void main(void)
{
	enum Color { RED, GREEN, BLUE } c;

	c = BLUE;
	exit((int)c);
}
