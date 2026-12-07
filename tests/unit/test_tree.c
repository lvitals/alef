#include <u.h>
#include <libc.h>
#include <bio.h>
#include <stdio.h>
#include <stdlib.h>
#include "parl.h"
/* extern, not nothing - see the note in test_misc.c. */
#define Extern extern
#include "globl.h"
#include "y.tab.h"

/*
 * Same test-harness stand-ins pattern as test_misc.c: main.c's own
 * diagnostics (diag()/warn()/fatal()/yyerror()) - main.o is
 * deliberately excluded from $(ALEFLIB) (see the Makefile) so it
 * never collides with this file's own main(). Every other function
 * this file used to stub (typecmp/typechk/typeval/vcmp/walktype -
 * type.c/type2.c; rtnode/dynt - func.c/misc.c) is ported for real now
 * and comes from $(ALEFLIB) instead. rewrite()'s OIF case calls
 * mklab(), a tree.c-local helper that calls lex.c's enter() to
 * register a fresh internal label symbol - which pulls lex.c's own
 * undefined reference to yylval into this link too, even though this
 * test never calls into the lexer/parser directly.
 */
static int diag_calls, warn_calls;

void
diag(Node *n, char *fmt, ...)
{
	USED(n); USED(fmt);
	diag_calls++;
}

void
warn(Node *n, char *fmt, ...)
{
	USED(n); USED(fmt);
	warn_calls++;
}

void
fatal(char *fmt, ...)
{
	USED(fmt);
	fprintf(stderr, "FAIL: fatal() called unexpectedly\n");
	exit(1);
}

void
yyerror(const CompilationContext *context, char *fmt, ...)
{
	USED(context); USED(fmt);
	fprintf(stderr, "FAIL: yyerror() called unexpectedly\n");
	exit(1);
}

YYSTYPE yylval;
YYLTYPE yylloc;	/* and its location (parl.y %locations) */

static int checks, failures;

static void
ck(int cond, const char *what)
{
	checks++;
	if(!cond) {
		failures++;
		fprintf(stderr, "FAIL: %s\n", what);
	}
}

static Type IntType = { .type = TINT };
static Type FloatType = { .type = TFLOAT };
static Type UintType = { .type = TUINT };

static void
init_test_types(void)
{
	const TargetInfo *info;

	info = target_info(ALEF_DM_LP64);
	IntType.align = info->int_align;
	IntType.size = info->int_size;
	FloatType.align = info->double_align;
	FloatType.size = info->double_size;
	builtype[TINT] = &IntType;
}

static Node *
mkconst(long ival)
{
	Node *n;

	n = an(OCONST, ZeroN, ZeroN);
	n->t = &IntType;
	n->ival = ival;
	return n;
}

static Node *
mkfconst(double fval)
{
	Node *n;

	n = an(OCONST, ZeroN, ZeroN);
	n->t = &FloatType;
	n->fval = fval;
	return n;
}

static void
test_frontend_helpers(void)
{
	Node *a, *b, *brk, *list, *vec[2], *v, *bad;
	Type array, fun, ptr;
	Sym vsym;

	/* func.c: flatten argument lists in source order and ignore breaks. */
	a = mkconst(1);
	b = mkconst(2);
	brk = an(OBREAK, ZeroN, ZeroN);
	list = an(OLIST, a, an(OLIST, brk, b));
	veccnt = 0;
	treeflat(list, vec);
	ck(veccnt == 2, "treeflat counts list leaves but not OBREAK");
	ck(vec[0] == a && vec[1] == b, "treeflat preserves source order");
	ck(promote(an(ONAME, ZeroN, ZeroN), an(ONAME, ZeroN, ZeroN)) == 1,
		"promote rejects nodes left untyped by an earlier error");

	/* init.c: direct semantic checks that need no parser or code generator. */
	memset(&vsym, 0, sizeof(vsym));
	vsym.name = "value";
	v = an(ONAME, ZeroN, ZeroN);
	v->sym = &vsym;

	diag_calls = 0;
	bad = an(OINDEX, mkconst(0), mkconst(1));
	ck(tasgninit(&IntType, bad, 0) == 1 && diag_calls == 1,
		"tasgninit rejects an array designator for a scalar");

	memset(&array, 0, sizeof(array));
	array.type = TARRAY;
	array.next = &IntType;
	array.size = IntType.size;
	diag_calls = 0;
	ck(tasgninit(&array, mkconst(1), 0) == 1 && diag_calls == 1,
		"tasgninit requires braces for an array");

	memset(&fun, 0, sizeof(fun));
	fun.type = TFUNC;
	diag_calls = 0;
	ck(tasgninit(&fun, mkconst(1), 0) == 1 && diag_calls == 1,
		"tasgninit rejects a non-initialisable type");

	diag_calls = 0;
	doinit(v, &array, mkconst(1), 0);
	ck(diag_calls == 1, "doinit requires a static array initializer list");

	memset(&ptr, 0, sizeof(ptr));
	ptr.type = TIND;
	ptr.next = &IntType;
	bad = an(ONAME, ZeroN, ZeroN);
	bad->t = nil;
	diag_calls = 0;
	doinit(v, &ptr, bad, 0);
	ck(diag_calls == 1, "doinit diagnoses an undefined pointer initializer");
}

static void
test_ispow2(void)
{
	/*
	 * ispow2() only checks shifts through half the target int width (16 here): a
	 * loop-bound artifact of the original algorithm, not something
	 * this port changed. It also returns 0, not -1, for a==0: the
	 * bit test `(a & (1<<i)) == a` is trivially true for a==0 at
	 * i==0 already (0 & 1 == 0), rather than failing all the way
	 * through to -1. Both rewrite()'s own callers (OMUL requires
	 * p2>0, ODIV rejects p2<=0) already guard around exactly this,
	 * so it's a known, load-bearing quirk, not a bug to "fix" here.
	 */
	ck(ispow2(1) == 0, "ispow2(1) == 0");
	ck(ispow2(2) == 1, "ispow2(2) == 1");
	ck(ispow2(4) == 2, "ispow2(4) == 2");
	ck(ispow2(8) == 3, "ispow2(8) == 3");
	ck(ispow2(1<<10) == 10, "ispow2(1<<10) == 10");
	ck(ispow2(1<<15) == 15, "ispow2(1<<15) == 15 (last shift the loop checks)");
	ck(ispow2(1<<16) == -1, "ispow2(1<<16) == -1 (past the loop bound)");
	ck(ispow2(0) == 0, "ispow2(0) == 0 (see above, not -1)");
	ck(ispow2(3) == -1, "ispow2(3) == -1");
	ck(ispow2(6) == -1, "ispow2(6) == -1");
}

static void
test_rewrite_fold_arith(void)
{
	Node *n;

	builtype[TINT] = &IntType;
	builtype[TFLOAT] = &FloatType;

	/* OADD of two int constants: rewrite -> foldop -> OCONST (the
	 * operator typed, as the type checker leaves it: foldop leaves alone
	 * a node without a type) */
	n = an(OADD, mkconst(2), mkconst(3));
	n->t = &IntType;
	rewrite(n);
	ck(n->type == OCONST && n->ival == 5, "rewrite folds 2+3 to OCONST 5");

	/* mixed operand types: right float / left int, and vice versa -
	 * foldop's own inner switch(r->t->type){switch(l->t->type)} has
	 * a case for each combination */
	n = an(OADD, mkconst(2), mkfconst(3.0));
	n->t = &FloatType;
	rewrite(n);
	ck(n->type == OCONST && n->fval == 5.0, "rewrite folds int+float (right float)");

	n = an(OADD, mkfconst(2.0), mkconst(3));
	n->t = &FloatType;
	rewrite(n);
	ck(n->type == OCONST && n->fval == 5.0, "rewrite folds float+int (left float)");

	/* OASGN reaching foldop (both sides happen to be constants):
	 * foldop's own OASGN case returns immediately, before setting
	 * n->type to OCONST - so it stays OASGN, unlike every other
	 * foldable op. */
	n = an(OASGN, mkconst(1), mkconst(2));
	rewrite(n);
	ck(n->type == OASGN, "rewrite: foldop's OASGN case leaves the node as OASGN");

	/* OSUB of two float constants */
	n = an(OSUB, mkfconst(2.5), mkfconst(1.0));
	n->t = &FloatType;
	rewrite(n);
	ck(n->type == OCONST && n->fval == 1.5, "rewrite folds 2.5-1.0 (float) to OCONST 1.5");

	/* division by zero constant: diag() called, still folds (ival=li/ri UB
	 * avoided here by using floats, which just produce inf, not a trap) */
	diag_calls = 0;
	n = an(ODIV, mkfconst(1.0), mkfconst(0.0));
	n->t = &FloatType;
	rewrite(n);
	ck(diag_calls == 1, "rewrite: constant division by zero calls diag once");

	/* a non-constant operand: no folding, just recursion (default case) */
	{
		Node *name;
		name = an(ONAME, ZeroN, ZeroN);
		n = an(OADD, mkconst(2), name);
		rewrite(n);
		ck(n->type == OADD, "rewrite leaves a non-constant OADD alone");
	}
}

static void
test_rewrite_mul_to_shift(void)
{
	Node *n;

	/* x * 8 -> x << 3 */
	{
		Node *name = an(ONAME, ZeroN, ZeroN);
		n = an(OMUL, name, mkconst(8));
		rewrite(n);
		ck(n->type == OALSH, "rewrite turns constant-power-of-2 OMUL into OALSH");
		ck(n->right->ival == 3, "rewrite: shift amount is log2 of the constant");
	}

	/* x * 6 (not a power of 2): stays OMUL */
	{
		Node *name = an(ONAME, ZeroN, ZeroN);
		n = an(OMUL, name, mkconst(6));
		rewrite(n);
		ck(n->type == OMUL, "rewrite leaves non-power-of-2 constant OMUL alone");
	}
}

static void
test_rewrite_commute(void)
{
	Node *n, *name;

	/*
	 * (x+3)+5: rewrite()'s OADD case recurses into both children
	 * first (leaving the inner "x+3" alone, since x isn't constant),
	 * then finds n->type==l->type (OADD==OADD) with r and l->right
	 * both OCONST - exactly commute()'s trigger - folding the two
	 * constants (3+5=8) and hoisting x to be n's direct left child.
	 */
	name = an(ONAME, ZeroN, ZeroN);
	n = an(OADD, an(OADD, name, mkconst(3)), mkconst(5));
	/* commute()'s very first check is `if(n->t == ZeroT) return;` -
	 * both OADD nodes need a real ->t for it to engage at all. */
	n->t = &IntType;
	n->left->t = &IntType;
	rewrite(n);
	ck(n->type == OADD, "rewrite: commute() keeps the outer node an OADD");
	ck(n->left == name, "rewrite: commute() hoists the non-constant operand to ->left");
	ck(n->right->ival == 8, "rewrite: commute() folds the two constants together (3+5)");
}

static void
test_rewrite_div_to_shift(void)
{
	Node *n;
	Node *name = an(ONAME, ZeroN, ZeroN);
	Node *sname = an(ONAME, ZeroN, ZeroN);

	/* unsigned x / 4 -> x >> 2 (logical, ORSH), constant replaced by the shift amount */
	n = an(ODIV, name, mkconst(4));
	n->t = &UintType;
	rewrite(n);
	ck(n->type == ORSH, "rewrite turns an unsigned constant-power-of-2 ODIV into ORSH");
	ck(n->right->ival == 2, "rewrite: shift amount is log2 of the divisor");

	/* signed x / 4 stays a division: -3/2 == -1 (truncation), but -3>>1 == -2 */
	n = an(ODIV, sname, mkconst(4));
	n->t = &IntType;
	rewrite(n);
	ck(n->type == ODIV, "rewrite leaves a signed constant-power-of-2 ODIV alone");
}

static void
test_rewrite_addr_ind(void)
{
	Node *n, *inner;

	/*
	 * &*x -> x (OADDR of OIND cancels): `*n = *l->left` copies x's
	 * *contents* into n's already-allocated Node - n keeps its own
	 * address (it's still the same rewrite(n) the caller holds a
	 * pointer to), it just now holds a copy of x's fields, rather
	 * than n becoming a pointer to x.
	 */
	inner = an(ONAME, ZeroN, ZeroN);
	n = an(OADDR, an(OIND, inner, ZeroN), ZeroN);
	rewrite(n);
	ck(n->type == inner->type && n->left == inner->left && n->right == inner->right,
		"rewrite: &*x collapses n into a copy of x's fields");

	/* *&x -> x (OIND of OADDR cancels, preserving n->t) */
	{
		Node *addr;
		Type *savedt = &FloatType;
		inner = an(ONAME, ZeroN, ZeroN);
		addr = an(OADDR, inner, ZeroN);
		n = an(OIND, addr, ZeroN);
		n->t = savedt;
		rewrite(n);
		ck(n->left == inner->left && n->t == savedt,
			"rewrite: *&x collapses to x, keeping the OIND's own ->t");
	}
}

static void
test_rewrite_if(void)
{
	Node *n, *then, *els;

	/* if(1) then -> just `then` (no OELSE) */
	then = an(ONAME, ZeroN, ZeroN);
	n = an(OIF, mkconst(1), then);
	rewrite(n);
	ck(n->left == then->left && n->right == then->right && n->type == then->type,
		"rewrite: if(true) with no else collapses to the then-branch");

	/* if(0) then; else els -> desugars to a label/goto OLIST (n->type == OLIST) */
	then = an(ONAME, ZeroN, ZeroN);
	els = an(ONAME, ZeroN, ZeroN);
	n = an(OIF, mkconst(0), an(OELSE, then, els));
	rewrite(n);
	ck(n->type == OLIST, "rewrite: if(false)/else desugars into an OLIST of goto/labels");

	/* if(0) then, no else -> desugars to goto/label OLIST too */
	then = an(ONAME, ZeroN, ZeroN);
	n = an(OIF, mkconst(0), then);
	rewrite(n);
	ck(n->type == OLIST && n->left->type == OGOTO,
		"rewrite: if(false) with no else still desugars via goto/label");

	/* if(x) ... with a non-constant condition: left alone (just recurses) */
	{
		Node *cond = an(ONAME, ZeroN, ZeroN);
		then = an(ONAME, ZeroN, ZeroN);
		n = an(OIF, cond, then);
		rewrite(n);
		ck(n->type == OIF, "rewrite: non-constant if condition is untouched");
	}
}

static void
test_rewrite_misc_cases(void)
{
	Node *n;

	/* OCONV of a constant folds via convop */
	n = an(OCONV, mkconst(300), ZeroN);
	n->t = &IntType;
	n->t->type = TCHAR;
	rewrite(n);
	ck(n->type == OCONST && n->ival == (300 & 0xff),
		"rewrite: OCONV of a constant folds via convop (TCHAR masks to a byte)");
	n->t->type = TINT; /* restore: IntType is shared */

	/* OCONV of a float constant that overflows int range: convop warns
	 * and leaves the node as-is (still OCONV, not OCONST) */
	warn_calls = 0;
	n = an(OCONV, mkfconst(1e20), ZeroN);
	n->t = &IntType;
	rewrite(n);
	ck(warn_calls == 1, "rewrite: OCONV overflow calls warn once");
	ck(n->type == OCONV, "rewrite: OCONV overflow leaves the node unfolded");

	/* terminal node types return immediately, untouched */
	n = an(ONAME, ZeroN, ZeroN);
	rewrite(n);
	ck(n->type == ONAME, "rewrite: ONAME is a terminal case, left as-is");

	n = ZeroN;
	rewrite(n); /* must not crash on nil */
	ck(1, "rewrite(ZeroN) does not crash");
}

static void
test_rewrite_deep_list(void)
{
	Node *list;
	int i;

	/* Generated byte-array initializers can contain tens of thousands of
	 * elements.  Their OLIST tree is left-deep and must not make rewrite()
	 * recurse once per element. */
	list = mkconst(0);
	for(i = 1; i < 100000; i++)
		list = an(OLIST, list, mkconst(i));
	rewrite(list);
	ck(list->type == OLIST, "rewrite handles a 100000-element left-deep OLIST");
}

/*
 * iter() (the `x := lo to hi` for-range desugaring) keeps a static
 * `lp` pointer to the innermost enclosing loop body it's currently
 * rewriting in place, threaded through OFOR/OASGN/OITER via a `goto
 * build` between two switch cases - deliberately not exercised here:
 * getting a synthetic tree right for that specific path (v.s. just
 * getting a plausible-looking one that happens to not crash) needs
 * a real parsed `for` statement to build on, which needs decl.c/
 * type.c (not ported yet). What's covered here is iter()'s plain
 * structural dispatch: it doesn't crash and doesn't corrupt nodes
 * it isn't supposed to touch, on every non-OITER case.
 */
static void
test_iter_dispatch(void)
{
	Node *leaf, *list, *blk, *kase, *els, *forn;

	leaf = an(ONAME, ZeroN, ZeroN);
	iter(leaf, 0);
	ck(leaf->type == ONAME, "iter: default case doesn't mutate a plain leaf");

	iter(ZeroN, 0);
	iter(ZeroN, 1);
	ck(1, "iter(ZeroN, ...) does not crash");

	list = an(OLIST, an(ONAME, ZeroN, ZeroN), an(ONAME, ZeroN, ZeroN));
	iter(list, 0);
	ck(list->type == OLIST, "iter: OLIST case doesn't mutate the list node itself");

	blk = an(OBLOCK, an(ONAME, ZeroN, ZeroN), ZeroN);
	iter(blk, 0);
	ck(blk->type == OBLOCK, "iter: OBLOCK recurses into ->left without mutating ->type");

	kase = an(OCASE, ZeroN, an(ONAME, ZeroN, ZeroN));
	iter(kase, 0);
	ck(kase->type == OCASE, "iter: OCASE recurses into ->right (doit=1)");

	els = an(OELSE, an(ONAME, ZeroN, ZeroN), an(ONAME, ZeroN, ZeroN));
	iter(els, 0);
	ck(els->type == OELSE, "iter: OELSE recurses into both sides (doit=1)");

	/* OFOR/OWHILE/etc dispatch the same way: ->left with doit=0,
	 * ->right (the loop body) with doit=1. A body with no OITER
	 * inside it just recurses normally. */
	forn = an(OFOR, an(ONAME, ZeroN, ZeroN), an(ONAME, ZeroN, ZeroN));
	iter(forn, 0);
	ck(forn->type == OFOR, "iter: OFOR recurses left(doit=0)/right(doit=1) without mutating itself");
}

/* void, not int: see the comment on test_misc.c's main() for why. */
void main(void);

void
main(void)
{
	init_test_types();
	test_frontend_helpers();
	test_ispow2();
	test_rewrite_fold_arith();
	test_rewrite_mul_to_shift();
	test_rewrite_commute();
	test_rewrite_div_to_shift();
	test_rewrite_addr_ind();
	test_rewrite_if();
	test_rewrite_misc_cases();
	test_rewrite_deep_list();
	test_iter_dispatch();

	printf("%d/%d checks passed\n", checks - failures, checks);
	exits(failures != 0 ? "test failures" : 0);
}
