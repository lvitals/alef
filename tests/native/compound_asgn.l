/* Compound assignment (`+=`/`-=`) against a real global AND a real
 * pointer dereference (`*p += ...`) - gen_stmt()'s new OADDEQ/OSUBEQ
 * case, and the shared storeto() helper it factors out of OASGN.
 * The OIND lvalue case evaluates the pointer expression exactly ONCE
 * (kept live in Rax throughout) rather than reading via gen_expr()
 * and writing via storeto() separately, which would evaluate it
 * twice - see that case's own note. Expected: (10-3)+(5+100) = 112. */
extern void exit(int);

int g;

void main(void)
{
	int x;
	int *p;

	g = 10;
	g -= 3;
	x = 5;
	p = &x;
	*p += 100;
	exit(g + x);
}
