/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/type.c: the
 * arithmetic/pointer type-coercion engine (tmathop, driven by
 * tcom.h's moptype/logtype tables) and typechk(), the expression
 * type-checker every other file's rewrite()/tycall()/doinit() etc.
 * call before touching a subtree. Pure semantic analysis, no
 * backend-specific code (confirmed by grep: no Inst/ai/mkaddr/ilink/
 * funentry/becomentry/sucalc/preamble anywhere in this file).
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "parl.h"
#include "y.tab.h"
#define Extern extern
#include "globl.h"
#include "tcom.h"

/*
 * detect casts which generate no code
 */
int
convisnop(Type *t1, Type *t2)
{
	int i, b;

	i = 0;
	if(t2)
		i = t2->type;
	b = 1<<i;
	i = 0;
	if(t1)
		i = t1->type;
	if(b)
	if(b & nopconv[i])
		return 1;

	return 0;
}

int
isnil(Node *n)
{
	Type *t;

	if(n->type != OCONST)
		return 0;

	t = n->t;
	if(t->type != TIND || t->next->type != TVOID)
		return 0;

	if(n->ival != 0)
		return 0;

	return 1;
}

/*
 * Real C's own null-pointer-constant rule: a plain integer constant
 * expression with value 0 (`0`, not necessarily written that way -
 * lgc.c's own real trigger, unmodified Lua 5.4, `default: lua_assert
 * (0); return 0;` inside a function declared to return `GCObject **`)
 * implicitly converts to a null pointer of ANY pointer type, in
 * assignment/return/initializer contexts alike - unlike isnil() just
 * above, which recognizes only ALEF's OWN `nil` keyword (already
 * void*-typed by the time it reaches here, an entirely separate real
 * literal shape - see this file's own `isnil()`, which stays as-is
 * for its own existing Alef-specific callers, TCHANNEL/TPOLY nil-
 * comparison included). A plain C integer literal `0` has ordinary
 * `int` type at this point (TINT, not TIND) - typeval()'s own type-
 * pair table (tcom.h's `typeasgn[TIND] == 0`) has no entry allowing
 * it, and promote() doesn't special-case a bare scalar literal either
 * - so every caller that already checks isnil() as an alternative to
 * typeval()/promote() failing (OASGN/ORET, this file; tasgninit(),
 * init.c) needs this as a SECOND, separate check for the same reason.
 */
int
isnullconst(Node *n)
{
	long v;

	/* (void*)0 and integer constant expressions not yet folded
	 * (`(void*)!(1)`, tgmath.h's __type1 trick) */
	while(n->type == OCONV && n->t != nil &&
	      (n->t->type == TIND || ((1<<n->t->type) & MINTEGRAL)) &&
	      (n->t->type != TIND || n->t->next == nil || n->t->next->type == TVOID))
		n = n->left;
	return intconstval(n, &v) && v == 0;
}

/* Value of an integer constant expression, folding what rewrite() does
 * not (ONOT); 0 when n is not constant. */
int
intconstval(Node *n, long *v)
{
	long a;

	while(n->type == OCONV && n->t != nil && ((1<<n->t->type) & MINTEGRAL))
		n = n->left;
	if(n->type == ONOT) {
		if(!intconstval(n->left, &a))
			return 0;
		*v = !a;
		return 1;
	}
	if(n->type != OCONST) {
		switch(n->type) {
		case OADD: case OSUB: case OMUL: case OEQ: case ONEQ:
		case OLT: case OGT: case OLEQ: case OGEQ: case OCAND: case OCOR:
		case OLAND: case OLOR: case OXOR: case OLSH: case ORSH:
			rewrite(n);
			break;
		}
	}
	if(n->type != OCONST || n->t == nil || ((1<<n->t->type) & MINTEGRAL) == 0)
		return 0;
	*v = n->ival;
	return 1;
}

/*
 * True when assigning/converting src to dst would discard const or
 * volatile from a pointed-to type (ISO C constraint on pointers).
 */
int
discardsqual(Type *dst, Type *src)
{
	if(dst == nil || src == nil)
		return 0;
	while(dst->type == TIND && src->type == TIND) {
		dst = dst->next;
		src = src->next;
		if(dst == nil || src == nil)
			return 0;
		if(((src->qual & ~dst->qual) & (Qconst|Qvolatile)) != 0)
			return 1;
	}
	return 0;
}

/* sizeof/_Alignof: size_t in C, int as in Alef */
static Type*
storagetype(void)
{
	return cmode ? sizettype() : builtype[TINT];
}

static int
constwrite(Node *n, Type *t)
{
	if(t != nil && (t->qual & Qconst)) {
		diag(n, "assignment of read-only location");
		return 1;
	}
	return 0;
}

/*
 * Widens `n` (an integer index/offset expression - real C allows any
 * integer type here, `ptr + i` for a narrow `char i` included) to
 * pointer width (TLINT/TLUINT, the same 8 bytes as
 * TIND itself, machdep.h's own note) before it becomes tmathop()'s
 * own scale-multiplication operand, below - real C's own pointer-
 * arithmetic semantics scale the OFFSET at pointer width, never at
 * the index expression's own original (possibly narrower) type,
 * exactly the promotion int/unsigned arithmetic already gets before
 * multiplying by anything else. Missing before: the scale
 * multiplication (`index * sizeof(element)`) used to keep the
 * INDEX's own original type (`n->t` unchanged, often a plain 32-bit
 * TINT/TUINT) - correct as long as the scaled product never exceeds
 * 32 bits, but silently WRONG (a real, confirmed truncation, not a
 * guess) once it does: a native.c 32-bit `shl`/`imul` computing the
 * byte offset loses the overflow bit before it ever reaches the
 * pointer addition, corrupting the final address - lstring.c's own
 * real trigger, unmodified Lua 5.4 (`tb->hash[lmod(h, tb->size)]`,
 * `h` a full 32-bit hash value) crashed on this exact shape. Zero/
 * sign-extension is chosen by MUNSIGNED (parl.h) - matching the SAME
 * classification condchk()'s own OLO/OHI rewrite already uses for an
 * unsigned-vs-signed comparison - so a genuinely negative signed
 * index still widens correctly (sign-extends), not just the unsigned
 * case this specific bug happened to be found through.
 */
static Node*
widenptroffset(Node *n)
{
	Node *dup;
	Type *wt;

	/* as wide as a pointer: int where that is a pointer's size (the Z80
	 * family), so `p + i` scales without wider arithmetic */
	if(builtype[TIND]->size == builtype[TINT]->size)
		wt = builtype[((1<<n->t->type) & MUNSIGNED) ? TUINT : TINT];
	else
		wt = builtype[((1<<n->t->type) & MUNSIGNED) ? TLUINT : TLINT];
	dup = dupn(n);
	n->type = OCONV;
	n->right = nil;
	n->t = wt;
	n->left = dup;
	return n;
}

/*
 * type arithmetic operators and do pointer arith scaling
 */
/*
 * `a[i]` of a decayed array (ptr, OADDR of the array): mark its index (the
 * widened integer operand, before scaling) with the array's element count
 * for -fsanitize=bounds - the index, not the OADD, which rewrite() may fold
 * other offsets into.  A trailing struct member array may be a flexible one
 * in disguise (`char name[1]`), as clang assumes by default.
 */
static void
subscriptbound(Node *n, Node *ptr, Node *index)
{
	Type *at;
	Node *x;
	vlong bound;

	if(ptr->type != OADDR || ptr->left == nil || ptr->left->ubmark == Ubflexarray)
		return;
	at = ptr->left->t;
	if(at == nil || at->type != TARRAY || at->next == nil || at->next->size <= 0 ||
	   at->size <= 0 || at->dcltree != nil)
		return;
	/* a constant index is known now; rewrite() would fold the array's
	 * own offset into it */
	x = index->type == OCONV ? index->left : index;
	if(x != nil && x->type == OCONST) {
		bound = at->size / at->next->size;
		if((vlong)x->ival < 0 || (vlong)x->ival > bound ||
		   ((vlong)x->ival == bound && n->ubmark != Ubsubscriptaddr))
			warn(n, "array index %lld is past the end of the array (%lld elements)",
				(vlong)x->ival, (vlong)bound);
		return;
	}
	index->ubmark = n->ubmark == Ubsubscriptaddr ? Ubindexaddr : Ubindex;
	index->ubbound = at->size / at->next->size;
	index->ubarray = at;
	index->srcline = n->srcline;
	index->srccol = n->srccol;
}

/* n becomes its value converted to t. */
static void
convto(Node *n, Type *t)
{
	Node *val;

	val = dupn(n);
	n->type = OCONV;
	n->right = nil;
	n->t = t;
	n->left = val;
}

/*
 * C's `unsigned short` where int holds all its values: it promotes to
 * int, not to unsigned.  Alef's usint is unsigned in arithmetic (the
 * tables), and so is C's where int is no wider (the Z80 family).
 */
static int
cushort(Type *t)
{
	return cmode && t->type == TSUINT && t->size < builtype[TINT]->size;
}

/* A C bitfield narrower than int, whatever its declared sign: int too. */
static int
cbitfield(Node *n)
{
	return cmode && n->type == OBITF && n->aux != nil && ((1<<n->t->type) & MUNSIGNED) &&
		((Type*)n->aux)->bitw < 8 * builtype[TINT]->size;
}

static int
tmathop(Node *n, int logical, int comparison)
{
	int v;
	char *op;
	Type *bt;
	Node *newn, *l, *r, *siz;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	l = n->left;
	r = n->right;
	if(opt('m'))
		print("tmathop: %N l %N r %N\n", n,  l, r);
	/* C's signed char is a real one-byte signed integer.  Alef has a
	 * distinct TSCHAR type for it; promote it before consulting the
	 * ordinary arithmetic tables, just as the C integer promotions do. */
	if(l->t->type == TSCHAR || cushort(l->t) || cbitfield(l))
		convto(l, builtype[TINT]);
	if(r->t->type == TSCHAR || cushort(r->t) || cbitfield(r))
		convto(r, builtype[TINT]);
	/* C: a shift has the type of its promoted left operand, whatever the
	 * count's; Alef takes the operands' common type */
	if(cmode && (n->type == OLSH || n->type == ORSH || n->type == OLSHEQ || n->type == ORSHEQ) &&
	   ((1<<l->t->type) & MINTEGRAL) && ((1<<r->t->type) & MINTEGRAL)) {
		bt = l->t;
		if(bt->size < builtype[TINT]->size)
			bt = builtype[TINT];
		if(r->t->type != bt->type)
			convto(r, bt);
	}

	if(l->t->type == TIND && n->type == OSUB && r->t->type == TIND) {
		/* C pointer subtraction yields ptrdiff_t: a signed integer as wide
		 * as a pointer - 64 bits on amd64 (TINT there selected a 32-bit
		 * subtraction), 16 on the Z80 family (TLINT a 64-bit one). */
		n->t = builtype[TIND]->size == builtype[TINT]->size ? builtype[TINT] : builtype[TLINT];
		bt = l->t->next;
		if(bt->type == TXXX)
			typesut(bt);
		v = bt->size;
		/* Make ODIV (OSUB ptr ptr) size */
		if(v <= 0) {
			diag(n, "pointer SUB '%T' illegal", l->t);
			return 1;
		}
		if(v == 1)
			return 0;

		newn = con(v);
		newn = an(ODIV, nil, newn);
		newn->t = newn->right->t;
		newn->left = dupn(n);
		*n = *newn;
		return 0;
	}
	/* C: a pointer compared with an integer that is not a null pointer
	 * constant - GCC's "comparison between pointer and integer", a
	 * warning; the integer becomes a pointer */
	if(cmode && comparison && !logical &&
	   ((l->t->type == TIND && ((1<<r->t->type) & MINTEGRAL)) ||
	    (r->t->type == TIND && ((1<<l->t->type) & MINTEGRAL)))) {
		Node *in = l->t->type == TIND ? r : l;
		Type *pt = l->t->type == TIND ? l->t : r->t;

		warn(n, "comparison between pointer and integer");
		newn = dupn(in);
		in->type = OCONV;
		in->right = nil;
		in->t = pt;
		in->left = newn;
	}
	v = comparison ? logtype[l->t->type][r->t->type]
		: moptype[l->t->type][r->t->type];

	switch(v) {
	case TFLOAT:
	case TSFLOAT:
	case TLFLOAT:
	case TIND:
		if(logical == 0)
			break;

		/* Fall through */
	case 0:
		goto bad;
	}

	/* One side needs fixing */
	if(v == TIND && !comparison) {
		switch(n->type) {
		default:
			goto bad;
		case OADD:
		case OSUB:
		case OADDEQ:
		case OSUBEQ:
			break;
		}
		op = treeop[(uchar)n->type]+1;
		/* Insert OADD (OMUL size int) ptr */
		if(l->t->type == TIND) {
			n->t = l->t;
			bt = l->t->next;
			if(bt->type == TXXX)
				typesut(bt);

			v = bt->size;
			if(v <= 0 && bt->type == TARRAY && bt->dcltree != nil && bt->next != nil){
				/* pointer to a VLA row (`char (*p)[width]`): run-time stride */
				r = widenptroffset(r);
				n->right = an(OMUL, r, dupn(bt->dcltree));
				n->right->t = r->t;
				if(bt->next->size != 1){
					n->right = an(OMUL, n->right, con(bt->next->size));
					n->right->t = r->t;
				}
				return 0;
			}
			if(v <= 0)
				goto perr;
			r = widenptroffset(r);
			if(n->ubmark == Ubsubscript || n->ubmark == Ubsubscriptaddr)
				subscriptbound(n, l, r);
			n->right = r;
			if(v == 1)
				return 0;
			siz = con(v);
			newn = an(OMUL, r, siz);
			newn->t = r->t;
			n->right = newn;
			return 0;
		}

		n->t = r->t;
		bt = r->t->next;
		if(bt->type == TXXX)
			typesut(bt);
		v = bt->size;
		if(v <= 0) {
			perr:
			diag(n, "pointer %s '%T' illegal", op, l->t);
			return 1;
		}
		l = widenptroffset(l);
		if(n->ubmark == Ubsubscript || n->ubmark == Ubsubscriptaddr)
			subscriptbound(n, r, l);	/* `i[a]` */
		n->left = l;
		if(v == 1)
			return 0;
		siz = con(v);
		newn = an(OMUL, l, siz);
		newn->t = l->t;
		n->left = newn;
		return 0;
	}

	/* Propogate results and insert converts to fix types */
	n->t = builtype[v];	
	if(l->t->type != v) {
		if(typecmp(n->t, l->t, 5) == 0) {
			newn = dupn(l);
			l->type = OCONV;
			l->right = nil;
			l->t = n->t;
			l->left = newn;
		}
	}
	if(r->t->type != v) {
		n->t = l->t;
		if(typecmp(n->t, r->t, 5) == 0) {
			newn = dupn(r);
			r->type = OCONV;
			r->right = nil;
			r->t = n->t;
			r->left = newn;
		}
	}
	/* `long long op long` is `long long`: one type here, but named as
	 * written (-fsanitize= reports) */
	if((v == TLINT || v == TLUINT) && !n->t->longlong &&
	   ((l->t->longlong && l->t->type == v) || (r->t->longlong && r->t->type == v))) {
		Type *ll = malloc(sizeof(Type));

		*ll = *n->t;
		ll->longlong = 1;
		n->t = ll;
	}
	if(opt('m')) {
		print("tmathop: %T %T result %s\n", l->t, r->t, strtype[v]);
		ptree(n, 0);
	}
	return 0;
bad:
	diag(n, "bad pointer math %T %s %T", l->t, treeop[(uchar)n->type]+1, r->t);
	return 1;
}

/*
 * Build a call through an ADT
 */
/*
 * `adtn`, not `adt` (this function's own original local variable
 * name) - `adt` is one of Alef's own reserved keyword tokens (see
 * lex.c's keyword table) - a real, confirmed collision self-hosting
 * this project's own compiler through itself (Makefile.alef): a plain
 * C identifier this file's own author picked long before any of this
 * self-hosting work, now rejected outright at parse time when THIS
 * file itself is compiled by alefc instead of the system `cc`. Purely
 * a local rename (the string literals below that happen to spell
 * "adt" in a diagnostic message are untouched - those were never the
 * identifier) - `chan` in alef-cc/cemit.c hit the exact same collision
 * earlier this session, same fix.
 */
static int
tyadt(Node *n)
{
	Sym *s;
	Type *t;
	int offset;
	Node *l, *adtn, *al;
	char buf[Strsize];

	l = n->left;
	adtn = l->left;
	if(typechk(adtn, 0))
		return 1;

	switch(adtn->t->type) {
	default:
		diag(n, "incompatible type: %T.%s()", adtn->t, l->sym->name);
		return 1;
	case TCHANNEL:
		t = at(TFUNC, at(TIND, builtype[TCHAR]));
		t->proto = an(ONAME, an(OVARARG, nil, nil), nil);
		if(chkchan(n, l->sym->name))
			return 1;
		sprint(buf, "ALEF_%s", l->sym->name);
		n->left = rtnode(buf, nil, t);
		n->right = an(OLIST, an(OTCHKED, l->left, nil), n->right);
		t = adtn->t->next;
		n->right = an(OLIST, n->right, con(typesig(t)));
		while(t) {
			packmk(typesig(t), t, Needed);
			t = t->variant;
		}
		return typechk(n, 0);
	case TADT:
	case TUNION:
	case TAGGREGATE:
		break;
	}

	offset = 0;
	t = walktype(adtn->t, l, &offset);
	if(t == nil) {
		diag(n, "%s not a member of %T", l->sym->name, adtn->t);
		return 1;
	}
	if(t->type != TFUNC) {
		/*
		 * Real C's function-pointer struct member, called
		 * directly with no explicit leading `*` (`z->reader(...)`
		 * - lzio.c; both spellings call a function pointer
		 * equally well in C) - not an Alef ADT method (those are
		 * always declared as a bare TFUNC member, mangled and
		 * dispatched below): walktype() found `reader`'s real
		 * declared type fine (a lua_Reader = pointer to function),
		 * it's simply the wrong shape for tyadt()'s own naming/
		 * implicit-first-argument machinery, which only makes
		 * sense for a genuine Alef ADT method. Let tydot() (its
		 * own, already-correct member-access resolution, offset-0
		 * shortcut included) resolve `l` normally instead, then
		 * auto-dereference the resulting function-pointer VALUE -
		 * exactly what this same function's non-ODOT caller
		 * (OCALL's own dispatch, just above) already does for a
		 * bare `(*fp)(...)`.
		 */
		if(t->type == TIND && t->next->type == TFUNC) {
			if(tydot(l))
				return 1;
			l = an(OIND, l, nil);
			l->t = l->left->t->next;
			n->left = l;
			if(typechk(n->right, 0))
				return 1;
			if(tycall(n))
				return 1;
			n->t = l->t->next;
			return 0;
		}
		diag(n, "adt call must be to function: %T", t);
		return 1;
	}

	n->poly = adtn;		/* tag the node with its deriving type */

	adtn = l;
	adtn->type = OTCHKED;

	s = ltytosym(parent);
	if(s == ZeroS)
		fatal("tyadt: %T", parent);
	sprint(buf, "%s_%s", s->name, t->tag->name);
	n->left = rtnode(buf, nil, t);

	l = t->proto;
	while(l->left)
		l = l->left;

	if(l->type != OADTARG)
		return typechk(n, 0);
	/*
	 * has *ADT or .ADT as first arg
	 */
	al = adtn->left;
	al->islval = 1;
	adtn = an(OADDR, adtn, nil);
	adtn = an(OCONV, adtn, nil);
	adtn->t = at(TIND, builtype[TCHAR]);
	adtn = an(OADD, adtn, con(offset));
	adtn = an(OCONV, adtn, nil);
	adtn->t = at(TIND, parent);
	if(l->t->type != TIND) {
		if(al->left && al->left->type == OCONST) {
			diag(n, "cannot pass *nil as implicit parameter");
			return 1;
		}
		adtn = an(OIND, adtn, nil);
	}
	if(n->right == nil)
		n->right = adtn;
	else
		addarg(n, adtn);

	return typechk(n, 0);
}

static int
tvariant(Node *n)
{
	Tyrec *tr;
	Type *lt, *rt;

	if(n->t->variant == nil)
		return 0;

	if(altrec == 0) {
		diag(n, "variant receive not in alt");
		return 1;
	}
	if(n->vlval == nil) {
		diag(n, "variant receive requires a simple assignment");
		return 1;
	}

	lt = n->vlval->t;
	rt = n->left->t;

	tr = malloc(sizeof(Tyrec));
	tr->vch = n->t;

	/* Search in variant channel */
	while(n->t) {
		if(typecmp(n->t, lt, 5))
			break;

		n->t = n->t->variant;
	}

	if(n->t == nil) {
		diag(n, "no match in variant %T = <-%T", lt, rt->next);
		return 1;
	}
	tr->rcv = n->t;

	tr->next = altrec->r;
	altrec->r = tr;

	return 0;
}

static void
tptlist(Node *n, int t)
{
	Node *x;

	if(n == 0)
		return;
	switch(n->type) {
	case OLIST:
		tptlist(n->left, t);
		tptlist(n->right, t);
		break;
	default:
		x = dupn(n);
		n->type = t;
		n->left = x;
		n->right = nil;
	}
}

static void
typepoly(Node *n, int eval)
{
	Type *ot;
	int dealloc;
	Node *x, *tmp, *ptr;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	if(opt('b')) {
		print("typepoly: bind %T -> %T\n", n->t, n->t->subst);
		ptree(n, 0);
	}

	if(eval & NOUNBOX)
		return;

	ot = n->t;
	/*
	 * Polymorphic ADT members store T as two pointer-sized slots even
	 * when bound to a scalar; the Type node can still say TINT with
	 * size 16. Unbox temps/loads need the real scalar width.
	 */
	if(ot->type == TIND)
		ot = at(TIND, ot->next);	/* builtype[TIND] is nil */
	else if(((1<<ot->type) & (MINTEGRAL|MFLOAT|MSFLOAT|MLFLOAT)) != 0)
		ot = builtype[ot->type];
	dealloc = 1;
	if(n->t->subst->sym == nil)
		dealloc = 0;
	n->t->subst = nil;
	n->t = polyshape;

	x = an(OTCHKED, dupn(n), nil);
	{
		Node *polysrc;

		/* Spill so ODOT works for call results (both free paths). */
		polysrc = stknode(polyshape);
		x = an(OASGN, dupn(polysrc), x);
		n->left = x;

		if(dealloc) {
			tmp = stknode(ot);
			ptr = stknode(at(TIND, ot));

			x = an(ODOT, dupn(polysrc), nil);
			x->sym = polyptr;
			x = an(OASGN, dupn(ptr), x);
			n->left = an(OLIST, n->left, x);

			x = an(OIND, dupn(ptr), nil);
			x = an(OASGN, dupn(tmp), x);
			n->left = an(OLIST, n->left, x);

			x = an(OCALL, dupn(unallocnode), ptr);
			n->left = an(OLIST, n->left, x);
			n->right = an(OLIST, an(OLIST, polysrc, ptr), tmp);
			n->type = OBLOCK;
			n->t = ot;
		}
		else {
			tmp = stknode(ot);
			x = an(ODOT, dupn(polysrc), nil);
			x->sym = polyptr;
			x = an(OCONV, x, nil);
			x->t = at(TIND, ot);
			x = an(OIND, x, nil);
			x = an(OASGN, dupn(tmp), x);
			n->left = an(OLIST, n->left, x);
			n->right = an(OLIST, polysrc, tmp);
			n->type = OBLOCK;
			n->t = ot;
		}
	}
	if(typechk(n, 0))
		fatal("typepoly");

	if(opt('b'))
		ptree(n, 0);
}

/*
 * detuple(): the general-case counterpart of parl.y's own `term`
 * action (`'(' telist ')'`) - see its own port note there. That
 * action already narrows `(a, b, ...)`'s real-C-comma-vs-Alef-tuple
 * ambiguity by one honest signal (a void-typed FIRST member can't be
 * a real tuple destructure target), but real C source - lua/lapi.c's
 * own lvm.h `tonumber(o,n)` macro, `(*(n) = fltvalue(o), 1)` - hits
 * the OTHER common shape that heuristic alone still misses: an
 * ASSIGNMENT (never void-typed) as the first element, used as a
 * ternary branch's own VALUE, not a discarded statement (parl.y's
 * `nlstmnt: zexpr ';'` rule already retags unconditionally there,
 * since a statement's value is ALWAYS thrown away regardless of
 * type - see its own note). A ternary branch's value never IS thrown
 * away, but it also can never legitimately BE a real Alef tuple:
 * real C's own `?:` requires both branches to already share one
 * common SCALAR type (see OCOND's own typecheck note on why nothing
 * further needs reconciling there), and genuine Alef tuple syntax
 * only ever appears where something explicit is waiting to consume
 * it as a whole (`return`, when curfunc's own declared type actually
 * IS a tuple/aggr - see ORET's own `l->t = t` override just below,
 * which happens BEFORE typechk() ever reaches this default; or a
 * tuple-destructuring assignment - type3.c's own tupleasgn()) - a
 * ternary branch is never one of those places. Retagging here,
 * unconditionally, whenever term's own narrower heuristic still left
 * a bare `(a, b, ...)` as a tuple guess, is exactly the same
 * "provably safe because the value can't be a tuple here" reasoning
 * nlstmnt's own fix already established, just applied to OCOND's two
 * branches instead of a statement.
 */
/*
 * Recurses into BOTH children of every OLIST(-turned-OCOMMA) node, not
 * just the left spine - lvm.c's own real trigger, unmodified Lua 5.4:
 * `Protect(exp)` (lvm.c's `(savestate(L,ci), (exp), updatetrap(ci))`)
 * wraps `savestate(L,ci)` itself (`(savepc(ci), L->top.p =
 * ci->top.p)`, ANOTHER parenthesized 2-element list, independently
 * mis-guessed as its OWN tuple by term's rule - `ci->u.l.savedpc =
 * pc`, its first element, is an assignment, never void-typed at parse
 * time either) as `Protect`'s OWN first element. A one-level-only fix
 * (the version this function/`nlstmnt` started with) retags the OUTER
 * list's spine (`Protect`'s three elements) to OCOMMA correctly, but
 * leaves `savestate(L,ci)`'s own inner OILIST wrapper - now sitting as
 * a plain LEAF of that spine - completely untouched: still `OILIST`,
 * still tagged with the generic placeholder `AGGR` type term's rule
 * always uses for a guess, regardless of what's actually inside. When
 * `gen_stmt()`'s own OCOMMA case (or any other) later evaluates that
 * leaf for its side effect and discards the result, it reaches
 * `gen_expr()` with a node of type `OILIST`/`AGGR` that was never
 * real, and `instwidth()` fatals on `AGGR`'s own placeholder size
 * (16 - never the real, matching struct's size; simply never
 * meaningful for a mis-guessed tuple to begin with).
 *
 * Once the OUTER context has already established "this can't really
 * be a tuple here" (every one of this function's own call sites, and
 * `nlstmnt`'s parse-time equivalent, only ever run somewhere a real
 * Alef tuple is provably impossible anyway), the SAME reasoning
 * applies transitively to anything nested inside it: a real Alef
 * tuple's own literal syntax never nests bare parens as one of its
 * own elements this way, so any OILIST found while walking either
 * child of an already-being-retagged node is unconditionally another
 * instance of the exact same "real C comma expression, misread as a
 * tuple because its own first element's type wasn't known yet at
 * parse time" gap, at any depth - not just the immediate leftmost
 * leaf, and not just one level deep.
 */
Node*
detuple(Node *n)
{
	/* nlstmnt's own zexpr (parl.y) can be a bare `;` - nil, unlike
	 * every OTHER call site here (a real &&/||/?:/= always has both
	 * operands). */
	if(n == nil)
		return n;
	if(n->type == OLIST){
		n->type = OCOMMA;
		n->left = detuple(n->left);
		n->right = detuple(n->right);
		return n;
	}
	if(n->type != OILIST)
		return n;
	return detuple(n->left);
}

/*
 * typecheck a portion of the tree
 */
/*
 * C99 _Complex lowering (see complextype(), decl.c). A complex value is a
 * `{ __re, __im }` aggregate; every operation is expanded here into plain
 * real arithmetic on automatic temporaries, as a comma chain ending in the
 * result temporary. Operands are evaluated once, into their own temporaries.
 * The nodes built below are typed by hand: their only shared subtrees are
 * the operands, which were already type-checked.
 */
typedef struct Cx Cx;
struct Cx {
	Node	*re;
	Node	*im;		/* nil: a real operand (imaginary part 0) */
};

static int
cxisreal(Type *t)
{
	return t != nil && (t->type == TFLOAT || t->type == TSFLOAT || t->type == TLFLOAT ||
		t->type == TINT || t->type == TUINT || t->type == TSINT || t->type == TSUINT ||
		t->type == TCHAR || t->type == TLINT || t->type == TLUINT ||
		t->type == TCLONG || t->type == TCULONG);
}

static Node*
cxmk(int op, Node *l, Node *r, Type *t)
{
	Node *n;

	n = an(op, l, r);
	n->t = t;
	return n;
}

static Node*
cxpart(Node *tmp, char *name)
{
	Node *d;

	d = an(ODOT, dupn(tmp), nil);
	d->sym = enter(name, 0);
	if(typechk(d, 0))
		return nil;
	return d;
}

static Node*
cxconv(Type *elem, Node *x)
{
	if(x->t->type == elem->type)
		return x;
	return cxmk(OCONV, x, nil, elem);
}

static Node*
cxzero(Type *elem)
{
	Node *z;

	z = con(0);
	z->t = builtype[TINT];
	return cxmk(OCONV, z, nil, elem);
}

static int
cxrank(Type *t)
{
	if(iscomplex(t))
		t = t->next;
	switch(t->type){
	case TSFLOAT: return 1;
	case TFLOAT: return 2;
	case TLFLOAT: return 3;
	}
	return 1;
}

static Type*
cxeleme(int rank)
{
	return at(rank == 1 ? TSFLOAT : rank == 3 ? TLFLOAT : TFLOAT, 0);
}

/* Evaluates x once into a temporary; *setup is the store. */
static void
cxbind(Node *x, Type *elem, Node **setup, Cx *c)
{
	Node *tmp;

	if(iscomplex(x->t)){
		tmp = cplxtemp(x->t);
		*setup = cxmk(OASGN, dupn(tmp), x, tmp->t);
		c->re = cxconv(elem, cxpart(tmp, "__re"));
		c->im = cxconv(elem, cxpart(tmp, "__im"));
	}else{
		tmp = cplxtemp(elem);
		*setup = cxmk(OASGN, dupn(tmp), cxconv(elem, x), elem);
		c->re = tmp;
		c->im = nil;
	}
}

/* `res.part = value;` */
static Node*
cxstore(Node *res, char *part, Node *value)
{
	Node *d;

	d = cxpart(res, part);
	return cxmk(OASGN, d, value, d->t);
}

static Node*
cxfinish(Node *seq, Node *res, Node *n)
{
	Node *out;

	out = cxmk(OCOMMA, seq, dupn(res), res->t);
	*n = *out;
	return n;
}

/*
 * File-scope constant folding for complex arithmetic. Inside a function
 * complex ops are lowered to temporaries (cxarith below); a static
 * initializer (`static double complex g = 3.0 + 2.0*I;`, musl's I is
 * `(0.0f+1.0fi)`) must stay a constant instead. A constant complex
 * value at file scope is a compound-literal static (imagconst(),
 * compoundlit()) whose init is `{re, im}`; a real constant counts too.
 */
static int
cxconstval(Node *x, double *re, double *im)
{
	Node *l;

	while(x != nil && (x->type == OTCHKED || (x->type == OCONV && x->left != nil &&
	      (iscomplex(x->left->t) || cxisreal(x->left->t)))))
		x = x->left;
	if(x == nil || x->t == nil)
		return 0;
	if(x->type == OCONST && cxisreal(x->t)){
		if(x->t->type == TFLOAT || x->t->type == TSFLOAT || x->t->type == TLFLOAT)
			*re = x->fval;
		else
			*re = x->ival;
		*im = 0;
		return 1;
	}
	if(x->type == ONAME && iscomplex(x->t) && x->ti != nil && x->ti->init != nil &&
	   x->ti->init->type == OILIST && (l = x->ti->init->left) != nil &&
	   l->type == OLIST && l->left != nil && l->left->type == OCONST &&
	   l->right != nil && l->right->type == OCONST){
		*re = l->left->fval;
		*im = l->right->fval;
		return 1;
	}
	return 0;
}

/* A file-scope constant `(_Complex elem){re, im}`, replacing *n. */
static void
cxconstnode(Node *n, Type *elem, double re, double im)
{
	Node *a, *b;

	a = an(OCONST, nil, nil);
	a->t = elem;
	a->fval = elem->type == TSFLOAT ? (float)re : re;
	b = an(OCONST, nil, nil);
	b->t = elem;
	b->fval = elem->type == TSFLOAT ? (float)im : im;
	*n = *compoundlit(complextype(elem), an(OILIST, an(OLIST, a, b), nil));
}

static int
cxfold(Node *n, Type *elem)
{
	double ar, ai, br, bi, re, im, d;

	if(Scope != 0 || !cxconstval(n->left, &ar, &ai) || !cxconstval(n->right, &br, &bi))
		return 0;
	switch(n->type){
	case OADD: re = ar + br; im = ai + bi; break;
	case OSUB: re = ar - br; im = ai - bi; break;
	case OMUL: re = ar*br - ai*bi; im = ar*bi + ai*br; break;
	case ODIV:
		d = br*br + bi*bi;
		re = (ar*br + ai*bi) / d;
		im = (ai*br - ar*bi) / d;
		break;
	default:
		return 0;
	}
	cxconstnode(n, elem, re, im);
	return 1;
}

static int
cxarith(Node *n)
{
	Node *l, *r, *sa, *sb, *seq, *res, *re, *im, *den;
	Cx a, b;
	Type *elem, *ct;
	int op, rank;

	l = n->left;
	r = n->right;
	if(!(iscomplex(l->t) || cxisreal(l->t)) || !(iscomplex(r->t) || cxisreal(r->t))){
		diag(n, "illegal complex operation %T, %T", l->t, r->t);
		return 1;
	}
	rank = cxrank(l->t);
	if(!iscomplex(l->t) && cxrank(r->t) > rank)
		rank = cxrank(r->t);
	if(iscomplex(l->t) && iscomplex(r->t) && cxrank(r->t) > rank)
		rank = cxrank(r->t);
	if(iscomplex(l->t) != iscomplex(r->t)){
		/* a real operand of higher precision widens the complex one */
		Type *rt = iscomplex(l->t) ? r->t : l->t;
		if(rt->type == TFLOAT || rt->type == TSFLOAT || rt->type == TLFLOAT)
			rank = cxrank(l->t) > cxrank(r->t) ? cxrank(l->t) : cxrank(r->t);
		else
			rank = cxrank(iscomplex(l->t) ? l->t : r->t);
	}
	elem = cxeleme(rank);
	ct = complextype(elem);
	op = n->type;
	if(cxfold(n, elem))
		return 0;

	cxbind(l, elem, &sa, &a);
	cxbind(r, elem, &sb, &b);
	seq = cxmk(OCOMMA, sa, sb, sb->t);
	res = cplxtemp(ct);

	switch(op){
	case OADD:
	case OSUB:
		re = cxmk(op, dupn(a.re), dupn(b.re), elem);
		if(a.im != nil && b.im != nil)
			im = cxmk(op, dupn(a.im), dupn(b.im), elem);
		else if(a.im != nil)
			im = dupn(a.im);
		else if(b.im != nil)
			im = op == OADD ? dupn(b.im) : cxmk(OSUB, cxzero(elem), dupn(b.im), elem);
		else
			im = cxzero(elem);
		break;
	case OMUL:
		if(a.im != nil && b.im != nil){
			re = cxmk(OSUB, cxmk(OMUL, dupn(a.re), dupn(b.re), elem),
				cxmk(OMUL, dupn(a.im), dupn(b.im), elem), elem);
			im = cxmk(OADD, cxmk(OMUL, dupn(a.re), dupn(b.im), elem),
				cxmk(OMUL, dupn(a.im), dupn(b.re), elem), elem);
		}else if(a.im != nil){
			re = cxmk(OMUL, dupn(a.re), dupn(b.re), elem);
			im = cxmk(OMUL, dupn(a.im), dupn(b.re), elem);
		}else{
			re = cxmk(OMUL, dupn(a.re), dupn(b.re), elem);
			im = cxmk(OMUL, dupn(a.re), dupn(b.im), elem);
		}
		break;
	default:	/* ODIV */
		if(b.im == nil){
			re = cxmk(ODIV, dupn(a.re), dupn(b.re), elem);
			im = cxmk(ODIV, dupn(a.im), dupn(b.re), elem);
			break;
		}
		den = cplxtemp(elem);
		seq = cxmk(OCOMMA, seq, cxmk(OASGN, dupn(den),
			cxmk(OADD, cxmk(OMUL, dupn(b.re), dupn(b.re), elem),
				cxmk(OMUL, dupn(b.im), dupn(b.im), elem), elem), elem), elem);
		if(a.im != nil){
			re = cxmk(ODIV, cxmk(OADD, cxmk(OMUL, dupn(a.re), dupn(b.re), elem),
				cxmk(OMUL, dupn(a.im), dupn(b.im), elem), elem), dupn(den), elem);
			im = cxmk(ODIV, cxmk(OSUB, cxmk(OMUL, dupn(a.im), dupn(b.re), elem),
				cxmk(OMUL, dupn(a.re), dupn(b.im), elem), elem), dupn(den), elem);
		}else{
			re = cxmk(ODIV, cxmk(OMUL, dupn(a.re), dupn(b.re), elem), dupn(den), elem);
			im = cxmk(ODIV, cxmk(OSUB, cxzero(elem),
				cxmk(OMUL, dupn(a.re), dupn(b.im), elem), elem), dupn(den), elem);
		}
		break;
	}
	seq = cxmk(OCOMMA, seq, cxstore(res, "__re", re), elem);
	seq = cxmk(OCOMMA, seq, cxstore(res, "__im", im), elem);
	cxfinish(seq, res, n);
	return 0;
}

/* Cast involving a complex type; n->left is already type-checked. */
int
cxconvert(Node *n)
{
	Node *l, *sa, *seq, *res, *out;
	Cx a;
	Type *elem, *ct;

	l = n->left;
	if(iscomplex(n->t) && iscomplex(l->t)){
		if(cxrank(n->t) == cxrank(l->t)){
			l->t = n->t;
			*n = *l;
			return 0;
		}
	}
	if(!iscomplex(n->t) && !cxisreal(n->t)){
		diag(n, "illegal convert (%T)%T", n->t, l->t);
		return 1;
	}
	if(!iscomplex(l->t) && !cxisreal(l->t)){
		diag(n, "illegal convert (%T)%T", n->t, l->t);
		return 1;
	}
	if(iscomplex(n->t)){
		double cr, ci;

		elem = cxeleme(cxrank(n->t));
		ct = n->t;
		if(Scope == 0 && cxconstval(l, &cr, &ci)){
			cxconstnode(n, elem, cr, ci);
			return 0;
		}
		cxbind(l, elem, &sa, &a);
		res = cplxtemp(ct);
		seq = cxmk(OCOMMA, sa, cxstore(res, "__re", dupn(a.re)), elem);
		seq = cxmk(OCOMMA, seq, cxstore(res, "__im",
			a.im != nil ? dupn(a.im) : cxzero(elem)), elem);
		cxfinish(seq, res, n);
		return 0;
	}
	/* complex -> real: the real part */
	elem = cxeleme(cxrank(l->t));
	cxbind(l, elem, &sa, &a);
	out = dupn(a.re);
	if(out->t->type != n->t->type)
		out = cxmk(OCONV, out, nil, n->t);
	out = cxmk(OCOMMA, sa, out, out->t);
	*n = *out;
	return 0;
}

/* Whether assigning/passing `from` to `to` needs a complex conversion. */
int
cxneedconv(Type *to, Type *from)
{
	if(to == nil || from == nil)
		return 0;
	if(iscomplex(to) != iscomplex(from))
		return iscomplex(to) ? cxisreal(from) : cxisreal(to);
	return iscomplex(to) && cxrank(to) != cxrank(from);
}

/* `a == b` / `a != b` with a complex operand: compare both parts. */
static int
cxcompare(Node *n)
{
	Node *sa, *sb, *seq, *cmp, *ci;
	Cx a, b;
	Type *elem;
	int rank, op, join;

	rank = cxrank(n->left->t) > cxrank(n->right->t) ? cxrank(n->left->t) : cxrank(n->right->t);
	elem = cxeleme(rank);
	cxbind(n->left, elem, &sa, &a);
	cxbind(n->right, elem, &sb, &b);
	op = n->type;
	join = op == OEQ ? OCAND : OCOR;
	cmp = cxmk(op, dupn(a.re), dupn(b.re), builtype[TINT]);
	if(a.im != nil || b.im != nil){
		Node *ai = a.im != nil ? dupn(a.im) : cxzero(elem);
		Node *bi = b.im != nil ? dupn(b.im) : cxzero(elem);

		ci = cxmk(op, ai, bi, builtype[TINT]);
		cmp = cxmk(join, cmp, ci, builtype[TINT]);
	}
	seq = cxmk(OCOMMA, sa, sb, sb->t);
	seq = cxmk(OCOMMA, seq, cmp, builtype[TINT]);
	*n = *seq;
	return 0;
}

/* __builtin_complex(re, im), __builtin_creal(z) and __builtin_cimag(z) */
static int
cxbuiltin(Node *n)
{
	Node *args, *x, *y, *res, *seq, *sa, *out;
	Cx a;
	Type *elem;

	if(n->left->type != ONAME || n->left->sym == nil)
		return 0;
	if(strcmp(n->left->sym->name, "__builtin_complex") == 0){
		args = n->right;
		if(args == nil || args->type != OLIST){
			diag(n, "__builtin_complex needs two arguments");
			return -1;
		}
		x = args->left;
		y = args->right;
		if(typechk(x, 0) || typechk(y, 0))
			return -1;
		elem = cxeleme(cxrank(x->t) > cxrank(y->t) ? cxrank(x->t) : cxrank(y->t));
		res = cplxtemp(complextype(elem));
		seq = cxmk(OCOMMA, cxstore(res, "__re", cxconv(elem, x)),
			cxstore(res, "__im", cxconv(elem, y)), elem);
		cxfinish(seq, res, n);
		return 1;
	}
	/* GNU `__real__ x` (parl.y): the real part; a real x is itself */
	if(strcmp(n->left->sym->name, "__builtin_creal") == 0){
		x = n->right;
		if(x == nil || typechk(x, 0))
			return -1;
		if(!iscomplex(x->t)){
			*n = *x;
			return 1;
		}
		elem = cxeleme(cxrank(x->t));
		cxbind(x, elem, &sa, &a);
		out = cxmk(OCOMMA, sa, dupn(a.re), elem);
		*n = *out;
		return 1;
	}
	if(strcmp(n->left->sym->name, "__builtin_cimag") == 0){
		x = n->right;
		if(x == nil || typechk(x, 0))
			return -1;
		if(!iscomplex(x->t)){
			out = cxzero(cxrank(x->t) == 3 ? cxeleme(3) : cxrank(x->t) == 1 && x->t->type == TSFLOAT ? cxeleme(1) : cxeleme(2));
			*n = *out;
			return 1;
		}
		elem = cxeleme(cxrank(x->t));
		cxbind(x, elem, &sa, &a);
		out = cxmk(OCOMMA, sa, dupn(a.im), elem);
		*n = *out;
		return 1;
	}
	return 0;
}

/*
 * GCC bit builtins, rewritten into ordinary expression trees so both
 * backends (and every architecture) get them without a helper library:
 * popcount by SWAR, ctz(x) = popcount((x & -x) - 1), clz by smearing the
 * top bit down, bswap by shifts and masks. A constant argument folds.
 */
static Node*
bbconst(unsigned long v, Type *t)
{
	Node *c;

	c = an(OCONST, nil, nil);
	c->t = t;
	c->ival = v;
	return c;
}

static Node*
bbop(int op, Node *l, Node *r, Type *t)
{
	return cxmk(op, l, r, t);
}

/* v = expression over the temporary `tmp` (width w bits) */
static Node*
bbpopcount(Node *tmp, Node *v, Type *u, int w)
{
	unsigned long m1, m2, m4, m8;
	Node *seq;

	m1 = w == 64 ? 0x5555555555555555UL : 0x55555555UL;
	m2 = w == 64 ? 0x3333333333333333UL : 0x33333333UL;
	m4 = w == 64 ? 0x0f0f0f0f0f0f0f0fUL : 0x0f0f0f0fUL;
	m8 = w == 64 ? 0x0101010101010101UL : 0x01010101UL;
	/* t = v; t -= (t>>1) & m1; t = (t&m2) + ((t>>2)&m2); t = (t + (t>>4)) & m4; (t*m8) >> (w-8) */
	seq = bbop(OASGN, dupn(tmp), v, u);
	seq = bbop(OCOMMA, seq, bbop(OASGN, dupn(tmp), bbop(OSUB, dupn(tmp),
		bbop(OLAND, bbop(ORSH, dupn(tmp), con(1), u), bbconst(m1, u), u), u), u), u);
	seq = bbop(OCOMMA, seq, bbop(OASGN, dupn(tmp), bbop(OADD,
		bbop(OLAND, dupn(tmp), bbconst(m2, u), u),
		bbop(OLAND, bbop(ORSH, dupn(tmp), con(2), u), bbconst(m2, u), u), u), u), u);
	seq = bbop(OCOMMA, seq, bbop(OASGN, dupn(tmp), bbop(OLAND,
		bbop(OADD, dupn(tmp), bbop(ORSH, dupn(tmp), con(4), u), u),
		bbconst(m4, u), u), u), u);
	return bbop(OCOMMA, seq, bbop(ORSH, bbop(OMUL, dupn(tmp), bbconst(m8, u), u),
		con(w - 8), u), u);
}

static unsigned long
bbfold(char *op, unsigned long x, int w)
{
	unsigned long r;
	int i;

	if(w == 32)
		x &= 0xffffffffUL;
	if(strcmp(op, "popcount") == 0 || strcmp(op, "parity") == 0) {
		for(r = 0; x; x &= x - 1)
			r++;
		return strcmp(op, "parity") == 0 ? r & 1 : r;
	}
	if(strcmp(op, "ctz") == 0 || strcmp(op, "ffs") == 0) {
		if(x == 0)
			return op[0] == 'f' ? 0 : w;
		for(i = 0; !(x & (1UL << i)); i++)
			;
		return op[0] == 'f' ? i + 1 : i;
	}
	if(strcmp(op, "clz") == 0) {
		for(i = 0; i < w && !(x & (1UL << (w - 1 - i))); i++)
			;
		return i;
	}
	/* bswap */
	r = 0;
	for(i = 0; i < w; i += 8)
		r |= ((x >> i) & 0xff) << (w - 8 - i);
	return r;
}

/*
 * __builtin_{add,sub,mul}_overflow(a, b, &r) (and the s/u, l/ll typed
 * spellings): store a op b wrapped to r's type T, yield 1 when the exact
 * result does not fit T. Operands of at most 32 bits are exact in 64-bit
 * arithmetic, so the check is a round trip through T; for 64-bit operands
 * the classic sign/unsigned identities are used (operands converted to T).
 */
static int
ovfbuiltin(Node *n, char *name)
{
	char *p;
	int op, wide, sgn;
	Node *a, *b, *ptr, *args, *ta, *tb, *tr, *tp, *seq, *ovf, *store;
	Type *t, *ct, *it;

	if((name[0] == 's' || name[0] == 'u') && (strncmp(name + 1, "add", 3) == 0 ||
	   strncmp(name + 1, "sub", 3) == 0 || strncmp(name + 1, "mul", 3) == 0))
		name++;			/* sadd_overflow/uaddl_overflow ... */
	if(strncmp(name, "add", 3) == 0)
		op = OADD;
	else if(strncmp(name, "sub", 3) == 0)
		op = OSUB;
	else if(strncmp(name, "mul", 3) == 0)
		op = OMUL;
	else
		return 0;
	p = name + 3;
	while(*p == 'l')
		p++;
	if(strcmp(p, "_overflow") != 0)
		return 0;

	args = n->right;
	if(args == nil || args->type != OLIST || args->left == nil ||
	   args->left->type != OLIST) {
		diag(n, "__builtin_%s_overflow takes three arguments", name);
		return -1;
	}
	a = args->left->left;
	b = args->left->right;
	ptr = args->right;
	if(typechk(a, 0) || typechk(b, 0) || typechk(ptr, 0))
		return -1;
	if(ptr->t->type != TIND || ((1<<ptr->t->next->type) & MINTEGRAL) == 0) {
		diag(n, "__builtin_%s_overflow: third argument must point to an integer", name);
		return -1;
	}
	t = ptr->t->next;
	it = builtype[TINT];
	sgn = ((1<<t->type) & MUNSIGNED) == 0;
	wide = t->size > 4 || a->t->size > 4 || b->t->size > 4;

	tp = cplxtemp(ptr->t);
	seq = cxmk(OASGN, dupn(tp), ptr, ptr->t);
	if(!wide) {
		/* exact in 64 bits: r = (lint)a op (lint)b; ovf = (lint)(T)r != r */
		ct = builtype[TLINT];
		tr = cplxtemp(ct);
		seq = cxmk(OCOMMA, seq, cxmk(OASGN, dupn(tr), cxmk(op,
			cxmk(OCONV, a, nil, ct), cxmk(OCONV, b, nil, ct), ct), ct), ct);
		ovf = cxmk(ONEQ, cxmk(OCONV, cxmk(OCONV, dupn(tr), nil, t), nil, ct),
			dupn(tr), it);
	} else {
		/* 64 bits: operate in T's own width, test the identity */
		ct = t->size == 8 ? t : builtype[sgn ? TLINT : TLUINT];
		ta = cplxtemp(ct);
		tb = cplxtemp(ct);
		tr = cplxtemp(ct);
		seq = cxmk(OCOMMA, seq, cxmk(OASGN, dupn(ta), cxmk(OCONV, a, nil, ct), ct), ct);
		seq = cxmk(OCOMMA, seq, cxmk(OASGN, dupn(tb), cxmk(OCONV, b, nil, ct), ct), ct);
		seq = cxmk(OCOMMA, seq, cxmk(OASGN, dupn(tr),
			cxmk(op, dupn(ta), dupn(tb), ct), ct), ct);
		if(!sgn) {
			if(op == OADD)		/* r < a (unsigned compare: OLO) */
				ovf = cxmk(OLO, dupn(tr), dupn(ta), it);
			else if(op == OSUB)	/* a < b */
				ovf = cxmk(OLO, dupn(ta), dupn(tb), it);
			else			/* a != 0 && r / a != b */
				ovf = cxmk(OCAND, cxmk(ONEQ, dupn(ta), bbconst(0, ct), it),
					cxmk(ONEQ, cxmk(ODIV, dupn(tr), dupn(ta), ct), dupn(tb), it), it);
		} else {
			Node *zero = bbconst(0, ct);

			if(op == OADD)		/* ((a ^ r) & (b ^ r)) < 0 */
				ovf = cxmk(OLT, cxmk(OLAND, cxmk(OXOR, dupn(ta), dupn(tr), ct),
					cxmk(OXOR, dupn(tb), dupn(tr), ct), ct), zero, it);
			else if(op == OSUB)	/* ((a ^ b) & (a ^ r)) < 0 */
				ovf = cxmk(OLT, cxmk(OLAND, cxmk(OXOR, dupn(ta), dupn(tb), ct),
					cxmk(OXOR, dupn(ta), dupn(tr), ct), ct), zero, it);
			else {
				/* a == 0 ? 0 : a == -1 ? b == MIN : r / a != b */
				Node *min = bbconst(1UL << 63, ct);

				ovf = cxmk(OCOND, cxmk(OEQ, dupn(ta), bbconst(0, ct), it),
					an(OLIST, con(0), cxmk(OCOND,
						cxmk(OEQ, dupn(ta), bbconst(-1UL, ct), it),
						an(OLIST, cxmk(OEQ, dupn(tb), min, it),
							cxmk(ONEQ, cxmk(ODIV, dupn(tr), dupn(ta), ct),
								dupn(tb), it)), it)), it);
			}
		}
	}
	store = cxmk(OASGN, cxmk(OIND, dupn(tp), nil, t), cxmk(OCONV, dupn(tr), nil, t), t);
	*n = *cxmk(OCOMMA, cxmk(OCOMMA, seq, store, t), ovf, it);
	return 1;
}

/*
 * GCC __atomic_* / __sync_* builtins, lowered to the runtime helpers
 * (libc/src/thread/alef_atomic.c, libalef/rt/posix/alef/atomic.c):
 *	__alef_atomic_load(p, size)		__alef_atomic_store(p, v, size)
 *	__alef_atomic_xchg(p, v, size)		__alef_atomic_cas(p, &expected, v, size)
 *	__alef_atomic_fetch(p, v, op, size)	__alef_atomic_fence()
 * Every operation is sequentially consistent; the memory-order arguments
 * are accepted and not needed.
 */
enum { Aadd, Asub, Aand, Aor, Axor, Anand };

static Node*
atomcall(char *name, Type *ret, Node *args)
{
	Node *f, *c;
	Type *t;

	f = an(ONAME, nil, nil);
	f->sym = enter(name, Tid);
	t = at(TFUNC, ret);
	t->proto = an(ONAME, an(OVARARG, nil, nil), nil);
	t->proto->sym = f->sym;
	f->t = t;
	f->ti = ati(t, Global);
	c = an(OCALL, f, args);
	if(typechk(c, 0))
		return con(0);		/* diagnosed */
	return c;
}

static int
atomargs(Node *a, Node **v, int max)
{
	int n;

	if(a == nil)
		return 0;
	if(a->type == OLIST) {
		n = atomargs(a->left, v, max);
		return n + atomargs(a->right, v + n, max - n);
	}
	if(max <= 0)
		return 1;
	v[0] = a;
	return 1;
}

/* 1: handled, 0: not ours, -1: error */
static int
atomicbuiltin(Node *n)
{
	char *name, *p;
	Node *a[8], *ptr, *v, *tv, *tp, *call, *res, *ulv;
	Type *t, *u, *it, *vp;
	int na, i, op, size, fetchfirst;

	name = n->left->sym->name;
	if(strncmp(name, "__atomic_", 9) != 0 && strncmp(name, "__sync_", 7) != 0)
		return 0;
	u = builtype[TLUINT];
	it = builtype[TINT];
	vp = at(TIND, builtype[TVOID]);
	na = atomargs(n->right, a, 8);
	for(i = 0; i < na && i < 8; i++)
		if(typechk(a[i], 0))
			return -1;

	if(strcmp(name, "__atomic_thread_fence") == 0 || strcmp(name, "__atomic_signal_fence") == 0 ||
	   strcmp(name, "__sync_synchronize") == 0) {
		*n = *atomcall("__alef_atomic_fence", builtype[TVOID], nil);
		return 1;
	}
	if(strcmp(name, "__atomic_always_lock_free") == 0 || strcmp(name, "__atomic_is_lock_free") == 0) {
		rewrite(a[0]);
		*n = *con(a[0]->type == OCONST && a[0]->ival <= 8);
		return 1;
	}
	if(na < 1 || a[0]->t == nil || a[0]->t->type != TIND) {
		diag(n, "%s: first argument must be a pointer", name);
		return -1;
	}
	ptr = a[0];
	t = ptr->t->next;
	size = t->size;
	if((size != 1 && size != 2 && size != 4 && size != 8) ||
	   t->type == TFLOAT || t->type == TSFLOAT || t->type == TLFLOAT) {
		diag(n, "%s: '%T' objects are not supported", name, t);
		return -1;
	}
	tp = cplxtemp(ptr->t);		/* the pointer, evaluated once */
	res = cxmk(OASGN, dupn(tp), ptr, ptr->t);
#define SZ	con(size)
#define ARGS2(x, y)	an(OLIST, x, y)

	if(strcmp(name, "__atomic_load_n") == 0) {
		call = atomcall("__alef_atomic_load", u, ARGS2(cxmk(OCONV, dupn(tp), nil, vp), SZ));
		*n = *cxmk(OCOMMA, res, cxmk(OCONV, call, nil, t), t);
		return 1;
	}
	if(strcmp(name, "__atomic_load") == 0 && na >= 2) {	/* (p, ret*, o) */
		call = atomcall("__alef_atomic_load", u, ARGS2(cxmk(OCONV, dupn(tp), nil, vp), SZ));
		*n = *cxmk(OCOMMA, res, cxmk(OASGN, cxmk(OIND, a[1], nil, t),
			cxmk(OCONV, call, nil, t), t), builtype[TVOID]);
		return 1;
	}
	if((strcmp(name, "__atomic_store_n") == 0 || strcmp(name, "__atomic_store") == 0 ||
	    strcmp(name, "__atomic_clear") == 0 || strcmp(name, "__sync_lock_release") == 0)) {
		if(strcmp(name, "__atomic_clear") == 0 || strcmp(name, "__sync_lock_release") == 0)
			v = con(0);
		else if(na < 2) {
			diag(n, "%s needs a value", name);
			return -1;
		} else if(strcmp(name, "__atomic_store") == 0)
			v = cxmk(OIND, a[1], nil, t);
		else
			v = a[1];
		call = atomcall("__alef_atomic_store", builtype[TVOID],
			ARGS2(ARGS2(cxmk(OCONV, dupn(tp), nil, vp), cxmk(OCONV, v, nil, u)), SZ));
		*n = *cxmk(OCOMMA, res, call, builtype[TVOID]);
		return 1;
	}
	if(strcmp(name, "__atomic_exchange_n") == 0 || strcmp(name, "__sync_lock_test_and_set") == 0 ||
	   strcmp(name, "__atomic_test_and_set") == 0 ||
	   (strcmp(name, "__atomic_exchange") == 0 && na >= 3)) {
		v = strcmp(name, "__atomic_test_and_set") == 0 ? con(1) :
			strcmp(name, "__atomic_exchange") == 0 ? cxmk(OIND, a[1], nil, t) : a[1];
		call = atomcall("__alef_atomic_xchg", u,
			ARGS2(ARGS2(cxmk(OCONV, dupn(tp), nil, vp), cxmk(OCONV, v, nil, u)), SZ));
		if(strcmp(name, "__atomic_test_and_set") == 0)
			*n = *cxmk(OCOMMA, res, cxmk(ONEQ, call, bbconst(0, u), it), it);
		else if(strcmp(name, "__atomic_exchange") == 0)
			*n = *cxmk(OCOMMA, res, cxmk(OASGN, cxmk(OIND, a[2], nil, t),
				cxmk(OCONV, call, nil, t), t), builtype[TVOID]);
		else
			*n = *cxmk(OCOMMA, res, cxmk(OCONV, call, nil, t), t);
		return 1;
	}
	if(strncmp(name, "__atomic_compare_exchange", 25) == 0 && na >= 3) {
		/* (p, expected*, desired | desired*, weak, so, fo) */
		v = strcmp(name, "__atomic_compare_exchange") == 0 ? cxmk(OIND, a[2], nil, t) : a[2];
		call = atomcall("__alef_atomic_cas", it,
			ARGS2(ARGS2(ARGS2(cxmk(OCONV, dupn(tp), nil, vp), cxmk(OCONV, a[1], nil, vp)),
				cxmk(OCONV, v, nil, u)), SZ));
		*n = *cxmk(OCOMMA, res, call, it);
		return 1;
	}
	if((strcmp(name, "__sync_bool_compare_and_swap") == 0 ||
	    strcmp(name, "__sync_val_compare_and_swap") == 0) && na >= 3) {
		Node *te;

		te = cplxtemp(t);		/* expected, in memory for the helper */
		res = cxmk(OCOMMA, res, cxmk(OASGN, dupn(te), cxmk(OCONV, a[1], nil, t), t), t);
		call = atomcall("__alef_atomic_cas", it,
			ARGS2(ARGS2(ARGS2(cxmk(OCONV, dupn(tp), nil, vp),
				cxmk(OCONV, cxmk(OADDR, dupn(te), nil, at(TIND, t)), nil, vp)),
				cxmk(OCONV, a[2], nil, u)), SZ));
		if(name[7] == 'b')
			*n = *cxmk(OCOMMA, res, call, it);
		else	/* old value: expected unchanged on success, the current value otherwise */
			*n = *cxmk(OCOMMA, cxmk(OCOMMA, res, call, it), dupn(te), t);
		return 1;
	}

	/* fetch-op: __atomic_fetch_OP / __atomic_OP_fetch / __sync_fetch_and_OP / __sync_OP_and_fetch */
	p = nil;
	fetchfirst = 0;
	if(strncmp(name, "__atomic_fetch_", 15) == 0) {
		p = name + 15;
		fetchfirst = 1;
	} else if(strncmp(name, "__sync_fetch_and_", 17) == 0) {
		p = name + 17;
		fetchfirst = 1;
	} else if(strncmp(name, "__atomic_", 9) == 0)
		p = name + 9;
	else if(strncmp(name, "__sync_", 7) == 0)
		p = name + 7;
	if(p == nil || na < 2)
		return 0;
	if(strncmp(p, "add", 3) == 0) op = Aadd;
	else if(strncmp(p, "sub", 3) == 0) op = Asub;
	else if(strncmp(p, "and", 3) == 0) op = Aand;
	else if(strncmp(p, "or", 2) == 0) op = Aor;
	else if(strncmp(p, "xor", 3) == 0) op = Axor;
	else if(strncmp(p, "nand", 4) == 0) op = Anand;
	else
		return 0;
	if(!fetchfirst && strstr(p, "fetch") == nil)
		return 0;
	/* pointer arithmetic: GCC's __atomic on T* adds bytes as written */
	tv = cplxtemp(u);
	res = cxmk(OCOMMA, res, cxmk(OASGN, dupn(tv), cxmk(OCONV, a[1], nil, u), u), u);
	call = atomcall("__alef_atomic_fetch", u,
		ARGS2(ARGS2(ARGS2(cxmk(OCONV, dupn(tp), nil, vp), dupn(tv)), con(op)), SZ));
	if(fetchfirst)
		ulv = call;
	else {
		int bop = op == Aadd ? OADD : op == Asub ? OSUB : op == Aand ? OLAND :
			op == Aor ? OLOR : op == Axor ? OXOR : OLAND;

		ulv = cxmk(bop, call, dupn(tv), u);
		if(op == Anand)
			ulv = cxmk(OXOR, ulv, bbconst(-1UL, u), u);
	}
	*n = *cxmk(OCOMMA, res, cxmk(OCONV, ulv, nil, t), t);
	return 1;
#undef SZ
#undef ARGS2
}

/*
 * C11 _Atomic lvalues: `a op= v` (op + - & | ^), `a++`/`++a`/`--`, and
 * `a = v` become the matching __atomic_* builtin (atomicbuiltin() above).
 * Plain reads stay plain loads (atomic for aligned scalars on every
 * target here). `*=`, `/=`, `%=`, shifts stay non-atomic RMW.
 * Called once the lvalue is type-checked (and const-checked).
 * 1: handled, 0: not ours, -1: error.
 */
static int
atomicrmw(Node *n)
{
	char *fn;
	Node *l, *r, *f, *c, *tmp;
	Type *t;

	switch(n->type) {
	case OADDEQ:	fn = "__atomic_add_fetch"; break;
	case OSUBEQ:	fn = "__atomic_sub_fetch"; break;
	case OANDEQ:	fn = "__atomic_and_fetch"; break;
	case OOREQ:	fn = "__atomic_or_fetch"; break;
	case OXOREQ:	fn = "__atomic_xor_fetch"; break;
	case OPINC:	fn = "__atomic_fetch_add"; break;
	case OPDEC:	fn = "__atomic_fetch_sub"; break;
	case OEINC:	fn = "__atomic_add_fetch"; break;
	case OEDEC:	fn = "__atomic_sub_fetch"; break;
	case OASGN:	fn = "__atomic_store_n"; break;
	default:
		return 0;
	}
	l = n->left;		/* already type-checked by the caller */
	if(!cmode || l == nil)
		return 0;
	t = l->t;
	if(t == nil || (t->qual & Qatomic) == 0)
		return 0;
	if(t->type != TIND && ((1<<t->type) & MINTEGRAL) == 0)
		return 0;		/* _Atomic float/struct: plain operation */
	r = n->right;
	if(n->type == OPINC || n->type == OPDEC || n->type == OEINC || n->type == OEDEC)
		r = con(1);
	if(t->type == TIND && n->type != OASGN) {
		if(t->next->type == TXXX || t->next->size < 1)
			typesut(t->next);
		r = an(OMUL, r, con(t->next->size));
	}
	f = an(ONAME, nil, nil);
	f->sym = enter(fn, Tid);
	if(n->type == OASGN) {
		/* the value of `a = v` is v, converted to a's type */
		Type *ut;

		ut = malloc(sizeof(Type));
		*ut = *t;
		ut->qual &= ~Qatomic;	/* the temporary itself is plain */
		tmp = cplxtemp(ut);
		c = an(OCALL, f, an(OLIST, an(OLIST, an(OADDR, l, nil), dupn(tmp)), con(5)));
		c = an(OCOMMA, an(OCOMMA, an(OASGN, dupn(tmp), r), c), dupn(tmp));
	} else
		c = an(OCALL, f, an(OLIST, an(OLIST, an(OADDR, l, nil), r), con(5)));
	if(typechk(c, 0))
		return -1;
	*n = *c;
	return 1;
}

/*
 * GNU __int128 (decl.c int128type(): `{ unsigned long __lo; long __hi; }`):
 * every operator becomes a call to an __alef_i128_* helper (libc
 * src/stdlib/alef_int128.c, libalef/rt/posix/alef/int128.c), the conversions too,
 * as _Complex arithmetic is lowered above. Arguments are type-checked.
 */
static int
isfloattype(Type *t)
{
	return t != nil && (t->type == TFLOAT || t->type == TSFLOAT || t->type == TLFLOAT);
}

static Node*
i128conv(Node *e, Type *to)
{
	Node *tmp, *c;
	Type *ft;
	int fk, tk, uns;

	ft = e->t;
	fk = isi128(ft);
	tk = isi128(to);
	if(!fk && !tk)
		return ft->type == to->type ? e : cxmk(OCONV, e, nil, to);
	if(fk && tk){
		if(fk == tk)
			return e;
		/* the same 128 bits, read with the other signedness */
		tmp = cplxtemp(ft);
		c = cxmk(OIND, cxmk(OCONV, cxmk(OADDR, dupn(tmp), nil, at(TIND, ft)), nil,
			at(TIND, to)), nil, to);
		return cxmk(OCOMMA, cxmk(OASGN, dupn(tmp), e, ft), c, to);
	}
	if(tk){
		if(isfloattype(ft))
			return atomcall(tk == 2 ? "__alef_i128_ufromf" : "__alef_i128_fromf", to,
				cxmk(OCONV, e, nil, builtype[TFLOAT]));
		uns = ft->type == TUINT || ft->type == TLUINT || ft->type == TSUINT ||
			ft->type == TCULONG || ft->type == TCHAR || ft->type == TIND;
		return atomcall(uns ? "__alef_i128_fromu" : "__alef_i128_froms", to,
			cxmk(OCONV, e, nil, builtype[uns ? TLUINT : TLINT]));
	}
	if(to->type == TVOID)
		return cxmk(OCONV, e, nil, to);
	if(to->isbool)
		return cxmk(OCONV, atomcall("__alef_i128_nz", builtype[TINT], e), nil, to);
	if(isfloattype(to)){
		c = atomcall(fk == 2 ? "__alef_i128_utof" : "__alef_i128_tof", builtype[TFLOAT], e);
		return to->type == TFLOAT ? c : cxmk(OCONV, c, nil, to);
	}
	/* integers and pointers: the low 64 bits */
	tmp = cplxtemp(ft);
	c = cxpart(tmp, "__lo");
	return cxmk(OCOMMA, cxmk(OASGN, dupn(tmp), e, ft), cxmk(OCONV, c, nil, to), to);
}

Node*
i128convert(Node *e, Type *to)
{
	return i128conv(e, to);
}

/* a truth value: `x` -> `__alef_i128_nz(x)` */
static Node*
i128truth(Node *e)
{
	if(e != nil && isi128(e->t))
		return atomcall("__alef_i128_nz", builtype[TINT], e);
	return e;
}

/* the common type of a binary operation (C: __int128 outranks the rest) */
static Type*
i128common(Node *l, Node *r)
{
	return int128type(isi128(l->t) == 2 || isi128(r->t) == 2);
}

/* + - * / % & | ^ << >> with an __int128 operand; 1 on error */
static int
i128arith(Node *n)
{
	Node *l, *r, *c;
	Type *rt;
	char *fn;
	int k;

	l = n->left;
	r = n->right;
	if(n->type == OLSH || n->type == ORSH){
		n->right = r = i128conv(r, builtype[TINT]);
		if(!isi128(l->t))
			return tmathop(n, 1, 0);
		fn = n->type == OLSH ? "__alef_i128_shl" :
			isi128(l->t) == 2 ? "__alef_i128_shr" : "__alef_i128_sar";
		c = atomcall(fn, l->t, an(OLIST, l, r));
		*n = *c;
		return 0;
	}
	if(isfloattype(l->t) || isfloattype(r->t)){
		rt = isfloattype(l->t) ? l->t : r->t;
		n->left = i128conv(l, rt);
		n->right = i128conv(r, rt);
		return tmathop(n, 0, 0);
	}
	rt = i128common(l, r);
	k = isi128(rt);
	switch(n->type){
	case OADD:	fn = "__alef_i128_add"; break;
	case OSUB:	fn = "__alef_i128_sub"; break;
	case OMUL:	fn = "__alef_i128_mul"; break;
	case ODIV:	fn = k == 2 ? "__alef_i128_divu" : "__alef_i128_divs"; break;
	case OMOD:	fn = k == 2 ? "__alef_i128_modu" : "__alef_i128_mods"; break;
	case OLAND:	fn = "__alef_i128_and"; break;
	case OLOR:	fn = "__alef_i128_or"; break;
	case OXOR:	fn = "__alef_i128_xor"; break;
	default:
		diag(n, "bad operator for __int128");
		return 1;
	}
	c = atomcall(fn, rt, an(OLIST, i128conv(l, rt), i128conv(r, rt)));
	*n = *c;
	return 0;
}

/* a comparison with an __int128 operand becomes `cmp(l, r) OP 0` */
static void
i128compare(Node *n)
{
	Type *rt;

	if(isfloattype(n->left->t) || isfloattype(n->right->t)){
		rt = isfloattype(n->left->t) ? n->left->t : n->right->t;
		n->left = i128conv(n->left, rt);
		n->right = i128conv(n->right, rt);
		return;
	}
	rt = i128common(n->left, n->right);
	n->left = atomcall(isi128(rt) == 2 ? "__alef_i128_cmpu" : "__alef_i128_cmps", builtype[TINT],
		an(OLIST, i128conv(n->left, rt), i128conv(n->right, rt)));
	n->right = con(0);
	typechk(n->right, 0);
}

/* Mark x for a -fsanitize= check, at the position of `at`. */
static void
ubmarkat(Node *x, Node *at, int mark)
{
	x->ubmark = mark;
	x->srcline = at->srcline;
	x->srccol = at->srccol;
}

/* 1: handled (n rewritten), 0: not a bit builtin, -1: error */
static int
bitbuiltin(Node *n)
{
	char *name, op[16];
	int w, len;
	Node *x, *tmp, *v, *r;
	Type *u, *rt;

	name = n->left->sym->name;
	if(strncmp(name, "__builtin_", 10) != 0)
		return 0;
	name += 10;

	if(strcmp(name, "expect") == 0 || strcmp(name, "assume_aligned") == 0) {
		x = n->right;
		while(x != nil && x->type == OLIST)
			x = x->left;	/* first argument */
		if(x == nil || typechk(x, 0))
			return -1;
		*n = *x;
		return 1;
	}
	if(strstr(name, "_overflow") != nil)
		return ovfbuiltin(n, name);
	if(strcmp(name, "unreachable") == 0) {
		long sl = n->srcline;
		int sc = n->srccol;

		*n = *con(0);
		n->srcline = sl;
		n->srccol = sc;
		n->ubmark = Ubunreachable;	/* -fsanitize=unreachable */
		return 1;
	}
	if(strcmp(name, "constant_p") == 0) {
		x = n->right;
		if(x == nil || typechk(x, 0))
			return -1;
		rewrite(x);
		*n = *con(x->type == OCONST);
		return 1;
	}

	/* ctz clz popcount ffs parity [l|ll], bswap16/32/64 */
	w = 32;
	rt = builtype[TINT];
	if(strncmp(name, "bswap", 5) == 0) {
		w = atoi(name + 5);
		if(w != 16 && w != 32 && w != 64)
			return 0;
		strcpy(op, "bswap");
	} else {
		len = strlen(name);
		if(len > 2 && strcmp(name + len - 2, "ll") == 0)
			len -= 2, w = 64;
		else if(len > 1 && name[len - 1] == 'l')
			len -= 1, w = 64;
		if(len >= (int)sizeof op)
			return 0;
		memmove(op, name, len);
		op[len] = 0;
		if(strcmp(op, "ctz") != 0 && strcmp(op, "clz") != 0 &&
		   strcmp(op, "popcount") != 0 && strcmp(op, "ffs") != 0 &&
		   strcmp(op, "parity") != 0)
			return 0;
	}
	u = uinttype(w / 8);
	if(strcmp(op, "bswap") == 0)
		rt = u;

	x = n->right;
	if(x == nil || x->type == OLIST) {
		diag(n, "__builtin_%s takes one argument", name);
		return -1;
	}
	if(typechk(x, 0))
		return -1;
	rewrite(x);
	if(x->type == OCONST && x->t != nil && ((1<<x->t->type) & MINTEGRAL)) {
		*n = *bbconst(bbfold(op, (unsigned long)x->ival, w), rt);
		return 1;
	}

	tmp = cplxtemp(u);
	v = cxmk(OCONV, x, nil, u);
	if(strcmp(op, "bswap") == 0) {
		Node *acc;
		int i;

		acc = bbop(OASGN, dupn(tmp), v, u);
		r = nil;
		for(i = 0; i < w; i += 8) {
			Node *b = bbop(OLAND, bbop(ORSH, dupn(tmp), con(i), u), bbconst(0xff, u), u);

			b = bbop(OLSH, b, con(w - 8 - i), u);
			r = r == nil ? b : bbop(OLOR, r, b, u);
		}
		*n = *bbop(OCOMMA, acc, r, u);
		return 1;
	}
	if(strcmp(op, "ctz") == 0) {
		/* popcount((x & -x) - 1) */
		Node *xs = cplxtemp(u);
		Node *lowbit;

		Node *a;

		lowbit = bbop(OSUB, bbop(OLAND, dupn(xs), bbop(OSUB, bbconst(0, u), dupn(xs), u), u),
			bbconst(1, u), u);
		a = bbop(OASGN, dupn(xs), v, u);
		ubmarkat(a, n, Ubctz);	/* -fsanitize=builtin: the argument */
		r = bbop(OCOMMA, a, bbpopcount(tmp, lowbit, u, w), u);
	} else if(strcmp(op, "clz") == 0) {
		/* smear the top bit down, clz = w - popcount */
		Node *xs = cplxtemp(u), *seq;
		int sh;

		seq = bbop(OASGN, dupn(xs), v, u);
		ubmarkat(seq, n, Ubclz);
		for(sh = 1; sh < w; sh <<= 1)
			seq = bbop(OCOMMA, seq, bbop(OASGN, dupn(xs), bbop(OLOR, dupn(xs),
				bbop(ORSH, dupn(xs), con(sh), u), u), u), u);
		r = bbop(OCOMMA, seq, bbop(OSUB, bbconst(w, u), bbpopcount(tmp, dupn(xs), u, w), u), u);
	} else if(strcmp(op, "ffs") == 0) {
		/* x ? ctz(x) + 1 : 0 */
		Node *xs = cplxtemp(u), *lowbit, *c;

		lowbit = bbop(OSUB, bbop(OLAND, dupn(xs), bbop(OSUB, bbconst(0, u), dupn(xs), u), u),
			bbconst(1, u), u);
		c = bbop(OCOND, bbop(ONEQ, dupn(xs), bbconst(0, u), builtype[TINT]),
			an(OLIST, bbop(OADD, bbpopcount(tmp, lowbit, u, w), bbconst(1, u), u),
				bbconst(0, u)), u);
		r = bbop(OCOMMA, bbop(OASGN, dupn(xs), v, u), c, u);
	} else {
		r = bbpopcount(tmp, v, u, w);
		if(strcmp(op, "parity") == 0)
			r = bbop(OLAND, r, bbconst(1, u), u);
	}
	*n = *cxmk(OCONV, r, nil, rt);
	return 1;
}

static int typechk1(Node*, int);

/*
 * The checks point `line` at the node they diagnose (tmathop(), tydot(),
 * ...), but the parser calls typechk() while the lexer still counts its
 * input in that same `line`: a statement or initializer spanning lines
 * would move the lexer back to its first line.
 */
int
typechk(Node *n, int evalfor)
{
	long oline, opline;
	int v, opcol;

	oline = line;
	opline = srcposline;
	opcol = srcposcol;
	v = typechk1(n, evalfor);
	line = oline;
	srcposline = opline;
	srcposcol = opcol;
	return v;
}

static int
typechk1(Node *n, int evalfor)
{
	Type *t, *alty;
	int v, size, aligning;
	Node *l, *r, *common;

	if(n == nil)
		return 0;

	alty = nil;
	aligning = 0;
	l = n->left;
	r = n->right;

	/*
	 * A left-deep OLIST (a 20000-element initializer: musl's iconv
	 * tables) is walked with a loop, in the same order the recursion
	 * would take, instead of one stack frame per element.
	 */
	if(n->type == OLIST && l != nil && l->type == OLIST) {
		Node **rs, *p;
		int nr, cap, bad;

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
		bad = typechk(p, 0);
		while(nr > 0)
			bad |= typechk(rs[--nr], 0);
		free(rs);
		return bad;
	}

	/*
	 * `bf op= v`, `bf++`, ...: a bitfield has no in-place operation, so
	 * these become the plain assignment `bf = bf op v` (the storage word is
	 * read, modified and written back by the backend's OBITF assignment).
	 * `bf++` used as a VALUE yields the new value rather than the old one -
	 * nothing in musl reads it.
	 */
	{
		int bop;

		switch(n->type) {
		case OADDEQ: bop = OADD; break;
		case OSUBEQ: bop = OSUB; break;
		case OMULEQ: bop = OMUL; break;
		case ODIVEQ: bop = ODIV; break;
		case OMODEQ: bop = OMOD; break;
		case OANDEQ: bop = OLAND; break;
		case OOREQ:  bop = OLOR; break;
		case OXOREQ: bop = OXOR; break;
		case OLSHEQ: bop = OLSH; break;
		case ORSHEQ: bop = ORSH; break;
		default: bop = -1;	/* not 0: that is OADD */
		}
		if(bop >= 0 && l != nil) {
			Node *bf;

			if(typechk(l, 0))
				return 1;
			if(l->t != nil && (l->t->qual & Qconst) == 0 && (v = atomicrmw(n)) != 0)
				return v < 0;
			if(isi128(l->t)) {
				/* x op= v  ->  x = x op v */
				n->type = OASGN;
				n->right = an(bop, dupn(l), r);
				r = n->right;
			}
			if(iscomplex(l->t) && (bop == OADD || bop == OSUB || bop == OMUL || bop == ODIV)) {
				/* z op= w  ->  z = z op w */
				n->type = OASGN;
				n->right = an(bop, dupn(l), r);
				r = n->right;
			}
			bf = l;
			while(bf->type == OCONV)
				bf = bf->left;
			if(bf->type == OBITF) {
				n->type = OASGN;
				n->left = bf;
				n->right = an(bop, dupn(bf), r);
				r = n->right;
			}
		}
	}

	switch(n->type) {
	default:
		return typechk(l, 0) | typechk(r, 0);

	case OSWITCH:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;

		switch(l->t->type) {
		default:
			diag(n, "switch %T must be integral or poly", l->t);
			return 1;
		case TINT:
		case TUINT:
		/*
		 * `switch(opt_index)` where `opt_index` is `size_t` (TLUINT)
		 * - vix/'s own real trigger, unmodified (vix-cmds.c's own
		 * `vix_option_set()`/`vix_print_option_value()`, an array-
		 * index loop counter switched on directly). No conversion
		 * needed, unlike TCHAR/TSINT/TSUINT just below (narrower
		 * types, widened UP to TINT): the native backend's own
		 * OSWITCH codegen (native.c) already sizes every compare via
		 * instwidth(n->left->t) generically, real 8-byte TLINT/TLUINT
		 * included - this diag was the only thing actually rejecting
		 * them, not a genuine backend limitation.
		 */
		case TLINT:
		case TLUINT:
		case TCLONG:
		case TCULONG:
			break;
		case TCHAR:
		case TSCHAR:
		case TSINT:
		case TSUINT:
			l = an(OCONV, l, nil);
			l->t = builtype[TINT];
			n->left = l;
			break;
		case TPOLY:
			polyswitch(n);
			break;
		}
		return 0;
		
	case OITER:
		return 0;

	case OXEROX:
		if(typechk(l, 0))
			return 1;
		if(l->t->type != TPOLY) {
			diag(l, "cannot xerox type %T", l->t);
			return 1;
		}
		polyxerox(n);
		break;

	case OIF:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;
		n->left = l = i128truth(l);

		v = l->t->type;
		if(((1<<v) & MBOOL) == 0) {
			diag(n, "if has non boolean type %T", l->t);
			return 1;
		}
		return 0;

	case OWHILE:
	case ODWHILE:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;
		n->left = l = i128truth(l);

		v = l->t->type;
		if(((1<<v) & MBOOL) == 0) {
			diag(n, "while has non boolean type %T", l->t);
			return 1;
		}
		return 0;

	case OFOR:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;

		l = l->right;
		if(l->left) {
			l->left = i128truth(l->left);
			t = l->left->t;
			v = t->type;
			if(((1<<v) & MBOOL) == 0) {
				diag(n, "for has non boolean type %T", t);
				return 1;
			}
		}
		return 0;

	case OTCHKED:
		*n = *l;
		return 0;

	case OALLOC:
		if(n->t)
			return polybox(n);
		*n = *l;
		return tyalloc(n);

	case OUALLOC:
		*n = *l;
		return tyunalloc(n);

	case OCALL:
		if(l->type == ODOT)
			return tyadt(n);

		if(l->type == ONAME) {
			v = cxbuiltin(n);
			if(v == 0)
				v = atomicbuiltin(n);
			if(v == 0)
				v = bitbuiltin(n);
			if(v < 0)
				return 1;
			if(v > 0)
				return 0;
		}

		if(typechk(l, 0) || typechk(r, 0))
			return 1;
		if(l->t->type == TIND && l->t->next->type == TFUNC) {
			l = an(OIND, l, nil);
			l->t = l->left->t->next;
			l->islval = 1;
			n->left = l;
		}

		if(tycall(n))
			return 1;
		/* Pick up the return type from TFUNC->next */
		n->t = l->t->next;
		break;

	case OPROCESS:
		if(l->type == OLIST) {
			tptlist(l, OPROCESS);
			*n = *l;
			return typechk(n, 0);
		}
		if(typechk(l, 0))
			return 1;

		if(l->type != OCALL) {
			diag(n, "proc must call a function");
			return 1;
		}

		typroc(l, procnode);
		*n = *l;
		return 0;

	case OTASK:
		if(l->type == OLIST) {
			tptlist(l, OTASK);
			*n = *l;
			return typechk(n, 0);
		}
		if(typechk(l, 0))
			return 1;

		if(l->type != OCALL) {
			diag(n, "task must call a function");
			return 1;
		}

		typroc(l, tasknode);
		*n = *l;
		return 0;

	case OBECOME:
		if(l->type != OCALL) {
			n->type = ORET;
			return typechk(n, 0);
		}

		if(typechk(l, 0))
			return 1;

		t = curfunc->t->next;	/* return type */
		if(typecmp(t, l->t, 5) == 0) {
			diag(n, "incompatible types: %T become %T", t, l->t);
			return 1;
		}
		return 0;

	case OCHECK:
		return tyassert(n);

	case OASMOP:
		if(l == nil)
			return 0;
		if(typechk(l, 0))
			return 1;
		n->t = l->t;
		n->islval = l->islval;
		break;

	case OASM:
		{
			Asm *a;
			int i;

			a = n->aux;
			if(typechk(l, 0))
				return 1;
			for(i = 0; i < a->nout; i++)
				if(a->op[i]->left != nil && a->op[i]->left->islval == 0) {
					diag(n, "asm output operand %d is not an lvalue", i);
					return 1;
				}
			n->t = builtype[TVOID];
		}
		break;

	case OVLA:
		if(typechk(l, 0))
			return 1;
		n->t = builtype[TVOID];
		break;

	case OILIST:
		n->left = l = mergedesig(l);
		if(n->t == nil)
			return typechk(l, 0);

		if(((1<<n->t->type)&MCOMPLEX) == 0) {
			diag(n, "initialiser type must be complex %T", n->t);
			return 1;
		}

		n->islval = 1;

		/* If we have no members build a tuple */
		if(n->t->next == 0) {
			if(typechk(l, 0))
				return 1;

			tupleof(n);
			return 0;
		}

		return tasgninit(n->t, n, 0);

	case ONAME:
		if(n->t == 0) {
			diag(n, "undefined variable %s", n->sym->name);
			return 1;
		}
		if(n->ti->class == Private) {
			switch(n->t->type) {
			default:
				diag(n, "private must be integral: %T", n->t);
				break;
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
			n->type = OREGISTER;
			n->reg = n->ti->offset;
		}
		if(n->ti->t == 0)
			fatal("no t in tinfo %s", n->sym->name);
		n->islval = 1;
		break;

	case OAGDECL:
	case OUNDECL:
	case OSETDECL:
	case OADTDECL:
		fatal("typechk");

	case OPINC:
	case OPDEC:
	case OEINC:
	case OEDEC:
		if(typechk(l, 0))
			return 1;

		if(chklval(l))
			return 1;

		if(constwrite(n, l->t))
			return 1;
		if((v = atomicrmw(n)) != 0)
			return v < 0;
		if(isi128(l->t)) {
			Node *tmp, *step;

			step = an(n->type == OPINC || n->type == OEINC ? OADD : OSUB, dupn(l), con(1));
			if(n->type == OEINC || n->type == OEDEC) {
				n->type = OASGN;
				n->right = step;
				return typechk(n, 0);
			}
			/* x++: (tmp = x, x = tmp + 1, tmp) */
			tmp = cplxtemp(l->t);
			step->left = dupn(tmp);
			*n = *an(OCOMMA, an(OCOMMA, an(OASGN, dupn(tmp), l), an(OASGN, dupn(l), step)),
				dupn(tmp));
			return typechk(n, 0);
		}

		v = (1<<l->t->type) & MINCDEC;
		if(v == 0) {
			diag(n, "bad type for ++ or -- '%T'", l->t);
			return 1;
		}
		n->t = l->t;
		if(n->t->type == TIND && n->t->next != nil) {
			/*
			 * `typedef struct S S; struct S {...}; void f(S *p){ p++; }`
			 * - the pointer may still name the typedef's TXXX shell
			 * after the tag was completed. Resolve before rejecting
			 * incomplete pointed-to size (same typesut as OADD).
			 */
			if(n->t->next->type == TXXX || n->t->next->size < 1)
				typesut(n->t->next);
			if(n->t->next->size < 1)
				diag(n, "illegal ++ or -- pointer math");
		}
		break;

	case ONOT:
		if(typechk(l, 0))
			return 1;
		n->left = l = i128truth(l);
		if(((1<<l->t->type)&MBOOL) == 0) {
			diag(n, "! has non boolean type %T", l->t);
			return 1;
		}
		n->t = builtype[TINT];
		break;

	case OEQ:
	case ONEQ:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;

		if((iscomplex(l->t) && (iscomplex(r->t) || cxisreal(r->t))) ||
		   (iscomplex(r->t) && cxisreal(l->t)))
			return cxcompare(n);
		if(isi128(l->t) || isi128(r->t)) {
			i128compare(n);
			l = n->left;
			r = n->right;
		}

		n->t = builtype[TINT];
		if(l->t->type == TCHANNEL && r->t->type == TCHANNEL)
			break;

		if(isnil(l)) {
			if(r->t->type == TCHANNEL)
				break;
			if(r->t->type == TPOLY) {
				r->t = polyshape;
				r = an(OTCHKED, r, nil);
				r = an(ODOT, r, nil);
				r->sym = polyptr;
				n->right = r;
				if(typechk(r, 0))
					return 1;
				n->t = l->t;
				break;
			}
		}
		if(isnil(r)) {
			if(l->t->type == TCHANNEL)
				break;
			if(l->t->type == TPOLY) {
				l->t = polyshape;
				l = an(OTCHKED, l, nil);
				l = an(ODOT, l, nil);
				l->sym = polyptr;
				n->left = l;
				if(typechk(l, 0))
					return 1;
				n->t = r->t;
				break;
			}
		}
		/*
		 * `p == 0`/`p != 0` - real C's null-pointer-constant rule
		 * (isnullconst()'s own note) - a BARE, uncast integer literal
		 * `0` compared against a pointer (`nil`/`NULL` already work
		 * without this: both sides being TIND already satisfies
		 * logtype[TIND][TIND] below, unconditionally, regardless of
		 * what either side actually points to - isnil()'s own checks
		 * just above are only for TCHANNEL/TPOLY, comparable to nil
		 * but never actually TIND themselves). OCONV-wrapped to the
		 * OTHER side's own real type - not just broken out of the
		 * switch untouched - so gen_expr()'s own comparison codegen
		 * evaluates both operands at the SAME width (the pointer's,
		 * 8 bytes) rather than mismatching against the literal's own
		 * natural `int` (4-byte) type.
		 */
		if(isnullconst(l) && r->t->type == TIND){
			n->left = an(OCONV, l, nil);
			n->left->t = r->t;
			n->t = builtype[TINT];
			break;
		}
		if(isnullconst(r) && l->t->type == TIND){
			n->right = an(OCONV, r, nil);
			n->right->t = l->t;
			n->t = builtype[TINT];
			break;
		}
		goto condchk;

	/*
	 * `&&`/`||` - unlike a real comparison (OLEQ/OLT/OGEQ/OGT, just
	 * below) or OEQ/ONEQ above, real C does NOT require its two
	 * operands to share - or even be compatible under - any common
	 * type: each side is independently reduced to a truth value (any
	 * scalar - arithmetic OR pointer, exactly ONOT's own MBOOL check
	 * just above, only binary here instead of unary), full stop. A
	 * real bug found compiling ldebug.c (unmodified Lua 5.4) -
	 * `ci->func.p && something_int` (a `CallInfo*` net to an `int`-
	 * typed right-hand side) used to route through the SAME
	 * `tmathop()`/`logtype[][]` machinery OLT/OLEQ/... need (that
	 * table finds a common type across BOTH sides, correctly
	 * required for an actual ordering comparison) - `logtype[TIND]`
	 * has no entry for TINT (only TIND-vs-TIND, a real pointer
	 * comparison), so `p && n` failed with "bad pointer math *AGGR
	 * CallInfo CAND INT" even though it's entirely ordinary C.
	 */
	case OCAND:
	case OCOR:
		/*
		 * detuple() both sides before typechecking - real C's
		 * `assign_expr, value` comma-idiom used directly as a &&/||
		 * operand (llimits.h's own real trigger, unmodified Lua 5.4:
		 * `lua_numbertointeger`'s `... && (*(p) = (LUA_INTEGER)(n), 1)`)
		 * hits the SAME wrong "real Alef tuple" guess term's own `'('
		 * telist ')'` rule (parl.y) already documents missing for a
		 * non-void-typed first element - here the first element is a
		 * plain assignment (`*(p) = ...`), never void-typed, so the
		 * parse-time heuristic can't catch it either. A tuple value
		 * can never sensibly be a &&/|| operand anyway (there's no
		 * MBOOL aggregate type), so, exactly OCOND's own two branches
		 * just below, it's safe to unconditionally un-guess it here.
		 */
		n->left = l = detuple(l);
		n->right = r = detuple(r);
		if(typechk(l, 0) || typechk(r, 0))
			return 1;
		n->left = l = i128truth(l);
		n->right = r = i128truth(r);
		if(((1<<l->t->type)&MBOOL) == 0) {
			diag(n, "left side of %s has non boolean type %T",
				n->type==OCAND ? "&&" : "||", l->t);
			return 1;
		}
		if(((1<<r->t->type)&MBOOL) == 0) {
			diag(n, "right side of %s has non boolean type %T",
				n->type==OCAND ? "&&" : "||", r->t);
			return 1;
		}
		n->t = builtype[TINT];
		break;

	case OLEQ:
	case OLT:
	case OGEQ:
	case OGT:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;
		if(isi128(l->t) || isi128(r->t))
			i128compare(n);

	condchk:
		if(tmathop(n, 0, 1))
			return 1;

		/*
		 * The comparison must use the signedness of the COMMON type
		 * selected by tmathop(), not the original operands.  In C,
		 * `int` compared with `unsigned char` promotes the latter to
		 * `int`; looking at the operands here incorrectly turns that
		 * comparison into an unsigned one.  The native backend then
		 * emits a below/above jump, so the sentinel register -1 used by
		 * freeexps() is treated as a live register and freereg underflows.
		 */
		if((n->t != nil && ((1<<n->t->type)&MUNSIGNED))) {
			switch(n->type) {
			case OLT:
				n->type = OLO;
				break;
			case OGT:
				n->type = OHI;
				break;
			case OGEQ:
				n->type = OHIS;
				break;
			case OLEQ:
				n->type = OLOS;
				break;
			}
		}
		n->t = builtype[TINT];
		break;

	case OSTORAGE:
		size = 0;
		aligning = n->ival == 1;	/* _Alignof / __alignof__ */
		if(n->t) {
			if(n->t->type == TXXX)
				typesut(n->t);
			/* `sizeof(T[n])`: run-time count * element size */
			if(n->t->type == TARRAY && n->t->size == 0 &&
			   n->t->dcltree != nil && n->t->next != nil) {
				Node *mul;

				mul = an(OMUL, dupn(n->t->dcltree), con(n->t->next->size));
				mul->t = storagetype();
				n->type = OTCHKED;
				n->left = mul;
				n->right = nil;
				n->t = storagetype();
				return typechk(n, evalfor);
			}
			size = n->t->size;
			alty = n->t;
		} else {
			if(typechk(l, NADDR))
				return 1;

			if(l->t) {
				if(l->t->type == TPOLY) {
					polysize(n);
					break;
				}
				if(l->t->type == TXXX)
					typesut(l->t);
				/*
				 * `typedef struct S S; extern S a[N];` declared the
				 * array while its element type was still an
				 * incomplete placeholder (size 0); re-size it now
				 * that the element may have been completed.
				 */
				if(l->t->type == TARRAY && l->t->size == 0 && l->t->nelem > 0 &&
				   l->t->next != nil) {
					if(l->t->next->type == TXXX)
						typesut(l->t->next);
					l->t->size = l->t->next->size * l->t->nelem;
				}
				/*
				 * C99 VLA: sizeof is evaluated at runtime as
				 * count * sizeof(element) (musl vfprintf).
				 */
				if(l->t->type == TARRAY && l->t->size == 0 &&
				   l->t->dcltree != nil && l->t->next != nil) {
					Node *mul, *esz;

					esz = con(l->t->next->size);
					mul = an(OMUL, dupn(l->t->dcltree), esz);
					mul->t = storagetype();
					n->type = OTCHKED;
					n->left = mul;
					n->right = nil;
					n->t = storagetype();
					return typechk(n, evalfor);
				}
				size = l->t->size;
				alty = l->t;
			}
		}
		/* GNU C: sizeof(void) and sizeof of a function type are 1
		 * (what void* arithmetic steps by) */
		if(size == 0 && cmode && alty != nil &&
		   (alty->type == TVOID || alty->type == TFUNC))
			size = 1;
		if(size == 0)
			diag(n, "sizeof unsized/unresovled type");
		if(aligning && alty != nil)
			size = layoutalign(alty);

		n->type = OCONST;
		n->ival = size;
		n->t = storagetype();
		break;

	/*
	 * C's va_start/va_end/va_copy/va_arg - see parl.h's own port
	 * note by OVASTART. No real type checking to do beyond the
	 * operand(s): cemit.c passes these straight through into the
	 * generated C, letting the real, final gcc/clang's own real
	 * <stdarg.h> give them their actual meaning.
	 */
	case OVASTART:
	case OVACOPY:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;
		n->t = builtype[TVOID];
		break;

	case OVAEND:
		if(typechk(l, 0))
			return 1;
		n->t = builtype[TVOID];
		break;

	case OVAARG:
		if(typechk(l, 0))
			return 1;
		/* n->t already set by the parser to the requested type */
		break;

	/*
	 * Real C's comma operator - see parl.y's own port note by
	 * term's `'(' telist ')'` alternative on why this is a distinct
	 * opcode from OLIST/OILIST rather than reusing either: the
	 * *value* (and type) of the whole expression is the RIGHT
	 * operand's alone, the left is evaluated only for its side
	 * effect and then discarded (never diagnosed as "unused" the
	 * way a bare statement-level expression might be - that's the
	 * whole point of the idiom, most commonly `((void)0, real_expr)`
	 * from a disabled assertion macro).
	 */
	case OCOMMA:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;
		n->t = r->t;
		break;

	/*
	 * Real C's ternary conditional (`cond ? a : b`) - see parl.y's
	 * own port note by expr's `expr '?' expr ':' expr` alternative.
	 * l is the condition, r is an OLIST(then, else) pair (parl.y's
	 * own action) - not typechecked as a real OLIST (no case for it
	 * exists/is needed here), just used as a plain two-slot holder.
	 * The result type is the THEN branch's - real C requires both
	 * branches to already share a common type for this to compile
	 * at all, so nothing further to reconcile here (unlike ORET's
	 * own promote() dance, needed there because a function's
	 * declared return type can differ from its expression's).
	 */
	case OBLOCK:
		/*
		 * `({ stmts; e; })`: the block's value is its last expression
		 * statement. It becomes `tmp = e;` and the OBLOCK yields tmp,
		 * the value shape both backends already evaluate (native.c
		 * gen_expr, cemit's `({ ...; tmp; })`).
		 */
		if(n->ival == StmtExpr || n->ival == StmtExprDone) {
			Node *x, *e, *tmp;


			n->ival = StmtExprDone;
			/*
			 * The expression may be type-checked again through a copy
			 * (an initializer is checked while parsed, then again in
			 * fungen()): the shared inner block remembers its result
			 * (vlval) and is never checked twice.
			 */
			if(l->ival == StmtExprInner) {
				n->right = l->vlval;
				n->t = l->vlval != nil ? l->vlval->t : builtype[TVOID];
				return 0;
			}
			l->ival = StmtExprInner;
			l->vlval = nil;
			if(typechk(l, 0))
				return 1;
			x = l->type == OBLOCK ? l->left : l;
			while(x != nil && x->type == OLIST && x->right != nil)
				x = x->right;
			e = x;
			if(e != nil && e->type != OLIST && e->t != nil && e->t->type != TVOID &&
			   e->type != OIF && e->type != OWHILE && e->type != OFOR &&
			   e->type != ORET && e->type != OLABEL && e->type != OSWITCH) {
				Node *ev;

				tmp = cplxtemp(e->t->type == TARRAY ? at(TIND, e->t->next) : e->t);
				ev = an(e->type, nil, nil);
				*ev = *e;
				*e = *cxmk(OASGN, dupn(tmp), ev, tmp->t);
				l->vlval = tmp;
				n->right = tmp;
				n->t = tmp->t;
			} else
				n->t = builtype[TVOID];
			return 0;
		}
		return typechk(l, 0) | typechk(r, 0);	/* an ordinary block (or a `({ })`'s inner one) */

	case OCOND:
		r->left = detuple(r->left);
		r->right = detuple(r->right);
		if(typechk(l, 0) || typechk(r->left, 0) || typechk(r->right, 0))
			return 1;
		n->left = l = i128truth(l);
		if(isi128(r->left->t) || isi128(r->right->t)) {
			Type *ct;

			ct = isi128(r->left->t) && isi128(r->right->t) ? i128common(r->left, r->right) :
				isi128(r->left->t) ? r->left->t : r->right->t;
			r->left = i128conv(r->left, ct);
			r->right = i128conv(r->right, ct);
		}
		/*
		 * A complex arm: both arms convert to the common complex type
		 * (usual arithmetic conversions), lowered like any complex
		 * conversion. It used to take the first arm's type, leaving a
		 * wider arm unconverted (tgmath.h's csqrtf/csqrt/csqrtl/sqrt
		 * chains).
		 */
		if((iscomplex(r->left->t) || iscomplex(r->right->t)) &&
		   (iscomplex(r->left->t) || cxisreal(r->left->t)) &&
		   (iscomplex(r->right->t) || cxisreal(r->right->t))) {
			int rank;
			Type *ct;
			Node **arm[2];
			int k;

			rank = cxrank(r->left->t) > cxrank(r->right->t) ?
				cxrank(r->left->t) : cxrank(r->right->t);
			ct = complextype(cxeleme(rank));
			arm[0] = &r->left;
			arm[1] = &r->right;
			for(k = 0; k < 2; k++) {
				Node *a = *arm[k];

				if(iscomplex(a->t) && cxrank(a->t) == rank)
					continue;
				a = cxmk(OCONV, a, nil, ct);
				if(cxconvert(a))
					return 1;
				*arm[k] = a;
			}
			n->t = ct;
			break;
		}
		/* The two value arms of ?: undergo the same usual arithmetic
		 * conversions as the operands of an arithmetic expression.  This
		 * is essential for expressions such as zgetc(): the first arm is
		 * unsigned char, while the EOF-producing arm is int.  Keeping the
		 * first arm's narrow type would turn -1 into 255. */
		if(((1<<r->left->t->type)&MARITH) != 0 &&
		   ((1<<r->right->t->type)&MARITH) != 0){
			common = an(OADD, r->left, r->right);
			if(tmathop(common, 0, 0))
				return 1;
			r->left = common->left;
			r->right = common->right;
			n->t = common->t;
		}else{
			Type *lt, *rt;
			Node *cv;

			/*
			 * C's conditional-operator typing for pointers: a pointer with
			 * the null pointer constant (`p ? p : 0`, `c ? 0 : p`) is the
			 * pointer type; with `void *` the other pointer type; else the
			 * first arm's type. (It used to take the first arm's type
			 * outright, so `l<0 ? 0 : password` was an int.)
			 */
			lt = r->left->t;
			rt = r->right->t;
			if(lt->type == TIND && isnullconst(r->right)){
				cv = dupn(r->right);
				r->right->type = OCONV;
				r->right->t = lt;
				r->right->left = cv;
				r->right->right = nil;
				n->t = lt;
			}else if(rt->type == TIND && isnullconst(r->left)){
				cv = dupn(r->left);
				r->left->type = OCONV;
				r->left->t = rt;
				r->left->left = cv;
				r->left->right = nil;
				n->t = rt;
			}else if(lt->type == TIND && rt->type == TIND &&
				 lt->next != nil && rt->next != nil &&
				 lt->next->type == TVOID && rt->next->type != TVOID)
				n->t = lt;	/* T* with (non-null) void*: void* (C 6.5.15) */
			else if(lt->type == TIND && rt->type == TIND &&
				 lt->next != nil && rt->next != nil &&
				 rt->next->type == TVOID && lt->next->type != TVOID)
				n->t = rt;
			else
				n->t = lt;
		}
		/*
		 * A struct-valued `c ? a : b` has no address of its own (a native
		 * aggregate argument is copied from one):
		 * `(c ? (t = a, 0) : (t = b, 0), t)`.  Semantics do not depend
		 * on the emitter; the C99 output takes the same form.
		 */
		if(n->t != nil && (n->t->type == TAGGREGATE || n->t->type == TUNION) &&
		   n->t->size > 0) {
			Node *tmp, *c;
			Type *st;

			st = n->t;
			tmp = cplxtemp(st);
			r->left = cxmk(OCOMMA, cxmk(OASGN, dupn(tmp), r->left, st), con(0), builtype[TINT]);
			r->right = cxmk(OCOMMA, cxmk(OASGN, dupn(tmp), r->right, st), con(0), builtype[TINT]);
			r->t = builtype[TINT];
			c = an(OCOND, l, r);
			c->t = builtype[TINT];
			*n = *cxmk(OCOMMA, c, dupn(tmp), st);
		}
		break;

	case OADD:
		if(n->t)			/* Adt already typed */
			return 0;
		/* fallthrough */

	case ODIV:
	case OSUB:
	case OMUL:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;

		if(iscomplex(l->t) || iscomplex(r->t))
			return cxarith(n);
		if(isi128(l->t) || isi128(r->t))
			return i128arith(n);
		return tmathop(n, 0, 0);

	case OMOD:
	case OXOR:
	case OLOR:
	case OLAND:
	case OLSH:
	case ORSH:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;

		if(isi128(l->t) || isi128(r->t))
			return i128arith(n);
		return tmathop(n, 1, 0);

	case OADDEQ:
	case OSUBEQ:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;

		if(chklval(l))
			return 1;

		if(constwrite(n, l->t))
			return 1;

		if(typeval(typeaddasgn, l->t, r->t)) {
			diag(n, "incompatible types: %T %s %T",
						l->t, treeop[(uchar)n->type]+1, r->t);
			return 1;
		}

		return tmathop(n, 0, 0);
		break;

	case OMULEQ:
	case ODIVEQ:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;

		if(chklval(l))
			return 1;

		if(constwrite(n, l->t))
			return 1;

		if(typeval(typeasgn, l->t, r->t)) {
			diag(n, "incompatible types: %T %s %T",
						l->t, treeop[(uchar)n->type]+1, r->t);
			return 1;
		}

		return tmathop(n, 0, 0);
		break;

	case ORSHEQ:
	case OLSHEQ:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;

		if(chklval(l))
			return 1;

		if(constwrite(n, l->t))
			return 1;

		v = 1<<l->t->type;
		v &= MINTEGRAL;
		if(v == 0) {
			diag(n, "bitwise shift of non-integral type");
			return 1;
		}
		v = 1<<r->t->type;
		v &= MINTEGRAL;
		if(v == 0) {
			diag(n, "shift count of non-integral type");
			return 1;
		}
		n->t = l->t;
		break;
	case OOREQ:
	case OANDEQ:
	case OXOREQ:
	case OMODEQ:
		if(typechk(l, 0) || typechk(r, 0))
			return 1;

		if(chklval(l))
			return 1;

		if(constwrite(n, l->t))
			return 1;

		if(typeval(typeasand, l->t, r->t)) {
			diag(n, "incompatible types: %T %s %T",
						l->t, treeop[(uchar)n->type]+1, r->t);
			return 1;
		}

		return tmathop(n, 1, 0);
		break;
	
	case ORECV:
		if(typechk(l, 0))
			return 1;

		t = l->t;
		if(t->type != TCHANNEL) {
			diag(n, "must receive on a channel: %T", t);
			return 1;
		}

		n->t = t->next;
		if(n->t->type == TXXX)
			typesut(n->t);

		if(tvariant(n))
			return 1;

		switch(n->t->type) {
		case TADT:
		case TUNION:
		case TAGGREGATE:
			l = an(OLIST, l, con(n->t->size));
			break;
		}
		n->right = l;
		n->left = rfun[n->t->type];
		break;

	case OCSND:
	case OCRCV:
		if(typechk(l, 0))
			return 1;

		if(l->t->type != TCHANNEL) {
			diag(n, "must ? a channel: %T", l->t);
			return 1;
		}
		n->t = builtype[TINT];
		if(n->type == OCSND)
			n->left = csndnode;
		else
			n->left = crcvnode;
		n->type = OCALL;
		n->right = l;
		break;

	case OVASGN:
		return tyvasgn(n);

	case OASGN:
		switch(l->type) {
		case OSEND:
			if(tysend(n))
				return 1;
			*n = *(n->left);
			return 0;
		case OILIST:
			return tupleasgn(n);	/* lhs is complex shape */
		}

		if(typechk(l, NOUNBOX) || chklval(l))
			return 1;

		/* ival marks an initializing store from localinit() */
		if(!n->ival && constwrite(n, l->t))
			return 1;
		if((v = atomicrmw(n)) != 0)
			return v < 0;

		/*
		 * Parenthesised commas are often mis-parsed as OILIST (term's
		 * heuristic runs before types exist). Un-guess only when the
		 * destination cannot be a real tuple/aggregate assignment:
		 * `p = (1, 2)` into an AGGR must keep the OILIST (seeded with
		 * the destination type, as ORET/OCONV already do). A scalar
		 * or pointer LHS still needs detuple() for the Lua comma-
		 * macro shape (`(checksize(...), newvector(...))`).
		 */
		if(r->type == OILIST && ((1<<l->t->type) & MCOMPLEX) != 0)
			r->t = l->t;
		else
			n->right = r = detuple(r);

		r->vlval = l;
		if(typechk(r, 0))
			return 1;

		if(isi128(l->t) != isi128(r->t)) {
			/* implicit conversion to / from __int128 */
			n->right = r = i128conv(r, l->t);
		}
		if(cxneedconv(l->t, r->t)) {
			/* implicit complex <-> real / complex precision conversion */
			r = an(OCONV, r, nil);
			r->t = l->t;
			n->right = r;
			if(cxconvert(r))
				return 1;
			r = n->right;
		}

		/* Aggregate-valued RHS lowering can revisit an already-lowered
		 * member lvalue through a shallow OIND node.  If that leaves the
		 * node carrying its aggregate's first-member type, its pointer
		 * operand still retains the authoritative pointee type.  Restore
		 * it only when that pointee is assignment-compatible with the
		 * aggregate RHS; an ordinary offset-zero scalar member therefore
		 * remains untouched. */
		if(((1<<r->t->type) & MCOMPLEX) != 0 && l->type == OIND &&
		   l->left != nil && l->left->t != nil && l->left->t->type == TIND &&
		   typeval(typeasgn, l->left->t->next, r->t) == 0)
			l->t = l->left->t->next;

		if(l->t->subst != nil) { /* deal with binding (no promotion??) */
			if(typeval(typeasgn, l->t, r->t)) {
				diag(n, "incompatible types: %T = %T", l->t, r->t);
				return 1;
			}
			r = an(OTCHKED, r, nil);
			if(typecmp(l->t, n->right->t, 5) == 0) {
				r = an(OCONV, r, nil);
				r->t = l->t;
			}
			r = an(OALLOC, r, nil);
			r->t = l->t->subst;
			n->right = r;
			l->t = polyshape;
			n->t = polyshape;
			return typechk(r, 0);
		}

		/*
		 * Special for nil
		 */
		if(isnil(r)) {
			if(l->t->type == TCHANNEL) {
				n->t = l->t;
				break;
			}
			if(l->t->type == TPOLY) {
				l->t = polyshape;
				l = an(OTCHKED, l, nil);
				l = an(ODOT, l, nil);
				l->sym = polyptr;
				n->left = l;
				if(typechk(l, 0))
					return 1;
				n->t = r->t;
				break;		
			}
		}

		/*
		 * `ptr = 0;` - real C's null-pointer-constant rule
		 * (isnullconst()'s own note) - checked as its own alternative
		 * to typeval()/promote() failing, same as isnil() just above
		 * for Alef's OWN `nil` keyword (a different literal shape
		 * entirely, already void*-typed by the time it reaches here).
		 */
		if(l->t->type == TIND && isnullconst(r)){
			n->right = an(OCONV, r, nil);
			n->right->t = l->t;
			n->t = l->t;
			break;
		}

		/*
		 * `bool delim = memchr(...);` - the SAME real pointer-to-
		 * `_Bool`/scalar truthiness conversion ORET's own identical
		 * fix (its own note has the full story - ISO C99 6.3.1.2)
		 * handles for a `return` statement, needed here too for a
		 * plain ASSIGNMENT/combined declare+init - vix/'s own real
		 * trigger, unmodified (sam.c's own `bool delim =
		 * (memchr)(until, c, len);`, `memchr()` a real `void*`-
		 * returning libc call). Same fix, same reasoning, this
		 * assignment's own `l->t`/`r` in place of ORET's `n->t`/`l`.
		 *
		 * `r->t != nil` guards a real crash found compiling vix/
		 * unmodified: a genuinely undefined callee (`sscanf()`
		 * before cshim/stdio.h declared it, ui-terminal.c's own
		 * `sscanf(s+1, "%2hhx...", ...)`) diags but does NOT
		 * `return 1` from ITS OWN typechk() - an ordinary "keep
		 * going, collect more diagnostics" case throughout this
		 * whole file - leaving `r->t` nil rather than aborting the
		 * whole assignment's own typecheck outright. Dereferencing
		 * `r->t->type` unconditionally right after crashed the
		 * compiler itself (SIGSEGV) instead of reporting the real,
		 * already-diagnosed error and moving on - this file's own
		 * "never generate silently wrong code" standard extends to
		 * "never crash on one either", the same defensive posture
		 * every other `->t` read after a fallible typechk() call in
		 * this file already takes.
		 */
		if(l->t != nil && r->t != nil &&
		   l->t->type != TIND && r->t->type == TIND &&
		   (cmode || l->t->isbool) &&
		   ((1<<l->t->type) & MINTEGRAL) != 0){
			r = an(ONEQ, r, con(0));
			if(typechk(r, 0))
				return 1;
			n->right = r;
		}

		/*
		 * C99 `_Bool` from a non-pointer scalar (ISO 6.3.1.2):
		 * `bool status = opts & (1<<8)` must store 1, not a truncated
		 * byte 0. Pointer→bool is handled just above; this covers the
		 * integral/float case Type.isbool distinguishes from plain
		 * TCHAR truncation.
		 *
		 * Do NOT re-enter typechk() on the wrapped RHS: it was already
		 * typed above, and a second pass (with vlval still pointing at
		 * the bool lvalue) corrupts later argument matching in large
		 * TUs (vix's own amalgamation: false "prototype mismatch" on
		 * strcmp/strstr and array→pointer params). Stamp ONEQ's type
		 * directly - same shape OEQ/ONEQ's own typechk would produce.
		 */
		if(l->t != nil && l->t->isbool && r->t != nil && !r->t->isbool &&
		   r->t->type != TIND &&
		   ((1<<r->t->type) & MSCALAR) != 0){
			r->vlval = nil;
			r = an(ONEQ, r, con(0));
			r->t = builtype[TINT];
			n->right = r;
		}

		/* Check legality */
		if(typeval(typeasgn, l->t, r->t) && promote(r, l)) {
			diag(n, "incompatible types: %T = %T", l->t, r->t);
			return 1;
		}

		if(cmode && discardsqual(l->t, r->t)) {
			diag(n, "assignment discards qualifiers from pointer target type");
			return 1;
		}

		switch(l->t->type) {
		case TPOLY:
			l->t = polyshape;
			r->t = polyshape;
			break;
		case TADT:
		case TAGGREGATE:
			if(vcmp(l->t->param, r->t->param))
				break;
			diag(n, "incompatible binding: %T = %T", l->t, r->t);
			return 1;
		default:
			/* Insert the cast */
			if(typecmp(l->t, r->t, 5) == 0) {
				n->right = an(OCONV, r, nil);
				n->right->t = l->t;
			}
		}
		n->t = l->t;
		break;

	case OSEND:
		diag(n, "send requires assignment");
		return 1;

	case OIND:
		if(typechk(l, 0))
			return 1;

		if(l->t->type != TIND) {
			diag(n, "illegal indirection through type %T", l->t);
			return 1;
		}
		n->t = l->t->next;
		n->islval = 1;
		break;

	case OADDR:
		/* `&a[n]` is a valid address (-fsanitize=bounds) */
		if(l->type == OIND && l->left != nil && l->left->ubmark == Ubsubscript)
			l->left->ubmark = Ubsubscriptaddr;
		if(typechk(l, NADDR))
			return 1;

		/*
		 * `&(T){...}`: a compound literal reaches here as OCOMMA(init,
		 * temp) - a non-lvalue expression; its address is the temporary's
		 * (a compound literal IS an lvalue in C). Hoisted:
		 * OCOMMA(init, &temp).
		 */
		if(l->type == OCOMMA && l->right != nil && l->right->type == ONAME) {
			Node *a;

			a = an(OADDR, l->right, nil);
			if(typechk(a, 0))
				return 1;
			n->type = OCOMMA;
			n->left = l->left;
			n->right = a;
			n->t = a->t;
			return 0;
		}

		/*
		 * C: `&array` is a pointer TO the array (`char (*)[100]`), same
		 * address as `array` decayed. Alef's own `&array` is the element
		 * pointer, kept for `.l` sources.
		 */
		/* `&(T[N]){...}`: typechk(l) already decayed the temporary, so the
		 * hoisted address is that decayed pointer, typed pointer-to-array. */
		if(cmode && l->type == OCOMMA && l->right != nil &&
		   l->right->type == OADDR && l->right->left != nil &&
		   l->right->left->t != nil && l->right->left->t->type == TARRAY) {
			n->type = OCOMMA;
			n->left = l->left;
			n->right = l->right;
			n->t = at(TIND, l->right->left->t);
			return 0;
		}

		if(cmode && l->t->type == TARRAY) {
			if(chklval(l))
				return 1;
			n->t = at(TIND, l->t);
			break;
		}

		if(l->t->type == TARRAY || l->t->type == TFUNC) {
			warn(n, "& of array/function ignored");
			tyaddr(l);
			*n = *l;
			return 0;
		}

		if(chklval(l))
			return 1;

		if(l->type == OREGISTER)
			diag(n, "cannot take address of private");

		n->t = at(TIND, l->t);
		break;

	case ODOT:
		if(tydot(n))
			return 1;
		break;

	case OBITF:
		return 0;		/* already typed by tydot() */

	case OCAST:
		if(typechk(l, 0))
			return 1;

		if(n->t->size != l->t->size) {
			diag(n, "cast must be same size: [%T]%T", n->t, l->t);
			return 1;
		}
		break;

	case OCONV:
		/*
		 * `(void)(a, b)` - real C's everyday disabled-assertion-macro
		 * shape (llex.c's own real trigger, unmodified Lua 5.4:
		 * `cast_void(save_and_next(ls))` expanding to `(void)((save
		 * (ls,ls->current), next(ls)))` - itself inside a larger
		 * comma-condition, this session's own forexprlist fix). Term's
		 * own `'(' telist ')'` rule (parl.y) ALREADY disambiguates a
		 * parenthesized comma-list from a real Alef tuple literal by
		 * checking whether its first element is void-typed - but that
		 * check runs at PARSE time, before typechk() has ever run, so
		 * it only actually catches a first element whose type is known
		 * SYNTACTICALLY right there (a literal, another cast) - never
		 * a plain function call (`save(ls, ls->current)`, genuinely
		 * `void`-returning here, but that's only knowable once its own
		 * declaration has been typechecked, which parse time hasn't
		 * done yet). Term's own heuristic misses this and guesses
		 * "real Alef tuple" (OILIST) instead - which then reaches
		 * HERE, wrapped in a cast to `void` (`n->t`), the one context
		 * that PROVES it can't have been a genuine tuple after all
		 * (nothing sensibly casts a real Alef tuple's value away - if
		 * it were one, the compound-literal seeding just below would
		 * be correct instead: exactly `ivardecl`'s own established
		 * "seed the target type first" pattern, just for a real target
		 * type, not `void`). Un-does the wrong guess: retags the
		 * OILIST's own OLIST chain to OCOMMA in place - the SAME
		 * retagging term's own rule already does for the case it DOES
		 * catch at parse time - then typechecks the result as a plain
		 * comma expression instead of a compound literal.
		 */
		if(l->type == OILIST && n->t->type == TVOID) {
			Node *p;

			for(p = l->left; p->type == OLIST; p = p->left)
				p->type = OCOMMA;
			n->left = l->left;
			l = n->left;
		}else if(l->type == OILIST) {
			t = n->t;
			*n = *l;
			n->t = t;
			return typechk(n, 0);
		}
		if(typechk(l, 0))
			return 1;

		/*
		 * `(_Bool)x` / `(bool)x` - ISO 6.3.1.2 truthiness. Stamp
		 * ONEQ's type; do not re-typechk (OASGN isbool note).
		 */
		if(n->t != nil && n->t->isbool && l->t != nil && !l->t->isbool &&
		   ((1<<l->t->type) & MSCALAR) != 0){
			l = an(ONEQ, l, con(0));
			l->t = builtype[TINT];
			n->left = l;
		}

		if((iscomplex(n->t) || iscomplex(l->t)) && n->t->type != TVOID)
			return cxconvert(n);
		if(isi128(n->t) || isi128(l->t)) {
			*n = *i128conv(l, n->t);
			return 0;
		}

		v = convtab[n->t->type] & (1<<l->t->type);
		/* C: a pointer converts to any integer type, `(u16)ptr` as much
		 * as `(long)ptr` */
		if(v == 0 && cmode && l->t->type == TIND && ((1<<n->t->type) & MINTEGRAL) != 0)
			v = 1;
		if(v == 0) {
			diag(n, "illegal convert (%T)%T", n->t, l->t);
			return 1;
		}
		if(convisnop(n->t, l->t)) {
			l->t = n->t;
			*n = *l;
		}
		break;

	case ORET:
		t = curfunc->t->next;	/* return type */

		if(l == nil) {
			if(t->type != TVOID) {
				diag(n, "return should be %P", curfunc);
				return 1; 
			}
			n->t = builtype[TVOID];
			break;
		}

		if(t->type == TVOID) {
			/* C (GNU): `return f();` in a void function, f void too:
			 * call f, then return */
			if(cmode && typechk(l, 0) == 0 && l->t != nil && l->t->type == TVOID) {
				Node *ret;

				ret = an(ORET, nil, nil);
				ret->t = builtype[TVOID];
				ret->srcline = n->srcline;
				n->type = OLIST;
				n->right = ret;
				n->t = builtype[TVOID];
				break;
			}
			diag(n, "return should be %P", curfunc);
			return 1;
		}

		if(l->type == OILIST)
			l->t = t;

		if(typechk(l, 0))
			return 1;

		n->t = t;

		if(cxneedconv(t, l->t)) {
			n->left = an(OCONV, l, nil);
			n->left->t = t;
			if(cxconvert(n->left))
				return 1;
			break;
		}
		if(isi128(t) != isi128(l->t)) {
			n->left = i128conv(l, t);
			break;
		}

		/*
		 * `return 0;` from a function declared to return a POINTER -
		 * real C's null-pointer-constant rule (isnullconst()'s own
		 * note - lgc.c's own real `default: lua_assert(0); return 0;`
		 * inside `getgclist()`, declared `GCObject **`). Checked as
		 * its own alternative to typeval()/promote() failing, same as
		 * isnil() already is just below for Alef's OWN `nil` keyword
		 * (a different literal shape entirely) - not folded into
		 * isnil() itself, which stays exactly as narrow as its own
		 * existing TCHANNEL/TPOLY-nil-comparison callers need.
		 */
		if(n->t->type == TIND && isnullconst(l)){
			n->left = an(OCONV, l, nil);
			n->left->t = n->t;
			break;
		}

		/*
		 * `return c;` from a function declared to return `bool` (a
		 * plain BYTE, stdbool.h's own note - lex.c already maps it
		 * there), `c` itself a POINTER - real C's own implicit
		 * pointer-to-`_Bool`/scalar truthiness conversion (ISO C99
		 * 6.3.1.2: any scalar converts to `_Bool` via "compare
		 * unequal to 0", not a raw bit-truncating copy - the ONLY
		 * shape that would silently produce, this port's own
		 * `promote()` never having been taught this specific
		 * conversion at all). vix/'s own real, pervasive trigger,
		 * unmodified (sam.c's own `static bool sam_insert(...) {
		 * SamChange *c = ...; ...; return c; }`/`sam_delete()`'s
		 * identical `return sam_change_new(...);`, both a real
		 * pointer returned directly as this function's own success/
		 * failure result). Synthesizes the REAL comparison (`c !=
		 * 0`) in place of the bare pointer - `ONEQ`'s own codegen
		 * (already correct and exercised everywhere else a pointer
		 * gets compared against a literal 0/nil) does the actual
		 * work; typechk() on the freshly-built node gives it a real
		 * `->t` of its own (an ordinary int-family result, already a
		 * ordinary, ALREADY-supported numeric conversion down to
		 * `n->t` itself, unlike the pointer this replaces) before
		 * falling through to the exact same `typeval()`/`promote()`
		 * check every other return value still goes through just
		 * below.
		 */
		/*
		 * `l->t != nil` - the same real crash-on-diagnostic guard
		 * OASGN's own identical fix (above, its own note has the
		 * full story) needed: a non-fatal typechk() diagnostic (an
		 * undefined callee, not `return 1`) can leave `l->t` nil
		 * without aborting this whole return statement's own
		 * typecheck.
		 */
		if(l->t != nil && l->t->type == TIND && (cmode || n->t->isbool) &&
		   ((1<<n->t->type) & MINTEGRAL) != 0){
			l = an(ONEQ, l, con(0));
			if(typechk(l, 0))
				return 1;
			n->left = l;
		}

		/*
		 * `_Bool` return of a non-pointer scalar - same ISO 6.3.1.2
		 * rule as OASGN's isbool block (no re-typechk; see that note).
		 */
		if(n->t != nil && n->t->isbool && l->t != nil && !l->t->isbool &&
		   l->t->type != TIND &&
		   ((1<<l->t->type) & MSCALAR) != 0){
			l = an(ONEQ, l, con(0));
			l->t = builtype[TINT];
			n->left = l;
		}

		if(typeval(typeasgn, n->t, l->t) && promote(l, n)) {
			diag(n, "incompatible types: %P returns %T", curfunc, l->t);
			return 1;
		}

		if(n->t->type == TPOLY) {
			n->t = polyshape;
			n->left->t = polyshape;
			break;
		}

		/* Insert the cast */
		if(typecmp(n->t, l->t, 5) == 0) {
			n->left = an(OCONV, l, nil);
			n->left->t = n->t;
		}
		break;

	case OSELECT:
		newalt();
		if(typechk(l, 0)) {
			altrec = altrec->prev;
			return 1;
		}
		tyalt(n);
		return chkaltcases(l);
	}

	if(n->t->type == TXXX)
		typesut(n->t);
	if(n->t->subst != nil)
		typepoly(n, evalfor);

	if(evalfor & NADDR)
		return 0;
	return tyaddr(n);
}

/*
 * Every case of an alt communicates (reference manual 6.4: "must
 * contain either a send or receive operation"): a receive, a receive
 * assigned (`case v = <-c:`, or a tuple of lvalues), or a send (the
 * type checker has made it a call to ALEF_snd*). A default has no
 * meaning there either. Both used to reach the back ends, which
 * crashed on the one and dropped the other.
 */
static int
isaltcomm(Node *c)
{
	while(c != nil && c->type == OTCHKED)
		c = c->left;
	if(c == nil)
		return 0;
	if(c->type == OASGN)
		c = c->right;
	while(c != nil && (c->type == OTCHKED || c->type == OCONV))
		c = c->left;
	if(c == nil)
		return 0;
	if(c->type == ORECV)
		return 1;
	return c->type == OCALL && c->left != nil && c->left->type == ONAME &&
		c->left->sym != nil && strncmp(c->left->sym->name, "ALEF_snd", 8) == 0;
}

int
chkaltcases(Node *n)
{
	if(n == nil)
		return 0;
	switch(n->type) {
	case OLIST:
		return chkaltcases(n->left) | chkaltcases(n->right);
	case OCASE:
		if(!isaltcomm(n->left)) {
			diag(n, "alt case must send or receive on a channel");
			return 1;
		}
		return 0;
	case ODEFAULT:
		diag(n, "alt has no default case");
		return 1;
	}
	return 0;
}

int
tyassert(Node *n)
{
	Node *s1, *s2;
	static Node *c;

	if(chks == 0) {
		n->type = OLIST;
		n->left = nil;
		n->right = nil;
		return 0;
	}

	n->left = an(ONOT, n->left, nil);
	n->type = OIF;
	s1 = strnarrow(mkstring("%L%s()", n->srcline, curfunc->sym->name));
	s2 = n->right;
	if(s2 == nil) {
		if(c == nil)
			c = strnarrow(mkstring("check"));
		s2 = dupn(c);
	}
	n->right = an(OCALL, checknode, an(OLIST, s1, s2));

	return typechk(n, 0);
}

/*
 * genericsel(): C11 _Generic. `list` is a chain of OLIST nodes,
 * ->left the association's expression, ->t its type (nil for
 * `default`), ->right the next association. Qualifiers are not part
 * of type identity in this compiler, so `const T *` and `T *` are the
 * same association type. Returns the selected expression.
 */
/*
 * Qualifier-aware type compatibility for _Generic: the structural
 * typecmp() plus equal qualifiers on every level of a pointer/array
 * chain. `top` says whether the outermost qualifiers take part; the
 * controlling expression is lvalue-converted, so its own are dropped
 * and an association naming `const int` never matches an `int`.
 */
static int
qualsame(Type *a, Type *b, int top)
{
	for(; a != nil && b != nil; a = a->next, b = b->next, top = 1) {
		if(top && (a->qual & Qmask) != (b->qual & Qmask))
			return 0;
		if(a->type != TIND && a->type != TARRAY)
			break;
		if(b->type != TIND && b->type != TARRAY)
			break;
	}
	return 1;
}

static int
genericcompat(Type *a, Type *b, int topq)
{
	return typecmp(a, b, 5) && qualsame(a, b, topq);
}

Node*
genericsel(Node *ctl, Node *list)
{
	Node *a, *b, *def;

	typechk(ctl, 0);
	def = nil;
	for(a = list; a; a = a->right) {
		if(a->t == nil) {
			if(def != nil)
				diag(ctl, "more than one default association in _Generic");
			def = a->left;
			continue;
		}
		for(b = list; b != a; b = b->right)
			if(b->t != nil && genericcompat(a->t, b->t, 1))
				diag(ctl, "_Generic has two associations with compatible types");
	}
	for(a = list; a; a = a->right) {
		if(a->t == nil)
			continue;
		if(ctl->t != nil && genericcompat(ctl->t, a->t, 0))
			return a->left;
	}
	if(def == nil) {
		diag(ctl, "no _Generic association matches the controlling expression");
		return ctl;
	}
	return def;
}

/* `_Static_assert(cond, msg)`: cond must be an integer constant expression. */
void
staticassert(Node *cond, String *msg)
{
	typechk(cond, 0);
	if(cond->t == nil)
		return;
	rewrite(cond);
	if(cond->type != OCONST) {
		diag(cond, "_Static_assert expression is not constant");
		return;
	}
	if(cond->ival == 0)
		diag(cond, "static assertion failed%s%s", msg != nil ? ": " : "",
			msg != nil ? msg->string : "");
}

/*
 * offsetofnode(): `__builtin_offsetof(T, designator)` as the classic
 * constant `(size_t)&((T*)0)->designator`. `chain` is the designator
 * with a nil innermost base, which is filled in here.
 */
Node*
offsetofnode(Type *t, Node *chain)
{
	Node *n, *base, *z;

	z = an(OCONST, nil, nil);
	z->t = at(TIND, at(TVOID, 0));
	z->ival = 0;
	base = an(OCONV, z, nil);
	base->t = at(TIND, t);
	base = an(OIND, base, nil);

	n = chain;
	for(;;) {
		if(n->type == OIND) {		/* OIND(OADD(inner, index)) */
			if(n->left->left == nil) {
				n->left->left = base;
				break;
			}
			n = n->left->left;
		} else {
			if(n->left == nil) {
				n->left = base;
				break;
			}
			n = n->left;
		}
	}
	n = an(OADDR, chain, nil);
	n = an(OCONV, n, nil);
	n->t = builtype[TLUINT];
	return n;
}
