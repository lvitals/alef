/* `x++` used as a VALUE (`old = g++;`) - real C postfix semantics:
 * the result is the OLD value, the increment still happens as a side
 * effect. gen_stmt()'s own OPINC/OPDEC already covered the bare-
 * statement shape (incdec.l), where that distinction never mattered;
 * this is gen_expr()'s own separate case, which has to keep the old
 * value alive in its own register while computing and storing the
 * new one elsewhere. Expected: 10 (old) + 11 (g after) = 21. */
extern void exit(int);

int g;

void main(void)
{
	int old;

	g = 10;
	old = g++;
	exit(old + g);
}
