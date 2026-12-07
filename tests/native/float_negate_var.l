/* Runtime unary minus on a non-constant double (`-(x)` for a variable/
 * parameter, never folded at compile time - only a LITERAL negation
 * like `-370.5` folds away entirely in tree.c's own foldop(), never
 * reaching this codegen path at all) - gen_fexpr()'s own OSUB case,
 * the special "preserve -0.0's sign bit" branch (real C/Lua semantics:
 * unary minus must flip the sign bit even for +0.0 -> -0.0, which a
 * plain SUBSD 0.0-0.0 would NOT do - real IEEE754 gives +0.0 there).
 *
 * `r` (this function's own top-of-function contract) is already
 * `fscratch[depth]` - evaluating the operand at that SAME depth
 * (`gen_fexpr(n->right, depth)`, this file's own old code) could hand
 * back that identical register whenever the operand is itself just a
 * plain ONAME/OCONST (no arithmetic of its own needing a deeper
 * slot) - a real, confirmed bug: `r`/`r2` aliasing the same physical
 * XMM register meant the LATER "load the -0.0 mask into r2" step
 * silently overwrote `r` too, so the final XORPD always computed
 * (mask XOR mask) = 0.0, regardless of the real operand's value.
 * Found via unmodified Lua 5.4's own llimits.h: `luai_numunm(L,a)`
 * (`(void)L, -(a)`), a real, non-inlined runtime negation of a
 * `lua_Number` variable.
 *
 * Expected: exit(1) - a genuine runtime negation of a 370.5-valued
 * variable/parameter gives -370.5, not 0.0. */
extern void exit(int);

double negate(double x)
{
	return -(x);
}

void main(void)
{
	double a, b;

	a = 370.5;
	b = negate(a);
	if(b == -370.5)
		exit(1);
	if(b == 0.0)
		exit(2);
	exit(3);
}
