/* Assignment used as a VALUE, not just a bare statement - real C's
 * everyday chained-assignment (`a = b = c;`) and assign-in-condition
 * (`while((i = i + 1) <= 3)`) idioms. gen_stmt() already had a full
 * OASGN case (the bare-statement shape, where the assigned value is
 * never needed again); gen_expr() had none at all until now - found
 * right after discarded_expr_stmt.l's own fix, compiling real
 * lcode.c further ("expressão do tipo OASGN ainda não suportada").
 *
 * a=b=c=5: chained assignment, all three must end up 5.
 * while((i=i+1)<=3): the assignment's OWN value drives the loop
 * condition - sum ends up 1+2+3=6.
 * *p=10 then reading *p back: confirms the plain (non-nested) OASGN
 * statement path (gen_stmt(), unchanged) still works alongside the
 * new expression one.
 * Expected: all five true, one bit each -> 31. */
extern void exit(int);

void main(void)
{
	int a, b, c, i, sum, *p, x;

	a = b = c = 5;
	i = 0;
	sum = 0;
	x = 0;
	p = &x;
	while((i = i + 1) <= 3){
		sum = sum + i;
	}
	*p = 10;

	exit((a==5) + (b==5)*2 + (c==5)*4 + (sum==6)*8 + (*p==10)*16);
}
