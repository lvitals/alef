/* `Type (name) (arglist);` - a function PROTOTYPE whose return type is
 * itself a `Ttypename` token immediately followed by `'('` (the same
 * "redundant parens around a declarator name" C idiom this port's own
 * `vardecl` grammar already accepts elsewhere, e.g. `lua_State
 * *(lua_newstate) (...)` - see that alternative's own port note) -
 * `lua.h`'s own real trigger, unmodified Lua 5.4:
 *   typedef int (*lua_CFunction) (lua_State *L);
 *   LUA_API lua_CFunction (lua_atpanic) (lua_State *L,
 *                                        lua_CFunction panicf);
 *
 * `tests/native/tag_collision.l` (same session, committed just before
 * this one) taught `lex.c` to downgrade a BARE `Ttypename` immediately
 * followed by `'('` to `Tid` - needed so a struct TAG and an ordinary
 * FUNCTION NAME sharing the same spelling (`struct sigaction`/
 * `sigaction()`) can coexist. But that fix's own trigger shape,
 * `Ttypename '(' ...`, is IDENTICAL at the token level to this file's
 * own shape (`CFunction (atpanic)...`) for the first two tokens -
 * confirmed as a real regression against real `lua.h` itself
 * (`lapi.c`, the very FIRST file `lua/makefile` compiles, failing
 * with "syntax error, near symbol 'lua_CFunction'" once the tag-
 * collision fix landed).
 *
 * Fixed by peeking a THIRD token: if what's directly inside the
 * parens is a single bare `Tid` (`(name)` - a real declarator, never a
 * real call's OWN colliding-name use, which always has something
 * other than a lone identifier before its matching `)` - a constant,
 * an operator, a comma, `&`, ...), leave `t` as `Ttypename` unchanged
 * (favoring the declaration reading, the idiom actually seen in real
 * headers); any other third token still downgrades to `Tid` as
 * before.
 *
 * Expected: exit(7) - proves the whole shape (typedef'd func-pointer
 * return type, name-in-parens, its own real prototype, a real
 * definition matching that prototype, and a real call passing a
 * function name as the argument and assigning the returned function
 * pointer to a local) round-trips, not just that it parses. Doesn't
 * call THROUGH the returned pointer - indirect calls are still a
 * separate, unrelated, already-tracked gap (the current implementation). */
extern void exit(int);

typedef int (*CFunction)(int);

CFunction (atpanic)(CFunction f);

int
incby7(int x)
{
	return x + 7;
}

CFunction
atpanic(CFunction f)
{
	return f;
}

void main(void)
{
	CFunction f;

	f = atpanic(incby7);
	if(f == incby7)
		exit(7);
	exit(0);
}
