/* `&&`/`||` (OCAND/OCOR) used as a plain VALUE (`int r = a && b;`),
 * not an `if`/`while` condition - jumpfalse()/jumptrue() already
 * handled the condition case via real short-circuit recursion, but
 * gen_expr() itself had no case at all for this shape until now,
 * failing with "expressão do tipo OCOR ainda não suportada" - the
 * exact blocker real lapi.c hit next after shift-operator support.
 *
 * sideeffect() increments `calls` and returns its argument - used to
 * prove real short-circuiting survives being used as a value, not
 * just as a condition: `a && sideeffect(1)` with a==0 must NOT call
 * it, `b || sideeffect(1)` with b==1 must NOT call it either, but
 * `b && sideeffect(1)` with b==1 MUST call it. Expected: calls ends
 * up exactly 1, not 0 (never short-circuits at all - would leave
 * calls at 3) or 3 (never short-circuits - same result) or 2. */
extern void exit(int);

int calls;

int
sideeffect(int v)
{
	calls = calls + 1;
	return v;
}

void main(void)
{
	int a, b, r1, r2, r3;

	calls = 0;
	a = 0;
	b = 1;
	r1 = a && sideeffect(1);
	r2 = b || sideeffect(1);
	r3 = b && sideeffect(1);
	exit((r1==0) + (r2==1)*2 + (r3==1)*4 + (calls==1)*8);
}
