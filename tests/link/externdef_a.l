/* The OTHER real bug 6l's own existence exposed (alongside `static`'s
 * own, see global_a.l): real Lua 5.4's own `LUA_API` macro (luaconf.h)
 * expands to plain `extern` on Linux, so EVERY `lua_*`/`luaL_*`
 * function DEFINITION in the real Lua source reads `extern int
 * lua_pushstring (...) { ... }` - a leading `extern` directly on a
 * real function BODY, not just a bare prototype. Real C treats
 * `extern` on an actual definition as entirely redundant - identical
 * to no storage class at all, ordinary external linkage either way -
 * but this compiler's own `sclass` grammar unconditionally mapped a
 * bare `extern` token to storage class `External`, and native.c's own
 * markdefined()/six_global() used to test ONLY `t->class == Global`
 * for "should this be exported" - so a definition shaped exactly like
 * this got `global=0` in its own object file, confirmed the hard way:
 * `lua_pushstring`/`lua_checkstack`/every other real Lua C API
 * function came back invisible to 6l, undefined at every real call
 * site in every OTHER liblua.a file and in lua.c itself, even though
 * the function's own body compiled fine. Fixed via native.c's new
 * isexported() (t->class == Global || t->class == External - only
 * `static`/Internal still opts out).
 *
 * Both a function AND a global variable defined this exact way (the
 * shape isn't function-specific - real C allows `extern int x = 5;`
 * too, same redundant-extern-on-a-real-definition idiom) - each
 * referenced from externdef_b.l with a PLAIN (no `extern` at all)
 * declaration, the ordinary way any other file would. */
extern int meaning = 42;

extern int triple(int x)
{
	return x * 3;
}
