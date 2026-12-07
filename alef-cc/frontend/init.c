/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/init.c: type-
 * checking and (partially, see below) code generation for
 * initializers - both the "lay down static data" form for globals
 * (sinit/doinit) and the "just an assignment" form used for locals
 * (tasgninit).
 *
 * Port notes:
 *  - sinit() and part of doinit() (the TLINT/TFLOAT/.../TIND cases'
 *    `ai()`/`mkdata()`/`mkaddr()`/`ilink()` calls) directly built
 *    Inst records to lay a constant's bytes into the object file at
 *    a given offset - the native backends' own static-data emission,
 *    tied to the Inst type this port dropped (see the note in
 *    parl.h). The type-checking these two functions also do (is this
 *    initializer legal for this type, recursing through arrays/
 *    aggregates) is real, needed frontend logic independent of that
 *    emission, so it's kept; the emission itself is left as an
 *    explicit TODO for Phase 2 (whose C99 backend will emit an
 *    equivalent C initializer instead of raw bytes at a byte
 *    offset - a different enough shape that porting the *old*
 *    emission code first would just be thrown away).
 *  - tasgninit() (the "assignment style" initializer used for
 *    locals, e.g. `int x = f();`) needed no changes at all: it never
 *    touches Inst, it just validates and rewrites the tree into a
 *    plain OCONV/assignment for the (not yet ported) codegen to
 *    handle like any other assignment.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "parl.h"
#include "y.tab.h"
#define Extern extern
#include "globl.h"

static int
sinit(Node *v, Type *t, Node *i, int off)
{
	Node *n;
	int z;
	String *s, **l;

	if(i->type != OADDR)
		return 0;

	n = i->left;
	if(n->type != ONAME)
		return 0;
	if(n->t->type != TARRAY)
		return 0;

	z = n->t->next->type;
	if(z != TCHAR && z != TSUINT)
		return 0;

	
	if(t->next->type != z)
		diag(n, "incompatible constant string initialisation %T = %T", t, i->t);

	l = &strdat;
	for(s = *l; s; s = s->next) {
		if(n->sym == s->n.sym) {
			*l = s->next;
			break;	
		}
		l = &s->next;
	}
	if(s == 0) {
		diag(n, "array initialisation must be constant");
		return 1;
	}

	if(t->size == 0)
		t->size = s->len;
	else
	if(t->size < s->len)
		diag(n, "array too small for string constant, need %d bytes", s->len);

	/*
	 * TODO(Phase 2): emit s->string[0..s->len) as v's initializer at
	 * byte offset `off` (was a per-byte Inst/ADATA emission here -
	 * see the port note at the top of this file). The validation
	 * above (constant string, fits in t, ...) is already complete;
	 * only the actual data emission is deferred.
	 */
	USED(v); USED(off);

	return 1;
}

static int
sametag(Type *t, char *name)
{
	if(t->tag == ZeroS)
		return 0;

	if(strcmp(t->tag->name, name) == 0)
		return 1;
	return 0;
}

void
doinit(Node *v, Type *t, Node *i, int off)
{
	char *n;
	Type *comt;
	Node **ilist, *in;
	int ind, l, cnt, dim, sz;

	n = v->sym->name;

	if(opt('i')) {
		print("DOINIT %N T %T\n", v, t);
		ptree(i, 0);
	}

	switch(t->type) {
	case TLINT:
	case TLUINT:
	case TCLONG:
	case TCULONG:
	case TINT:
	case TUINT:
	case TSINT:
	case TSUINT:
	case TCHAR:
	case TFLOAT:
	case TSFLOAT:
	case TLFLOAT:
		if(i->t == nil) {
			if(i->sym)
				diag(i, "undefined symbol %s initialising %s", i->sym->name, n);
			else
				diag(i, "undefined symbol initialising %s type %T", n, t);
			return;
		}

		if(i->type == OINDEX) {
			diag(v, "array index specifier not in array");
			return;
		}

		if(i->type != OCONST) {
			diag(v, "%s initialisation must be constant", n);
			return;
		}

		if(typeval(typeasgn, t, i->t)) {
			diag(v, "illegal initialiser type: %s '%T'", n, i->t);
			return;
		}
		goto emit;
	
	case TIND:
		if(i->t == nil) {
			diag(i, "undefined symbol in initialisation %s", n);
			return;
		}

		switch(i->t->type) {
		default:
			diag(v, "illegal initialiser type: %s '%T'", n, i->t);
			return;

		case TIND:
			if(typeval(typeasgn, t, i->t)) {
				diag(v, "illegal initialiser type: %s '%T'", n, i->t);
				return;
			}
			comt = i->t->next;
			if(comt == nil || comt->type != TFUNC)
				break;
			if(protocmp(comt->proto, t->next->proto) == 0)
				break;

			diag(v, "prototype mismatch: %P = %P",comt->proto, t->next->proto);
			break;
		case TFUNC:
		case TARRAY:
			i = an(OADDR, i, nil);
			break;
		}
	emit:
		/*
		 * TODO(Phase 2): emit i's constant value as v's initializer,
		 * t->size bytes at byte offset `off` (was a single Inst/
		 * ADATA emission here - see the port note at the top of this
		 * file). The validation above is already complete for both
		 * the arithmetic-constant and TIND cases that reach this
		 * label; only the actual data emission is deferred.
		 */
		break;

	case TARRAY:
		if(sinit(v, t, i, off))
			break;

		if(i->type != OILIST) {
			diag(v, "%s[] initialiser requires '{ }' element list", n);
			return;
		}

		veccnt = 0;
		listcount(i->left, 0);
		ilist = malloc(sizeof(Node*)*veccnt);
		veccnt = 0;
		listcount(i->left, ilist);
		cnt = veccnt;

		sz = t->next->size;
		ind = 0;
		dim = 0;
		for(l = 0; l < cnt; l++) {
			if(ind > dim)
				dim = ind;
			in = ilist[l];

			if(in->type != OINDEX) {
				doinit(v, t->next, in, off+ind);
				ind += sz;
				continue;
			}

			if(in->left->type != OCONST) {
				diag(v, "array index must have constant expression");
				return;
			}

			ind = in->left->ival*sz;	
			doinit(v, t->next, in->right, off+ind);
			ind += sz;
		}	
		if(ind > dim)
			dim = ind;
		if(t->size == 0)
			t->size = dim;
		if(dim > t->size)
			diag(v, "%s too many initialisers", n);
		if(t->size == 0)
			diag(v, "%s[] cannot have zero elements", n);
		break;

	case TUNION:
		diag(v, "cannot initialise union");
		return;

	case TADT:
	case TAGGREGATE:
		if(i->type == OINDEX) {
			diag(v, "array index specifier not in array");
			return;
		}

		if(i->type != OILIST) {
			diag(v, "initialiser requires '{ }' member list");
			return;
		}

		veccnt = 0;
		listcount(i->left, 0);
		ilist = malloc(sizeof(Node*)*veccnt);
		veccnt = 0;
		listcount(i->left, ilist);

		cnt = veccnt;
		comt = t->next;
		for(l = 0; l < cnt; l++) {
			if(comt == nil) {
				diag(v, "%s too many members for '%T'", n, t);
				return;
			}
			in = ilist[l];
			if(in->type == OINDEX) {
				comt = t->next;
				while(comt) {
					if(sametag(comt, in->sym->name))
						break;
					comt = comt->member;
				}
				if(comt == nil) {
					diag(in, "%s not member of %T", in->sym->name, t);
					return;
				}
				in = in->left;
			}
			doinit(v, comt, in, off+comt->offset);
			for(;;) {
				comt = comt->member;
				if(comt == nil)
					break;
				/* Skip adt prototypes */
				if(comt->type != TFUNC)
					break;
			}
		}
		break;

	default:
		diag(v, "cannot initialise %s to type '%T'", n, v->t);
	}
}

int
tasgninit(Type *t, Node *i, int off)
{
	Type *comt;
	Node **ilist, *in, *n;
	int ind, l, cnt, dim, sz, nilok;

	if(opt('i')) {
		print("TASGNINIT %N T %T\n", i, t);
		ptree(i, 0);
	}

	nilok = 0;
	switch(t->type) {
	case TCHANNEL:
		nilok = 1;
		/* fallthrough */
	case TIND:
	case TLINT:
	case TLUINT:
	case TCLONG:
	case TCULONG:
	case TINT:
	case TUINT:
	case TSINT:
	case TSUINT:
	case TCHAR:
	case TFLOAT:
	case TSFLOAT:
	case TLFLOAT:
	assign:
		if(i->type == OINDEX) {
			diag(i, "array index specifier not in array");
			return 1;
		}
		if(typechk(i, 0))
			return 1;

		if(nilok && isnil(i))
			break;

		/*
		 * `GCObject *x = 0;` (or a `{...}`-list element at TIND, the
		 * same shared `assign:` block a nested pointer member's own
		 * initializer reaches) - real C's null-pointer-constant rule
		 * (type.c's own isnullconst() note - checked as its own
		 * alternative to typeval() failing, same as isnil() just
		 * above for Alef's OWN `nil` keyword). Reuses the exact same
		 * cast-insertion this function's own tail already does for
		 * any other type mismatch it accepts.
		 */
		if(t->type == TIND && isnullconst(i)){
			n = an(0, nil, nil);
			*n = *i;
			i->type = OCONV;
			i->t = t;
			i->left = n;
			i->right = nil;
			break;
		}

		if(typeval(typeasgn, t, i->t)) {
			diag(i, "illegal initialiser type: '%T' = '%T'", t, i->t);
			return 1;
		}

		/* Insert the cast */
		if(typecmp(t, i->t, 5) == 0) {
			n = an(0, nil, nil);
			*n = *i;
			i->type = OCONV;
			i->t = t;
			i->left = n;
			i->right = nil;
		}
		break;
	

	case TARRAY:
		if(i->type != OILIST) {
			diag(i, "[] initialiser requires '{ }' element list");
			return 1;
		}

		veccnt = 0;
		listcount(i->left, 0);
		ilist = malloc(sizeof(Node*)*veccnt);
		veccnt = 0;
		listcount(i->left, ilist);
		cnt = veccnt;

		if(t->size == 0) {
			diag(i, "attempt to initialise unsized array");
			return 1;
		}

		sz = t->next->size;
		ind = 0;
		dim = 0;
		for(l = 0; l < cnt; l++) {
			if(ind > dim)
				dim = ind;
			in = ilist[l];

			if(in->type != OINDEX) {
				if(tasgninit(t->next, in, off+ind))
					return 1;
				ind += sz;
				continue;
			}

			if(in->left->type != OCONST) {
				diag(i, "array index must have constant expression");
				return 1;
			}

			ind = in->left->ival*sz;
			if(tasgninit(t->next, in->right, off+ind))
				return 1;
			ind += sz;
		}	
		if(ind > dim)
			dim = ind;
		if(dim > t->size) {
			diag(i, "too many initialisers");
			return 1;
		}
		if(t->size == 0) {
			diag(i, "array cannot have zero elements");
			return 1;
		}
		break;

	case TADT:
	case TUNION:
	case TAGGREGATE:
		if(i->type == OINDEX) {
			diag(i, "array index specifier not in array");
			return 1;
		}

		if(i->type != OILIST)
			goto assign;

		/* A nested `{...}` in a tuple (`o = (1, {2, 3})`) arrives with
		 * the parser's member-less placeholder type: it is a t. */
		if(i->t == nil || i->t->next == nil)
			i->t = t;

		veccnt = 0;
		listcount(i->left, 0);
		ilist = malloc(sizeof(Node*)*veccnt);
		veccnt = 0;
		listcount(i->left, ilist);

		cnt = veccnt;
		comt = t->next;
		for(l = 0; l < cnt; l++) {
			if(comt == nil) {
				diag(i, "too many initialisers for '%T'", t);
				return 1;
			}

			if(tasgninit(comt, ilist[l], off+comt->offset))
				return 1;

			for(;;) {
				comt = comt->member;
				if(comt == nil)
					break;
				/* Skip adt prototypes */
				if(comt->type != TFUNC)
					break;
			}
		}
		if(comt != nil)
			diag(i, "incomplete tuple/aggregate assignment");
		break;

	default:
		diag(i, "cannot initialise type '%T'", i->t);
		return 1;
	}
	return 0;
}

/*
 * Checks a global's initializer in Alef mode. doinit() above also
 * checks, but it unlinks string constants from strdat and wants every
 * scalar folded to OCONST, which the C emitter does not need; this
 * walk only diagnoses, leaving the tree to cemit's C initializer.
 */
static int
constinit(Node *i)
{
	if(i == ZeroN)
		return 1;

	switch(i->type) {
	case OCALL:
		return 0;
	case ONAME:
		if(i->t == nil)
			return 1;
		return i->t->type == TARRAY || i->t->type == TFUNC;
	case OADDR:
	case OCONST:
		return 1;
	default:
		return constinit(i->left) && constinit(i->right);
	}
}

static Node*
untchk(Node *i)
{
	while(i != ZeroN && i->type == OTCHKED)
		i = i->left;
	return i;
}

static void
chkinit(Node *v, Type *t, Node *i)
{
	Node **ilist, *in;
	Type *comt;
	int l, cnt, ind, dim;
	char *n;

	i = untchk(i);
	if(i == ZeroN || t == nil)
		return;
	n = v->sym->name;

	switch(t->type) {
	case TARRAY:
		if(i->type != OILIST) {
			if(t->next != nil && (t->next->type == TCHAR || t->next->type == TSUINT))
				return;
			diag(v, "%s[] initialiser requires '{ }' element list", n);
			return;
		}
		veccnt = 0;
		listcount(i->left, 0);
		ilist = malloc(sizeof(Node*)*veccnt);
		veccnt = 0;
		listcount(i->left, ilist);
		cnt = veccnt;
		ind = 0;
		dim = 0;
		for(l = 0; l < cnt; l++) {
			in = untchk(ilist[l]);
			if(in->type == OINDEX && in->right != ZeroN) {
				if(in->left->type != OCONST) {
					diag(v, "array index must have constant expression");
					break;
				}
				ind = in->left->ival;
				in = in->right;
			}
			chkinit(v, t->next, in);
			ind++;
			if(ind > dim)
				dim = ind;
		}
		free(ilist);
		if(t->size > 0 && t->next != nil && t->next->size > 0 &&
		   dim > t->size/t->next->size)
			diag(v, "%s too many initialisers", n);
		return;

	case TAGGREGATE:
	case TADT:
		if(i->type != OILIST)
			return;
		veccnt = 0;
		listcount(i->left, 0);
		ilist = malloc(sizeof(Node*)*veccnt);
		veccnt = 0;
		listcount(i->left, ilist);
		cnt = veccnt;
		comt = t->next;
		while(comt != nil && comt->type == TFUNC)
			comt = comt->member;
		for(l = 0; l < cnt; l++) {
			in = untchk(ilist[l]);
			if(in->type == OINDEX && in->sym != ZeroS && in->right == ZeroN) {
				for(comt = t->next; comt != nil; comt = comt->member)
					if(comt->tag != ZeroS && strcmp(comt->tag->name, in->sym->name) == 0)
						break;
				if(comt == nil) {
					diag(in, "%s not member of %T", in->sym->name, t);
					break;
				}
				in = in->left;
			}
			if(comt == nil) {
				diag(v, "%s too many members for '%T'", n, t);
				break;
			}
			chkinit(v, comt, in);
			do
				comt = comt->member;
			while(comt != nil && comt->type == TFUNC);
		}
		free(ilist);
		return;

	case TUNION:
		return;

	default:
		if(i->type == OILIST) {
			veccnt = 0;
			listcount(i->left, 0);
			if(veccnt != 1) {
				diag(v, "%s: scalar initialiser needs one value", n);
				return;
			}
			ilist = malloc(sizeof(Node*));
			veccnt = 0;
			listcount(i->left, ilist);
			in = untchk(ilist[0]);
			free(ilist);
			if(in->type == OINDEX) {
				diag(v, "array index specifier not in array");
				return;
			}
			i = in;
		}
		if(!constinit(i))
			diag(v, "%s initialisation must be constant", n);
	}
}

/*
 * C: the value of a pointer object read in a static initializer
 * (`extern const u8 *p; const u8 *t[] = { p };`) is not a constant, as
 * gcc says; its address (`&p`, an array, a function) is.
 */
static Node*
cnonconst(Node *i)
{
	Node *r;

	if(i == ZeroN)
		return ZeroN;
	switch(i->type) {
	case OADDR:
	case OCONST:
		return ZeroN;
	case OCALL:
		return i;
	case ONAME:
		return i->t != nil && i->t->type == TIND && i->sym != nil ? i : ZeroN;
	default:
		if((r = cnonconst(i->left)) != ZeroN)
			return r;
		return cnonconst(i->right);
	}
}

void
globinit(Node *n)
{
	Node *bad;

	if(n == ZeroN)
		return;
	if(cmode) {
		if(n->type == OLIST) {
			globinit(n->left);
			globinit(n->right);
		}else if(n->type == ONAME && n->init != ZeroN && (bad = cnonconst(n->init)) != ZeroN)
			diag(n, "initializer element is not constant%s%s",
				bad->type == ONAME ? ": " : "", bad->type == ONAME ? bad->sym->name : "");
		return;
	}

	switch(n->type) {
	case OLIST:
		globinit(n->left);
		globinit(n->right);
		break;
	case ONAME:
		if(n->init != ZeroN && n->t != nil && n->t->type != TFUNC)
			chkinit(n, n->t, n->init);
		break;
	}
}
