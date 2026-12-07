/* A global `{...}`-list initializer with an element that's a plain
 * NAMED global's address (real C's array-to-pointer decay again),
 * not a compiler-synthesized string literal - ltm.c's own real
 * trigger, unmodified Lua 5.4:
 *   static const char udatatypename[] = "userdata";
 *   const char *const luaT_typenames_[] = {
 *     "nil", "boolean", udatatypename, "number", ...
 *   };
 * ("userdata" appears twice in the real type-name table, so Lua
 * factors it into its own named array and references it twice
 * instead of repeating the string literal).
 *
 * `globalinitval()` (native.c) already handled a plain OCONST and a
 * COMPILER-SYNTHESIZED string literal (`strinit()`, matching an
 * OADDR wrapped around decl.c's own `strnode()` ONAME by symbol
 * against `findstring()`'s table) - but `udatatypename` here is an
 * ORDINARY named global, never registered there, so it fell through
 * to the "only a scalar constant or a string literal" fatal.
 *
 * Fixed with a general OADDR-of-ONAME branch (checked after
 * strinit()'s narrower one): reuses `globaladdr()` exactly as any
 * other reference to a global already does elsewhere in this file -
 * safe regardless of whether `udatatypename`'s own `six_global()` ran
 * before or after this array's (globaloff()'s own lazy, idempotent,
 * declaration-order-independent lookup-by-Sym). A function's address
 * here (TFUNC) is deliberately excluded and still falls through to
 * the fatal - a code address, only known after six_encode()'s own
 * two-pass layout, unlike a data address; not needed by ltm.c.
 *
 * Expected: names[2] IS udatatypename's own address (not a fresh
 * copy) (+1), names[2][0] == 'u' (+2), names[0][0] == 'n' (+4) -> 7.
 */
extern void exit(int);

static const char udatatypename[] = "userdata";

const char *const names[] = {
	"nil", "boolean", udatatypename, "number"
};

void main(void)
{
	int r;

	r = 0;
	if(names[2] == udatatypename)
		r = r + 1;
	if(names[2][0] == 'u')
		r = r + 2;
	if(names[0][0] == 'n')
		r = r + 4;
	exit(r);
}
