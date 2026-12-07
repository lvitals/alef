/* `static const char x[] = "text";` - a STATIC LOCAL array (persists
 * across calls, class Internal, NOT a stack Automatic - the same
 * `static` LOCAL support this session's own "mixed declarations and
 * code" work first made a local declaration like this reachable at
 * all) initialized directly from a STRING LITERAL, not a `{...}` list
 * - loadlib.c's own real trigger, unmodified Lua 5.4:
 *   static void createlibstr (lua_State *L, void *plib) {
 *     static const char dummy[] = "01234567890";
 *     lua_pushexternalstring(L, dummy, sizeof(dummy) - 1, freelib, plib);
 *   }
 *
 * Two real, separate bugs stacked here, both now fixed:
 *
 * 1. `applyarray()` (type3.c)'s own empty-bracket-array size-from-
 *    initializer backfill (`tests/native/empty_array_sizeof.l`, this
 *    session's own earlier fix) only counted a `{...}`-list
 *    initializer, deliberately leaving a STRING-literal one
 *    unhandled - `t->size` stayed 0, so `sizeof(dummy)` still failed.
 *    Fixed by reading the matching `String` off `strdat` (by `->sym`,
 *    the same list decl.c's own strnode() already links every
 *    literal onto) and using its own real, already-correct
 *    `->t->size` (set by strnode() itself at creation).
 *
 * 2. `decl.c`'s `localinit()` (resugars a local's combined
 *    declare+init into real code) treated ANY non-`{...}`-list
 *    initializer as a plain assignment (`dummy = "...";`) - illegal
 *    in real C too (a whole array is never a valid assignment
 *    TARGET, only initialization at declaration time gets to fill
 *    one directly) - failed with "not an l-value". Fixed by
 *    detecting this exact shape (an array-typed local, a string-
 *    literal initializer) and building an EQUIVALENT synthetic
 *    `{...}` list (one `OCONST` per byte of the literal's own real
 *    text) instead, reusing `expandinit()`'s own already-correct,
 *    already-tested element-by-element assignment code - the exact
 *    same real semantics a string-literal array initializer always
 *    has (a byte copy into the array's own storage), instead of
 *    teaching a second, parallel byte-copy code path.
 *
 * Merging fix #1 into `applyarray()` had a real side effect on
 * six_global() (this same session, same commit): a GLOBAL empty-
 * bracket array with a string initializer used to signal "handle my
 * real size specially" via `t->size == 0` specifically - now that
 * `applyarray()` always resolves the real size up front, that signal
 * is gone, so six_global()'s own two TARRAY branches (one gated on
 * size==0, one on a nonzero size) were merged into one, sized
 * directly off the now-always-correct `n->t->size` either way -
 * confirmed by the FULL suite (particularly `global_strings.l`/
 * `global_addr_elem.l`, both broken by fix #1 alone before this
 * merge) passing again.
 *
 * Expected: both the correct LENGTH (`sizeof(dummy)-1` - 11, the
 * string's own real character count, not the nul) and the correct
 * BYTE CONTENTS (dummy[0]/dummy[10]) are readable back - 11+1+1 = 13. */
extern void exit(int);

int check(void)
{
	static const char dummy[] = "01234567890";
	int r;

	r = 0;
	r = r + (sizeof(dummy) - 1);
	if(dummy[0] == '0')
		r = r + 1;
	if(dummy[10] == '0')
		r = r + 1;
	return r;
}

void main(void)
{
	exit(check());
}
