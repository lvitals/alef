/* `enum Foo { ... };` and `typedef enum Foo Foo;` as two SEPARATE
 * statements - the enum sibling of split_tag_typedef.l's own
 * struct/union case. A real bison/yacc-generated trigger, self-hosting
 * this project's own compiler through itself (Makefile.alef):
 * build/y.tab.c's own `enum yysymbol_kind_t {...};` followed by
 * `typedef enum yysymbol_kind_t yysymbol_kind_t;`.
 *
 * Unlike struct/union (buildtype(), type3.c - always a fresh, uniquely
 * tagged Type object), `enum` used to reuse the one shared, global
 * `builtype[TINT]` singleton directly as its own type (parl.y), with
 * no per-declaration identity and no `->tag` back-reference to the
 * tag's own name anywhere - so a later bare reference to the same tag
 * (this file's own `typedef enum Foo Foo;`) had no way to prove "same
 * enum, not a genuine redeclaration" to newtype()'s own check
 * (decl.c), and always misfired "Foo redeclared type specifier INT".
 *
 * Expected: exit(1) (FOO_B's own ordinal value). */
extern void exit(int);

enum Foo {
	FOO_A,
	FOO_B
};
typedef enum Foo Foo;

void main(void)
{
	Foo f;

	f = FOO_B;
	exit((int)f);
}
