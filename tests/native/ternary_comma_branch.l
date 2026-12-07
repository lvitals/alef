/* The general-case counterpart of comma_stmt_nonvoid.l: a real C
 * comma-expression, first element non-void, used as a TERNARY
 * BRANCH's own value (never discarded, unlike a bare statement) -
 * lua/lvm.h's own `tonumber(o,n)` macro:
 *
 *   (ttisfloat(o) ? (*(n) = fltvalue(o), 1) : luaV_tonumber_(o,n))
 *
 * term's own `'(' telist ')'` rule only retags a paren-list to
 * OCOMMA when its FIRST element is void-typed; an assignment
 * (`*(n) = fltvalue(o)`) never is, so the "not disambiguated, guess
 * tuple" fallback wrapped it in OILIST, which type.c's own OCOND case
 * then propagated as the ternary's real type - an aggregate `(FLOAT,
 * INT)` instead of plain `INT` - "incompatible types: INT ... returns
 * AGGR (FLOAT, INT)".
 *
 * Fixed via type.c's new detuple(): a ternary branch can never
 * legitimately BE a real Alef tuple (real C's own `?:` requires both
 * branches to already share one common scalar type), so OCOND's own
 * typecheck retags OILIST -> OCOMMA on both branches unconditionally,
 * the same "provably safe here" reasoning nlstmnt's own statement-
 * level fix already used. */
extern void exit(int);

int
maybeset(int cond, int *n)
{
	return cond ? (*n = 5, 1) : 0;
}

void main(void)
{
	int n, r;

	n = 0;
	r = maybeset(1, &n);
	exit((r==1) + (n==5)*2);
}
