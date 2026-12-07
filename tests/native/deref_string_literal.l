/* `*STRING_LITERAL` - real C's everyday "the separator CHARACTER, not
 * the string" idiom, dereferencing a single-char string literal
 * directly - loadlib.c's own real trigger, unmodified Lua 5.4:
 *   #define LUA_PATH_SEP ";"
 *   ...
 *   luaL_addchar(&b, *LUA_PATH_SEP);
 *
 * tree.c's own `rewrite()`, `case OIND: ... if(l->type == OADDR)
 * *n = *l->left;`, simplifies `*&x` down to plain `x` (the same
 * "&*x -> x" idea OADDR's own rewrite() case documents, just the
 * mirror direction) - correct in general, but for a STRING LITERAL
 * specifically: `*l->left` copies the literal's own ONAME
 * (decl.c's strnode() - `->sym`/`->ti` unchanged, still correctly
 * Internal-classed) while `n->t` gets overwritten right after with
 * the DEREFERENCED type (a plain, SHARED `builtype[TCHAR]`, whose own
 * `.class` field was never meaningful storage-class info to begin
 * with - always 0/unset on a shared builtin Type). The result reaches
 * `gen_expr()`'s ONAME case looking like an ordinary read whose
 * `n->t->class` no longer reflects the symbol's real storage class at
 * all - `islocalvar()`'s own note already documents this exact
 * `t->class`-unreliability class of bug for an AGGREGATE name; this
 * is the same root cause, a different shape of it (a scalar-narrowed
 * string-literal reference, not an aggregate address) - fell through
 * to the generic "must be a local" branch and failed with "só
 * variáveis locais automáticas/parâmetros são suportados... (.sN é
 * internal)".
 *
 * Fixed by checking `findstring(n->sym)` FIRST in that same ONAME
 * case (mirroring the earlier OADDR-case fix for a string literal
 * used as a plain VALUE, `tests/native/local_string_literal_value.l`)
 * - using `stringaddr()` (which, unlike `globaladdr()`, always passes
 * the literal's own real bytes through to `globaloff()`, needed since
 * this may be the string's very first reference in the file) whenever
 * it matches, before ever falling through to the ordinary
 * `t->class` checks.
 *
 * Expected: both a stored copy of the dereferenced character (`c =
 * *SEP;`) and a direct comparison against the SAME dereference
 * (`*SEP == ';'`) read the real byte (';', 59) correctly - 1+2 = 3. */
#define SEP ";"
extern void exit(int);

void main(void)
{
	char c;
	int r;

	r = 0;
	c = *SEP;
	if(c == ';')
		r = r + 1;
	if(*SEP == ';')
		r = r + 2;
	exit(r);
}
