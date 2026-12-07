/* A real C cast with a leading type QUALIFIER on the cast's own
 * TARGET type (`(const char *)expr`, `const` right inside the
 * parens, not on a declaration) - lstrlib.c's own real trigger,
 * unmodified Lua 5.4:
 *   static int writer (lua_State *L, const void *b, size_t size, ...) {
 *     ...
 *     luaL_addlstring(&state->B, (const char *)b, size);
 *   }
 *   ...
 *   while (l1 > 0 && (init = (const char *)memchr(s1, *s2, l1)) != NULL)
 *
 * `castexpr`'s own `'(' typecast ')' castexpr` rule (parl.y) - the
 * grammar for a real cast expression - reduces its bracketed TYPE
 * through `typecast`, whose every existing alternative starts
 * straight with `xtname`/`Ttuple` - none of them accepted a leading
 * `Tcqual` (`const`/`volatile`) at all, so `(const char *)expr` hit a
 * flat syntax error ("near symbol 'const'") even though `(char
 * *)expr` (no qualifier) already worked fine.
 *
 * Fixed with a new `Tcqual typecast` alternative on `typecast` itself
 * - the same ignore-and-recurse treatment `arg`'s own `Tcqual arg`
 * and `sclass`'s own `Tcqual sclass` alternatives already use
 * elsewhere in this file: this compiler doesn't track const-ness as
 * part of a type's own identity (real const-correctness checking is
 * out of scope, same as every other qualifier here), so dropping the
 * qualifier and reusing the same typecast it was attached to is
 * correct, not a shortcut. Confirmed no new grammar conflicts
 * (`yacc -y -d`, still exactly the existing `%expect 2` baseline).
 *
 * Expected: `p` (cast from `const void *` down to `char *`) correctly
 * reads back `'h'` (104) - the cast itself is a genuine reinterpret,
 * not silently dropped or misparsed. */
extern void exit(int);

void main(void)
{
	const void *b;
	char *p;

	b = "hi";
	p = (char *)(const char *)b;
	exit(p[0]);
}
