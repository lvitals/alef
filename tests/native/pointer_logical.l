/* `&&`/`||` (OCAND/OCOR) mixing a POINTER and an ARITHMETIC operand -
 * ldebug.c's own real trigger (unmodified Lua 5.4), `ci->func.p &&
 * something_int`-shaped. Real C requires no common type between the
 * two sides of `&&`/`||` at all - each is independently reduced to a
 * truth value (any scalar: arithmetic OR pointer), unlike an actual
 * ordering comparison (`<`/`<=`/`>`/`>=`), which DOES need a common
 * type and correctly still goes through tmathop()/logtype[][].
 *
 * type.c's OCAND/OCOR case used to share that SAME tmathop()/
 * logtype[][] machinery (correct for OLEQ/OLT/OGEQ/OGT, wrong here) -
 * logtype[TIND] has no entry for TINT (only TIND-vs-TIND, a real
 * pointer comparison), so `ptr && intexpr` failed with "bad pointer
 * math *T && INT" even though it's ordinary C. Fixed by giving OCAND/
 * OCOR their own case: each side independently checked against MBOOL
 * (the same check ONOT/`!` already used, just binary here), no
 * shared-type requirement between the two sides at all.
 *
 * Expected: 1+2+4+8 = 15 (see each check's own comment below). */
extern void exit(int);

void main(void)
{
	int *p, n, r;

	p = &n;
	n = 5;
	r = 0;
	if(p && n)		/* pointer && int, both truthy */
		r = r + 1;
	if(n && p)		/* int && pointer, both truthy */
		r = r + 2;
	n = 0;
	if(p || n)		/* pointer || int, pointer truthy */
		r = r + 4;
	if(!(p && n))		/* n now 0: p && n is false */
		r = r + 8;
	exit(r);
}
