/* A bare `0` (real C's own null-pointer constant, no cast) passed
 * directly where a pointer-typed function PARAMETER is expected -
 * lstrlib.c's own real trigger, unmodified Lua 5.4:
 *   return push_captures(&ms, NULL, 0) + 2;
 * (`push_captures(MatchState*, const char*, const char*)` - `NULL`
 * itself already maps to `nil` (libc/`NULL` (or Alef `nil`), TIND
 * from the start), but the literal `0` right after it, for the SAME
 * `const char *` third parameter, is a plain `INT` constant - failed
 * with "prototype mismatch: ... at arg 3 of type INT").
 *
 * `isnullconst()` (type.c) already recognized this exact shape for
 * `return`/assignment/initializer/`==`/`!=` (this session's own
 * earlier fix, `tests/native/null_pointer_const.l`) - just never
 * wired into function-CALL argument matching (`tyarg()`, func.c)
 * until now. Checked BEFORE `typeval()`/`promote()` there, same as
 * every other `isnullconst()` site: reuses the exact same cast-
 * insertion those sites already do for any other type mismatch.
 *
 * Expected: both bare-`0` pointer arguments correctly read back as
 * null (1+2), plus the ordinary int argument passes through
 * unaffected (4) - 7. */
extern void exit(int);

int f(int *p, char *q, int n)
{
	int r;

	r = 0;
	if(p == 0)
		r = r + 1;
	if(q == 0)
		r = r + 2;
	r = r + n;
	return r;
}

void main(void)
{
	exit(f(0, 0, 4));
}
