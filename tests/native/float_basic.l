/* Basic floating-point (TFLOAT, always `double` - alef-cc/machdep.h's own
 * Machfloat=8) support in the native backend - previously entirely
 * unimplemented (lobject.c's own real trigger, unmodified Lua 5.4,
 * `va_arg` of `lua_Number`, needed real float support end to end
 * before va_arg specifically could even be attempted).
 *
 * This is the FIRST slice: local/global float variables (declare,
 * assign, read), arithmetic (+, -, *, /) via gen_fexpr() (native.c,
 * new - a completely separate function/register file from gen_expr()'s
 * own scratch[], using Xmm0-7 instead - six.h's own note on why the
 * two can never be mixed through one shared return value), comparison
 * (==, !=, <, >) via UCOMISD (jumpfalse()/jumptrue()'s own new float
 * branch, reusing the SAME unsigned-style AJLO/AJHI/... jump family
 * the existing unsigned-int comparison path already has, since UCOMISD
 * sets flags the same way an unsigned CMP does), and float-to-int
 * conversion ((int)d, CVTTSD2SI - gen_expr()'s own OCONV case).
 *
 * Expected: a=3.0, b=4.0; c=a+b=7.0; c-=1=6.0; c*=2=12.0; c/=4=3.0;
 * c+=g(2.5)=5.5. Then: c==5.5 (+1), c!=0.0 (+2), c<6.0 (+4), c>5.0
 * (+8), (int)c==5 (+16). Total 31. */
extern void exit(int);

double g = 2.5;

void main(void)
{
	double a, b, c;
	int r;

	a = 3.0;
	b = 4.0;
	c = a + b;
	c = c - 1.0;
	c = c * 2.0;
	c = c / 4.0;
	c = c + g;

	r = 0;
	if(c == 5.5)
		r = r + 1;
	if(c != 0.0)
		r = r + 2;
	if(c < 6.0)
		r = r + 4;
	if(c > 5.0)
		r = r + 8;
	if((int)c == 5)
		r = r + 16;

	exit(r);
}
