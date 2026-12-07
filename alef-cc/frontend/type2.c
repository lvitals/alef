/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/type2.c: builtin-
 * type table construction (typeinit(), consuming CompilationContext),
 * %T/%t/%V format-verb implementations
 * (typeconv/tconv), and further type comparison/derivation helpers
 * (typecmp/derivetype/vcmp/walktype/...). No backend-specific code
 * (confirmed by grep, same as type.c/type3.c) except typroc(), which
 * needs framesize()/frsize (misc.c/globl.h - see the port note on
 * framesize() itself).
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "parl.h"
#include "y.tab.h"
#define Extern extern
#include "globl.h"

static int
memberoffset(Type *aggregate, Type *member)
{
	ulong offset;
	int sawbits;
	Type *m;

	/* Every member of a union starts at the same address.  Recomputing
	 * its fields with the sequential aggregate algorithm below turns
	 * later alternatives into nonzero offsets (YYSTYPE.ltype, for
	 * example), even though their stored Type.offset is correctly zero. */
	if(aggregate->type == TUNION)
		return 0;

	/* An adt method (`member->type == TFUNC`) never occupies storage
	 * (buildtype(), type3.c, deliberately skips it when laying out
	 * `offset`/`m->size` for real data members) - its address, for
	 * tyadt()'s implicit-self-pointer machinery (type.c), is always
	 * just the base address of whatever struct directly declares it,
	 * never a byte offset into it. Without this, the loop below still
	 * returns the running byte offset reached by summing every
	 * PRECEDING data member's size before hitting the method in
	 * declaration order - meaningless for a method, but silently
	 * nonzero whenever any data member is declared before it (`adt Vec
	 * { int n; int data[8]; void push(*Vec); ... }`: every method call
	 * came out adding sizeof(Vec) to `&v` instead of 0, corrupting
	 * whatever memory followed `v` on the stack - samples/11_adt.l's
	 * real stack-smashing crash). */
	if(member->type == TFUNC)
		return 0;

	/* __attribute__((packed)): relayout() (type3.c) stored the packed
	 * offsets; the natural-alignment sum below would put a member past
	 * the end of the object (`struct { char c; int i; }`: 4, not 1). */
	if(aggregate->packed)
		return member->offset;

	offset = 0;
	sawbits = 0;
	for(m = aggregate->next; m; m = m->member) {
		/* Bitfields share storage units and the next member may start
		 * mid-unit; the sequential sum below does not model that, but the
		 * layout (type3.c) already stored the right byte offset in every
		 * member, for a bitfield and for whatever follows a run of them. */
		if(m->bitw)
			sawbits = 1;
		if(m == member && sawbits)
			return member->offset;
		offset = (offset + layoutalign(m) - 1) / layoutalign(m);
		offset *= layoutalign(m);
		if(m == member)
			return offset;
		offset += m->size;
	}
	return member->offset;
}

/*
 * `struct tyconsttag`, not `struct tyconst` (this file's own original
 * tag spelling) - real, standard C's own `struct tag {...} tag[] =
 * {...};` idiom (real C's tag and ordinary-identifier namespaces are
 * separate, so the array variable just below and the struct tag can
 * freely share one spelling) collides with this project's own
 * documented architectural choice of a single, UNIFIED namespace for
 * both (decl.c's own newtype() port note) - a real, confirmed gap
 * self-hosting this project's own compiler through itself
 * (Makefile.alef): lex.c's own armtag()/tagarmed mechanism can tell
 * "the declaration itself" apart from Alef's own no-op repeat-tag
 * idiom now (this session's own fix, its own note has the full
 * story), but every LATER reference to the same spelling (`ty =
 * tyconst;`, below) still unconditionally re-lexes as the type name,
 * not the variable - `sym->lexval` is a single, persistent, symbol-
 * wide flag, with no notion of "here it's the type, there it's the
 * value" the way two genuinely separate namespaces would give for
 * free. A full namespace split is a substantially bigger change than
 * this one occurrence justifies - renaming just the TAG (never
 * referenced by that spelling anywhere else - confirmed by grep;
 * every other use already goes through the `Tyconst` typedef alias
 * or the `tyconst` variable itself) sidesteps the collision
 * entirely without touching either of those.
 */
typedef struct tyconsttag Tyconst;
struct tyconsttag
{
	int	type;
	int	size;
	int	align;
	char	*rcvfun;
	char	*sndfun;
}tyconst[] = {
	{TXXX,		0,	   0,		   0,		0},
	{TLINT, 0, 0, "rcvlint", "sndlint"},
	{TLUINT, 0, 0, "rcvlint", "sndlint"},
	{TINT, 0, 0, "rcvint", "sndint"},
	{TUINT, 0, 0, "rcvint", "sndint"},
	{TSINT, 0, 0, "rcvsint", "sndsint"},
	{TSUINT, 0, 0, "rcvsint", "sndsint"},
	{TCHAR, 0, 0, "rcvchar", "sndchar"},
	{TFLOAT, 0, 0, "rcvflt", "sndflt"},
	/* pointers and channels are 8 bytes on every 64-bit target: the
	 * 32-bit Plan 9 "int" pair truncated them (chan(byte*) aborted with
	 * "channel element size mismatch (4, expected 8)") */
	{TIND, 0, 0, "rcvlint", "sndlint"},
	{TCHANNEL, 0, 0, "rcvlint", "sndlint"},
	{TARRAY,		0,	   0,		   0,		0},
	{TAGGREGATE, 0, 0, "rcvmem", "sndmem"},
	{TUNION, 0, 0, "rcvmem", "sndmem"},
	{TFUNC,		0,	   0,		   0,		0},
	{TVOID,		0,	   0,		   0,		0},
	{TADT, 0, 0, "rcvmem", "sndmem"},
	{TPOLY, 0, 0, "rcvmem", "sndmem"},
	{TSCHAR, 0, 0, "rcvchar", "sndchar"},
	{TSFLOAT,		0,	   0,		   0,		0},
	{TLFLOAT,		0,	   0,		   0,		0},
	{TCLONG,		0,	   0,		   0,		0},	/* C only: no channels */
	{TCULONG,		0,	   0,		   0,		0},
};

/* The unsigned integer type of `size` bytes in the data model. */
Type*
uinttype(int size)
{
	static int kinds[] = { TCHAR, TSUINT, TUINT, TCULONG, TLUINT };
	int i;

	for(i = 0; i < (int)(sizeof kinds / sizeof kinds[0]); i++)
		if(builtype[kinds[i]] != nil && builtype[kinds[i]]->size == size)
			return builtype[kinds[i]];
	return builtype[TLUINT];
}

/*
 * C's size_t: `unsigned _Addr` (libc alltypes.h.in), `unsigned int`
 * when int is pointer-wide, else `unsigned long`.
 */
Type*
sizettype(void)
{
	if(builtype[TINT]->size == builtype[TIND]->size)
		return builtype[TUINT];
	return builtype[clongkind(1)];
}

char *strtype[] =
{
	[TXXX] = "UNRESOLVED",
	[TLINT] = "LINT",
	[TLUINT] = "ULINT",
	[TINT] = "INT",
	[TUINT] = "UINT",
	[TSINT] = "SINT",
	[TSUINT] = "USINT",
	[TCHAR] = "BYTE",
	[TFLOAT] = "FLOAT",
	[TIND] = "*",
	[TCHANNEL] = "CHAN<-",
	[TARRAY] = "[]",
	[TAGGREGATE] = "AGGR",
	[TUNION] = "UNION",
	[TFUNC] = "FUNC()",
	[TVOID] = "VOID",
	[TADT] = "ADT",
	[TPOLY] = "POLY",
	[TSCHAR] = "SCHAR",
	[TSFLOAT] = "SFLOAT",
	[TLFLOAT] = "LFLOAT",
	[TCLONG] = "CLONG",
	[TCULONG] = "CULONG",
};

int
issend(Node *n)
{
	int i;

	if(n->type != ONAME)
		return 0;

	for(i = 0; i < Ntype; i++)
		if(sfun[i] == n)
			return 1;

	return 0;
}

static int
telem(int i, Type *t, char *buf)
{
	int tn;
	int q;

 	if(t->type == TXXX && t->sym && t->sym->ltype) {
		/*
		 * Keep qualifiers that withqual() stamped on a copy of the
		 * incomplete tag (`const struct Tag *` while Tag was still
		 * TXXX).  Blind `*t = *ltype` would drop them - see typesut().
		 */
		q = t->qual;
		*t = *(t->sym->ltype);
		t->qual |= q;
	}

	tn = t->type;

	if(opt('z'))
		i += sprint(buf+i, "%s(%d)", strtype[tn], t->size);

	if(tn == TARRAY && t->next && t->next->size != 0)
		i += sprint(buf+i, "[%d]", t->size/t->next->size);
	else
	if(tn == TPOLY)
		i += sprint(buf+i, "%s<%s>", strtype[tn], t->sym->name);
	else
		i += sprint(buf+i, "%s", strtype[tn]);

	if(tn != TAGGREGATE && tn != TUNION && tn != TADT)
		return i;

	if(t->tag)
		i += sprint(buf+i, " %s", t->tag->name);
	else
	if(t->sym)
		i += sprint(buf+i, " %s", t->sym->name);
	else
		i += sprint(buf+i, " %t", t);
		
	return i;
}

static int
tvarp(int i, Type *t, char *buf, char *paren)
{
	buf[i++] = paren[0];
	while(t) {
		i = telem(i, t, buf);
		t = t->variant;
		if(t) {
			buf[i++] = ',';
			buf[i++] = ' ';
		}
	}
	buf[i++] = paren[1];
	buf[i] = '\0';
	return i;
}

int
typeconv(Fmt *f)
{
	Type *t;
	int i, n;
	char buf[1024];

	t = va_arg(f->args, Type *);

	if(t == 0) {
		fmtstrcpy(f, "TZ");
		return 0 /* (sizeof(Type*)) */;
	}

	i = 0;
	while(t) {
		if(t->variant && f->r != 'V')
			i = tvarp(i, t, buf, "()");
		else
			i = telem(i, t, buf);
		n = t->type;
		if(n == TAGGREGATE || n == TADT || n == TUNION) {
			if(t->param)
				tvarp(i, t->param, buf, "[]");
			break;
		}
		t = t->next;
	}
	fmtstrcpy(f, buf);
	return 0 /* (sizeof(Type*)) */;
}

int
tconv(Fmt *f)
{
	int i;
	Sym *s;
	Type *t;
	char buf[1024];

	t = va_arg(f->args, Type *);

	s = ltytosym(t);
	if(s != 0)
		fmtstrcpy(f, s->name);
	else {	
		t = t->next;
		i = 1;
		buf[0] = '(';
		while(t) {
			if(t->member)
				i += sprint(buf+i, "%T, ", t);
			else
				i += sprint(buf+i, "%T", t);
			t = t->member;
		}
		buf[i++] = ')';
		buf[i] = '\0';

		fmtstrcpy (f, buf);
	}
	return 0 /* (sizeof(Type*)) */;
}

/*
 * Print out a complex type with sizes and types
 */
void
prnagun(Type *t, int depth)
{
	Type *m, *n;
	char indent[10];

	if(depth > 5) {
		print("\nRecursive ...\n");
		return;
	}
	memset(indent, ' ', sizeof(indent));
	indent[depth*2] = '\0';

	if(t->tag)
		print("%s'%s' %s", indent, t->tag->name, strtype[t->type]);
	else
		print("%s%s", indent, strtype[t->type]);
		
	print(" (%d %d)\n", t->size, t->offset);
	for(m = t->next; m; m = m->member) {
		print("%s", indent);
		for(n = m; n; n = n->next) {
			if(MCOMPLEX & (1<<n->type))
				break;

			if(n->tag)
		 		print(" '%s' %s ",
					n->tag->name, strtype[n->type]);
			else
				print(" %s ", strtype[n->type]);
			print("(%d %d) ", n->size, n->offset);
		}
		if(n)
			prnagun(n, depth+1);
		else
			print("\n");
	}
}

/* 
 * Install the basic types
 */
void
typeinit(const CompilationContext *context)
{
	int i;
	Sym *s;
	Node *n;
	Type *t;
	Tyconst *ty;
	const TargetInfo *info;
	char name[32];

	if(context == nil || context->target_info == nil)
		fatal("typeinit: contexto de compilação sem TargetInfo");
	info = context->target_info;
	/* Fill the builtin table from the ABI/data model, never from the ISA. */
	for(i = 0; i < Ntype; i++) {
		ty = &tyconst[i];
		switch(ty->type) {
		case TLINT: case TLUINT: ty->size = info->long_long_size; ty->align = info->long_long_align; break;
		case TCLONG: case TCULONG: ty->size = info->long_size; ty->align = info->long_align; break;
		case TINT: case TUINT: ty->size = info->int_size; ty->align = info->int_align; break;
		case TSINT: case TSUINT: ty->size = info->short_size; ty->align = info->short_align; break;
		case TCHAR: case TSCHAR: ty->size = info->char_size; ty->align = info->char_align; break;
		case TFLOAT: ty->size = info->double_size; ty->align = info->double_align; break;
		case TSFLOAT: ty->size = info->float_size; ty->align = info->float_align; break;
		case TLFLOAT: ty->size = info->long_double_size; ty->align = info->long_double_align; break;
		case TIND: ty->size = info->pointer_size; ty->align = info->pointer_align; break;
		case TCHANNEL: ty->size = info->channel_size; ty->align = info->channel_align; break;
		case TAGGREGATE: case TUNION: case TADT: ty->align = info->int_align; break;
		/*
		 * Two pointer-sized slots: (ptr, sig). Classic Alef used two
		 * integers when int and pointer had equal width; LP64 requires
		 * the shape and its signature offset to follow pointer width.
		 */
		case TPOLY: ty->size = 2*info->pointer_size; ty->align = info->pointer_align; break;
		}
	}

	ty = tyconst;
	for(i = 0; i < Ntype; i++) {
		t = abt(ty->type);
		t->size = ty->size;
		t->align = ty->align;
		builtype[ty->type] = t;

		if(ty->rcvfun) {
			sprint(name, "ALEF_%s", ty->rcvfun);
			n = an(ONAME, nil, nil);
			s = lookup(name);
			if(s == 0)
				s = enter(name, Tid);
			n->sym = s;
			n->t = abt(ty->type);
			n->ti = ati(n->t, Global);
			rfun[ty->type] = n;
		}
		if(ty->sndfun) {
			sprint(name, "ALEF_%s", ty->sndfun);
			n = an(ONAME, nil, nil);
			s = lookup(name);
			if(s == 0)
				s = enter(name, Tid);
			n->sym = s;
			n->t = abt(TFUNC);
			n->t->next = abt(TVOID);
			n->ti = ati(n->t, Global);
			sfun[ty->type] = n;
		}
		ty++;
	}

	/*
	 * A polymorphic value: { ptr, sig, siz }. sig is the value's type
	 * signature (typesig()) itself - the same in every compilation unit,
	 * so a value made in one is taken apart by a typeof in another -
	 * and siz the size of what ptr points at, for zerox and `:=`. No
	 * per-unit tables of types.
	 */
	{
		Type *z;
		long need;

		z = at(TINT, 0);
		z->offset = info->pointer_size + builtype[TINT]->size;
		z->tag = polysz;
		t = at(TINT, 0);
		t->offset = info->pointer_size;
		t->tag = polysig;
		t->member = z;
		need = info->pointer_size + 2*builtype[TINT]->size;
		need = (need + info->pointer_size - 1) / info->pointer_size * info->pointer_size;
		if(builtype[TPOLY]->size < need)
			builtype[TPOLY]->size = need;
	}
	polyshape = at(TVOID, 0);
	polyshape = at(TIND, polyshape);
	polyshape->member = t;
	polyshape->tag = polyptr;
	polyshape = at(TAGGREGATE, polyshape);
	polyshape->size = builtype[TPOLY]->size;
}

/*
 * take the address of func/array automatically
 */
int
tyaddr(Node *n)
{
	Node *new;

	switch(n->t->type) {
	case TFUNC:
		if(chklval(n))
			return 1;

		new = an(0, nil, nil);
		*new = *n;
		n->type = OADDR;
		n->islval = 0;
		n->left = new;
		n->t = at(TIND, new->t);
		break;

	case TARRAY:
		/* `(T[N]){...}` used as a value: OCOMMA(init, temp); the array
		 * decays through its temporary. */
		if(n->type == OCOMMA && n->right != nil && n->right->type == ONAME) {
			if(tyaddr(n->right))
				return 1;
			n->t = n->right->t;
			return 0;
		}
		if(chklval(n))
			return 1;

		new = an(0, nil, nil);
		*new = *n;
		n->type = OADDR;
		n->islval = 0;
		n->left = new;
		n->t = at(TIND, new->t->next);
		break;
	}

	return 0;
}

void
typesut(Type *t)
{
	int q, clas;

	if(t->sym && t->sym->ltype) {
		/*
		 * withqual() copies the TXXX shell when applying a leading
		 * const/volatile to an incomplete tag (`const struct M *p`
		 * before `struct M { ... };`).  Completing the tag updates
		 * only the original placeholder; those copies stay TXXX
		 * until resolved here.  Preserve their qual bits - otherwise
		 * `*t = *ltype` strips const and a later
		 * `p = (const struct M *)...` falsely discardsqual().
		 * Also keep the declaration's storage class: `static
		 * TypedefName g` carries Internal on the TXXX shell, while
		 * the completed tag's Type is Global — overwriting class
		 * made static file-scope objs export incorrectly.
		 */
		q = t->qual;
		clas = t->class;
		*t = *(t->sym->ltype);
		t->qual |= q;
		t->class = clas;
		return;
	}

	diag(nil, "partially formed complex %s", t->sym->name);
}

/*
 * check for a valid type combination in the supplied table
 */
int
typeval(ulong *bvec, Type *t1, Type *t2)
{
	int ok;
	ulong m;

	/*
	 * A nil Type* here means an earlier typechk() on this same
	 * statement already failed and diag()'d (nerr was already
	 * incremented) without a real type to attach to its node -
	 * expected once real C source hits a construct this front-end
	 * partially rejects (Lua's lbaselib.c: `checkvalres(res)`
	 * expanding to `{ if(res == -1) break; }`, reached from
	 * `typechk`'s OAS case). Treat it as "not a valid combination"
	 * (the normal, already-diagnosed-error return) instead of
	 * dereferencing t1/t2->type below - real crash otherwise, not
	 * just a second diagnostic for the same root problem.
	 */
	if(t1 == nil || t2 == nil)
		return 1;

	/* Same type always ok */
	if(typecmp(t1, t2, 5))
		return 0;

	/* Use the provided table */
	m = 1<<t1->type;
	if(m & bvec[t2->type])
		return 0;

	/* Fix up void pointers */
	ok = 0;
	while(t1->next && t2->next) {
		if(t1->type != TIND || t2->type != TIND)
			break;
		t2 = t2->next;
		t1 = t1->next;
		ok = 1;
	}
	if(ok && (t1->type == TVOID || t2->type == TVOID))
		return 0;

	return 1;
}

int
vcmp(Type *l, Type *r)
{
	for(;;) {
		if(l == r)
			return 1;

		if(typecmp(l, r, 5) == 0)
			return 0;

		l = l->variant;
		r = r->variant;
	}
}

int
typecmp(Type *l, Type *r, int d)
{
	int t;

	d--;
	for(;;) {
		if(l == r)
			return 1;

		if(l == nil || r == nil)
			return 0;

		if(l->type == TXXX)
			typesut(l);
		if(r->type == TXXX)
			typesut(r);

		if(l == r)
			return 1;

		if(d < 0)
			return 1;

		t = l->type;
		if(t != r->type)
			return 0;

		if(t == TPOLY && l->sym != r->sym)
			return 0;

		l = l->next;
		r = r->next;

		switch(t) {
		case TADT:
		case TUNION:
		case TAGGREGATE:
			for(;;) {
				if(l == r)
					return 1;

				if(typecmp(l, r, d) == 0)
					return 0;

				l = l->member;
				r = r->member;
			}
			break;
		case TCHANNEL:
			if(vcmp(l->variant, r->variant) == 0)
				return 0;
			break;
		}
	}
}

void
derivetype(Node *n)
{
	if(n->sym->instance == nil)
		return;

	n->ti = n->sym->instance;
	n->ti->ref = 1;
	n->t = n->sym->instance->t;
	if(n->t->subst != nil)
		n->t = tmcpy(n->t);
}

Type*
mkcast(Type *t, Node *n)
{
	/*
	 * indsp root is the outermost `*`; left walks inward.  Node.ival
	 * qualifies that pointer level, so wrap innermost-first:
	 * `char *const *` → TIND → TIND(Qconst) → char, not the reverse
	 * (which made the outer pointer const and rejected `p = q`).
	 */
	if(n == nil)
		return t;
	t = mkcast(t, n->left);
	t = at(TIND, t);
	if(n->ival)
		t = withqual(t, (int)n->ival);
	return t;
}

static Type*
polysub(Type *pl, Type *t)
{
	Type *nt, *f;

	if(t == nil)
		return nil;

	nt = abt(TXXX);
	*nt = *t;
	if(t->type == TPOLY) {
		for(f = pl; f; f = f->variant) {
			if(f->sym == t->sym) {
				*nt = *f;
				nt->size = t->size;
				nt->variant = 0;
				nt->subst = t;
				return nt;
			}
		}
		if(!f)
			fatal("polysub");
	}
	else
		*nt = *t;

	nt->next = polysub(pl, t->next);
	return nt;	
}

/* 
 * Serach for a tag/type offset in a complex type
 */
Type*
walktype(Type *wt, Node *s, int *o)
{
	int subo;
	char *name;
	Type *t, *f, *n, *lt;
	static char e1[] = "ambiguous complex member: %s";
	static char e2[] = "ambiguous unnamed complex member: %s";

	SET(parent);

	f = nil;
	name = s->sym->name;
	lt = s->sym->ltype;

	if(opt('a'))
		print("walktype: %T for '%s'\n", wt, name);

	/*
	 * Look for direct reference by type in type/unamed tag which is
	 * the highest precedence
	 */
	for(t = wt->next; t; t = t->member) {
		if(t->tag == 0 && lt && typecmp(t, lt, 5)) {
			if(f) {
				diag(s, e1, name);
				break;
			}
			/*
			 * Check access
			 */
			if(wt->type == TADT && t->class != External)
			if(typecmp(wt, adtbfun, 5) == 0)
				diag(s, "%s is a hidden member", name);

			f = t;
			parent = wt;
			*o += memberoffset(wt, f);
		}
	}

	if(f) {
		if(wt->param)
			f = polysub(wt->param, f);
		return f;
	}
	/*
	 * Look for direct tag/type
	 */
	for(t = wt->next; t; t = t->member) {
		if(t->tag && strcmp(t->tag->name, name) == 0) {
			if(f) {
				diag(s, e1, name);
				break;
			}
			if(wt->type == TADT && t->class != External)
			if(typecmp(wt, adtbfun, 5) == 0)
				diag(s, "%s is a hidden member", name);

			f = t;
			parent = wt;
			*o += memberoffset(wt, f);
		}
	}

	if(f) {
		if(wt->param)
			f = polysub(wt->param, f);
		return f;
	}

	/*
	 * Look for unnamed complex types by walking recursively through the
	 * type.
	 */
	subo = 0;
	for(t = wt->next; t; t = t->member) {
		if(t->tag == 0) {
			n = walktype(t, s, &subo);
			if(n) {
				if(opt('a'))
					print("found %T\n", n);
				if(f) {
					diag(s, e2, name);
					break;
				}
				f = n;
				*o += memberoffset(wt, t) + subo;
			}
		}
	}
	if(wt->param)
		f = polysub(wt->param, f);
	return f;
}

/*
 * typecheck structure dereferencing
 */
/*
 * `n` is now the lvalue of a bitfield's storage word (typed as the
 * unsigned unit); turn it into the bitfield itself: OBITF(word), typed as
 * the member's declared type, still an lvalue (assignable).
 */
static void
bitwrap(Node *n, Type *bm)
{
	Node *w;

	w = dupn(n);
	n->type = OBITF;
	n->left = w;
	n->right = nil;
	n->aux = bm;
	n->t = bm;
	n->islval = 1;
}

int
tydot(Node *n)
{
	Sym *s;
	Type *t;
	char *sname;
	char buf[Strsize];
	int offset, tn, aq, packed;
	Node *l, *new1, *new2;
	Type *bm;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	l = n->left;

	if(typechk(l, 0))
		return 1;

	/*
	 * `(T){...}.field`, `((union{float _f; uint32_t _i;}){x})._i`: a
	 * compound literal reaches here as OCOMMA(initializers, temp) - a
	 * non-lvalue, which the lowering below can't turn into a plain
	 * address+offset. Select from the trailing temporary instead
	 * (OCOMMA(initializers, temp.field)): same value, initialization
	 * still sequenced first, and the temp IS an lvalue (musl's
	 * asuint()/asfloat() macros, every src/math file).
	 */
	if(l->type == OCOMMA && l->right != nil && l->right->type == ONAME) {
		Node *d;

		d = an(ODOT, l->right, nil);
		d->sym = n->sym;
		d->srcline = n->srcline;
		if(tydot(d))
			return 1;
		n->type = OCOMMA;
		n->left = l->left;
		n->right = d;
		n->t = d->t;
		n->islval = d->islval;
		return 0;
	}

	sname = n->sym->name;

	tn = l->t->type;
	switch(tn) {
	default:
		diag(n, "incompatible type: %T.%s", l->t, sname);
		return 1;

	case TAGGREGATE:
	case TUNION:
	case TADT:
		break;
	}

	offset = 0;
	t = walktype(l->t, n, &offset);
	if(t == nil) {
		diag(n, "%s not a member of %T", sname, l->t);
		return 1;
	}

	if(t->type == TFUNC) {
		s = ltytosym(parent);
		if(s == ZeroS)
			fatal("tydot");
		sprint(buf, "%s_%s", s->name, t->tag->name);
		*n = *rtnode(buf, nil, t);
		return 0;
	}

	/*
	 * A bitfield member: address its whole storage unit as a plain
	 * unsigned integer (the member's `offset` is the unit's byte offset),
	 * then wrap that lvalue in an OBITF node carrying the width/position -
	 * the backend reads/writes the field with shifts and masks
	 * (native.c's bitread()/bitstore()).
	 */
	bm = nil;
	if(t->bitw) {
		bm = t;
		t = uinttype(t->size);
		if(l->islval == 0) {
			diag(n, "bitfield %s of a non-lvalue is not supported", sname);
			return 1;
		}
	}

	n->islval = l->islval;
	if(n->islval == 0) {
		new1 = con(offset);
		n->right = new1;
		n->t = t;
		if(l->t != nil && (l->t->qual & (Qconst|Qvolatile)))
			n->t = withqual(n->t, l->t->qual & (Qconst|Qvolatile));

		return 0;
	}

	/*
	 * Lower `base.field` / `ptr->field` to `*(T *)((char *)&base + off)`.
	 * Always go through OADD (even for offset 0): the bare
	 * `*n = *n->left` shortcut for offset 0 made `f->flags` (first
	 * field) look like `*f` with a patched member type, and a second
	 * typechk of that OIND restored the aggregate type - breaking
	 * `f->flags &= ...` (musl FILE::flags). OADD short-circuits when
	 * already typed (`if(n->t) return 0`), so re-typechk keeps the
	 * member type.
	 */
	aq = 0;
	packed = 0;
	if(l->t != nil) {
		aq = l->t->qual & (Qconst|Qvolatile);
		packed = l->t->packed;
	}
	n->left->t = t;

	new2 = an(OADDR, n->left, nil);
	new2->t = at(TIND, t);
	new2->t->size = builtype[TIND]->size;

	new1 = con(offset);
	new1 = an(OADD, new1, new2);
	new1->t = new2->t;
	new1->ubmark = Ubmember;

	n->type = OIND;
	n->left = new1;
	n->right = nil;
	n->t = aq ? withqual(t, aq) : t;
	/* -fsanitize=: a trailing array may be flexible (bounds); a packed
	 * struct's member needs no alignment (alignment) */
	if(t->type == TARRAY && t->member == nil)
		n->ubmark = Ubflexarray;
	if(packed)
		n->ubalign = 1;

	if(bm != nil)
		bitwrap(n, bm);
	return 0;
}

/* 
 * rewrite <-=
 */
int
tysend(Node *n)
{
	Type *chant;
	Node *l, *r, *c, *size, *signature;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	l = n->left;
	r = n->right;

	*l = *(l->left);
	if(typechk(l, 0))
		return 1;

	if(l->t->type != TCHANNEL) {
		diag(n, "must send on a channel %T", l->t);
		return 1;
	}

	if(typechk(r, 0))
		return 1;

	/*
	 * Search for match in variant types
	 */
	for(chant = l->t->next; chant; chant = chant->variant)
		if(typeval(typeasgn, chant, r->t) == 0)
			break;

	if(chant == nil) {
		diag(n, "incompatible types: %T <-= %T", l->t->next, r->t);
		return 1;
	}

	signature = con(typesig(chant));

	if(MCOMPLEX & (1<<r->t->type)) {
		size = con(r->t->size);
		c = an(0, nil, nil);
		*c = *r;
		r->left = c;
		r->right = nil;
		r->t = at(TIND, c->t);
		r->type = OADDR;
		if(c->type == OILIST) {
			Node *tmp, *a;

			/* `c <-= (a, b)`: a tuple literal has no address;
			 * send it from a temporary, (tmp = (a, b), &tmp) */
			tmp = stknode(c->t);
			latetemps = latetemps == nil ? tmp : an(OLIST, latetemps, tmp);
			a = an(OASGN, tmp, c);
			a->t = c->t;
			r->left = dupn(tmp);
			r = an(OCOMMA, a, r);
			r->t = r->right->t;
		}
		size = an(OLIST, size, signature);
		r = an(OLIST, r, size);
		c = an(OCALL, sfun[chant->type], an(OLIST, l, r));
		c->t = l->t->next->next;
		n->type = OSEND;
		n->left = c;
	}
	else {
		/* Insert the cast */
		if(typecmp(chant, r->t, 5) == 0) {
			r = an(OCONV, r, nil);
			r->t = chant;
		}
		/* pointers/channels travel as ALEF_sndlint's `long long`
		 * (a no-op natively; the C99 route needs the cast) */
		if(chant->type == TIND || chant->type == TCHANNEL) {
			r = an(OCONV, r, nil);
			r->t = builtype[TLINT];
		}
		r = an(OLIST, r, signature);
		c = an(OLIST, l, r);
		n->type = OSEND;
		n->left = an(OCALL, sfun[chant->type], c);
		n->left->t = builtype[TVOID];
	}
	return 0;
}

/*
 * rewrite a proc call from  func(arg1, arg2) into
 * ALEF_proc(&func, framesize, arg1 ...)
 */
void
typroc(Node *n, Node *runtime)
{
	Node *rf, *fsize, *narg;

	rf = n->left;		/* real function */
	n->left = runtime;
	n->left->t = runtime->t;

	if(rf->type != OIND)
		fatal("typroc");

	frsize = 0;
	framesize(n->right);
	fsize = con(frsize);

	narg = an(OLIST, rf->left, fsize);
	if(n->right == nil)
		n->right = narg;
	else
		addarg(n, narg);
}

int
tyalloc(Node *n)
{
	int sz;
	Type *vt;
	Node *alf, *cons;

	if(n == nil)
		return 0;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	switch(n->type) {
	case OLIST:
		if(tyalloc(n->left) || tyalloc(n->right))
			return 1;
		return 0;

	default:
		if(typechk(n, 0))
			break;

		if(chklval(n))
			return 1;

		switch(n->t->type) {
		default:
			diag(n, "bad type for alloc %T", n->t);
			return 1;
		case TCHANNEL:
			alf = n->t->next != nil && n->t->next->variant != nil ?
				chvallocnode : challocnode;
			/* Size of largest member of variant set */
			sz = 0;
			for(vt = n->t->next; vt; vt = vt->variant)
				if(vt->size > sz)
					sz = vt->size;
			cons = an(OLIST, con(n->t->nbuf), con(sz));
			break;
		case TIND:
			alf = allocnode;
			sz = n->t->next->size;
			cons = con(sz);
			break;
		}

		if(sz == 0) {
			diag(n, "alloc cannot size %T", n->t);
			return 1;
		}

		n->left = dupn(n);
		n->type = OASGN;
		n->t = at(TIND, builtype[TVOID]);
		n->right = an(OCALL, dupn(alf), cons);
		n->right->t = n->t;
		return 0;
	}
	return 1;
}

int
tyunalloc(Node *n)
{
	char *s;
	Node *alf, *n1;

	if(n == nil)
		return 0;

	line = n->srcline;
	srcposline = n->srcline;
	srcposcol = n->srccol;

	switch(n->type) {
	case OLIST:
		if(tyunalloc(n->left) || tyunalloc(n->right))
			return 1;
		break;
	default:
		if(typechk(n, 0))
			break;

		alf = unallocnode;
		n1 = an(OTCHKED, dupn(n), nil);
		switch(n->t->type) {
		case TCHANNEL:
			alf = chunallocnode;
			break;
		case TPOLY:
			n1->left->t = polyshape;
			n1 = an(ODOT, n1, nil);
			n1->sym = polyptr;
			break;
		case TIND:
			break;
		default:
			s = "";
			if(n->sym && n->sym->name)
				s = n->sym->name;
				diag(n, "bad type for unalloc: %T %s", n->t, s);
			return 1;
		}
		n->left = dupn(alf);
		n->right = n1;
		n->type = OCALL;
		n->t = builtype[TVOID];		
		if(typechk(n, 0))
			fatal("unalloc");
	}
	return 0;
}

int
tyvasgn(Node *n)
{
	Type *t;
	Node *l, *r;

	l = n->left;
	r = n->right;

	if(typechk(l, 0))
		return 1;
	if(chklval(l))
		return 1;
	if(typechk(r, NOUNBOX))
		return 1;

	if(r->t->subst != nil) {
		t = r->t;
		t->subst = nil;
		/* a bound adt's T member: the Type may say TINT yet carry the
		 * polyshape's size (see typepoly()) - use the real scalar */
		if(t->type == TIND)
			t = at(TIND, t->next);
		else if(((1<<t->type) & (MINTEGRAL|MFLOAT|MSFLOAT|MLFLOAT)) != 0)
			t = builtype[t->type];
		r->t = polyshape;
		r = an(OTCHKED, r, nil);
		r = an(ODOT, r, nil);
		r->sym = polyptr;
		r = an(OCONV, r, nil);
		r->t = at(TIND, t);
		r = an(OIND, r, nil);
		r->t = t;

		if(typeval(typeasgn, l->t, r->t)) {
			diag(n, "incompatible types: %T := %T", l->t, r->t);
			return 1;
		}

		if(typecmp(l->t, r->t, 5) == 0) {
			r = an(OCONV, r, nil);
			r->t = l->t;
		}

		n->right = r;
		n->type = OASGN;
		n->t = l->t;
		if(typechk(r, 0))
			fatal("tyvasgn");
		return 0;
	}

	if(l->t->type == TPOLY && r->t->type == TPOLY && l->t->sym == r->t->sym) {
		polyvasgn(n);
		return 0;
	}

	diag(n, "incompatible types: %T := %T", l->t, r->t);
	return 1;
}
