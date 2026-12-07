/* C-comma-vs-Alef-tuple disambiguation, general fix. term's own `'(' telist
 * ')'` rule retags a paren-list to OCOMMA only when its FIRST element is
 * void-typed (the everyday `(void)0, expr` disabled-assertion-macro
 * shape) - real lapi.c hit the OTHER, more common shape at statement
 * level, `(x++, api_check(...))` (lua's own api_incr_top macro), whose
 * first element is a plain int increment, not void. That heuristic alone
 * misread it as a genuine Alef tuple literal (OILIST), which the native
 * backend then rejected as an unsupported statement.
 *
 * A tuple literal used as a bare statement always has its own value
 * discarded - constructing one just to throw it away is never real Alef
 * style - so nlstmnt's own `zexpr ';'` rule now retags OILIST -> OCOMMA
 * unconditionally at that one point, regardless of the first element's
 * type. Confirmed against the exact failing shape from lapi.c: an
 * increment first, a call-like second operand, at statement level.
 *
 * Expected: x is incremented as a side effect, exit(x) reports 6. */
extern void exit(int);

int x;

int
bump(int v)
{
	return v;
}

void main(void)
{
	x = 5;
	(x++, bump(x));
	exit(x);
}
