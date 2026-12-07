/* Real C allows a parameter to share the function's own spelling.
 * c_param_bind() may attach an istemp Parameter instance to that Sym
 * before fundecl() runs; redeclaration checks must ignore those. */
typedef struct { int n; } Buf;
typedef struct Ctx Ctx;

static Buf encode(Ctx *ctx, const char *encode)
{
	Buf b;

	(void)ctx;
	b.n = encode != 0 ? 1 : 0;
	return b;
}

int main(void)
{
	Buf b = encode(0, "x");
	return b.n == 1 ? 0 : 1;
}
