/* Two DIFFERENT functions, each with a `static` LOCAL array of the
 * SAME NAME but DIFFERENT content - liolib.c's own real trigger,
 * unmodified Lua 5.4:
 *   static int f_seek (lua_State *L) {
 *     static const char *const modenames[] = {"set", "cur", "end", NULL};
 *     int op = luaL_checkoption(L, 2, "cur", modenames);
 *     ...
 *   static int f_setvbuf (lua_State *L) {
 *     static const char *const modenames[] = {"no", "full", "line", NULL};
 *     ...
 *
 * decl.c's own symbol table has exactly ONE canonical `Sym*` per
 * spelling, file-wide (`enter()`/`lookup()`, by design - scoping
 * lives entirely in the per-declaration `Tinfo` chain layered on top
 * of that one Sym), so both functions' own `modenames` share the
 * IDENTICAL `Sym*` even though they're two genuinely separate `static`
 * storage locations (real C semantics). native.c's own `globaloff()`
 * used to dedup a global/static's own data-segment slot by `Sym*`
 * alone - correct for a real file-scope global (exactly one Tinfo
 * ever exists for one of those), but for two same-named local statics
 * in different functions it silently treated the SECOND function's
 * declaration as "already allocated, reuse the first one's slot" -
 * whichever one's own six_global() call ran SECOND overwrote the
 * first's slot with its own strings, so the first function's search
 * over its OWN list at runtime silently searched the OTHER function's
 * bytes instead, failing every real lookup that should have matched.
 *
 * Fixed by keying `globaloff()`'s dedup on the pair (Sym*, Tinfo*),
 * not `Sym*` alone: `atinfo()` mints a fresh `Tinfo` per declaration
 * occurrence, so two functions' own same-named locals get two
 * different `Tinfo` objects even though `Sym*` is identical.
 *
 * Expected: f("cur") finds "cur" at index 1 in its OWN list
 * ({"set","cur","end"}), g("no") finds "no" at index 0 in ITS OWN,
 * different list ({"no","full","line"}) - 1 + 0 = 1. */
extern void exit(int);

int mystrcmp(char *a, char *b)
{
	while(*a && *a == *b) {
		a++;
		b++;
	}
	return *a - *b;
}

int f(char *name)
{
	static char *modenames[] = {"set", "cur", "end", 0};
	int i;

	for(i = 0; modenames[i]; i++)
		if(mystrcmp(modenames[i], name) == 0)
			return i;
	return -1;
}

int g(char *name)
{
	static char *modenames[] = {"no", "full", "line", 0};
	int i;

	for(i = 0; modenames[i]; i++)
		if(mystrcmp(modenames[i], name) == 0)
			return i;
	return -1;
}

void main(void)
{
	exit(f("cur") + g("no"));
}
