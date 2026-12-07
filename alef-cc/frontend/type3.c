/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/type3.c: aggregate/
 * ADT/union type-building (buildtype/agmember/agunion/...),
 * assignment/parameter/promotion checks (typechk-adjacent: tyassert,
 * tycast, ...), and typesig() (the type-signature hash used
 * throughout pack.c/init.c for ALEFpack_XXXXXXXX-style symbol
 * names). No backend-specific code (confirmed by grep, same as
 * type.c/type2.c).
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "parl.h"
#include "y.tab.h"
#define Extern extern
#include "globl.h"

static Type **agtail;
static Type *sptr;
static Type *tu;

/*
 * Return the number of elements required by a C99 array initializer.
 *
 * Counting leaves is insufficient for an unsized array containing
 * designators: `int a[] = {[7] = 1};` has eight elements, not one.  Apart
 * from making sizeof wrong, the native backend used that undersized Type
 * when reserving global storage, so the following global could be placed
 * in the live tail of the array.  Keep the C99 "next element" cursor while
 * walking the top-level OLIST spine; an OINDEX resets that cursor to its
 * designated index and ordinary entries continue from there.
 */
static void
arrayinitextent(Node *n, long *next, long *extent)
{
	Node *idx, *p, **work;
	long atidx;
	int nw, cap;

	if(n == nil)
		return;
	/* Large generated initializers form a left-deep OLIST.  Use an explicit
	 * DFS stack so inferring an unsized array's extent cannot overflow the
	 * process stack.  Pushing right before left preserves source order,
	 * which matters after an array designator changes the next index. */
	cap = 64;
	nw = 0;
	work = malloc(cap * sizeof(Node*));
	work[nw++] = n;
	while(nw > 0){
		p = work[--nw];
		if(p == nil)
			continue;
		if(p->type == OLIST){
			if(nw + 2 > cap){
				cap *= 2;
				work = realloc(work, cap * sizeof(Node*));
			}
			work[nw++] = p->right;
			work[nw++] = p->left;
			continue;
		}
		atidx = *next;
		if(p->type == OINDEX){
			idx = p->left;
			if(idx->type == OCONV)
				idx = idx->left;
			if(idx->type == OCONST)
				atidx = idx->ival;
		}
		*next = atidx + 1;
		if(*next > *extent)
			*extent = *next;
	}
	free(work);
}

static void
applyarray(Node *n, Type *t, int isparam)
{
	int sz;
	char *s;
	Node *f, *l;

	s = n->sym->name;

	for(f = n->left; f; f = f->right) {
		sz = 0;
		if(f->left) {
			l = f->left;
			if(cmode && isparam && (l->t == nil || l->type != OCONST)) {
				/*
				 * `T a[n]` as a parameter (regexec's
				 * `regmatch_t pmatch[nmatch]`): the dimension
				 * is a run-time expression that may name an
				 * earlier parameter; the parameter decays to a
				 * pointer, so the size is dropped.
				 */
				sz = 0;
			} else if(l->t == nil || ((1<<l->t->type)&MINTEGRAL) == 0) {
				diag(n, "%s array size not integral type", s);
				break;
			} else if(l->type != OCONST) {
				/*
				 * C99 VLA: `T a[n];` with runtime `n` (musl's
				 * vfprintf fmt_fp `uint32_t big[bufsize]`).
				 * Keep the size expression on the array Type
				 * (`dcltree`); backend allocates via alloca.
				 * Parameters still need a constant (or empty)
				 * size - they decay to pointers.
				 */
				if(cmode && !isparam && !inaggrbody()) {
					typechk(l, 0);
					rewrite(l);
				}
				if(l->type != OCONST) {
					if(!(cmode && !isparam && !inaggrbody())) {
						diag(n, "%s[] must have constant size", s);
						break;
					}
					sz = -1;	/* VLA sentinel; real size in dcltree */
				} else
					sz = l->ival;
			} else
				sz = l->ival;
		}
		/*
		 * `T name[] = {...};` (empty brackets, real element count only
		 * ever knowable from the initializer's own top-level element
		 * list) - lauxlib.c's own real trigger, unmodified Lua 5.4:
		 * `static const luaL_Reg boxmt[] = {{"__gc",boxgc}, ...};`,
		 * later used as `sizeof(boxmt)` (`luaL_newlibtable`'s own
		 * macro expansion) - a genuinely separate gap from the
		 * parameter one just below: `ivardecl`'s own grammar action
		 * (parl.y) already typechecks a `{...}` initializer against
		 * `$1->t` immediately - but for anything with an array spec,
		 * `vardecl`'s own action (parl.y, just above) never sets `->t`
		 * at all (only THIS function does, called later, from the
		 * OUTER `decl` rule) - so that immediate typecheck always sees
		 * a still-nil target type and silently falls through OILIST's
		 * "not disambiguated, guess tuple" path instead of ever
		 * reaching `tasgninit()`'s own TARRAY case (the ONE place that
		 * would otherwise compute a real element count) - `t->size`
		 * was left at 0 forever, `%T`'s own consumers (`sizeof`, this
		 * function's OWN later dimensions of a multi-dimensional
		 * array) then had nothing correct to read.
		 *
		 * Counted directly here instead, straight from `n->init`'s own
		 * raw OILIST (already attached by `ivardecl`'s `$1->init = $2`
		 * before this ever runs) - the exact same `listcount()`
		 * (misc.c) idiom every other such walk in this codebase uses.
		 * The OTHER real initializer shape an empty-bracket array can
		 * have - a bare string literal, `char arr[] = "hi"` - gets the
		 * exact same treatment just below, separately (a completely
		 * different node shape to count, not reachable through this
		 * OILIST-only branch at all).
		 */
		if(sz == 0 && n->init != nil && n->init->type == OILIST){
			long next, extent;

			next = extent = 0;
			arrayinitextent(n->init->left, &next, &extent);
			sz = extent;
			/* `char s[] = { "xyz" }`: a braced string is the whole
			 * character array, not its first element */
			if(sz == 1 && ((1 << t->type) & MINTEGRAL) != 0) {
				Node *str;
				String *sd;

				str = n->init->left;
				if(str != nil && str->type == OADDR)
					str = str->left;
				for(sd = strdat; str != nil && str->type == ONAME && sd != nil; sd = sd->next)
					if(sd->n.sym == str->sym && str->t != nil && t->size > 0) {
						sz = str->t->size / t->size;
						break;
					}
			}
		}
		/*
		 * `T name[] = "text";` (empty brackets, a STRING LITERAL
		 * initializer instead of a `{...}` list - the OTHER shape the
		 * comment just above this one used to leave deliberately
		 * unhandled) - loadlib.c's own real trigger, unmodified Lua
		 * 5.4: `static const char dummy[] = "01234567890";`, later
		 * used as `sizeof(dummy)`. By the time this runs, `n->init`
		 * has already been through `ivardecl`'s own immediate
		 * `typechk()` (parl.y), which - like every other plain
		 * reference to a TARRAY/TFUNC value - already decayed a bare
		 * string-literal reference into `OADDR` around its own ONAME
		 * (type2.c's tyaddr(), automatic); unwrapped here the same
		 * way native.c's own strinit() does. `decl.c`'s strnode()
		 * already stamps that ONAME's own `->t->size` with the
		 * literal's real byte length (`s->len`, including the nul)
		 * the moment it's created - reused directly here, since for a
		 * `char`-element array specifically (the only element type a
		 * real string-literal initializer can ever target) an element
		 * COUNT and a BYTE length are the exact same number
		 * (`t->next->size == 1`).
		 */
		if(sz == 0 && n->init != nil){
			Node *sinit;

			sinit = n->init;
			if(sinit->type == OADDR)
				sinit = sinit->left;
			/* element count, not bytes: L"..." has 4-byte elements */
			if(sinit->type == ONAME && sinit->t != nil && sinit->t->type == TARRAY)
				sz = sinit->t->size /
					(sinit->t->next != nil && sinit->t->next->size > 0 ?
					 sinit->t->next->size : 1);
		}
		/*
		 * Real C's own function-PARAMETER array decay:
		 * `T name[]` (empty brackets, the OUTERMOST dimension only) is
		 * always legal in a parameter list regardless of any
		 * initializer or `extern` - argproto() (just below) throws the
		 * whole array type away anyway right after this call, replacing
		 * it with a plain `TIND` (a parameter array is ALWAYS really
		 * just a pointer - lauxlib.h's own real trigger, unmodified Lua
		 * 5.4: `luaL_checkoption(lua_State*, int, const char*, const
		 * char *const lst[])`). Only the FIRST dimension gets this
		 * relaxation (`isparam` checked here, before it's cleared for
		 * every dimension after the first) - a later dimension of a
		 * real multi-dimensional parameter array (`int m[][5]`) still
		 * needs a genuine size, same as real C (every dimension but the
		 * first affects the pointer arithmetic between rows).
		 */
		/*
		 * `struct Line { ...; Cell cells[]; };` - a real C99
		 * flexible array member (vix/'s own real trigger: view.h,
		 * counting on real GCC's own well-known "empty brackets as
		 * a struct's own trailing member" rule - no size counted in
		 * `sizeof`, `t->size = t->next->size*sz` a few lines below
		 * already computes exactly that once `sz` is left 0, same
		 * as every other bypass here). `inaggrbody()` (lex.c) is how
		 * this call even finds out it's building a struct/union
		 * member at all - see that function's own note for why: a
		 * struct member shares the exact same `decl`/`applytype()`/
		 * `applyarray()` path an ordinary local/global does, with no
		 * dedicated grammar action of its own to carry an `isfield`
		 * flag through the way `isparam` already does for a
		 * function parameter just below. Not validated to be the
		 * struct's own LAST member (real C requires that too) -
		 * genuinely out of scope for now, same "narrow, not
		 * speculative" reasoning as every other cshim/front-end gap
		 * this port's own notes already carry; a member after one
		 * would still lay out at a real, correct (if unusual)
		 * offset either way, just without real C's own extra
		 * "that's illegal" diagnostic.
		 */
		if(sz < 0 && !(cmode && !isparam && !inaggrbody() && f->left != nil && f->left->type != OCONST)) {
			diag(n, "%s[%d] must be positive constant", s, sz);
			break;
		}
		if(sz == 0 && !isparam && !n->init && t->class != External && !inaggrbody() &&
		   !(cmode && Scope == 0)) {	/* C: a file-scope `T a[];` is a tentative definition, completed later */
			diag(n, "%s[%d] must be positive constant", s, sz);
			break;
		}
		isparam = 0;
		/*
		 * `typedef struct S S;` placeholder that has since been
		 * completed: use the real type so the array's size is right.
		 */
		if(t->type == TXXX && t->sym != nil && t->sym->ltype != nil &&
		   t->sym->ltype->type != TXXX)
			typesut(t);
		t = at(TARRAY, t);
		if(sz < 0) {
			/* VLA: size is runtime; dcltree holds the element-count expr */
			t->size = 0;
			t->dcltree = f->left;
		} else {
			t->size = t->next->size*sz;
			t->nelem = sz;
		}
		/*
		 * `at(TARRAY, t)` (misc.c) stamps every fresh TARRAY node's own
		 * `->align` from `builtype[TARRAY]` - always 0 (type2.c's own
		 * tyconst[] entry, `{TARRAY, 0, 0, 0, 0}` - an array's real
		 * alignment obviously depends on its element type, so there's
		 * no single constant to give it up front). Real C's own rule:
		 * an array's alignment is simply its ELEMENT type's alignment
		 * (an array is just repeated elements back to back - nothing
		 * about repeating a thing changes what boundary the first copy
		 * needs to start on). Left at 0 (falsy), maxalign() (just
		 * above unshape()) silently ignored every array member
		 * entirely when computing an outer struct's own real
		 * alignment - confirmed the hard way: `struct { unsigned long
		 * val[16]; }`, needing real 8-byte alignment same as any bare
		 * `unsigned long`, read back as needing only the generic
		 * fallback of 1 without this line.
		 */
		t->align = t->next->align;
	}
	n->t = t;
}

/*
 * `T (*)[N]`: `indsp` levels of pointer to an array of `tbasic`
 * (`arrayspec` nil: just a parenthesized pointer, `T (*)`). Built the
 * way argproto() builds its own array parameter - applyarray() on a
 * throwaway OPROTO - but the pointer levels wrap the ARRAY, not the
 * element, and the result keeps its (pointer) type instead of decaying.
 */
Node*
argptrarray(Type *tbasic, Node *indsp, Node *arrayspec)
{
	Node *n;
	Sym s;

	n = an(OPROTO, nil, nil);
	if(arrayspec == nil) {
		n->t = mkcast(tbasic, indsp);
		return n;
	}
	s.name = "PROTO";
	n->sym = &s;
	n->left = arrayspec;
	applyarray(n, tbasic, 1);
	n->t = mkcast(n->t, indsp);
	n->sym = nil;
	return n;
}

Node*
argproto(Type *tbasic, Node *indsp, Node *arrayspec)
{
	Node *n;
	Sym s;

	n = an(OPROTO, nil, nil);
	if(arrayspec) {
		s.name = "PROTO";
		n->sym = &s;
		n->left = arrayspec;
		applyarray(n, mkcast(tbasic, indsp), 1);
		n->t->type = TIND;
		n->t->size = builtype[TIND]->size;
	}
	else {
		n->t = mkcast(tbasic, indsp);
		/*
		 * `void longjmp(jmp_buf, int);` - the SAME real-`jmp_buf`-
		 * is-secretly-an-array-type trigger as `applytype()`'s own
		 * identical note (type3.c, ONAME case) - this is that
		 * exact same gap's OTHER call site: an UNNAMED prototype
		 * parameter (no declarator at all, not even a bare name -
		 * `indsp`/`arrayspec` both nil here) whose own array-ness
		 * arrives entirely pre-baked through `tbasic` (resolved
		 * from a typedef), never spelled out as a literal `[...]`
		 * this function's own `if(arrayspec)` branch just above
		 * would already have caught.
		 */
		if(n->t != nil && n->t->type == TARRAY) {
			n->t->type = TIND;
			n->t->size = builtype[TIND]->size;
		}
	}

	return n;
}
/* 
 * recurse through the declaration list attaching types to symbols and tags
 */
void
applytype(Type *tbasic, Node *n, int isparam)
{
	char class;
	Node *proto, *p;

	if(n == nil)
		return;

	proto = nil;

	switch(n->type) {
	default:
		applytype(tbasic, n->left, isparam);
		applytype(tbasic, n->right, isparam);
		break;

	case OPROTO:
		diag(n, "illegal argument list");
		break;

	case OFUNC:
		/*
		 * Nested `T (*(*name)(inner))(outer)`: left is
		 * OLIST(OLIST(arr, inner_ind), outer_args). Must not use
		 * Node.init — that holds the declarator initializer.
		 */
		if(n->left != nil && n->left->left != nil &&
		   n->left->left->type == OLIST){
			Node *f, *outerargs, *inner_ind, *outer_ind, *pair;
			Type *t;

			pair = n->left->left;
			outerargs = n->left->right;
			outer_ind = n->right;
			inner_ind = pair->right;
			t = at(TFUNC, tbasic);
			p = an(ONAME, outerargs, nil);
			p->sym = n->sym;
			p->t = t;
			t->proto = p;
			for(f = outer_ind; f != nil; f = f->left)
				t = at(TIND, t);
			t = at(TFUNC, t);
			p = an(ONAME, n->proto, nil);
			p->sym = n->sym;
			p->t = t;
			t->proto = p;
			for(f = inner_ind; f != nil; f = f->left)
				t = at(TIND, t);
			n->type = ONAME;
			n->t = t;
			n->left = nil;
			n->right = nil;
			n->proto = nil;
			n->t->class = tbasic->class;
			c_param_proto_done();
			c_param_proto_done();
			break;
		}
		/*
		 * `T (*name)(args)` / `T *(*name)(args)` / `T (*name[N])(args)`.
		 * Array dimensions bind to the declarator (C's `(*tab[1])(int)`
		 * is an array of pointers to functions), NOT to the return
		 * type — applying `[N]` to the return first produced a
		 * pointer to a function returning an array (and size 8).
		 */
		{
			Node *ind, *arr, *args;
			Type *ret, *ft, *t;

			arr = n->left != nil ? n->left->left : nil;
			ind = n->left != nil ? n->left->right : nil;
			args = n->proto;
			ret = mkcast(tbasic, n->right);
			ft = at(TFUNC, ret);
			p = an(ONAME, args, nil);
			p->sym = n->sym;
			p->t = ft;
			ft->proto = p;
			t = mkcast(ft, ind);
			n->type = ONAME;
			n->left = arr;
			n->right = nil;
			n->proto = nil;
			if(arr != nil)
				applyarray(n, t, isparam);
			else
				n->t = t;
			n->t->class = tbasic->class;
			c_param_proto_done();
			break;
		}

	case ONAME:
		class = tbasic->class;

		tbasic = mkcast(tbasic, n->right);

		applyarray(n, tbasic, isparam);

		/* `T (*p)[N]`: pointer levels applied after the array dimensions */
		if(n->vlval != nil && n->t != nil)
			n->t = mkcast(n->t, n->vlval);

		/*
		 * `void longjmp(jmp_buf buf, int val);` - vix/'s own real
		 * trigger (a large, unmodified real C editor): real glibc's
		 * own `jmp_buf` IS an array type (`typedef struct
		 * __jmp_buf_tag jmp_buf[1];`, cshim/setjmp.h's own copy of
		 * that exact real shape - needed for real C's own array-to-
		 * pointer parameter decay to apply automatically, the same
		 * way it already does for `int arr[10]`), but the array-ness
		 * here arrives entirely through `tbasic` itself (resolved
		 * from the `jmp_buf` TYPEDEF, already `TARRAY` by the time
		 * this function was even called) - `n->left` (this
		 * declarator's OWN literal `[...]` syntax, empty here: the
		 * source just says plain `buf`, no brackets at all) is nil,
		 * so `applyarray()` just above never even entered its own
		 * loop, let alone reached ITS `isparam` bypass. The two
		 * existing param-array-to-pointer conversions (parl.y's own
		 * `arg: xtname vardecl`/`tuplearg: tname vardecl` actions,
		 * right after their own `applytype()` calls) only ever
		 * catch a LITERAL empty-bracket declarator (`char
		 * *const lst[]`) for the exact same reason - moved here,
		 * into `applytype()` itself, instead of a third copy at a
		 * third grammar call site: this one case-independent check
		 * covers a parameter array regardless of whether its own
		 * `[]` was spelled out directly or arrived pre-baked through
		 * a typedef, and the two existing grammar-level checks
		 * (their own job already done by the time control reaches
		 * them here) become harmless no-ops rather than needing to
		 * be removed.
		 */
		if(isparam && n->t != nil && n->t->type == TARRAY) {
			n->t->type = TIND;
			n->t->size = builtype[TIND]->size;
		}

		/* Rearrange for pointer to function declaration */
		if(proto) {
			n->t = at(TFUNC, n->t);
			p = an(ONAME, n->proto, nil);
			p->sym = n->sym;
			p->t = n->t;
			n->proto = p;
			n->t->proto = p;
			n->t = mkcast(n->t, proto->right);

			if(proto->left) {
				n->left = proto->left;
				applyarray(n, n->t, isparam);
			}
			/*
			 * Close the parameter csymtab scope `c_param_bind()`
			 * opened while parsing this declarator's own argument
			 * list. A pointer-to-function declarator is neither a
			 * function definition (fundecl adopts the scope) nor a
			 * top-level prototype (funproto drops it) - same gap
			 * newtype() already closes for function-pointer
			 * typedefs. Leaving it open would register later
			 * file-scope tags at the wrong depth until some other
			 * close pops them. No-op when nothing is open.
			 */
			c_param_proto_done();
		}
		n->t->class = class;
		if(class == Private)
		if(((1<<n->t->type) & (MINTEGRAL|MIND)) == 0)
			diag(n, "bad storage class for type %T", n->t);
		break;
	}
}

/*
 * Recompute a struct/union layout after __attribute__((packed)) or
 * ((aligned(N))) applies to the whole type (lex.c applyattr()). Same
 * SysV rules as buildtype(); packed drops every member's alignment to 1
 * unless the member asked for one itself. Safe to redo: an attribute
 * after the closing brace comes before any declarator using the type.
 */
static ulong	alignsize(ulong, ulong);
Type	*lastaggr;
int	aggrgen, aggrpacked, aggralign;

void
relayout(Type *t)
{
	Type *m;
	ulong offset, a, maxa, usize;
	long bit, unit;

	offset = 0;
	bit = 0;
	usize = 0;
	maxa = 1;
	for(m = t->next; m; m = m->member) {
		if(m->type == TFUNC)
			continue;
		a = t->packed && m->alignreq == 0 ? 1 : layoutalign(m);
		if(!isanonbf(m) && a > maxa)
			maxa = a;
		if(t->type == TUNION) {
			m->offset = 0;
			if((ulong)m->size > usize)
				usize = m->size;
			continue;
		}
		if(m->bitw == BFZERO) {
			unit = m->size*8;
			bit = (bit + unit - 1) / unit * unit;
			m->offset = bit / 8;
			m->bitpos = 0;
			continue;
		}
		if(m->bitw) {
			unit = m->size*8;
			if(bit % unit + m->bitw > unit)
				bit = (bit + unit - 1) / unit * unit;
			m->offset = bit / unit * m->size;
			m->bitpos = bit - (bit / unit) * unit;
			bit += m->bitw;
			continue;
		}
		offset = alignsize((bit + 7) / 8, a);
		m->offset = offset;
		offset += m->size;
		bit = offset * 8;
	}
	if(t->alignreq > maxa)
		maxa = t->alignreq;
	if(maxa > 128)
		maxa = 128;
	t->align = maxa;
	t->size = alignsize(t->type == TUNION ? usize : (ulong)((bit + 7) / 8), maxa);
}

Type*
tmcpy(Type *t)
{
	Type *new;

	new = abt(t->type);
	new->next = t->next;
	new->size = t->size;
	new->align = t->align;
	new->member = 0;
	new->class = t->class;
	new->qual = t->qual;
	new->isbool = t->isbool;
	new->bitw = t->bitw;
	new->bitpos = t->bitpos;
	new->packed = t->packed;
	new->tls = t->tls;
	new->alignreq = t->alignreq;
	new->sym = t->sym;
	new->tag = t->tag;
	/* See parl.h's own note on `origtag`: capture the real tag now,
	 * before agunshape()'s ONAME case (the only caller that goes on
	 * to overwrite `tag` itself) gets a chance to replace it with a
	 * member's field name instead. */
	new->origtag = t->origtag ? t->origtag : t->tag;
	/*
	 * `nbuf`/`proto`/`dcltree` are one union (parl.h's Type struct):
	 * an int alongside two Node* fields. The original copied it via
	 * `new->nbuf = t->nbuf;` verbatim below - correct wherever
	 * sizeof(int) == sizeof(Node*), true on Plan9's own 32-bit
	 * targets (8/386's `int`/pointer are both 4 bytes), but not on
	 * this port's LP64 targets (amd64/arm64: 4-byte int, 8-byte
	 * pointer). There, copying through the 4-byte member only copies
	 * half of a TFUNC/TADT/TAGGREGATE/TUNION Type's real ->proto/
	 * ->dcltree pointer, silently truncating it - a real, reachable
	 * crash (tmcpy() runs on every complex-type member via
	 * agunshape(), so any adt method prototype's Type going through
	 * it comes out with a corrupted ->proto once something - e.g.
	 * decl.c's adtchk() - dereferences it). Copying through the
	 * pointer-sized member instead copies the whole union correctly
	 * in every case, since the int case only ever wrote its low
	 * bytes to begin with (the rest was already zero from the
	 * original Type's allocation).
	 */
	new->proto = t->proto;
	new->variant = t->variant;
	new->param = t->param;
	new->subst = t->subst;

	return new;
}

static void
agunshape(Node *n)
{
	Type *t;

	if(n == nil)
		return;

	switch(n->type) {
	default:
		agunshape(n->left);
		agunshape(n->right);
		return;

	case OTYPE:
		t = tmcpy(n->t);
		t->tag = 0;			/* Unnamed so kill tag */
		break;

	case OAGDECL:
	case OUNDECL:
	case OADTDECL:
		t = tmcpy(n->t);
		if(t->tag == 0)
			t->tag = n->sym;
		break;

	case ONAME:
		t = tmcpy(n->t);
		t->tag = n->sym;
		break;
	}	
	*agtail = t;
	agtail = &t->member;
}

/*
 * A struct/union/adt/tuple's own real alignment - real C's own rule:
 * the WORST (largest) alignment any of its own members needs, not a
 * flat, one-size-fits-all default. `abt(TAGGREGATE)` (misc.c, via
 * typeinit()'s own tyconst[] table) hands every new aggregate type
 * node the SAME starting `->align` regardless of what it actually
	 * ends up containing (the data model's `int` alignment) - correct only for a
 * struct that never needs more than that, silently wrong once one of
 * its own members does. Every one of this function's own callers used
 * to round the aggregate's own TRAILING size using a hardcoded
 * `builtype[TINT]` (4-byte) alignment directly instead of the real
 * structure's own - meaning a MEMBER placed right after a narrower
 * one, whose own correct alignment could only be discovered by
 * recursing into ITS OWN members (a nested struct/union, not a plain
 * scalar - a scalar member's own `->align` is already set correctly,
 * straight from tyconst[]'s own per-scalar-type entries), got no
 * padding at all when it needed some. Confirmed the hard way: real,
 * unmodified glibc's own `struct __jmp_buf_tag` (bits/types/struct___
 * jmp_buf_tag.h - ldo.c's own real trigger, Lua 5.4's own portable
 * `_setjmp`/`_longjmp`-based error handling) - `int
 * __mask_was_saved;` immediately followed by `__sigset_t
 * __saved_mask;`, ITSELF a struct wrapping a real `unsigned long[16]`
 * array needing 8-byte alignment - came out 4 bytes short
 * (`sizeof(jmp_buf)` 196 instead of glibc's own real 200, confirmed
 * against a real `cc`-compiled reference program) - real glibc's own
 * `_setjmp()`/`_longjmp()` write the REAL, correctly-sized 200 bytes
 * regardless of what THIS compiler allocated for them, silently
 * corrupting 4 bytes of whatever memory followed - a real, genuine
 * stack-corruption bug, not just a wrong `sizeof()` answer on its
 * own; SILENTLY corrupting unrelated state further away on the stack
 * (`global_State`'s own `strt` string table, in the specific crash
 * this was first found through - lstring.c's own `internshrstr()`,
 * dereferencing a hash-bucket pointer computed from an `tb->hash`
 * that read back NULL) is exactly the kind of confusing, seemingly-
 * unrelated symptom real stack corruption produces.
 */
/* The native target follows the LP64 ABI: a 64-bit integer is aligned to
 * eight bytes even when the declaration arrived through the C-compatibility
 * grammar.  Keep this invariant at the layout boundary, where copied or
 * derived member types are normalized as well. */
static ulong	layoutalign0(Type*);

ulong
layoutalign(Type *t)
{
	ulong a;

	a = layoutalign0(t);
	if(t != nil && t->alignreq > a)
		a = t->alignreq;
	return a;
}

static ulong
layoutalign0(Type *t)
{
	/* Alignment metadata is not reliable on every derived type.  In
	 * particular, pointer and integer types can arrive here through a
	 * copied declaration before their shared builtin descriptor has been
	 * attached.  The type kind is the stable source of the ABI rule. */
	if(t == nil)
		return 1;
	switch(t->type){
	case TLINT:
	case TLUINT:
		return builtype[TLINT]->align;
	case TCLONG:
	case TCULONG:
		return builtype[TCLONG]->align;
	case TIND:
		return builtype[TIND]->align;
	case TCHANNEL:
		return builtype[TCHANNEL]->align;
	case TFLOAT:
		return builtype[TFLOAT]->align;
	case TSFLOAT:
		return builtype[TSFLOAT]->align;
	case TLFLOAT:
		return builtype[TLFLOAT]->align;
	case TSINT:
	case TSUINT:
		return builtype[TSINT]->align;
	case TINT:
	case TUINT:
		return builtype[TINT]->align;
	case TARRAY:
		return layoutalign(t->next);
	}
	return t->align ? t->align : 1;
}

static ulong
maxalign(Type *t)
{
	ulong a;
	Type *m;

	a = 1;
	for(m = t->next; m; m = m->member)
		if(!isanonbf(m) && layoutalign(m) > a)	/* SysV: unnamed bitfields don't align */
			a = layoutalign(m);
	return a;
}

/*
 * Rounds `offset` up to a multiple of `algn` - the exact same
 * rounding decl.c's own align() does, but callable directly on a
 * plain alignment VALUE instead of a Type* whose own ->size decl.c's
 * align() insists on reading first. That distinction is why this
 * needed to exist at all, not just a call to align(offset, t): every
 * one of this file's own three call sites needs to round `t`'s
 * TRAILING size using `t`'s own JUST-COMPUTED ->align - but at that
 * exact point `t->size` itself hasn't been assigned yet (computing it
 * is the whole point of this call), so decl.c's own
 * `if(p==0 || t->size==0) return val;` guard (meant to skip aligning
 * against a member of a genuinely zero-size/incomplete type) always
 * saw a zero t->size and silently skipped rounding entirely - a real,
 * separate bug THIS session's own maxalign() fix (just above)
 * exposed rather than caused: every struct/union whose real trailing
 * size needed actual padding (not just a member's own mid-struct
 * offset) got none. Confirmed the hard way: real, unmodified Lua
 * 5.4's own `TValue` (lobject.h - `Value value_; lu_byte tt_;`, 8+1
 * logical bytes needing 8-byte alignment) kept computing as a
 * genuinely unpadded 9 instead of the real 16 - `StackValue` (a union
 * of `TValue` and a same-shaped `tbclist` variant) inherited the same
 * wrong, too-small size, and `L->top.p - (nargs+1)` (lapi.c's real
 * `lua_pcallk`, real C pointer arithmetic scaled by `sizeof(*L->top.
 * p)`) landed nowhere near the real function value on the stack.
 */
static ulong
alignsize(ulong offset, ulong algn)
{
	ulong slop;

	if(algn == 0)
		return offset;
	slop = offset%algn;
	if(slop == 0)
		return offset;
	return offset + (algn-slop);
}

Type*
unshape(Type *t)
{
	Type *m;
	ulong offset;
	long bit, unit;

	t = at(TAGGREGATE, t);

	offset = 0;
	bit = 0;		/* running position in BITS - only differs from offset*8 inside a run of bitfields */
	for(m = t->next; m; m = m->member) {
		m->class = External;
		if(m->bitw == BFZERO) {	/* `T :0;` closes the current storage unit */
			unit = m->size*8;
			bit = (bit + unit - 1) / unit * unit;
			m->offset = bit / 8;
			m->bitpos = 0;
			offset = bit / 8;
			continue;
		}
		if(m->bitw) {
			/*
			 * System V AMD64 bitfield layout: allocated LSB first inside a
			 * storage unit of the declared type's size, and a field never
			 * straddles a unit boundary (it starts the next unit instead).
			 * `offset` is the unit's byte offset (aligned to its size),
			 * `bitpos` the field's position inside it.
			 */
			unit = m->size*8;
			if(bit % unit + m->bitw > unit)
				bit = (bit + unit - 1) / unit * unit;
			m->offset = bit / unit * m->size;
			m->bitpos = bit - (bit / unit) * unit;
			bit += m->bitw;
			offset = (bit + 7) / 8;
			continue;
		}
		offset = alignsize((bit + 7) / 8, layoutalign(m));
		m->offset = offset;
		offset += m->size;
		bit = offset * 8;
	}
	t->align = maxalign(t);
	t->size = alignsize((bit + 7) / 8, t->align);

	if(opt('C')) {
		print("unshape:\n");
		prnagun(t, 0);
	}
	return t;
}

static int
ispoly(Type *t)
{
	while(t) {
		if(t->type == TIND)
			break;
		if(t->type == TFUNC && t->next->type != TPOLY)
			break;
		if(t->type == TPOLY)
			return 1;
		t = t->next;
	}
	return 0;		
}

/*
 * Build a type structure for a complex
 */
void
buildtype(Node *n)
{
	Node *f;
	ulong offset;
	long bit, unit;
	Sym *sym, *tag;
	Type *t, *m, *s, *placeholder;
	char *sn, *tn, *e, *e1;

	if(n->type ==  OSETDECL)
		return;

	f = n->left;
	sym = ZeroS;
	if(f->left)
		sym = f->left->sym;

	tag = ZeroS;
	if(f->right)
		tag = f->right->sym;

	switch(n->type) {
	default:
		fatal("buildtype %N", n);

	case OAGDECL:
		t = at(TAGGREGATE, 0);
		break;

	case OADTDECL:
		t = at(TADT, 0);
		break;

	case OUNDECL:
		t = at(TUNION, 0);
		break;
	}		

	/* Recurse through */
	agtail = &t->next;
	agunshape(n->right);
	n->t = t;


	/*
	 * Tag the parse tree with the name.
	 *
	 * placeholder: real C's `struct Tag *field;` (Tag still fresh -
	 * lex.c's case 1) allocates a real, concrete TXXX Type object
	 * right then, and any EARLIER field/variable of that pointer
	 * type stores a raw Type* straight to it - not a lookup through
	 * sym->ltype, which is why simply rebinding sym->ltype to a
	 * freshly `at()`-allocated `t` here (verbatim original) left
	 * every such earlier pointer stuck looking at the original,
	 * forever-incomplete TXXX shell, even after the real body
	 * arrives right here. Confirmed hitting this for real: lstate.h
	 * declares `struct global_State *l_G;` inside `lua_State` a full
	 * ~300 lines before `global_State`'s own `typedef struct
	 * global_State {...} global_State;` - every member access
	 * through a `global_State*` obtained via `l_G` (lmem.c's own
	 * `G(L)` macro) mistyped as TXXX/incomplete instead of the real
	 * aggregate. Fixed by completing the ORIGINAL object in place
	 * (below, once t is fully built) instead of replacing it -
	 * every earlier pointer's Type* keeps pointing at the same
	 * object, whose contents just became real.
	 */
	placeholder = nil;
	if(sym) {
		if(sym->ltype) {
			if(sym->ltype->type != TXXX)
				diag(n, "%s redeclared type specifier %T", sym->name, sym->ltype);
			else
				placeholder = sym->ltype;
		}

		sym->ltype = t;
	}

	/* pick up the tag if this is a sub of a complex type */
	if(tag)
		t->tag = tag;
	else
		t->tag = sym;

	/* propagate sizes and align structure members */
	offset = 0;
	bit = 0;
	for(m = t->next; m; m = m->member) {
		/*
		 * A typedef can name an incomplete tag before that tag is
		 * completed (`typedef struct S ST; struct S {...};`).  Members
		 * declared later through ST retain the typedef's TXXX shell, whose
		 * symbol now points at the completed tag type.  Resolve that shell
		 * before deciding that a by-value member has unknown size.  This is
		 * the layout-time counterpart of telem()'s existing lazy resolution.
		 */
		if(m->type == TXXX && m->sym && m->sym->ltype && m->sym->ltype != m) {
			Sym *membertag;
			Type *membernext;
			char memberclass;
			int memberqual;

			membertag = m->tag;
			membernext = m->member;
			memberclass = m->class;
			memberqual = m->qual;
			*m = *m->sym->ltype;
			m->tag = membertag;
			m->member = membernext;
			m->class = memberclass;
			m->qual |= memberqual;
		}
		/*
		 * `m->type != TARRAY` joins the pre-existing `TFUNC` carve-
		 * out here for the exact same reason: a genuine C99 flexible
		 * array member (`Cell cells[];`, vix/'s own real trigger -
		 * this file's own `inaggrbody()` note, above) is now a
		 * SECOND real, intentional `m->size == 0` shape reaching
		 * this loop, not just an unresolved type that never got a
		 * real one - `applyarray()`'s own `inaggrbody()` check is
		 * what already made THIS one legitimate; nothing else
		 * anywhere in this project ever leaves a struct member as a
		 * genuinely-zero-sized `TARRAY` for any other reason (a
		 * function parameter's own empty-bracket array is turned
		 * into a plain `TIND` well before this, in `argproto()` -
		 * never a `TARRAY` a struct's own layout ever sees).
		 */
		if(m->size == 0 && m->type != TFUNC && m->type != TARRAY) {
			e = "UNNAMED";
			e1 = e;
			if(t->tag)
				e = t->tag->name;
			if(m->tag)
				e1 = m->tag->name;
			diag(n, "%s member %s is of unknown type", e, e1);
			s = at(TINT, 0);
			s->member = m->member;
			*m = *s;
		}
		if(m->class == Global)
			m->class = External;

		/* Type derives something polymorphic */
		m->poly = ispoly(m);
		switch(t->type) {
		case TAGGREGATE:
			m->class = External;
			/* Fall through */

		case TADT:
			if(m->class == Adtdeflt) {
				m->class = Internal;
				if(m->type == TFUNC)
					m->class = External;
			}
			if(m->poly)
				t->dcltree = n;
			if(m->type == TFUNC)
				break;

			if(m->bitw == BFZERO) {	/* `T :0;`: see unshape() */
				unit = m->size*8;
				bit = (bit + unit - 1) / unit * unit;
				m->offset = bit / 8;
				m->bitpos = 0;
				offset = bit / 8;
				break;
			}
			if(m->bitw) {
				/*
				 * System V AMD64 bitfield layout: LSB first inside a
				 * storage unit of the declared type's size, never
				 * straddling a unit boundary (it starts the next unit).
				 * `offset` becomes the unit's byte offset, `bitpos` the
				 * position inside it; `bit` tracks the running bit
				 * position across a run of bitfields.
				 */
				unit = m->size*8;
				if(bit % unit + m->bitw > unit)
					bit = (bit + unit - 1) / unit * unit;
				m->offset = bit / unit * m->size;
				m->bitpos = bit - (bit / unit) * unit;
				bit += m->bitw;
				offset = (bit + 7) / 8;
				break;
			}
			offset = alignsize(offset, layoutalign(m));
			m->offset = offset;
			offset += m->size;
			bit = offset * 8;
			break;

		case TUNION:
			m->class = External;
			if(m->poly)
				diag(n, "polymorphic union type illegal");
			if((ulong)m->size > offset)
				offset = m->size;
			m->offset = 0;
			break;
		}
	}
	/* Align the tail to the structure's own real alignment - see
	 * maxalign()'s own comment above unshape() for why this can't
	 * just be a hardcoded builtype[TINT]. */
	t->align = maxalign(t);
	t->size = alignsize(offset, t->align);
	if(t->size == 0 && t->type == TADT)
		t->size = builtype[TINT]->size;

	/*
	 * t is fully built now - see placeholder's own note above.
	 * Complete the ORIGINAL forward-declared object in place rather
	 * than leaving every earlier pointer to it stuck incomplete.
	 */
	if(placeholder) {
		*placeholder = *t;
		sym->ltype = placeholder;
		n->t = placeholder;
		t = placeholder;
	}

	if(sym && (acid == 1 || (acid > 1 && inbase)))
		typerec(n, sym->ltype);

	/* __attribute__((packed/aligned)) written before the body
	 * (`struct __attribute__((packed)) P {`) or already seen after it */
	if(t->type == TAGGREGATE || t->type == TUNION) {
		lastaggr = t;
		aggrgen++;
		if(aggrpacked || aggralign) {
			t->packed |= aggrpacked;
			if(aggralign > t->alignreq)
				t->alignreq = aggralign;
			aggrpacked = 0;
			aggralign = 0;
			relayout(t);
		}
	}

	if(opt('C')) {
		sn = "unnamed";
		tn = sn;
		if(sym)
			sn = sym->name;
		if(tag)
			tn = tag->name;
		print("COMPLEX %s.%s\n", sn, tn);
		prnagun(t, 0);
		print("*\n");
	}
}

static
void
covertype(Node *n)
{
	Type *t;

	if(n == nil)
		return;

	switch(n->type) {
	case OLIST:
		covertype(n->left);
		covertype(n->right);
		break;
	default:
		t = at(n->t->type, n->t->next);
		t->size = n->t->size;
		*agtail = t;
		agtail = &t->member;
	}
}

void
tupleof(Node *n)
{
	Type *t, *m;
	ulong offset;

	t = n->t;
	agtail = &t->next;

	covertype(n->left);

	offset = 0;
	for(m = t->next; m; m = m->member) {
		m->class = External;
		offset = alignsize(offset, layoutalign(m));
		m->offset = offset;
		offset += m->size;
	}
	t->align = maxalign(t);
	t->size = alignsize(offset, t->align);

	if(opt('C')) {
		print("shapeof:\n");
		prnagun(t, 0);
	}
}

static
int
mkasgn(Node *n, ulong off)
{
	Node *r, *l;
	Type *svsptr;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	if(n == nil)
		return 0;

	if(sptr == 0) {
		diag(n, "tuples are incompatible %t", tu);
		return 1;
	}

	switch(n->type) {
	case OLIST:
		if(mkasgn(n->left, off) || mkasgn(n->right, off))
			return 1;
		break;
	default:
		/*
		 * nil in the l-val means skip the assignment
		 */
		if(n->type == OCONST && n->ival == 0) {
			n->type = OLIST;
			n->left = nil;
			n->right = nil;
			n->t = nil;
			sptr = sptr->member;
			break;
		}

		if(typechk(n, 0))
			return 1;

		if(n->type == OILIST) {
			n->type = OLIST;
			svsptr = sptr;
			if(n->t->type != TAGGREGATE) {
				diag(n, "tuple must be aggregate %T", n->t);
				return 1;
			}
			sptr = n->t->next;
			if(mkasgn(n->left, off+svsptr->offset))
				return 1;
			if(sptr != nil) {
				diag(n, "tuple is incompatible %t", tu);
				return 1;
			}
			sptr = svsptr->member;
			return 0;		
		}

		if(chklval(n))
			return 1;

		l = an(0, nil, nil);
		*l = *n;

		n->type = OASGN;
		n->left = l;

		/* OREG is a placeholder until we compute $rhs in genexp */
		r = an(OREGISTER, nil, nil);
		r->t = sptr;
		r = an(OADD, con(off+sptr->offset), r);
		r->t = at(TIND, sptr);
		r = an(OIND, r, nil);
		r->t = sptr;

		n->right = r;

		if(typeval(typeasgn, l->t, sptr)) {
			diag(n, "incompatible types: %T = %T", l->t, sptr);
			return 1;
		}

		/* Insert the cast */
		if(typecmp(l->t, sptr, 5) == 0) {
			n->right = an(OCONV, r, nil);
			n->right->t = l->t;
		}
		n->t = l->t;
		sptr = sptr->member;
		/* Skip function declarations in an adt */
		while(sptr && sptr->type == TFUNC)
			sptr = sptr->member;
		break;
	}
	return 0;
}

int
tupleasgn(Node *n)
{
	Node *r;
	r = n->right;

	if(typechk(r, 0))
		return 1;

	if(r->t->type != TAGGREGATE) {
		diag(n, "tuple must be aggregate %T", r->t);
		return 1;
	}

	n->t = r->t;
	tu = n->t;
	sptr = tu->next;

	if(mkasgn(n->left->left, 0))
		return 1;

	if(sptr != nil) {
		diag(n, "tuple is incompatible %t", tu);
		return 1;
	}

	return 0;
}

/*
 * FNV-1a, 32 bits wide whatever ulong is: every byte of a name and
 * every type code moves all the bits. The former `sig*7 + c` let
 * different names collide outright (A19 and A22: 1*7+9 == 2*7+2), and
 * two types with one signature are one type to typeof and to the
 * channel check.
 */
static ulong
sigmix(ulong sig, ulong v)
{
	sig ^= v & 0xFF;
	sig *= 16777619UL;
	sig ^= (v >> 8) & 0xFF;
	sig *= 16777619UL;
	return sig & 0xFFFFFFFFUL;
}

static ulong
signame(ulong sig, char *c)
{
	while(*c)
		sig = sigmix(sig, (uchar)*c++);
	return sigmix(sig, 0);		/* ends the name: "ab"+"c" != "a"+"bc" */
}

static ulong
tsigacc(Type *t, ulong sig, int depth)
{
	if(t == nil || depth > 10)
		return sig;

	while(t) {
		/*
		 * A pointer to a named aggregate is identified by the tag's
		 * name, not by walking the pointee: its members may still be
		 * an unresolved TXXX shell early in a file and complete later,
		 * so the walk gave `chan(Reprog*)` two different signatures in
		 * regcomp.l ("channel type signature mismatch").
		 */
		if(t->type == TIND && t->next != nil &&
		   (t->next->type == TAGGREGATE || t->next->type == TUNION ||
		    t->next->type == TADT || t->next->type == TXXX)) {
			Sym *tag = t->next->tag != nil ? t->next->tag : t->next->sym;

			sig = sigmix(sig, TIND);
			sig = sigmix(sig, TAGGREGATE);
			if(tag != nil)
				sig = signame(sig, tag->name);
			return sig;
		}
		sig = tsigacc(t->member, sig, depth+1);
		sig = tsigacc(t->variant, sig, depth+1);
		sig = tsigacc(t->param, sig, depth+1);
		sig = sigmix(sig, t->type);
		t = t->next;
	}

	return sig;
}

ulong
typesig(Type *t)
{
	Sym *s;
	ulong sig;

	sig = 2166136261UL;		/* FNV offset basis */
	s = ltytosym(t);
	if(s != 0)
		sig = signame(sig, s->name);
	sig = tsigacc(t, sig, 0);
	/*
	 * The original's ulong was 32 bits; here it may be 64. Signatures
	 * land in an int field (a polymorphic value's sig, a channel
	 * operation's element type) and int case labels (typeof), so keep
	 * them non-negative ints of the target: a negative one would read
	 * as the runtime's "any type".
	 */
	sig = (sig ^ (sig >> 31)) & 0x7FFFFFFFUL;
	if(builtype[TINT]->size < 4)
		sig = (sig ^ (sig >> 15)) & 0x7FFFUL;

	if(opt('S'))
		print("HASH #%.8luX %V\n", sig, t);

	return sig;
}

void
mkdynt(Node *sn, Type *f)
{
	ulong s;
	Dynt *h, **l;

	s = typesig(f);
	l = &dynhash[s%NDYHASH];
	for(h = *l; h; h = h->hash)
		if(h->sig == s) {
			/* typeof and the tables tell types apart only by this */
			if(typecmp(h->t, f, 5) == 0)
				diag(sn, "polymorphic types %T and %T have the same signature %.8luX",
					h->t, f, s);
			return;
		}

	h = malloc(sizeof(Dynt));
	h->sig = s;
	h->t = f;
	h->n = sn;
	h->hash = *l;
	*l = h;
}

void
newalt(void)
{
	Altrec *a;

	a = malloc(sizeof(Altrec));
	a->r = 0;
	a->prev = altrec;
	altrec = a;
}

/*
 * Check a variant alt for exhaustive matches
 *	this routine should check no type is supplied by more than one
 *	variant
 */
void
tyalt(Node *n)
{
	Type *t;
	Altrec *a;
	Tyrec *r, *k;

	a = altrec;
	altrec = a->prev;

	if(a->r == 0)
		return;

	/* Force type compare of whole variant */
	for(r = a->r; r; r = r->next)
		r->vch = at(TCHANNEL, r->vch);

	/* Make a unique list of the variants */
	for(r = a->r; r; r = r->next) {
		for(k = a->r; k; k = k->next) {
			if(r == k)
				continue;
			if(typecmp(r->vch, k->vch, 5))
				r->vch = 0;
		}
	}

	/* Check each variant for an alt clause */
	for(r = a->r; r; r = r->next) {
		if(r->vch == 0)
			continue;
		for(t = r->vch->next; t; t = t->variant) {
			for(k = a->r; k; k = k->next) {
				if(typecmp(t, k->rcv, 5))
					break;
			}
			if(k == 0)
				diag(n, "non exhaustive match: no %V", t);
		}
	}
}

void
polytyp(Node *n)
{
	Sym *s;

	s = n->sym;
	if(s->instance)
		diag(n, "redeclaration of %s as type variable", s->name);

	if(s->ltype && s->ltype->type != TPOLY)
		diag(n, "redeclaration of %s from %T", s->name, s->ltype);

	s->ltype = at(TPOLY, 0);
	s->ltype->sym = s;
	s->lexval = Ttypename;
}

/*
 * `l := r` on two values of the same polymorphic type: copy r's value
 * into l's existing storage and take on r's type,
 *
 *	tmp = r; lp = &l;
 *	memmove(lp->ptr, tmp.ptr, tmp.siz); lp->sig = tmp.sig; lp->siz = tmp.siz;
 *
 * the same siz-sized copy polyxerox() makes.
 */
void
polyvasgn(Node *n)
{
	Type *ot;
	Node *l, *r, *tmp, *lp, *c, *d;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	tmp = stknode(polyshape);
	lp = stknode(at(TIND, polyshape));

	l = n->left;
	r = n->right;
	ot = l->t;
	l->t = polyshape;
	r->t = polyshape;

	c = an(OASGN, tmp, an(OTCHKED, r, nil));
	d = an(OADDR, l, nil);
	d->t = at(TIND, polyshape);
	d = an(OASGN, lp, d);
	n->left = an(OLIST, c, d);

	c = an(ODOT, an(OIND, dupn(lp), nil), nil);
	c->sym = polyptr;
	d = an(ODOT, dupn(tmp), nil);
	d->sym = polyptr;
	c = an(OLIST, c, d);
	d = an(ODOT, dupn(tmp), nil);
	d->sym = polysz;
	c = an(OCALL, movenode, an(OLIST, c, d));
	n->left = an(OLIST, n->left, c);

	c = an(ODOT, an(OIND, dupn(lp), nil), nil);
	c->sym = polysig;
	d = an(ODOT, dupn(tmp), nil);
	d->sym = polysig;
	n->left = an(OLIST, n->left, an(OASGN, c, d));
	c = an(ODOT, an(OIND, dupn(lp), nil), nil);
	c->sym = polysz;
	d = an(ODOT, dupn(tmp), nil);
	d->sym = polysz;
	n->left = an(OLIST, n->left, an(OASGN, c, d));

	n->type = OBLOCK;
	/* OLIST(lp, tmp): declare both autos */
	n->right = an(OLIST, lp, tmp);
	n->t = ot;

	if(typechk(n->left, 0))
		fatal("polyvasgn");
}

Type*
polybuild(Type *base, Type *param)
{
	Node *n;
	Sym *tn;
	Type *t;

	if(opt('b'))
		print("buildpoly: %T[%T]\n", base, param);

	if(base->dcltree == nil) {
		diag(nil, "%T not a polymorphic adt", base);
		return base;
	}
	tn = base->dcltree->left->left->sym;

	n = base->dcltree->poly;
	for(t = param; t; t = t->variant) {
		if(n == nil)
			goto paramc;

		t->sym = n->sym;
		n = n->left;
	}
	if(n)
		goto paramc;

	t = tmcpy(base);
	t->param = param;
	return t;
paramc:
	diag(nil, "wrong number of type parameters: %s[%T]", tn->name, param);
	return base;
}

int
polybox(Node *n)
{
	Type *t;
	Node *l, *c, *tmp, *a, *d;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	t = n->t;
	if(t->type != TPOLY) {
		diag(n, "(alloc %T) must box with a type variable", n->t);
		return 1;
	}

	if(typechk(n->left, 0))
		return 1;

	l = an(OTCHKED, n->left, nil);
	l->t = l->left->t;

	tmp = stknode(at(TIND, l->t));

	mkdynt(n, l->t);	/* only to catch a signature collision */
	a = con((long)typesig(l->t));
	a->t = builtype[TINT];
	d = con(l->t->size);
	d->t = builtype[TINT];

	/* the (ptr, sig, siz) tuple; ptr, the block below, goes in first */
	n->left = an(OLIST, an(OLIST, nil, a), d);

	a = an(OCALL, dupn(allocnode), con(l->t->size));
	a->t = at(TIND, builtype[TVOID]);
	a = an(OASGN, tmp, a);

	c = an(OIND, dupn(tmp), nil);
	c = an(OASGN, c, l);
	c = an(OLIST, a, c);

	c = an(OBLOCK, c, dupn(tmp));
	c->t = c->right->t;

	n->left->left->left = c;
	n->type = OILIST;
	n->t = polyshape;

	if(opt('b')) {
		print("polybox:\n");
		ptree(n, 0);
	}

	if(typechk(n->left, 0))
		fatal("polybox");

	n->t = t;
	return 0;
}

void
polyxerox(Node *n)
{
	Type *ot;
	Node *tmp, *l, *ptr, *c, *d;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	tmp = stknode(polyshape);
	ptr = stknode(at(TIND, builtype[TVOID]));

	l = n->left;
	ot = l->t;
	l->t = polyshape;

	c = an(OTCHKED, l, nil);
	c = an(OASGN, tmp, c);
	n->left = c;

	c = an(ODOT, dupn(tmp), nil);
	c->sym = polysz;
	c = an(OCALL, dupn(allocnode), c);
	c = an(OASGN, ptr, c);
	n->left = an(OLIST, n->left, c);

	c = an(ODOT, dupn(tmp), nil);
	c->sym = polyptr;
	c = an(OLIST, ptr, c);
	d = an(ODOT, dupn(tmp), nil);
	d->sym = polysz;
	c = an(OLIST, c, d);
	c = an(OCALL, movenode, c);
	n->left = an(OLIST, n->left, c);

	c = an(ODOT, dupn(tmp), nil);
	c->sym = polyptr;
	c = an(OASGN, c, ptr);
	n->left = an(OLIST, n->left, c);

	n->type = OBLOCK;
	/* OLIST(ptr, tmp): declare both autos; yield tmp (rightmost). */
	n->right = an(OLIST, ptr, tmp);
	n->t = ot;

	if(typechk(n->left, 0))
		fatal("polyxerox");
}

void
polyswitch(Node *n)
{
	Node *l;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	l = n->left;
	l->t = polyshape;
	l = an(OTCHKED, l, nil);
	l = an(ODOT, l, nil);
	l->sym = polysig;	/* the type signature the cases name */

	n->left = l;

	if(typechk(n->left, 0))
		fatal("polyswitch");
}

void
settype(Type *t)
{
	Tinfo *v;

	if(swstack->type != ONAME)
		return;

	if(opt('b'))
		print("case %T: on %s\n", t, swstack->sym->name);

	v = swstack->sym->instance;
	if(v == nil)
		return;

	t->subst = builtype[TPOLY];
	v->t = t;
}

void
unsettype(void)
{
	Tinfo *v;

	if(swstack->type != ONAME)
		return;

	v = swstack->sym->instance;
	if(v == nil)
		return;
	v->t = v->t->subst;
}

void
polysize(Node *n)
{
	Node *l;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	n->left->t = polyshape;
	l = an(OTCHKED, n->left, nil);
	l = an(ODOT, l, nil);
	l->sym = polysz;
	*n = *l;

	if(typechk(n, 0))
		fatal("polysize");
}
