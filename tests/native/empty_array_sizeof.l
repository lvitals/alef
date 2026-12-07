/* `sizeof()` on a `T name[] = {...};` global (empty brackets, real
 * element count only ever knowable from the `{...}` initializer's own
 * top-level element list) - lauxlib.c's own real trigger, unmodified
 * Lua 5.4:
 *   static const luaL_Reg boxmt[] = {  // box metamethods
 *     {"__gc", boxgc}, {"__close", boxgc}, {NULL, NULL}
 *   };
 *   ...
 *   luaL_newlibtable(L, boxmt);  // expands to sizeof(boxmt)/sizeof(...)
 *
 * `ivardecl`'s own grammar action (parl.y) already typechecks a
 * `{...}` initializer against the declared variable's own type
 * immediately, right there - but for ANYTHING with an array spec,
 * `vardecl`'s own action (parl.y) never sets `->t` at all (only
 * `applyarray()`/`applytype()`, called LATER, from the outer `decl`
 * rule, ever does) - so that immediate typecheck always sees a still-
 * nil target type and silently falls through `OILIST`'s "not
 * disambiguated, guess tuple" path instead of ever reaching
 * `tasgninit()`'s own `TARRAY` case (the one place that would
 * otherwise compute a real element count). `t->size` stayed 0
 * forever - harmless for six_global()'s own writeinit() (which counts
 * the initializer directly, via countinitlist(), never needing
 * t->size for that), but wrong for anything reading `%T`'s own size
 * LATER, like a plain `sizeof` expression.
 *
 * Fixed in `applyarray()` (type3.c) itself: when the bracket is empty
 * (`sz == 0`) and the declarator already has a real `{...}`-list
 * initializer attached (`n->init`, set by `ivardecl`'s own `$1->init
 * = $2` before this ever runs), the real element count is counted
 * directly from it (`listcount()`, the same idiom every other such
 * walk in this codebase already uses) instead of leaving `t->size` at
 * 0. Deliberately narrow: only a `{...}` LIST initializer, not a
 * string literal (`char arr[] = "hi"` - a real, separate,
 * already-documented gap, tests/native/global_strings.l's own note).
 *
 * Expected: sizeof(regs) is 3 struct-sized elements' worth of bytes,
 * sizeof(regs[0]) is one element's own size - dividing gives 3, the
 * real element count. */
extern void exit(int);

typedef struct { char *name; int val; } Reg;

static const Reg regs[] = {
	{"a", 1},
	{"b", 2},
	{0, 0}
};

void main(void)
{
	int n;

	n = sizeof(regs) / sizeof(regs[0]);
	exit(n);
}
