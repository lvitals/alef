/* Two genuinely conflicting bodies for the SAME enum tag - must still
 * be rejected as an illegal redeclaration even after teaching newtype()
 * (decl.c) and parl.y's own `Tset ztag '{' setlist '}'`/
 * `Tset Ttypename '{' setlist '}'` actions to recognize the harmless
 * split tag+typedef idiom (enum_split_tag_typedef.l). The fix that
 * makes the harmless idiom pass must not also silently accept this -
 * see parl.y's own note on why the tag's OWN body-bearing declaration
 * is registered directly (mirroring buildtype()'s inline check)
 * instead of routed through newtype()'s identity check, which cannot
 * tell the two cases apart on its own. */
extern void exit(int);

enum Foo {
	FOO_A,
	FOO_B
};

enum Foo {
	FOO_C,
	FOO_D
};

void main(void)
{
	exit(0);
}
