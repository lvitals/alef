/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/tree.c: constant
 * folding (foldop/commute/convop), tree rewriting/simplification
 * (rewrite() - dangling-else desugaring into goto/label, constant
 * mul/div to shift), and `for`-range desugaring (iter()). Pure
 * AST-level logic; no backend-specific code to prune here.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "parl.h"
#include "y.tab.h"
#define Extern extern
#include "globl.h"

#ifdef __LDBL_MANT_DIG__
#define LDBL_MANT_DIG_ __LDBL_MANT_DIG__
#else
#define LDBL_MANT_DIG_ 64
#endif

/*
 * long double constants keep their exact 64-bit mantissa: folding them
 * through Node.fval (a double) would silently round. Arithmetic on them is
 * left to the x87 at run time - except negating a literal (`-0x1.8p-3L`),
 * done on the extended bytes (flip the sign), which is what keeps such
 * constants usable as static initializers. Returns 1 if `n` was handled.
 */
/* A constant node's value as a host long double (exact for long double
 * literals, via their extended bytes). */
static long double
ldval(Node *c)
{
	long double v;

	if(c->t->type == TLFLOAT && c->aux != nil) {
		v = 0;
		memmove(&v, c->aux, 10);
		return v;
	}
	if(c->t->type == TFLOAT || c->t->type == TSFLOAT || c->t->type == TLFLOAT)
		return c->fval;
	/*
	 * Integer constants: Node.ival is signed long, but an UNSIGNED
	 * source (e.g. SIZE_MAX = 0xff..ffUL stored as ival == -1) must
	 * be read as unsigned or `(long double)SIZE_MAX` folds to -1.
	 */
	if(c->t != nil && ((1<<c->t->type) & MUNSIGNED)) {
		switch(c->t->size) {
		case 1: return (unsigned char)c->ival;
		case 2: return (unsigned short)c->ival;
		case 4: return (unsigned int)c->ival;
		default: return (unsigned long)c->ival;
		}
	}
	return (long)c->ival;
}

/*
 * Integer constant → double for cast folding. Same unsigned-vs-signed
 * trap as ldval(): `(double)SIZE_MAX` must be 2^64, not -1.0.
 */
static double
ival2d(Node *c)
{
	if(c->t != nil && ((1<<c->t->type) & MUNSIGNED)) {
		switch(c->t->size) {
		case 1: return (double)(unsigned char)c->ival;
		case 2: return (double)(unsigned short)c->ival;
		case 4: return (double)(unsigned int)c->ival;
		default: return (double)(unsigned long)c->ival;
		}
	}
	return (double)c->ival;
}

static int
ldfold(Node *n)
{
	Node *l, *r;

	l = n->left;
	r = n->right;
	if(l == nil || r == nil || l->t == nil || r->t == nil)
		return 0;
	if(l->t->type != TLFLOAT && r->t->type != TLFLOAT)
		return 0;
	if(n->type == OSUB && l->type == OCONST && r->type == OCONST &&
	   (((l->t->type == TFLOAT || l->t->type == TSFLOAT || l->t->type == TLFLOAT) && l->fval == 0.0) ||
	    (l->t->type != TFLOAT && l->t->type != TSFLOAT && l->t->type != TLFLOAT && l->ival == 0)) &&
	   r->t->type == TLFLOAT) {
		unsigned char *e;

		e = malloc(16);
		if(r->aux != nil)
			memmove(e, r->aux, 16);
		else
			dbl2ext(r->fval, e);
		e[9] ^= 0x80;
		n->type = OCONST;
		n->left = ZeroN;
		n->right = ZeroN;
		n->t = builtype[TLFLOAT];
		n->fval = -r->fval;
		n->aux = e;
		return 1;
	}
	/*
	 * Arithmetic on two constants, done at extended precision with the
	 * host's own x87 long double (the compiler is built with one - and,
	 * self-hosted, compiles to one): an initializer such as musl's
	 * `toint = 1/LDBL_EPSILON` must still fold. Anything else stays for
	 * the backend to evaluate at run time.
	 */
	if(sizeof(long double) == 16 && LDBL_MANT_DIG_ == 64 && l->type == OCONST && r->type == OCONST &&
	   (n->type == OADD || n->type == OSUB || n->type == OMUL || n->type == ODIV) &&
	   n->t != nil && n->t->type == TLFLOAT) {
		long double a, b, v;
		unsigned char *e;

		a = ldval(l);
		b = ldval(r);
		v = n->type == OADD ? a + b : n->type == OSUB ? a - b : n->type == OMUL ? a * b : a / b;
		e = malloc(16);
		memset(e, 0, 16);
		memmove(e, &v, 10);
		n->type = OCONST;
		n->left = ZeroN;
		n->right = ZeroN;
		n->t = builtype[TLFLOAT];
		n->fval = (double)v;
		n->aux = e;
		return 1;
	}
	return 1;	/* leave it unfolded: the backend evaluates it */
}

static void foldop_(Node *n);
static void foldop(Node *n);

/* fold constant operators */
static void
foldop(Node *n)
{
	/* the operator or an operand left without a type by an error already
	 * reported */
	if(n->t == nil || n->left == nil || n->right == nil || n->left->t == nil || n->right->t == nil)
		return;
	/* long double wider than double folds at extended precision;
	 * where the data model makes it double, it folds as one */
	if((builtype[TLFLOAT] == nil || builtype[TFLOAT] == nil ||
	    builtype[TLFLOAT]->size > builtype[TFLOAT]->size) && ldfold(n))
		return;
	foldop_(n);
}

/*
 * An integer constant holds its value in its type's width in the data
 * model: `0U - 1` is 65535 where unsigned is 16 bits, not 2^64-1.
 */
static void
narrowconst(Node *n)
{
	int bits;
	unsigned long m;

	if(n->t == nil || n->t->size <= 0 || n->t->size >= 8 ||
	   ((1<<n->t->type) & MINTEGRAL) == 0)
		return;
	bits = n->t->size * 8;
	m = (1UL << bits) - 1;
	n->ival &= m;
	if(((1<<n->t->type) & MUNSIGNED) == 0 && (n->ival & (1UL << (bits - 1))))
		n->ival |= ~m;
}

static void
foldop_(Node *n)
{
	/*
	 * `long`, not `int` - a real, pre-existing truncation bug found
	 * compiling real C: lmathlib.c's own real trigger, unmodified Lua
	 * 5.4, `#define scaleFIG (l_mathop(0.5) / ((Rand64)1 << (FIGS -
	 * 1)))` (`Rand64` an unsigned long, `FIGS` 52 for a real IEEE
	 * double) - `(1UL << 52)`'s own constant-folded VALUE (2^52,
	 * `Node.ival`'s own field is already `long`, holds it correctly)
	 * got truncated back down to 32 bits the moment it was read INTO
	 * these locals for the OUTER `0.5 / ...` division's own fold -
	 * 2^52's low 32 bits are all zero (52 >= 32), so the truncated
	 * value came out as a silent, wrong 0 - "division by zero
	 * constant" fired on a divisor that was never actually zero.
	 * `convop()`'s own `int v` (just below) had the identical bug for
	 * a constant CAST specifically, same fix, same reasoning.
	 */
	long li, ri;
	int fop;
	double lf, rf;
	int isflt;
	Node *l, *r;

	fop = 0;
	n->fval = 0.0;
	n->ival = 0;

	r = n->right;
	l = n->left;

	/*
	 * Originally `SET(ri, li, rf, lf);` here: the Plan9 compiler's
	 * SET() took any number of arguments, purely to silence its own
	 * "possibly used uninitialized" warning for ri/li/rf/lf (this
	 * project's SET, from the runtime layer, is the single-argument
	 * ISO C form). Not needed for correctness: exactly one of the
	 * {ri,li}/{rf,lf} pairs is always assigned below, on every path,
	 * before the `isflt`-gated switch further down reads back only
	 * the pair that was set.
	 */
	switch(r->t->type) {
	default:
		switch(l->t->type) {
		default:
			ri = r->ival;
			li = l->ival;
			isflt = 0;
			break;
		case TFLOAT:
		case TSFLOAT:
		case TLFLOAT:
			rf = r->ival;
			lf = l->fval;
			isflt = 1;
			break;
		}
		break;
	case TFLOAT:
	case TSFLOAT:
	case TLFLOAT:
		switch(l->t->type) {
		default:
			rf = r->fval;
			lf = l->ival;
			isflt = 1;
			break;
		case TFLOAT:
		case TSFLOAT:
		case TLFLOAT:
			rf = r->fval;
			lf = l->fval;
			isflt = 1;
		}
		break;
	}

	switch(n->type) {
	default:
		fatal("fold: %N", n);

	case OASGN:		/* Not l-value case reported elsewhere */
		return;

	case OADD:
		if(isflt)
			n->fval = lf + rf;
		else
			n->ival = li + ri;
		fop = 1;
		break;

	case ODIV:
		if(isflt) {
			/* C (IEEE 754, Annex F): x/0.0 is +-inf, 0.0/0.0 is NaN - a
			 * defined value, not an error (musl's nan(), j0(), ilogb()
			 * build their results from exactly these constants). Alef's
			 * own float semantics keep the diagnostic. */
			if(rf == 0 && !cmode)
				diag(n, "division by zero constant");
			n->fval = lf / rf;
		}
		else {
			if(ri == 0)
				diag(n, "division by zero constant");
			/*
			 * Signed vs unsigned division are genuinely different
			 * results, not just a different opcode (native.c's own
			 * ADIV/AIDIV note has the full story) - `(ulong)li`/
			 * `(ulong)ri` here is the exact same idiom ORSH/OLSH,
			 * just above/below, already use for their own unsigned
			 * shift - a real, confirmed bug this session found the
			 * hard way: llimits.h's own real trigger, unmodified
			 * Lua 5.4's `MAXASIZEB` (`MAX_SIZET/(sizeof(Value)+1)`,
			 * both sides already constants by the time this runs) -
			 * `li` here is `MAX_SIZET`'s own already-correct 64-bit
			 * value (all bits set), but read as a PLAIN (signed)
			 * `long` that's exactly -1, so `li / ri` (SIGNED
			 * division, truncating toward zero) silently gave 0
			 * instead of the real, huge unsigned quotient.
			 */
			if((1<<n->t->type) & MUNSIGNED)
				n->ival = (ulong)li / (ulong)ri;
			else
				n->ival = li / ri;
		}
		fop = 1;
		break;

	case OMOD:
		if((1<<n->t->type) & MUNSIGNED)
			n->ival = (ulong)li % (ulong)ri;
		else
			n->ival = li % ri;
		break;

	case OSUB:
		/*
		 * `lf == 0.0` isn't "subtract zero" here - it's parl.y's own
		 * unary-minus desugaring (`'-' castexpr { $$ = an(OSUB,
		 * con(0), $2); }`), indistinguishable from a real `0.0 - x`
		 * by the time it reaches this fold (no separate AST shape for
		 * "this was really a negation"). For every finite x the two
		 * give the identical VALUE - except x == +0.0: real IEEE754
		 * subtraction gives `0.0 - 0.0 == +0.0` (round-to-nearest,
		 * this project's only mode), but real C/Alef unary minus must
		 * flip the sign bit even on zero (`-0.0`, a genuinely
		 * different bit pattern - gen_fexpr()'s own runtime OSUB case,
		 * native.c, already special-cases exactly this for a
		 * non-constant operand, XORing in the sign bit instead of
		 * subtracting, with the identical reasoning spelled out
		 * there). This compile-time fold never got the same care: a
		 * literal `-0.0` anywhere in real source folded silently to
		 * `+0.0` - found self-hosting this project's own compiler
		 * through itself (Makefile.alef): native.c's OWN `floataddr(
		 * -0.0, &ns)` (gen_fexpr()'s runtime negation, just cited)
		 * is ITSELF a compile-time constant when alefc compiles
		 * native.c - folding it to +0.0 turned that runtime
		 * negation's own sign-flip mask into an all-zero no-op,
		 * silently breaking every runtime float negation the
		 * self-hosted binary performs (confirmed via
		 * tests/native/float_negate_var.l: passes under a normal
		 * cc-built alefc, fails only once alefc2 - built by folding
		 * this exact constant wrong - performs the same runtime
		 * negation itself). True negation (`-rf`), not subtraction,
		 * whenever the left side is exactly zero: safe for every
		 * value, not just this one - `0.0 - x` and `-x` never differ
		 * except at x == +0.0.
		 */
		if(isflt)
			n->fval = lf == 0.0 ? -rf : lf - rf;
		else
			n->ival = li - ri;
		fop = 1;
		break;

	case OMUL:
		if(isflt)
			n->fval = lf * rf;
		else
			n->ival = li * ri;

		fop = 1;
		break;

	case OXOR:
		n->ival = li ^ ri;
		break;

	case OLOR:
		n->ival = li | ri;
		break;

	case OLAND:
		n->ival = li & ri;
		break;

	case OCAND:
		n->ival = li && ri;
		break;

	case OCOR:
		n->ival = li || ri;
		break;

	case ONOT:
		n->ival = !li;
		break;

	case OARSH:		
		n->ival = li >> ri;
		break;

	case ORSH:
		/* arithmetic on a signed type, as the backends shift it */
		if(n->t != nil && ((1<<n->t->type) & MUNSIGNED) == 0)
			n->ival = li >> ri;
		else
			n->ival = (ulong)li >> ri;
		break;

	case OALSH:	
		n->ival = li << ri;
		break;

	case OLSH:
		n->ival = (ulong)li << ri;
		break;

	/*
	 * Comparisons of float constants compare lf/rf (li/ri are unset
	 * then) and yield an int: `return 0.0 == 0.0;` used to diagnose
	 * "invalid float operator CONST" (musl/GNU `__imag__ x == 0.0`).
	 */
	case OEQ:
		n->ival = isflt ? lf == rf : li == ri;
		isflt = 0;
		break;

	case OGT:
		n->ival = isflt ? lf > rf : li > ri;
		isflt = 0;
		break;

	case ONEQ:
		n->ival = isflt ? lf != rf : li != ri;
		isflt = 0;
		break;

	case OGEQ:
		n->ival = isflt ? lf >= rf : li >= ri;
		isflt = 0;
		break;

	case OLEQ:
		n->ival = isflt ? lf <= rf : li <= ri;
		isflt = 0;
		break;

	case OLT:
		n->ival = isflt ? lf < rf : li < ri;
		isflt = 0;
		break;

	}
	if(!isflt)
		narrowconst(n);

	if(opt('c')) {
		if(n->t->type == TFLOAT || n->t->type == TSFLOAT || n->t->type == TLFLOAT)
			print("fold: %ld(%N) [%N] %ld(%N) = %e\n",
				li, l, n, ri, r, n->fval);
		else
			print("fold: %ld(%N) [%N] %ld(%N) = %ld\n",
				li, l, n, ri, r, n->ival);
	}

	n->type = OCONST;
	n->left = ZeroN;
	n->right = ZeroN;
	if(isflt) {
		/* the operator's own (already typechecked) type: a float op float
		 * folds to float, rounded to single precision */
		if(n->t == nil || (n->t->type != TFLOAT && n->t->type != TSFLOAT && n->t->type != TLFLOAT))
			n->t = builtype[TFLOAT];
		if(n->t->type == TSFLOAT)
			n->fval = (float)n->fval;
		if(fop == 0)
			diag(n, "invalid float operator %s", treeop[(uchar)n->type]+1);
	}
	/*
	 * The integer case used to always stamp `n->t = builtype[TINT]`
	 * here, discarding whatever real result type type.c's own
	 * tmathop() had already, correctly, unified both operands to
	 * (TLUINT, TLINT, TUINT, ... - whichever the operation's real
	 * arithmetic conversion produced) and replacing it with a fixed,
	 * always-32-bit-signed one - a real, confirmed bug this session
	 * found the hard way: llimits.h's own real trigger, unmodified
	 * Lua 5.4's `MAX_SIZET` (`(size_t)(~(size_t)0))`) - `~0` (parl.y
	 * desugars it to `0 ^ -1`, both operands already correctly
	 * unified to TLUINT by tmathop before this ever runs) folded down
	 * to a single OCONST here, its own real 64-bit value (all bits
	 * set) computed correctly - but then mistyped right back down to
	 * a plain 32-bit `int`, so every later stage (this constant's own
	 * eventual `sixconst()`, gen_expr()'s own OCONST case) loaded it
	 * as a bare 32-bit immediate and let the CPU's own free (zero,
	 * not sign) extension on a 32-bit register write silently drop
	 * its own upper 32 bits back to zero - `MAX_SIZET` computing as
	 * `0xFFFFFFFF` instead of the real, correct `0xFFFFFFFFFFFFFFFF`.
	 * Simply leaving `n->t` alone (already correct, set once by
	 * type-checking, well before this later constant-folding pass
	 * ever runs) fixes it - there is no real ambiguity left to
	 * resolve here the way con()'s own analogous fix needed one.
	 */
}

static void
commute(Node *n)
{
	Node *l, *r;

	if(n->t == ZeroT)
		return;

	l = n->left;
	r = n->right;

	if(n->type != l->type)
		return;
	/*
	 * Only associative operators may be reassociated as
	 * (x op c1) op c2 -> x op (c1 op c2). OEQ commutes (the
	 * constant is moved to the right by rewrite()) but is NOT
	 * associative: (x==c1)==c2 is not x==(c1==c2), e.g.
	 * (v==3)==1 must stay a test of the comparison's 0/1 result.
	 */
	if(n->type == OEQ)
		return;
	if(r->type != OCONST || l->right->type != OCONST)
		return;

	switch(n->t->type) {
	default:
		return;
	case TLINT:
	case TLUINT:
	case TCLONG:
	case TCULONG:
	case TINT:
	case TUINT:
	case TSINT:
	case TSUINT:
	case TCHAR:
	case TIND:
		break;
	}

	switch(n->type) {
	default:
		fatal("commute");

	case OADD:
		r->ival = r->ival + l->right->ival;
		n->left = l->left;
		break;

	case OMUL:
		r->ival = r->ival * l->right->ival;
		n->left = l->left;
		break;

	case OXOR:
		r->ival = r->ival ^ l->right->ival;
		n->left = l->left;
		break;

	case OLAND:
		r->ival = r->ival & l->right->ival;
		n->left = l->left;
		break;

	case OLOR:
		r->ival = r->ival | l->right->ival;
		n->left = l->left;
		break;
	}
}

int
ispow2(int a)
{
	int m, i;

	for(i = 0; i < builtype[TINT]->size*4; i++) {
		m = 1<<i;
		if((a & m) == a)
			return i;
	}
	return -1;
}

/*
 * fold away constant casts
 */
static void
convop(Node *n)
{
	/*
	 * `long`, not `int` - the exact same truncation bug foldop()'s own
	 * `li`/`ri` had (its own note there has the full story): any
	 * constant being cast that doesn't fit in 32 bits (a real `long`/
	 * `ulong` constant, or an earlier fold's own 64-bit result -
	 * `Node.ival` itself is already `long`) got silently truncated
	 * right here, the moment it was read into this local for the
	 * switch below to apply the cast's own real narrowing/no-op
	 * logic. Only the INTEGER path (`v = l->ival`) was affected - the
	 * FLOAT path just below already has its own separate, pre-existing
	 * 32-bit-range overflow check/warn, unrelated to and unchanged by
	 * this fix.
	 */
	long v;
	double fv;
	Node *l;

	l = n->left;
	if(l->t->type == TFLOAT || l->t->type == TSFLOAT || l->t->type == TLFLOAT) {
		if(l->fval > 0x7fffffff || l->fval < -0x7fffffff) {
			warn(n, "overflow in (INT)FLOAT conversion");
			return;
		}
		fv = l->fval;
		v = l->fval;
	}
	else {
		v = l->ival;
		fv = ival2d(l);
	}
	
	switch(n->t->type) {
	default:
		n->ival = v;
		break;

	case TCHAR:
		n->ival = v & 0xff;
		break;

	case TSINT:
		n->ival = v & 0xffff;
		if(n->ival & 0x8000)
			n->ival |= ~0xffff;
		break;

	case TSUINT:
		n->ival = v & 0xffff;
		break;

	/*
	 * `int`/`unsigned`/`signed char` narrow too, by the target's own
	 * width: `((unsigned)-1 >> 2) + 1` (zlib gzwrite.c's `max`) folded
	 * to 1<<62 and truncated to 0 at the store, so gz_comp() looped
	 * forever writing 0 bytes.
	 */
	case TINT:
	case TUINT:
	case TSCHAR:
	case TCLONG:
	case TCULONG:
		n->ival = v;
		narrowconst(n);
		break;

	case TFLOAT:
		n->fval = fv;
		break;

	case TSFLOAT:
		n->fval = (float)fv;
		break;

	case TLFLOAT:
		n->fval = fv;
		if(l->t->type == TLFLOAT)
			n->aux = l->aux;	/* keep the exact extended value */
		break;
	}
	n->left = ZeroN;
	n->type = OCONST;
}

static Sym*
mklab(void)
{
	char buf[32];
	static int nlab;

	sprint(buf, ".lab%d", nlab++);
	return enter(buf, Tid);
}

void
rewrite(Node *n)
{
	Sym *s, *s2;
	int p2;
	Type *t;
	Node *l, *r, *n1;

	if(n == ZeroN)
		return;

	if(opt('d'))
		print("rewrite: %N\n", n);

	l = n->left;
	r = n->right;

	/*
	 * Initializer and statement lists are built left-deep.  Large generated
	 * initializers (the embedded font table in wordprocess is about 75000
	 * elements) therefore used to consume one rewrite() stack frame per
	 * element and eventually crash.  Walk the spine explicitly, preserving
	 * the recursive left-to-right visitation order.  typechk() uses the same
	 * treatment for this tree shape.
	 */
	if(n->type == OLIST && l != nil && l->type == OLIST) {
		Node **rs, *p;
		int nr, cap;

		cap = 64;
		nr = 0;
		rs = malloc(cap * sizeof(Node*));
		for(p = n; p != nil && p->type == OLIST; p = p->left) {
			if(nr == cap) {
				cap *= 2;
				rs = realloc(rs, cap * sizeof(Node*));
			}
			rs[nr++] = p->right;
		}
		rewrite(p);
		while(nr > 0)
			rewrite(rs[--nr]);
		free(rs);
		return;
	}

	switch(n->type) {
	default:
		rewrite(l);
		rewrite(r);
		return;

	/*
	 * OTCHKED (type.c's own port note on it, and decl.c's
	 * localinit()'s): an already-typechecked-AND-rewritten subtree
	 * (ivardecl's own action, parl.y, runs both immediately on a
	 * declaration's init expression) reused later, not built fresh -
	 * typechk() already has its own pass-through case for exactly
	 * this reason (`*n = *l; return 0;`), but rewrite() had none,
	 * silently falling to the generic default just above and
	 * recursing into `l` a SECOND time. Harmless for most node
	 * shapes (rewrite()'s own simplifications are largely
	 * idempotent) but not for one that matters here: tyaddr()
	 * (type2.c, an array-to-pointer decay run automatically at the
	 * end of every typechk() call) encodes the decay as an
	 * OADDR wrapping a saved copy of the pre-decay node - which,
	 * when that copy's own type is OIND, looks structurally
	 * identical to a literal, semantically-empty `&(*expr)` a human
	 * might write. rewrite()'s own OADDR case simplifies exactly
	 * that shape away (`*n = *l->left`) - correct for the real
	 * `&*expr` idiom, but wrong here: it undoes tyaddr()'s decay,
	 * reverting a multi-dimensional array member index back to one
	 * dimension short of what the assignment actually needs
	 * (confirmed for real: `TString **p = G(L)->strcache[i];`,
	 * lstring.c - failed type-checking after this exact double
	 * rewrite, "incompatible types: **AGGR TString = *[2]*AGGR
	 * TString"). Same fix as typechk()'s own: pass through once,
	 * unwrapped, never re-rewritten.
	 */
	case OTCHKED:
		*n = *l;
		return;

	case OIF:
		rewrite(l);
		rewrite(r);
		if(l->type != OCONST || (((1<<l->t->type)&MINTEGRAL) == 0))
			return;
		if(l->ival) {			/* True */
			*n = *r;
			if(n->type != OELSE)
				return;
			n->type = OLIST;
			s = mklab();
			n1 = an(OLABEL, nil, nil);
			n1->sym = s;
			n1 = an(OLIST, r->right, n1);
			r = an(OGOTO, nil, nil);
			r->sym = s;
			r = an(OLIST, r, n1);
			n->right = r;
			return;
		}
		s = mklab();			/* False */
		if(r->type == OELSE) {
			*n = *r;
			n->type = OLIST;
			n1 = an(OGOTO, nil, nil);
			n1->sym = s;
			s2 = mklab();
			r = an(OGOTO, nil, nil);
			r->sym = s2;
			r = an(OLIST, n->left, r);
			n->left = an(OLIST, n1, r);
			n1 = an(OLABEL, nil, nil);
			n1->sym = s;
			r = an(OLABEL, nil, nil);
			r->sym = s2;
			n->right = an(OLIST, n->right, r);
			n->right = an(OLIST, n1, n->right);
			return;
		}
		n->type = OLIST;
		l = an(OGOTO, nil, nil);
		l->sym = s;
		n->left = l;
		r = an(OLABEL, nil, nil);
		r->sym = s;
		n->right = an(OLIST, n->right, r);
		return;

	/*
	 * `sizeof(long)==8?14:9` as a global ARRAY SIZE - musl's own real
	 * <bits/alltypes.h> (`pthread_attr_t`/`pthread_mutex_t`/`mtx_t`,
	 * every one of them via this exact idiom, real trigger for
	 * <sys/types.h>) - `applyarray()`'s own check (type3.c) requires
	 * the size expression's node to be a literal `OCONST` outright,
	 * not merely constant-VALUED; a ternary (`OCOND`) never folded to
	 * one at all before this - confirmed with the simplest possible
	 * repro, `int arr[1==1?14:9];`, no `sizeof` involved, still
	 * failing the same way. `case OIF` just above already folds the
	 * identical shape at STATEMENT level (dead-branch elimination
	 * when the condition is a compile-time constant) - this is the
	 * same idea one level down, at EXPRESSION level: `OCOND`'s own
	 * shape (`parl.y`'s own `an(OCOND, cond, an(OLIST, true, false))`)
	 * has no `OELSE`/label-rewriting complexity `OIF`'s own multi-exit
	 * control-flow shape needs - replacing `*n` with whichever
	 * already-rewritten branch the constant condition selects is
	 * enough; both branches are recursively folded first regardless
	 * of which one survives, so a further-nested constant ternary
	 * inside either arm folds too.
	 */
	case OCOND:
		rewrite(l);
		rewrite(r->left);
		rewrite(r->right);
		if(l->type != OCONST || (((1<<l->t->type)&MINTEGRAL) == 0))
			return;
		if(l->ival)
			*n = *r->left;
		else
			*n = *r->right;
		return;

	case OADD:			/* Commutative ops rewrite constants */
	case OEQ:			/* to the right */
	case OXOR:
	case OLAND:
	case OLOR:
		rewrite(l);
		rewrite(r);
		if(l->type == OCONST) {
			n->right = n->left;
			n->left = r;	
		}
		commute(n);
		l = n->left;
		r = n->right;
		break;

	case OMUL:
		rewrite(l);
		rewrite(r);

		/* Rewrite constant integer multiplies to shifts */
		if(r->type == OCONST)
		if(r->t->type != TFLOAT && r->t->type != TSFLOAT && r->t->type != TLFLOAT) {
			p2 = ispow2(r->ival);
			if(p2 > 0) {
				n->type = OALSH;
				r->ival = p2;
				rewrite(n);
				return;
			}
		}

		if(l->type == OCONST) {
			n->right = n->left;
			n->left = r;	
		}
		commute(n);
		l = n->left;
		r = n->right;
		break;

	case ODIV:
		rewrite(l);
		rewrite(r);

		/*
		 * Rewrite constant integer divides by a power of two to shifts -
		 * only where that is EXACT: an unsigned dividend (a logical
		 * shift). A signed `x / 2^k` truncates toward zero (-3/2 == -1)
		 * but an arithmetic shift floors (-3>>1 == -2), so it stays a
		 * real division; this used to turn every such divide into OARSH.
		 */
		if(r->type == OCONST && n->t != nil && ((1<<n->t->type) & MUNSIGNED))
		if(r->t->type != TFLOAT && r->t->type != TSFLOAT && r->t->type != TLFLOAT) {
			p2 = ispow2(r->ival);
			if(p2 <= 0)
				break;
			n->type = ORSH;
			r->ival = p2;
		}
		break;

	case OASGN:
	case OMOD:
	case OSUB:
	case OCAND:
	case OCOR:
	case OGT:
	case ONEQ:
	case OGEQ:
	case OLEQ:
	case OLT:
	case ORSH:
	case OLSH:
	case OARSH:
	case OALSH:
		rewrite(l);
		rewrite(r);
		break;

	case OADDR:
		rewrite(l);
		t = n->t;			/* Maybe decayed from tyaddr() -
						 * see OIND's own, identical
						 * "Maybe rewrite from DOT" note
						 * just below: `&*x` simplifies
						 * to plain `x` by value, but x's
						 * own type isn't always the type
						 * this OADDR was actually built
						 * to have (tyaddr()'s own array-
						 * decay, type2.c, builds exactly
						 * this &(*array-value) shape on
						 * purpose, needing ITS type kept,
						 * not the pre-decay pointer's -
						 * confirmed for real: a 2D array
						 * member index came out one
						 * dimension short, reverted by
						 * this exact simplification,
						 * without this fix). */
		if(l->type == OIND)
			*n = *l->left;
		if(l->type == OCONST)
			*n = *l;
		n->t = t;
		return;

	case OIND:
		rewrite(l);
		t = n->t;			/* Maybe rewrite from DOT */
		if(l->type == OADDR)
			*n = *l->left;
		n->t = t;
		return;

	case OCAST:
		rewrite(l);
		return;

	case OCONV:
		rewrite(l);
		if(l->type == OCONST)
			convop(n);
		return;

	case ODOT:
	case ONOT:
		rewrite(l);
		return;

	case OCONST:
	case ONAME:
	case OFUNC:
	case OAGDECL:
	case OUNDECL:
	case OADTDECL:
		return;
	}

	/* Fold the constant operators */
	if(l->type == OCONST)
	if(r->type == OCONST)
		foldop(n);
}

void
iter(Node *n, int doit)
{
	static Node *lp;
	Node *olp, *v, *f, *a, *s;

	if(n == nil)
		return;

	olp = nil;
	if(doit) {
		olp = lp;
		lp = n;
	}
	switch(n->type) {
	default:
		iter(n->left, 0);
		iter(n->right, 0);
		break;
	case OCASE:
		iter(n->right, 1);
		break;
	case OIF:
	case OFOR:
	case OWHILE:
	case ODWHILE:
		iter(n->left, 0);
		iter(n->right, 1);
		break;
	case OLIST:
		iter(n->left, doit);
		iter(n->right, doit);
		break;
	case OELSE:
		iter(n->left, 1);
		iter(n->right, 1);
		break;
	case OBLOCK:
	case OLBLOCK:
		iter(n->left, 1);
		break;
	case OASGN:
		if(n->right->type == OITER) {
			v = n->left;
			a = n->right;
			*n = *v;
			n = a;
			goto build;
		}
		iter(n->left, 0);
		iter(n->right, 0);
		break;
	case OITER:
		v = stknode(builtype[TINT]);
		latetemps = latetemps == nil ? v : an(OLIST, latetemps, v);
	build:
		if(n->right->type == OCONST)
			a = n->right;
		else {
			a = stknode(builtype[TINT]);
			latetemps = latetemps == nil ? a : an(OLIST, latetemps, a);
		}

		f = an(OPINC, v, ZeroN);
		f = an(OLIST, an(OLT, v, a), f);
		s = an(OCONV, n->left, ZeroN);
		s->t = builtype[TINT];
		f = an(OLIST, an(OASGN, v, s), f);
		f = an(OFOR, f, dupn(lp));
		s = an(OCONV, n->right, ZeroN);
		s->t = builtype[TINT];
		if(a->type != OCONST)
			f = an(OLIST, an(OASGN, a, s), f);

		*lp = *f;
		lp = f->right;
		*n = *v;
		break;		
	}
	if(doit)
		lp = olp;
}
