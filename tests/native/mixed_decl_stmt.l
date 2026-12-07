/* Real C99's "mixed declarations and code" - a local declaration is
 * no longer required to sit before every other statement in its own
 * block (the original, unconditional Plan9 Alef/C89 rule this port
 * inherited) - lstrlib.c's own real trigger, unmodified Lua 5.4:
 *   lua_Integer n = lua_tointeger(L, arg);
 *   const char *format = (n == LUA_MININTEGER)
 *                      ? "0x%" LUA_INTEGER_FRMLEN "x"
 *                      : LUA_INTEGER_FMT;
 * (the SECOND declaration here comes AFTER an already-executed
 * statement in the SAME block - block's own grammar (parl.y) used to
 * require ALL declarations (`autolist`) to fully precede ALL
 * statements (`slist`), unconditionally, no interleaving at all).
 *
 * `block`'s own separate `autolist` nonterminal - the thing that
 * enforced this - is gone: a local declaration is now just ANOTHER
 * alternative for what `nlstmnt` can be (`sclass xtname vardecllist
 * ';'`/`Ttuple tname vardecllist ';'`, mirroring the OLD `autodecl`'s
 * own action exactly, just reached through `slist`'s own ordinary
 * left-recursion instead of a separate up-front list), interleaved
 * freely wherever real C source puts it - confirmed no new grammar
 * conflicts (`yacc -y -d -Wcounterexamples`; keeping BOTH the old
 * `autolist` AND this new alternative simultaneously genuinely was
 * ambiguous, 4 shift/reduce + 38 reduce/reduce - `autolist` had to go,
 * not coexist). `scopeis()`'s own stack-offset pass and the new
 * `scopelocals()` (decl.c, replacing `autolist`'s own raw declarator
 * list for cemit.c's clocals()) both now read directly off
 * `block[Scope]`'s own Tinfo chain, populated incrementally by each
 * interleaved declaration's own immediate `pushdcl()` - still only
 * need to run ONCE, right before `leaveblock()`, regardless of where
 * in `slist` each declaration appeared.
 *
 * Also exercises: a nested `{ }` block declaring its OWN locals after
 * a statement, and variable shadowing across block boundaries -
 * neither is new, but both need to keep working unchanged.
 *
 * Expected: 2 (nested block, decl-after-stmt) + 3 (helper call on a
 * decl-after-stmt local) + 100 + 101 (second nested block) + 1 (outer
 * `x`, unshadowed after the inner block using the same name closes) =
 * 207. */
extern void exit(int);

int helper(int x)
{
	return x + 1;
}

void main(void)
{
	int x;
	int r;

	x = 1;
	r = 0;
	if(x == 1) {
		int b;

		b = 2;
		r = r + b;
		int c = helper(b);
		r = r + c;
	}
	{
		int y = 100;

		r = r + y;
		int z = y + 1;
		r = r + z;
	}
	{
		int x;

		x = 999;
	}
	r = r + x;
	exit(r);
}
