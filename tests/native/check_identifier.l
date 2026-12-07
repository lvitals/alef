/* Alef's own `check` keyword (Tcheck - parl.y's `nlstmnt: Tcheck expr
 * info ';'`) collides with real C's unrestricted identifier space -
 * lobject.c's own real trigger (unmodified Lua 5.4), `lua_Number check
 * = lua_str2number(buff, NULL);` (a local variable named `check`).
 *
 * A fresh Alef `check` statement can only ever be the FIRST token of a
 * new statement - never immediately after a type name, which is
 * always mid-declaration - so `Typename check` is unambiguous: lex.c's
 * own yylex() peeks past a Ttypename token and, if `check` follows,
 * overrides it to a plain Tid AND permanently reclassifies the Sym's
 * own lexval (not just this one token) - later, unrelated references
 * to the same spelling (`return check;` below) go through a completely
 * separate later call to yylex() with no memory of the declarator that
 * proved it wasn't the keyword, so the reclassification has to persist
 * on the symbol itself, not just override one occurrence.
 *
 * Expected: check(21) doubles it via a local variable literally named
 * `check`, declared through a typedef'd type name -> 42. */
extern void exit(int);

typedef int MyNum;

int f(int n)
{
	MyNum check = n * 2;
	return check;
}

void main(void)
{
	int r;

	r = f(21);
	exit(r);
}
