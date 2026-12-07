/* `union Foo { ... };` and `typedef union Foo Foo;` as two SEPARATE
 * statements (real C's tag and typedef-name namespaces are separate,
 * so this is entirely equivalent to the combined `typedef union Foo
 * { ... } Foo;` form this project's own newtype() already handled) -
 * a real bison/yacc-generated trigger, self-hosting this project's
 * own compiler through itself (Makefile.alef): build/y.tab.h's own
 * `union YYSTYPE {...};` followed by `typedef union YYSTYPE YYSTYPE;`.
 *
 * newtype()'s own existing "same spelling" check (decl.c) only
 * compared `sym->ltype == tspec` (are these the literal SAME Type
 * object?) - true for the combined one-statement form (parl.y's own
 * ztname rule binds them together directly), but NOT for this split
 * form: `tspec`, resolved fresh for the separate typedef statement's
 * own `union Foo` type-specifier, doesn't come back as the identical
 * pointer `sym->ltype` already holds from the first statement, even
 * though it names the exact same tag - a real, confirmed gap the
 * check's own comment already described (`tspec->tag == sym`) but the
 * code never actually checked.
 *
 * Expected: exit(42). */
extern void exit(int);

union Foo {
	int x;
	long y;
};
typedef union Foo Foo;

void main(void)
{
	Foo f;

	f.y = 42;
	exit((int)f.y);
}
