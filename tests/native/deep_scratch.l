/* Real 7-level-deep arithmetic nesting (a + (b + (c + ... + h))) -
 * needs 8 simultaneously-live scratch registers, more than the
 * original 4 (Rax/Rcx/Rdx/Rbx) this backend started with - native.c's
 * scratch[] now also includes R8-R11 (its own note on why that's
 * safe alongside docall()'s own use of R8/R9 as the 5th/6th argument
 * registers - never at the same time). Expected: 1+2+...+8 = 36. */
extern void exit(int);

void main(void)
{
	int a, b, c, d, e, f, g, h;

	a = 1; b = 2; c = 3; d = 4; e = 5; f = 6; g = 7; h = 8;
	exit(a + (b + (c + (d + (e + (f + (g + h)))))));
}
