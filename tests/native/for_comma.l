/* Real C's `for(...; ...; expr1, expr2)` - the comma operator used
 * unparenthesized in a for-loop's increment clause (lua/lapi.c's own
 * reverse(): `for (; from < to; from++, to--)`), root-caused this
 * session as a genuine grammar gap: real C's own `expression` grammar
 * already includes comma-chaining, but this port's zexpr never did -
 * only the parenthesized, void-first-disambiguated form (`(a, b)`)
 * worked. parl.y's new zfexpr/forexprlist (init and increment clauses
 * only, not the condition) fixes this with no backend changes at all
 * - it just builds an OCOMMA chain, and gen_stmt()'s own OCOMMA case
 * already ran both sides for side effects. Expected: 1+2 = 3
 * (from=1,to=5 then from=2,to=4, loop stops when from>=to). */
extern void exit(int);

void main(void)
{
	int from, to, sum;

	sum = 0;
	from = 1;
	to = 5;
	for (; from < to; from++, to--)
		sum = sum + from;
	exit(sum);
}
