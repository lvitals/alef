/*
 * AST -> Alef IR lowering for scalar expressions and structured control
 * flow (see lower.h).  Every local and parameter lives in a stack slot and
 * is accessed with LOAD/STORE; temporaries carry values only within an
 * expression or across a join, so the IR stays free of register decisions.
 *
 * Unsupported constructs set Lower.why (lower_why()); for a backend that
 * generates from the IR that is a compile error.  The AST is read, never
 * modified.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include <stdio.h>
#include "../frontend/parl.h"
#define Extern extern
#include "../frontend/globl.h"
#include "ir.h"
#include "lower.h"

enum { Maxloops = 64, Maxargs = 256, Maxubpool = 32 };

typedef struct Local Local;
typedef struct Label Label;
typedef struct Loop Loop;
typedef struct Static Static;
typedef struct Lower Lower;

struct Local {
	Tinfo *ti;
	int slot;
};

struct Label {
	void *key;		/* Sym* of a user label, Node* of a case */
	IrBlock *block;
};

struct Loop {
	IrBlock *brk;
	IrBlock *cont;		/* nil inside a switch outside any loop */
};

/* Block-scope `static` objects get unit-unique names (dataname()). */
struct Static {
	Sym *sym;
	Tinfo *ti;
	char *name;
};

struct Lower {
	const CompilationContext *context;
	/* A `par` arm: locals live in the owner's frame, reached through
	 * `frame` (the arm's parameter) */
	Lower *owner;
	int frame;
	Type *rettype;		/* AST return type of the function */
	IrModule *m;
	IrFunction *f;
	IrBlock *b;
	char why[160];

	Local *locals;
	int nlocals, caplocals;
	Label *labels;
	int nlabels, caplabels;
	Loop loops[Maxloops];
	int nloops;

	/* va_list parameters: their slot holds a pointer to the caller's
	 * va_list (an array type decays), not the object itself */
	Tinfo *valistparams[8];
	int nvalistparams;

	/* Alef `raise` without a name: the latest rescue block, in text order */
	IrBlock *currescue;

	/* Alef tuple unpacking: OREGISTER is the right-hand aggregate's
	 * address (mkasgn() in type3.c), innermost last */
	int tuplebase[8];
	int ntuplebase;

	/* AST aggregate type -> its IR descriptor, in this function's module */
	struct { Type *t; IrAggregate *agg; } *aggs;
	int naggs, capaggs;

	/* -fsanitize=null: an OIND address() is now taken to store through */
	int ubstore;
	/* -fsanitize=float-cast-overflow: the expression a conversion is for */
	Node *ubwhere;
	/* -fsanitize=: scratch temporaries and slots of the checks, reused by
	 * each check (ubbegin()) - the backends give every temporary its own
	 * stack slot, and a check-per-operation function would grow its frame
	 * by a few words per operation (deep recursion overflows the stack) */
	int ubpool[IR_FX + 1][Maxubpool];
	int ubnpool[IR_FX + 1], ubused[IR_FX + 1];
	int ubslots[Maxubpool];
	unsigned long ubslotsize[Maxubpool];
	int ubnslots, ubusedslots;
};

/*
 * Each function is lowered into its own module, with declarations for what
 * it references: nothing consumes a whole unit yet (phase 6), and callees
 * defined later in the file cannot retroactively re-type earlier calls.
 * Static names are unit-wide so they match the backends' spelling.
 */
static Static *statics;
static int nstatics, capstatics;

/* strdat up to here has been handed to the backend (lower_strings()) */
static String *stringsdone;

static int lowered, fellback, dumped;
static char lastwhy[160];

static void*
grow(void *p, int *cap, int need, int elem)
{
	if(need <= *cap)
		return p;
	*cap = *cap ? *cap * 2 : 16;
	while(*cap < need)
		*cap *= 2;
	p = realloc(p, (ulong)*cap * elem);
	if(p == nil)
		fatal("IR lowering: out of memory");
	return p;
}

/* Record the first reason this function cannot be lowered. */
static int
unsupported(Lower *L, Node *n, char *what)
{
	if(L->why[0] == 0) {
		if(n != nil)
			snprint(L->why, sizeof L->why, "%s (%s, line %ld)", what,
				treeop[(uchar)n->type], n->srcline);
		else
			snprint(L->why, sizeof L->why, "%s", what);
	}
	return IR_NONE;
}

static int
failed(Lower *L)
{
	return L->why[0] != 0;
}

/* Types. */

static int
isunsigned(Type *t)
{
	return t != nil && ((1 << t->type) & MUNSIGNED) != 0;
}

static IrSign
signof(Type *t)
{
	return isunsigned(t) ? IR_UNSIGNED : IR_SIGNED;
}

static IrType
inttype(int size)
{
	switch(size) {
	case 1:	return IR_I8;
	case 2:	return IR_I16;
	case 4:	return IR_I32;
	case 8:	return IR_I64;
	}
	return IR_VOID;
}

/* IR type of a scalar AST type; IR_VOID (and a reason) otherwise. */
static IrType
irtype(Lower *L, Type *t, Node *where)
{
	IrType r;

	if(t == nil) {
		unsupported(L, where, "untyped node");
		return IR_VOID;
	}
	switch(t->type) {
	case TVOID:
		return IR_VOID;
	case TIND:
		return IR_PTR;
	case TCHANNEL:
		/* a handle to a runtime channel object */
		if(L->context->target_info->channel_size == L->context->target_info->pointer_size)
			return IR_PTR;
		break;
	case TFLOAT:
	case TSFLOAT:
		if(t->size == 8)
			return IR_F64;
		if(t->size == 4)
			return IR_F32;
		break;
	case TLFLOAT:
		/* the target's extended format, unless the data model makes
		 * long double plain double */
		if(L->context->target_info->long_double_size > L->context->target_info->double_size)
			return IR_FX;
		return IR_F64;
	case TLINT:
	case TLUINT:
	case TCLONG:
	case TCULONG:
	case TINT:
	case TUINT:
	case TSINT:
	case TSUINT:
	case TCHAR:
	case TSCHAR:
		/* types built by at(TINT, 0) carry no size yet: the data
		 * model's builtin for the same kind has it */
		r = inttype(t->size > 0 ? t->size :
			builtype[t->type] != nil ? builtype[t->type]->size : 0);
		if(r != IR_VOID)
			return r;
		break;
	}
	unsupported(L, where, smprint("type %T (size %d)", t, t->size));
	return IR_VOID;
}

/* An integer type as wide as a pointer, for pointer differences. */
static IrType
intptrtype(Lower *L)
{
	return inttype(L->context->target_info->pointer_size);
}

/* A branch condition's truth value: C int, whose width is the target's. */
static IrType
truthtype(Lower *L)
{
	return inttype(L->context->target_info->int_size);
}

/* The frontend's layout alignment, including _Alignas / aligned(N). */
static unsigned
alignof(Type *t)
{
	unsigned a;

	a = t != nil ? layoutalign(t) : 1;
	if(a == 0)
		a = 1;
	while(a & (a - 1))
		a &= a - 1;
	return a;
}

/* Blocks. */

static int
terminated(IrBlock *b)
{
	return b == nil || (b->last != nil && ir_is_terminator(b->last->op));
}

/* The block to append to; code after a terminator opens an unreachable one. */
static IrBlock*
cur(Lower *L)
{
	if(terminated(L->b))
		L->b = ir_block_new(L->f);
	return L->b;
}

/* Continue in nb, falling through from the current block if it is open. */
static void
openblock(Lower *L, IrBlock *nb)
{
	if(L->b != nil && !terminated(L->b))
		ir_jump(L->b, nb);
	L->b = nb;
}

static void
jumpto(Lower *L, IrBlock *target)
{
	ir_jump(cur(L), target);
}

static IrBlock*
labelblock(Lower *L, void *key)
{
	int i;

	for(i = 0; i < L->nlabels; i++)
		if(L->labels[i].key == key)
			return L->labels[i].block;
	L->labels = grow(L->labels, &L->caplabels, L->nlabels + 1, sizeof L->labels[0]);
	L->labels[L->nlabels].key = key;
	L->labels[L->nlabels].block = ir_block_new(L->f);
	return L->labels[L->nlabels++].block;
}

/* Values. */

/* dst = src, both temporaries of `type` (a same-type CAST is a copy). */
static void
copy(Lower *L, int dst, int src, IrType type)
{
	IrInst *i;

	i = ir_emit(cur(L), IR_CAST, type);
	i->dst = dst;
	i->a = src;
}

static int
zero(Lower *L, IrType type)
{
	if(type == IR_FX)
		return ir_const_fx(cur(L), 0, nil);
	if(type == IR_F32 || type == IR_F64)
		return ir_const_float(cur(L), type, 0);
	return ir_const_int(cur(L), type, 0);
}

static IrType
temptype(Lower *L, int t)
{
	if(t < 0 || t >= L->f->ntemps)
		return IR_VOID;
	return L->f->temps[t];
}

static void ubbool(Lower *L, Node *n, int v);
static void ubfloatcast(Lower *L, int v, Type *from, IrType to, Type *tot);
static void ubunreachable(Lower *L, Node *n);

/*
 * Convert temporary v (of AST type `from`) to IR type `to`, whose AST type
 * is `tot` (nil: same signedness as `from`).
 */
static int
convert(Lower *L, int v, Type *from, IrType to, Type *tot)
{
	IrType have;

	have = temptype(L, v);
	if(failed(L) || have == to || to == IR_VOID)
		return v;
	if(ir_type_is_float(have) && to == IR_PTR)
		return unsupported(L, nil, "float to pointer conversion");
	if(have == IR_PTR && ir_type_is_float(to))
		return unsupported(L, nil, "pointer to float conversion");
	/* float->int takes the result's signedness; everything else the source's */
	if(ir_type_is_float(have) && !ir_type_is_float(to)) {
		ubfloatcast(L, v, from, to, tot);
		return ir_cast(cur(L), to, signof(tot != nil ? tot : from), v);
	}
	return ir_cast(cur(L), to, signof(from), v);
}

static int
islocalname(Node *n)
{
	Type *t;

	if(n->ti == nil || (n->ti->class != Automatic && n->ti->class != Parameter))
		return 0;
	/* `void f(int);` inside a block declares a function with linkage, not
	 * a local object, though the frontend files it as Automatic */
	t = n->ti->t != nil ? n->ti->t : n->t;
	return t == nil || t->type != TFUNC || n->ti->class == Parameter;
}

/* A C99 VLA local: its slot holds a pointer to the array (OVLA). */
static int
isvla(Node *n)
{
	Type *t;

	t = n->ti != nil && n->ti->t != nil ? n->ti->t : n->t;
	return t != nil && t->type == TARRAY && t->size == 0 && t->dcltree != nil;
}

static int
localslot(Lower *L, Node *n)
{
	Type *t;
	int i;

	if(L->owner != nil)
		return localslot(L->owner, n);
	for(i = 0; i < L->nlocals; i++)
		if(L->locals[i].ti == n->ti)
			return L->locals[i].slot;
	if(isvla(n)) {
		L->locals = grow(L->locals, &L->caplocals, L->nlocals + 1, sizeof L->locals[0]);
		L->locals[L->nlocals].ti = n->ti;
		L->locals[L->nlocals].slot = ir_slot(L->f,
			L->context->target_info->pointer_size, L->context->target_info->pointer_align);
		return L->locals[L->nlocals++].slot;
	}
	t = n->ti->t != nil ? n->ti->t : n->t;
	if(t == nil || t->size <= 0)
		return unsupported(L, n, "local without a size");
	L->locals = grow(L->locals, &L->caplocals, L->nlocals + 1, sizeof L->locals[0]);
	L->locals[L->nlocals].ti = n->ti;
	L->locals[L->nlocals].slot = ir_slot(L->f, t->size, alignof(t));
	return L->locals[L->nlocals++].slot;
}

/* A local's slot address; in a `par` arm, the owner's slot via its frame. */
static int
localaddr(Lower *L, Node *n)
{
	IrInst *in;
	int slot;

	slot = localslot(L, n);
	if(L->owner == nil || failed(L))
		return ir_address_slot(cur(L), slot);
	in = ir_emit(cur(L), IR_ADDRESS, IR_PTR);
	in->dst = ir_temp(L->f, IR_PTR);
	in->slot = slot;
	in->slotowner = L->owner->f;
	in->a = L->frame;
	return in->dst;
}

/* lowerpar()'s `__alef_frame`: the frame the arms share. */
static int
framevalue(Lower *L)
{
	IrInst *in;

	if(L->owner != nil)
		return L->frame;
	in = ir_emit(cur(L), IR_FRAME, IR_PTR);
	in->dst = ir_temp(L->f, IR_PTR);
	return in->dst;
}

static int
nodeclass(Node *n)
{
	if(n->ti != nil)
		return n->ti->class;
	return n->t != nil ? n->t->class : 0;
}

/*
 * Unit-unique data name.  File-scope objects keep their own name (C allows
 * one per spelling there, `static` or not); a block-scope `static` gets
 * `.static.<name>.<n>`, which no source identifier can spell.
 */
static char*
dataname(Node *n)
{
	String *s;
	int i, duplicate;

	if(nodeclass(n) != Internal || (n->ti != nil && n->ti->block == 0))
		return n->sym->name;
	for(s = strdat; s != nil; s = s->next)
		if(s->n.sym == n->sym)
			return n->sym->name;
	duplicate = 0;
	for(i = 0; i < nstatics; i++) {
		if(statics[i].sym == n->sym && statics[i].ti == n->ti)
			return statics[i].name;
		if(statics[i].sym == n->sym)
			duplicate++;
	}
	statics = grow(statics, &capstatics, nstatics + 1, sizeof statics[0]);
	statics[nstatics].sym = n->sym;
	statics[nstatics].ti = n->ti;
	statics[nstatics].name = smprint(".static.%s.%d", n->sym->name, duplicate);
	return statics[nstatics++].name;
}

/* The IR linkage of a symbol of storage class `class`. */
static IrLinkage
linkage(int class)
{
	switch(class) {
	case Internal:
		return IR_LOCAL;
	case Global:
		return IR_EXPORT;
	}
	return IR_EXTERN;
}

/*
 * A declaration of data this function refers to: its size, alignment and
 * linkage in the unit (lower_global_data() defines it, in its own module).
 */
static IrGlobal*
global(Lower *L, Node *n)
{
	IrGlobal *g;
	char *name;
	Type *t;

	name = dataname(n);
	g = ir_global_find(L->m, name);
	if(g != nil)
		return g;
	if(ir_function_find(L->m, name) != nil) {
		unsupported(L, n, "data and function share a name");
		return nil;
	}
	t = n->t;
	g = ir_global_new(L->m, name, linkage(nodeclass(n)),
		t != nil && t->size > 0 ? t->size : 0, alignof(t), nil);
	/* a struct use keeps its tls mark only on the Tinfo's type */
	g->tls = (t != nil && t->tls) || (n->ti != nil && n->ti->t != nil && n->ti->t->tls);
	return g;
}

static int isaggregate(Type *t);
static IrAggregate *aggregate(Lower *L, Type *t, Node *where);

/*
 * Callee declaration: variadic without fixed parameters unless defined
 * here.  A name that is not typed as a function (an implicit or method
 * name) returns `callt`, the call's own type.
 */
/* the named parameters of a prototype's list; *dots: it ends in `...` */
static int
namedparams(Node *n, int *dots)
{
	if(n == nil)
		return 0;
	if(n->type == OLIST)
		return namedparams(n->left, dots) + namedparams(n->right, dots);
	if(n->type == OVARARG) {
		*dots = 1;
		return 0;
	}
	if(n->t != nil && n->t->type == TVOID)
		return 0;
	return 1;
}

/* IrFunction.varargfrom of a C function type */
static int
varargfrom(Type *t)
{
	int n, dots;

	if(t == nil || t->type != TFUNC || t->proto == nil)
		return -1;
	dots = 0;
	n = namedparams(t->proto->left, &dots);
	return dots ? n : -1;
}

static IrFunction*
function(Lower *L, Node *n, Type *callt)
{
	IrFunction *f;
	IrType ret;
	Type *rt;

	f = ir_function_find(L->m, n->sym->name);
	if(f != nil)
		return f;
	if(ir_global_find(L->m, n->sym->name) != nil) {
		unsupported(L, n, "data and function share a name");
		return nil;
	}
	rt = n->t != nil && n->t->type == TFUNC ? n->t->next : callt;
	/* a parametrised ADT's method returning its type parameter: the
	 * declared integer kind carries the poly size; the call knows */
	if(rt != nil && callt != nil && ((1 << rt->type) & MINTEGRAL) != 0 &&
	   inttype(rt->size) == IR_VOID && rt->size > 0)
		rt = callt;
	if(rt == nil) {
		unsupported(L, n, "function without a type");
		return nil;
	}
	ret = isaggregate(rt) ? IR_VOID : irtype(L, rt, n);
	if(failed(L))
		return nil;
	f = ir_function_new(L->m, n->sym->name, IR_EXTERN, ret, 1);
	f->regparm = declregparm(n->sym->name);
	f->varargfrom = varargfrom(n->t);
	f->retsign = signof(rt);
	if(isaggregate(rt))
		f->retaggr = aggregate(L, rt, n);
	return f;
}

static int rvalue(Lower *L, Node *n);
static int valistaddr(Lower *L, Node *n);
static int flatten(Node *n, Node **v, int *count, int max);
static void stmt(Lower *L, Node *n);
static Node *blockresult(Node *n);
static int address(Lower *L, Node *n);
static void ubnull(Lower *L, Node *n, int p, int kind);
static int lowerasm(Lower *L, Node *n);
static int assign(Lower *L, Node *n);
static void effect(Lower *L, Node *n);
static void cond(Lower *L, Node *n, IrBlock *yes, IrBlock *no);
static void stmt(Lower *L, Node *n);

static Node*
stripconv(Node *n)
{
	while(n != nil && (n->type == OCONV || n->type == OCAST))
		n = n->left;
	return n;
}

/* Address of an lvalue (or of a function designator). */
static int
address(Lower *L, Node *n)
{
	IrGlobal *g;
	IrFunction *f;

	if(n == nil)
		return unsupported(L, nil, "missing lvalue");
	switch(n->type) {
	case ONAME:
		if(n->sym == nil)
			return unsupported(L, n, "unnamed object");
		if(islocalname(n) && isvla(n))	/* the array OVLA allocated */
			return ir_load(cur(L), IR_PTR, localaddr(L, n));
		if(islocalname(n))	/* a register-pinned local too: GNU binds it
					 * only at asm operands (lowerasm()) */
			return localaddr(L, n);
		if(n->t != nil && n->t->type == TFUNC) {
			f = function(L, n, nil);
			return f != nil ? ir_address_function(cur(L), f) : IR_NONE;
		}
		g = global(L, n);
		return g != nil ? ir_address_global(cur(L), g) : IR_NONE;
	case OIND: {
		int p, store;

		store = L->ubstore;
		L->ubstore = 0;
		p = rvalue(L, n->left);
		ubnull(L, n, p, store);
		return p;
	}
	case OBLOCK:
		/* typeof/poly helper blocks: statements, then the lvalue */
		stmt(L, n->left);
		if(blockresult(n) == nil)
			return unsupported(L, n, "block lvalue without a result");
		return address(L, blockresult(n));
	}
	return unsupported(L, n, "lvalue");
}

static int
isscalar(Type *t)
{
	return t != nil && ((1 << t->type) & (MSCALAR|MCHANNEL)) != 0;
}

static int
isvalist(Type *t)
{
	return t != nil && t->type == TAGGREGATE &&
		((t->tag != nil && strcmp(t->tag->name, "va_list") == 0) ||
		 (t->origtag != nil && strcmp(t->origtag->name, "va_list") == 0));
}

static int
isvalistparam(Lower *L, Node *n)
{
	int i;

	if(n->type != ONAME || n->ti == nil)
		return 0;
	for(i = 0; i < L->nvalistparams; i++)
		if(L->valistparams[i] == n->ti)
			return 1;
	return 0;
}

/* The address of the va_list object an expression names. */
static int
valistaddr(Lower *L, Node *n)
{
	if(n == nil || !isvalist(n->t))
		return unsupported(L, n, "va_list operand");
	if(isvalistparam(L, n))
		return ir_load(cur(L), IR_PTR, address(L, n));
	return address(L, n);
}

/* By-value aggregates; an Alef poly value is one too: the fat pointer
 * {pointer, type signature} laid out as polyshape. */
static int
isaggregate(Type *t)
{
	return t != nil && ((1 << t->type) & (MAGGREGATE|MUNION|MADT|MPOLY)) != 0;
}

enum { Maxleaves = 64 };

/* Scalar leaves of t at `base`, as the backends' ABI code needs them. */
static int
leaves(Lower *L, Type *t, unsigned long base, IrField *v, int *n)
{
	Type *m;
	long i, count;
	IrType it;

	switch(t->type) {
	case TPOLY:
		if(polyshape == nil || polyshape->type == TPOLY)
			return unsupported(L, nil, "poly layout"), 0;
		return leaves(L, polyshape, base, v, n);
	case TAGGREGATE:
	case TUNION:
	case TADT:
		for(m = t->next; m != nil; m = m->member) {
			if(m->type == TFUNC)
				continue;
			if(!leaves(L, m, base + m->offset, v, n))
				return 0;
		}
		return 1;
	case TARRAY:
		if(t->next == nil || t->next->size <= 0)
			return 1;
		count = t->size / t->next->size;
		for(i = 0; i < count; i++)
			if(!leaves(L, t->next, base + i * t->next->size, v, n))
				return 0;
		return 1;
	}
	if(t->size <= 0)
		return 1;
	it = irtype(L, t, nil);
	if(failed(L))
		return 0;
	if(*n >= Maxleaves) {
		(*n)++;
		return 1;
	}
	v[*n].offset = base;
	v[*n].type = it;
	(*n)++;
	return 1;
}

/* The IR descriptor of a by-value aggregate type (cached per function). */
static IrAggregate*
aggregate(Lower *L, Type *t, Node *where)
{
	IrField v[Maxleaves];
	IrAggregate *a;
	int i, n;

	for(i = 0; i < L->naggs; i++)
		if(L->aggs[i].t == t)
			return L->aggs[i].agg;
	if(!isaggregate(t) || t->size <= 0) {
		unsupported(L, where, "aggregate shape");
		return nil;
	}
	if((t->tag != nil && strcmp(t->tag->name, "va_list") == 0) ||
	   (t->origtag != nil && strcmp(t->origtag->name, "va_list") == 0)) {
		unsupported(L, where, "va_list value");
		return nil;
	}
	n = 0;
	if(!leaves(L, t, 0, v, &n))
		return nil;
	if(n > Maxleaves) {
		if(t->size <= 16) {
			unsupported(L, where, "aggregate layout");
			return nil;
		}
		n = 0;	/* a large aggregate is described by its size alone */
	}
	/* one descriptor per layout: struct types are often copied */
	for(a = L->m->aggregates; a != nil; a = a->next) {
		IrAggregate probe;

		probe.size = t->size;
		probe.align = alignof(t);
		probe.fields = v;
		probe.nfields = n;
		if(ir_aggregate_equal(a, &probe))
			break;
	}
	if(a == nil)
		a = ir_aggregate_new(L->m, t->size, alignof(t), v, n);
	L->aggs = grow(L->aggs, &L->capaggs, L->naggs + 1, sizeof L->aggs[0]);
	L->aggs[L->naggs].t = t;
	L->aggs[L->naggs].agg = a;
	L->naggs++;
	return a;
}

/* A fresh stack temporary for an aggregate value; its address. */
static int
aggtemp(Lower *L, IrAggregate *a)
{
	return ir_address_slot(cur(L), ir_slot(L->f, a->size, a->align));
}

static int
loadlvalue(Lower *L, Node *n, int ptr)
{
	IrType t;

	if(!isscalar(n->t))
		return unsupported(L, n, "aggregate value");
	t = irtype(L, n->t, n);
	if(failed(L))
		return IR_NONE;
	ptr = ir_load(cur(L), t, ptr);
	ubbool(L, n, ptr);
	return ptr;
}

static int
constant(Lower *L, Node *n)
{
	IrType t;

	if(n->ubmark == Ubunreachable)
		ubunreachable(L, n);
	t = irtype(L, n->t, n);
	if(failed(L) || t == IR_VOID)	/* `(void)0` folds to a void constant */
		return IR_NONE;
	if(t == IR_FX)	/* aux: the lexer's exact value, in the target's format */
		return ir_const_fx(cur(L), n->fval, n->aux);
	if(ir_type_is_float(t))
		return ir_const_float(cur(L), t, n->fval);
	return ir_const_int(cur(L), t, (uvlong)(vlong)n->ival);
}

/*
 * -fsanitize= (CodegenOptions.sanitize).  An operation of C source whose
 * undefined behavior a check can see is followed by that check; when it
 * fails, the program calls __ubsan_handle_<what>[_abort](data, values...)
 * of the common UBSan runtime ABI, and with a recoverable check carries on
 * with the operation as written.  `data` is a writable record (the runtime
 * marks a reported location): SourceLocation {file, u32 line, u32 column}
 * followed by the check's TypeDescriptor pointers {u16 kind, u16 info,
 * name} and its own bytes.  A value that fits a pointer is passed in one,
 * a wider value by its address.  Descriptors and file names are defined
 * once per unit, by the first function module that uses them.
 */
typedef struct UbName UbName;
struct UbName {
	char *key;
	char *name;
	UbName *next;
};
static UbName *ubnames;
static int nubdata;

static int
ubsan(Lower *L, unsigned check)
{
	return cmode && (L->context->codegen.sanitize & check) != 0;
}

static unsigned
ubptrsize(Lower *L)
{
	return L->context->target_info->pointer_size;
}

/* A scratch temporary of type t for the check being emitted. */
static int
ubtemp(Lower *L, IrType t)
{
	int k;

	k = L->ubused[t]++;
	if(k >= Maxubpool)
		return ir_temp(L->f, t);
	if(k >= L->ubnpool[t]) {
		L->ubpool[t][k] = ir_temp(L->f, t);
		L->ubnpool[t] = k + 1;
	}
	return L->ubpool[t][k];
}

/* A new check: its scratch temporaries and slots start over. */
static void
ubbegin(Lower *L)
{
	memset(L->ubused, 0, sizeof L->ubused);
	L->ubusedslots = 0;
}

static IrInst*
ubemit(Lower *L, IrOp op, IrType t)
{
	IrInst *i;

	i = ir_emit(cur(L), op, t);
	i->dst = ubtemp(L, t);
	return i;
}

static int
ubk(Lower *L, IrType t, int64_t v)
{
	IrInst *i;

	i = ubemit(L, IR_CONST, t);
	i->imm = ir_type_bits(t) >= 64 || t == IR_PTR ? (uint64_t)v :
		(uint64_t)v & (((uint64_t)1 << ir_type_bits(t)) - 1);
	return i->dst;
}

static int
ubkf(Lower *L, IrType t, double v)
{
	IrInst *i;

	i = ubemit(L, IR_CONST, t);
	i->fimm = v;
	return i->dst;
}

/*
 * An fx constant -(2^e + 1), which no double holds: the frontend's long
 * double is x87 extended (TLFLOAT), a 64-bit mantissa with its integer bit
 * then a sign and 15-bit exponent, in 16 bytes.
 */
static void ubput(unsigned char *b, unsigned long v, int n);

static int
ubkfxmin1(Lower *L, int e)
{
	IrInst *i;

	i = ubemit(L, IR_CONST, IR_FX);
	i->fimm = -(double)((uint64_t)1 << e);
	i->fxbits = mallocz(16, 1);
	if(i->fxbits == nil)
		fatal("IR lowering: out of memory");
	ubput(i->fxbits, 1, 4);
	ubput(i->fxbits + 4, 0x80000000u, 4);
	ubput(i->fxbits + 8, 0x8000 | (16383 + e), 2);
	return i->dst;
}

static int
ubbin(Lower *L, IrOp op, IrSign sign, int x, int y)
{
	IrInst *i;

	i = ubemit(L, op, temptype(L, x));
	i->sign = sign;
	i->a = x;
	i->b = y;
	return i->dst;
}

static int
ubcast(Lower *L, IrType t, IrSign sign, int v)
{
	IrInst *i;

	i = ubemit(L, IR_CAST, t);
	i->sign = sign;
	i->a = v;
	return i->dst;
}

static int
ubaddrg(Lower *L, IrGlobal *g)
{
	IrInst *i;

	i = ubemit(L, IR_ADDRESS, IR_PTR);
	i->global = g;
	return i->dst;
}

static int
ubload(Lower *L, IrType t, int p)
{
	IrInst *i;

	i = ubemit(L, IR_LOAD, t);
	i->a = p;
	return i->dst;
}

/* A scratch stack slot of `size` bytes (and alignment). */
static int
ubslot(Lower *L, unsigned long size)
{
	int k;

	for(k = L->ubusedslots; k < L->ubnslots; k++)
		if(L->ubslotsize[k] == size)
			break;
	if(k < L->ubnslots && k == L->ubusedslots) {
		L->ubusedslots++;
		return L->ubslots[k];
	}
	if(L->ubnslots >= Maxubpool || L->ubusedslots != L->ubnslots)
		return ir_slot(L->f, size, size);
	L->ubslots[L->ubnslots] = ir_slot(L->f, size, size);
	L->ubslotsize[L->ubnslots++] = size;
	L->ubusedslots++;
	return L->ubslots[L->ubnslots - 1];
}

static int
ubaddrs(Lower *L, int slot)
{
	IrInst *i;

	i = ubemit(L, IR_ADDRESS, IR_PTR);
	i->slot = slot;
	return i->dst;
}

static void
ubput(unsigned char *b, unsigned long v, int n)
{
	int i;

	for(i = 0; i < n; i++)
		b[i] = (unsigned char)(v >> (8*i));	/* every target is little-endian */
}

/* Unit-local constant data `key` stands for: defined here on first use. */
static IrGlobal*
ubshared(Lower *L, char *key, unsigned char *init, unsigned long size, unsigned align)
{
	UbName *u;
	IrGlobal *g;

	for(u = ubnames; u != nil; u = u->next)
		if(strcmp(u->key, key) == 0) {
			g = ir_global_find(L->m, u->name);
			return g != nil ? g : ir_global_new(L->m, u->name, IR_LOCAL, size, align, nil);
		}
	u = malloc(sizeof *u);
	if(u == nil)
		fatal("IR lowering: out of memory");
	u->key = strdup(key);
	u->name = smprint(".ubsan.%d", nubdata++);
	u->next = ubnames;
	ubnames = u;
	g = ir_global_new(L->m, u->name, IR_LOCAL, size, align, init);
	g->defined = 1;
	g->has_initializer = 1;
	g->readonly = 1;
	return g;
}

/* The C spelling of an integer type the runtime prints. */
static char*
ubintname(Lower *L, Type *t)
{
	const TargetInfo *ti;
	int u;

	ti = L->context->target_info;
	u = isunsigned(t);
	if(t->type == TCHAR)
		return "char";
	if(t->type == TSCHAR)
		return "signed char";
	if((unsigned)t->size == ti->short_size && ti->short_size != ti->int_size)
		return u ? "unsigned short" : "short";
	if((unsigned)t->size == ti->int_size)
		return u ? "unsigned int" : "int";
	if(t->longlong)
		return u ? "unsigned long long" : "long long";
	if((unsigned)t->size == ti->long_size)
		return u ? "unsigned long" : "long";
	return u ? "unsigned long long" : "long long";
}

/* The C spelling of t, as the runtime prints it (`int *`, `char[4]`). */
static void
ubtypename(Lower *L, Type *t, char *buf, int n)
{
	char inner[128];
	Sym *tag;

	if(t == nil) {
		snprint(buf, n, "<unknown>");
		return;
	}
	if(t->isbool) {
		snprint(buf, n, "_Bool");
		return;
	}
	if(((1 << t->type) & MINTEGRAL) != 0) {
		snprint(buf, n, "%s", ubintname(L, t));
		return;
	}
	tag = t->origtag != nil ? t->origtag : t->tag;
	switch(t->type) {
	case TFLOAT:
	case TSFLOAT:
	case TLFLOAT:
		snprint(buf, n, "%s", t->type == TLFLOAT ? "long double" :
			t->size == 4 ? "float" : "double");
		return;
	case TVOID:
		snprint(buf, n, "void");
		return;
	case TIND:
		ubtypename(L, t->next, inner, sizeof inner);
		snprint(buf, n, "%s%s*", inner, inner[strlen(inner)-1] == '*' ? "" : " ");
		return;
	case TARRAY:
		ubtypename(L, t->next, inner, sizeof inner);
		if(t->next != nil && t->next->size > 0 && t->size > 0)
			snprint(buf, n, "%s[%ld]", inner, (long)(t->size / t->next->size));
		else
			snprint(buf, n, "%s[]", inner);
		return;
	case TAGGREGATE:
	case TUNION:
		snprint(buf, n, "%s %s", t->type == TUNION ? "union" : "struct",
			tag != nil ? tag->name : "(anonymous)");
		return;
	case TFUNC:
		snprint(buf, n, "function");
		return;
	}
	snprint(buf, n, "%T", t);
}

/* TypeDescriptor {u16 kind, u16 info, char name[]} of `t`. */
static IrGlobal*
ubtype(Lower *L, Type *t)
{
	unsigned char b[4 + 128];
	char name[128], key[160];
	unsigned kind, info, bits;
	int n;

	kind = 0xffff;	/* unknown: printed by name only */
	info = 0;
	if(t != nil && ((1 << t->type) & MINTEGRAL) != 0 && inttype(t->size) != IR_VOID) {
		kind = 0;
		for(bits = 0; (8u << bits) < (unsigned)t->size * 8; bits++)
			;
		info = (bits + 3) << 1 | (!isunsigned(t) && !t->isbool);
	} else if(t != nil && ((1 << t->type) & (MFLOAT|MSFLOAT|MLFLOAT)) != 0) {
		kind = 1;
		info = t->type == TLFLOAT ? 80 : t->size * 8;
	}
	ubtypename(L, t, name, sizeof name);
	n = strlen(name) + 1;
	ubput(b, kind, 2);
	ubput(b + 2, info, 2);
	memmove(b + 4, name, n);
	snprint(key, sizeof key, "type %ud %ud %s", kind, info, name);
	return ubshared(L, key, b, 4 + n, 2);
}

/*
 * The source lines of a file -fsanitize= reports point into, to find the
 * column of a construct of the preprocessed line in the line as written.
 */
typedef struct UbSource UbSource;
struct UbSource {
	char *name;
	char *text;		/* lines NUL-separated */
	char **lines;
	long nlines;
	UbSource *next;
};
static UbSource *ubsources;

static char*
ubsrcline(char *path, unsigned long lineno)
{
	UbSource *u;
	FILE *f;
	long n, cap, k;
	int c;

	for(u = ubsources; u != nil; u = u->next)
		if(strcmp(u->name, path) == 0)
			break;
	if(u == nil) {
		u = mallocz(sizeof *u, 1);
		if(u == nil)
			fatal("IR lowering: out of memory");
		u->name = strdup(path);
		u->next = ubsources;
		ubsources = u;
		f = fopen(path, "r");
		if(f != nil) {
			n = 0;
			cap = 4096;
			u->text = malloc(cap);
			while(u->text != nil && (c = getc(f)) != EOF) {
				if(n + 2 >= cap) {
					cap *= 2;
					u->text = realloc(u->text, cap);
					if(u->text == nil)
						break;
				}
				u->text[n++] = c == '\n' ? 0 : c;
			}
			fclose(f);
			if(u->text != nil) {
				u->text[n++] = 0;
				for(k = 0; k < n; k++)
					if(u->text[k] == 0)
						u->nlines++;
				u->lines = malloc((u->nlines + 1) * sizeof u->lines[0]);
				if(u->lines != nil) {
					u->lines[0] = u->text;
					for(k = 0, c = 1; k < n - 1; k++)
						if(u->text[k] == 0)
							u->lines[c++] = u->text + k + 1;
				} else
					u->nlines = 0;
			}
		}
	}
	if(lineno == 0 || (long)lineno > u->nlines)
		return nil;
	return u->lines[lineno - 1];
}

/* Past blanks and same-line comments: what cpp turns into one space. */
static int
ubblank(char *o, int j)
{
	for(;;) {
		while(o[j] == ' ' || o[j] == '\t' || o[j] == '\r' || o[j] == '\f' || o[j] == '\v')
			j++;
		if(o[j] != '/' || o[j+1] != '*')
			return j;
		j += 2;
		while(o[j] != 0 && (o[j] != '*' || o[j+1] != '/'))
			j++;
		if(o[j] == 0)
			return j;
		j += 2;
	}
}

/*
 * The column, in source line `o`, of what is at column `col` of the
 * preprocessed line `c`; 0 when the two differ before it (a macro
 * expansion).  cpp keeps each line's first token at its column (a tab
 * counts one) and turns any other run of blanks or comments into one
 * space.
 */
static unsigned
ubmapcolumn(char *c, char *o, int col)
{
	int i, j, target;

	target = col - 1;
	if(target < 0 || target >= (int)strlen(c))
		return 0;
	for(i = 0; c[i] == ' ' || c[i] == '\t'; i++)
		;
	if(i > target || i >= (int)strlen(o))
		return 0;
	j = i;
	if(ubblank(o, 0) != j)
		return 0;
	while(i < target) {
		if(c[i] == ' ' || c[i] == '\t') {
			while(c[i] == ' ' || c[i] == '\t')
				i++;
			j = ubblank(o, j);
			continue;
		}
		if(o[j] != c[i])
			return 0;
		i++;
		j++;
	}
	if(o[j] != c[i])
		return 0;
	return j + 1;
}

/*
 * The file name (a NUL-terminated string), line and column of node n
 * (whose AST line is `srcline`).
 */
static IrGlobal*
ubfile(Lower *L, Node *n, long srcline, unsigned long *lineno, unsigned *column)
{
	char *pos, *sp, *colon, *c, *o, key[600];
	IrGlobal *g;

	pos = smprint("%L", srcline);
	/* innermost first: "file:line: outer:line:" */
	sp = strchr(pos, ' ');
	if(sp != nil)
		*sp = 0;
	if(*pos != 0 && pos[strlen(pos) - 1] == ':')
		pos[strlen(pos) - 1] = 0;
	*lineno = 0;
	colon = strrchr(pos, ':');
	if(colon != nil) {
		*colon = 0;
		*lineno = strtoul(colon + 1, nil, 10);
	}
	if(*pos == 0)
		strcpy(pos, "<unknown>");
	*column = 0;
	if(n != nil && n->srccol > 0 && n->srcline == srcline &&
	   (c = cppline(srcline)) != nil && (o = ubsrcline(pos, *lineno)) != nil)
		*column = ubmapcolumn(c, o, n->srccol);
	snprint(key, sizeof key, "file %s", pos);
	g = ubshared(L, key, (unsigned char*)pos, strlen(pos) + 1, 1);
	free(pos);
	return g;
}

/*
 * The record of the check at n: SourceLocation, the descriptors of
 * types[0..ntypes), then tail[0..ntail).
 */
static IrGlobal *ubdatatd(Lower*, Node*, IrGlobal**, int, unsigned char*, int);

static IrGlobal*
ubdata(Lower *L, Node *n, Type **types, int ntypes, unsigned char *tail, int ntail)
{
	IrGlobal *td[2];
	int i;

	for(i = 0; i < ntypes; i++)
		td[i] = ubtype(L, types[i]);
	return ubdatatd(L, n, td, ntypes, tail, ntail);
}

/* The same, with the descriptors given. */
static IrGlobal*
ubdatatd(Lower *L, Node *n, IrGlobal **td, int ntypes, unsigned char *tail, int ntail)
{
	IrGlobal *where, *g;
	unsigned char *b;
	unsigned long lineno, off, size;
	unsigned P, column;
	char *name;
	int i;

	P = ubptrsize(L);
	where = ubfile(L, n, n != nil && n->srcline > 0 ? n->srcline : L->f->line, &lineno, &column);
	off = (P + 8 + P - 1) / P * P;
	size = (off + ntypes*P + ntail + P - 1) / P * P;
	b = calloc(1, size);
	if(b == nil)
		fatal("IR lowering: out of memory");
	ubput(b + P, lineno, 4);
	ubput(b + P + 4, column, 4);	/* 0: unknown */
	if(ntail > 0)
		memmove(b + off + ntypes*P, tail, ntail);
	name = smprint(".ubsan.%d", nubdata++);
	g = ir_global_new(L->m, name, IR_LOCAL, size, P, b);
	free(name);
	free(b);
	g->defined = 1;
	g->has_initializer = 1;
	ir_global_reloc(g, 0, where->name, 0);
	for(i = 0; i < ntypes; i++)
		ir_global_reloc(g, off + i*P, td[i]->name, 0);
	return g;
}

/* The bits of float v as an integer of its width (a ValueHandle). */
static int
ubfloatbits(Lower *L, int v)
{
	IrType t;
	int slot, p;

	t = temptype(L, v);
	slot = ubslot(L, ir_type_bits(t) / 8);
	p = ubaddrs(L, slot);
	ir_store(cur(L), v, p);
	return ubload(L, t == IR_F32 ? IR_I32 : IR_I64, p);
}

/* A ValueHandle: v itself when it fits a pointer, else its address. */
static int
ubvalue(Lower *L, int v, IrSign sign)
{
	IrType t, pt;
	int slot, p;

	t = temptype(L, v);
	if(t == IR_PTR)
		return v;
	if(t == IR_FX) {	/* wider than any pointer: by address */
		slot = ubslot(L, 16);
		p = ubaddrs(L, slot);
		ir_store(cur(L), v, p);
		return p;
	}
	pt = inttype(ubptrsize(L));
	if(t == IR_F32 || (t == IR_F64 && ir_type_bits(pt) >= 64))
		return ubcast(L, pt, IR_UNSIGNED, ubfloatbits(L, v));
	if(ir_type_bits(t) <= ir_type_bits(pt))
		return ubcast(L, pt, sign, v);
	slot = ubslot(L, ir_type_bits(t) / 8);
	p = ubaddrs(L, slot);
	ir_store(cur(L), v, p);
	return p;
}

/*
 * When `fail` is non-zero: __ubsan_handle_<handler>(data, values), the
 * _abort entry unless every one of `checks` recovers.  Continues after.
 */
static void
ubreport(Lower *L, int fail, unsigned checks, char *handler, IrGlobal *data,
	int *vals, IrSign *signs, int nvals)
{
	IrBlock *bad, *ok;
	IrFunction *f;
	char *name;
	int args[4], i;

	bad = ir_block_new(L->f);
	ok = ir_block_new(L->f);
	ir_branch(cur(L), fail, bad, ok);
	L->b = bad;
	name = smprint("__ubsan_handle_%s%s", handler,
		(L->context->codegen.sanitizerecover & checks) == checks ? "" : "_abort");
	f = ir_function_find(L->m, name);
	if(f == nil)
		f = ir_function_new(L->m, name, IR_EXTERN, IR_VOID, 1);
	free(name);
	args[0] = ubaddrg(L, data);
	for(i = 0; i < nvals; i++)
		args[i+1] = ubvalue(L, vals[i], signs[i]);
	ir_call(cur(L), f, args, nvals + 1);
	openblock(L, ok);
}

static int
ubor(Lower *L, int a, int b)
{
	if(a == IR_NONE)
		return b;
	return ubbin(L, IR_OR, IR_UNSIGNED, a, b);
}

static int
ubcmp(Lower *L, IrPred pred, IrSign sign, int x, int y)
{
	IrInst *i;

	i = ubemit(L, IR_CMP, IR_I32);
	i->pred = pred;
	i->sign = sign;
	i->a = x;
	i->b = y;
	return i->dst;
}

static int
ubconst(Lower *L, int like, int64_t v)
{
	return ubk(L, temptype(L, like), v);
}

/*
 * Whether x*y overflows, for a type with no wider IR integer: with
 * r = x*y wrapped, x == -1 overflows on the minimum only, otherwise
 * r/x != y does (x != 0).
 */
static int
ubmulwide(Lower *L, int x, int y, int r, unsigned bits)
{
	IrBlock *minus1, *other, *nonzero, *join;
	int fail;

	fail = ubtemp(L, IR_I32);
	minus1 = ir_block_new(L->f);
	other = ir_block_new(L->f);
	nonzero = ir_block_new(L->f);
	join = ir_block_new(L->f);
	copy(L, fail, ubk(L, IR_I32, 0), IR_I32);
	ir_branch(cur(L), ubcmp(L, IR_EQ, IR_SIGNED, x, ubconst(L, x, -1)), minus1, other);
	L->b = minus1;
	copy(L, fail, ubcmp(L, IR_EQ, IR_SIGNED, y,
		ubconst(L, y, (int64_t)((uint64_t)1 << (bits - 1)))), IR_I32);
	jumpto(L, join);
	L->b = other;
	ir_branch(cur(L), ubcmp(L, IR_NE, IR_SIGNED, x, ubconst(L, x, 0)), nonzero, join);
	L->b = nonzero;
	copy(L, fail, ubcmp(L, IR_NE, IR_SIGNED,
		ubbin(L, IR_DIV, IR_SIGNED, r, x), y), IR_I32);
	openblock(L, join);
	return fail;
}

/* Signed x op y (ADD, SUB, MUL) of AST type t, checked for overflow. */
static int
ubsigned(Lower *L, Node *n, IrOp op, int x, int y, Type *t)
{
	IrType rt, wt;
	IrSign signs[2];
	unsigned bits;
	int r, fail, vals[2], wr;

	ubbegin(L);

	rt = temptype(L, x);
	bits = ir_type_bits(rt);
	r = IR_NONE;
	fail = IR_NONE;
	switch(op) {
	case IR_ADD:
		r = ir_binary(cur(L), IR_ADD, IR_SIGNED, x, y);
		fail = ubbin(L, IR_AND, IR_SIGNED,
			ubbin(L, IR_XOR, IR_SIGNED, x, r),
			ubbin(L, IR_XOR, IR_SIGNED, y, r));
		fail = ubcmp(L, IR_LT, IR_SIGNED, fail, ubconst(L, fail, 0));
		break;
	case IR_SUB:
		r = ir_binary(cur(L), IR_SUB, IR_SIGNED, x, y);
		fail = ubbin(L, IR_AND, IR_SIGNED,
			ubbin(L, IR_XOR, IR_SIGNED, x, y),
			ubbin(L, IR_XOR, IR_SIGNED, x, r));
		fail = ubcmp(L, IR_LT, IR_SIGNED, fail, ubconst(L, fail, 0));
		break;
	default:	/* IR_MUL */
		wt = bits <= 32 ? inttype(bits / 4) : IR_VOID;
		if(wt != IR_VOID) {
			wr = ubbin(L, IR_MUL, IR_SIGNED,
				ubcast(L, wt, IR_SIGNED, x), ubcast(L, wt, IR_SIGNED, y));
			r = ir_cast(cur(L), rt, IR_SIGNED, wr);
			fail = ubcmp(L, IR_NE, IR_SIGNED, wr, ubcast(L, wt, IR_SIGNED, r));
		} else {
			r = ir_binary(cur(L), IR_MUL, IR_SIGNED, x, y);
			fail = ubmulwide(L, x, y, r, bits);
		}
		break;
	}
	vals[0] = x;
	vals[1] = y;
	signs[0] = signs[1] = IR_SIGNED;
	/* unary minus is `0 - x` in the AST */
	if(op == IR_SUB && n->type == OSUB && n->left != nil && n->left->type == OCONST &&
	   n->left->ival == 0)
		ubreport(L, fail, SanitizeSignedOverflow, "negate_overflow",
			ubdata(L, n, &t, 1, nil, 0), vals + 1, signs, 1);
	else
		ubreport(L, fail, SanitizeSignedOverflow,
			op == IR_ADD ? "add_overflow" : op == IR_SUB ? "sub_overflow" : "mul_overflow",
			ubdata(L, n, &t, 1, nil, 0), vals, signs, 2);
	return r;
}

/* x / y and x % y: by zero, and the minimum by -1. */
static void
ubdivide(Lower *L, Node *n, IrSign sign, int x, int y, Type *t, int promoted)
{
	IrSign signs[2];
	unsigned bits, checks;
	int fail, vals[2];

	ubbegin(L);

	fail = IR_NONE;
	checks = 0;
	if(ubsan(L, SanitizeDivZero)) {
		fail = ubcmp(L, IR_EQ, IR_UNSIGNED, y, ubconst(L, y, 0));
		checks |= SanitizeDivZero;
	}
	if(sign == IR_SIGNED && promoted && ubsan(L, SanitizeSignedOverflow)) {
		bits = ir_type_bits(temptype(L, x));
		fail = ubor(L, fail, ubbin(L, IR_AND, IR_UNSIGNED,
			ubcmp(L, IR_EQ, IR_SIGNED, x, ubconst(L, x, (int64_t)((uint64_t)1 << (bits - 1)))),
			ubcmp(L, IR_EQ, IR_SIGNED, y, ubconst(L, y, -1))));
		checks |= SanitizeSignedOverflow;
	}
	if(fail == IR_NONE)
		return;
	vals[0] = x;
	vals[1] = y;
	signs[0] = signs[1] = sign;
	ubreport(L, fail, checks, "divrem_overflow", ubdata(L, n, &t, 1, nil, 0),
		vals, signs, 2);
}

/*
 * x << y, x >> y: the exponent (y0, of AST type yt, before conversion)
 * within [0, width); a signed left shift of a non-negative x whose result
 * is representable.
 */
static void
ubshift(Lower *L, Node *n, IrOp op, int x, int y, int y0, Type *t, Type *yt)
{
	Type *types[2];
	IrSign signs[2];
	unsigned bits, checks;
	int fail, e, inrange, amount, vals[2];

	ubbegin(L);

	bits = ir_type_bits(temptype(L, x));
	e = ubcast(L, IR_I64, signof(yt), y0);
	inrange = ubcmp(L, IR_LT, IR_UNSIGNED, e, ubk(L, IR_I64, bits));
	fail = IR_NONE;
	checks = 0;
	if(ubsan(L, SanitizeShiftExponent)) {
		fail = ubcmp(L, IR_EQ, IR_UNSIGNED, inrange, ubk(L, IR_I32, 0));
		checks |= SanitizeShiftExponent;
	}
	if(op == IR_SHL && !isunsigned(t) && ubsan(L, SanitizeShiftBase)) {
		/* nothing may reach the sign bit: x >> (width-1-y) is 0 */
		amount = ubbin(L, IR_AND, IR_UNSIGNED,
			ubbin(L, IR_SUB, IR_UNSIGNED, ubconst(L, y, bits - 1), y),
			ubconst(L, y, bits - 1));
		fail = ubor(L, fail, ubbin(L, IR_AND, IR_UNSIGNED, inrange,
			ubcmp(L, IR_NE, IR_UNSIGNED,
				ubbin(L, IR_SHR, IR_UNSIGNED, x, amount), ubconst(L, x, 0))));
		checks |= SanitizeShiftBase;
	}
	if(fail == IR_NONE)
		return;
	types[0] = t;
	types[1] = yt;
	vals[0] = x;
	vals[1] = y0;
	signs[0] = signof(t);
	signs[1] = signof(yt);
	ubreport(L, fail, checks, "shift_out_of_bounds", ubdata(L, n, types, 2, nil, 0),
		vals, signs, 2);
}

/*
 * Access through pointer p to the object n designates: not null
 * (-fsanitize=null), aligned for its type (alignment; a packed member's
 * is 1).  kind: 0 load, 1 store (the runtime's TypeCheckKind).
 */
static void
ubnull(Lower *L, Node *n, int p, int kind)
{
	unsigned char tail[2];
	unsigned align, checks;
	IrSign sign;
	int fail, a;

	ubbegin(L);

	if(failed(L) || n->t == nil || n->t->type == TFUNC || n->t->type == TARRAY ||
	   temptype(L, p) != IR_PTR)
		return;
	align = n->ubalign != 0 ? 1u << (n->ubalign - 1) : alignof(n->t);
	fail = IR_NONE;
	checks = 0;
	if(ubsan(L, SanitizeNull)) {
		fail = ubcmp(L, IR_EQ, IR_UNSIGNED, p, ubk(L, IR_PTR, 0));
		checks |= SanitizeNull;
	}
	if(ubsan(L, SanitizeAlignment) && align > 1) {
		a = ubcast(L, intptrtype(L), IR_UNSIGNED, p);
		a = ubbin(L, IR_AND, IR_UNSIGNED, a, ubconst(L, a, align - 1));
		fail = ubor(L, fail, ubcmp(L, IR_NE, IR_UNSIGNED, a, ubconst(L, a, 0)));
		checks |= SanitizeAlignment;
	}
	if(fail == IR_NONE)
		return;
	tail[0] = 0;
	while(align > 1u << tail[0])
		tail[0]++;
	tail[1] = kind;
	sign = IR_UNSIGNED;
	ubreport(L, fail, checks, "type_mismatch_v1",
		ubdata(L, n, &n->t, 1, tail, 2), &p, &sign, 1);
}

/* A _Bool loaded as v: its byte is 0 or 1. */
static void
ubbool(Lower *L, Node *n, int v)
{
	IrSign sign;
	int fail;

	ubbegin(L);

	if(!ubsan(L, SanitizeBool) || failed(L) || n->t == nil || !n->t->isbool ||
	   !ir_type_is_int(temptype(L, v)))
		return;
	fail = ubcmp(L, IR_GT, IR_UNSIGNED, v, ubconst(L, v, 1));
	sign = IR_UNSIGNED;
	ubreport(L, fail, SanitizeBool, "load_invalid_value",
		ubdata(L, n, &n->t, 1, nil, 0), &v, &sign, 1);
}

/*
 * Float v (AST type from) converted to the integer type tot: in range.
 * The bounds are exclusive: (MIN-1, MAX+1), or [MIN, ...) when MIN-1 has
 * no exact float value; NaN fails both comparisons.
 */
static void
ubfloatcast(Lower *L, int v, Type *from, IrType to, Type *tot)
{
	Type *types[2];
	IrType ft;
	IrSign sign;
	unsigned bits, mant;
	double lo, hi;
	int fail, ok;

	ubbegin(L);

	ft = temptype(L, v);
	if(!ubsan(L, SanitizeFloatCast) || failed(L) || tot == nil || tot->isbool ||
	   (ft != IR_F32 && ft != IR_F64 && ft != IR_FX) || !ir_type_is_int(to) || from == nil)
		return;
	bits = ir_type_bits(to);
	mant = ft == IR_F32 ? 24 : ft == IR_F64 ? 53 : 64;
	if(isunsigned(tot)) {
		lo = -1.0;
		hi = 2.0 * (double)((uint64_t)1 << (bits - 1));
	} else {
		lo = -(double)((uint64_t)1 << (bits - 1));
		hi = (double)((uint64_t)1 << (bits - 1));
		if(bits <= mant)
			lo -= 1.0;	/* MIN-1 is exact: exclusive */
	}
	if(!isunsigned(tot) && ft == IR_FX && bits == 64)	/* MIN-1: not a double */
		ok = ubcmp(L, IR_GT, IR_SIGNED, v, ubkfxmin1(L, 63));
	else if(isunsigned(tot) || bits <= mant)
		ok = ubcmp(L, IR_GT, IR_SIGNED, v, ubkf(L, ft, lo));
	else
		ok = ubcmp(L, IR_GE, IR_SIGNED, v, ubkf(L, ft, lo));
	ok = ubbin(L, IR_AND, IR_UNSIGNED, ok,
		ubcmp(L, IR_LT, IR_SIGNED, v, ubkf(L, ft, hi)));
	fail = ubcmp(L, IR_EQ, IR_UNSIGNED, ok, ubk(L, IR_I32, 0));
	types[0] = from;
	types[1] = tot;
	sign = IR_SIGNED;
	ubreport(L, fail, SanitizeFloatCast, "float_cast_overflow",
		ubdata(L, L->ubwhere, types, 2, nil, 0), &v, &sign, 1);
}

/*
 * Pointer arithmetic x op y (y in bytes, signed) giving r: no wrap
 * around the address space, and null stays null only with a zero offset
 * (-fsanitize=pointer-overflow).
 */
static void
ubpointer(Lower *L, Node *n, IrOp op, int x, int y, int r)
{
	IrSign signs[2];
	int fail, off, nonneg, up, vals[2];

	ubbegin(L);

	if(failed(L) || !ubsan(L, SanitizePointerOverflow) || n->ubmark == Ubmember)
		return;
	off = ubcast(L, IR_I64, IR_SIGNED, y);
	if(op == IR_SUB)
		off = ubbin(L, IR_SUB, IR_SIGNED, ubk(L, IR_I64, 0), off);
	/* (x == 0) != (r == 0), or r on the wrong side of x for off's sign */
	fail = ubcmp(L, IR_NE, IR_UNSIGNED, ubcmp(L, IR_EQ, IR_UNSIGNED, x, ubk(L, IR_PTR, 0)),
		ubcmp(L, IR_EQ, IR_UNSIGNED, r, ubk(L, IR_PTR, 0)));
	nonneg = ubcmp(L, IR_GE, IR_SIGNED, off, ubk(L, IR_I64, 0));
	up = ubcmp(L, IR_GE, IR_UNSIGNED, r, x);
	fail = ubor(L, fail, ubcmp(L, IR_NE, IR_UNSIGNED, nonneg, up));
	vals[0] = x;
	vals[1] = r;
	signs[0] = signs[1] = IR_UNSIGNED;
	ubreport(L, fail, SanitizePointerOverflow, "pointer_overflow",
		ubdata(L, n, nil, 0, nil, 0), vals, signs, 2);
}

/*
 * The index v of `a[i]` (n, marked by the frontend): 0 <= i < n, or <= n
 * for an address, as an unsigned comparison of the widened value.
 */
static void
ubindex(Lower *L, Node *n, int v)
{
	unsigned char b[4 + 200];
	char name[160], aname[200];
	IrGlobal *td[2];
	IrSign sign;
	int fail;

	ubbegin(L);

	/* folded to a constant after the frontend marked it: rewrite() may
	 * have added other offsets in (the frontend checked a literal) */
	if(failed(L) || !ubsan(L, SanitizeBounds) || n->ubbound <= 0 || n->ubarray == nil ||
	   n->type == OCONST || !ir_type_is_int(temptype(L, v)))
		return;
	fail = ubcmp(L, n->ubmark == Ubindexaddr ? IR_GT : IR_GE, IR_UNSIGNED,
		ubcast(L, IR_I64, signof(n->t), v),
		ubk(L, IR_I64, (uint64_t)n->ubbound));
	ubtypename(L, n->ubarray->next, name, sizeof name);
	snprint(aname, sizeof aname, "%s[%ld]", name, n->ubbound);
	ubput(b, 0xffff, 2);
	ubput(b + 2, 0, 2);
	memmove(b + 4, aname, strlen(aname) + 1);
	snprint(name, sizeof name, "type 65535 0 %s", aname);
	td[0] = ubshared(L, name, b, 4 + strlen(aname) + 1, 2);
	td[1] = ubtype(L, n->left != nil && n->type == OCONV ? n->left->t : n->t);
	sign = signof(n->t);
	ubreport(L, fail, SanitizeBounds, "out_of_bounds", ubdatatd(L, n, td, 2, nil, 0),
		&v, &sign, 1);
}

/* __builtin_unreachable() reached: never returns. */
static void
ubunreachable(Lower *L, Node *n)
{
	IrFunction *f;
	int arg;

	ubbegin(L);

	if(!ubsan(L, SanitizeUnreachable) || failed(L))
		return;
	f = ir_function_find(L->m, "__ubsan_handle_builtin_unreachable");
	if(f == nil)
		f = ir_function_new(L->m, "__ubsan_handle_builtin_unreachable", IR_EXTERN, IR_VOID, 1);
	arg = ubaddrg(L, ubdata(L, n, nil, 0, nil, 0));
	ir_call(cur(L), f, &arg, 1);
}

/* __builtin_ctz/clz's argument v (assigned by n): not zero. */
static void
ubbuiltin(Lower *L, Node *n, int v)
{
	unsigned char tail[1];
	int fail;

	ubbegin(L);

	if(!ubsan(L, SanitizeBuiltin) || failed(L) || !ir_type_is_int(temptype(L, v)))
		return;
	tail[0] = n->ubmark == Ubclz;	/* the runtime's BuiltinCheckKind */
	fail = ubcmp(L, IR_EQ, IR_UNSIGNED, v, ubconst(L, v, 0));
	ubreport(L, fail, SanitizeBuiltin, "invalid_builtin", ubdata(L, n, nil, 0, tail, 1),
		nil, nil, 0);
}

/* A VLA's element count v (of AST type t) is positive. */
static void
ubvla(Lower *L, Node *n, int v, Type *t)
{
	IrSign sign;
	int fail;

	ubbegin(L);

	if(!ubsan(L, SanitizeVlaBound) || failed(L) || t == nil)
		return;
	sign = signof(t);
	fail = ubcmp(L, sign == IR_SIGNED ? IR_LE : IR_EQ, sign, v, ubconst(L, v, 0));
	ubreport(L, fail, SanitizeVlaBound, "vla_bound_not_positive",
		ubdata(L, n, &t, 1, nil, 0), &v, &sign, 1);
}

/* x op y (converted to t's IR type), with the checks -fsanitize= asks. */
static int
ubarith(Lower *L, Node *n, IrOp op, IrSign sign, int x, int y, int y0, Type *t, Type *yt)
{
	int promoted;

	/* narrower operands are promoted in C: an operation of a narrower
	 * type is a compound assignment's, computed in int there */
	promoted = ir_type_bits(temptype(L, x)) >= L->context->target_info->int_size * 8;
	switch(op) {
	case IR_ADD:
	case IR_SUB:
	case IR_MUL:
		if(sign == IR_SIGNED && promoted && !t->isbool &&
		   ubsan(L, SanitizeSignedOverflow))
			return ubsigned(L, n, op, x, y, t);
		break;
	case IR_DIV:
	case IR_MOD:
		ubdivide(L, n, sign, x, y, t, promoted);
		break;
	case IR_SHL:
	case IR_SHR:
		/* `x * 2^k` (rewrite() made it OALSH): a multiplication */
		if(n->type == OALSH && n->right != nil && n->right->type == OCONST) {
			if(sign == IR_SIGNED && promoted && !t->isbool &&
			   ubsan(L, SanitizeSignedOverflow))
				return ubsigned(L, n, IR_MUL, x, ir_const_int(cur(L), temptype(L, x),
					(uint64_t)1 << n->right->ival), t);
			break;
		}
		if(promoted && yt != nil)
			ubshift(L, n, op, x, y, y0, t, yt);
		break;
	default:
		break;
	}
	return ir_binary(cur(L), op, sign, x, y);
}

static IrOp
binop(Node *n)
{
	switch(n->type) {
	case OADD: case OADDEQ:	return IR_ADD;
	case OSUB: case OSUBEQ:	return IR_SUB;
	case OMUL: case OMULEQ:	return IR_MUL;
	case ODIV: case ODIVEQ:	return IR_DIV;
	case OMOD: case OMODEQ:	return IR_MOD;
	case OLAND: case OANDEQ: return IR_AND;
	case OLOR: case OOREQ:	return IR_OR;
	case OXOR: case OXOREQ:	return IR_XOR;
	case OLSH: case OALSH: case OLSHEQ: return IR_SHL;
	case ORSH: case OARSH: case ORSHEQ: return IR_SHR;
	}
	return IR_NOPS;
}

/*
 * x op y at AST type `t`: operands are brought to t's IR type, except a
 * pointer offset (ptr ± int) and a pointer difference.
 */
static int
arith(Lower *L, Node *n, IrOp op, int x, Type *xt, int y, Type *yt, Type *t)
{
	IrType rt, xi, yi;
	IrSign sign;
	int tmp, y0, r;

	rt = irtype(L, t, n);
	if(failed(L))
		return IR_NONE;
	xi = temptype(L, x);
	yi = temptype(L, y);
	if(rt == IR_PTR && (op == IR_ADD || op == IR_SUB)) {
		if(xi != IR_PTR && op == IR_ADD) {
			tmp = x; x = y; y = tmp;
			xt = yt;
			yi = xi;
		}
		if(temptype(L, x) != IR_PTR || !ir_type_is_int(yi))
			return unsupported(L, n, "pointer arithmetic shape");
		r = ir_binary(cur(L), op, IR_SIGNED, x, y);
		ubpointer(L, n, op, x, y, r);
		return r;
	}
	if(xi == IR_PTR && yi == IR_PTR) {
		if(op != IR_SUB || !ir_type_is_int(rt))
			return unsupported(L, n, "pointer operands");
		x = ir_cast(cur(L), intptrtype(L), IR_UNSIGNED, x);
		y = ir_cast(cur(L), intptrtype(L), IR_UNSIGNED, y);
		return convert(L, ir_binary(cur(L), IR_SUB, IR_SIGNED, x, y), t, rt, t);
	}
	y0 = y;
	x = convert(L, x, xt, rt, t);
	y = convert(L, y, yt, rt, t);
	if(n->type == OARSH)
		sign = IR_SIGNED;
	else if(op == IR_SHR)
		sign = signof(xt);
	else
		sign = signof(t);
	if(ir_type_is_int(rt) && ubsan(L, SanitizeUndefined))
		return ubarith(L, n, op, sign, x, y, y0, t, yt);
	return ir_binary(cur(L), op, sign, x, y);
}

static int
cmppred(Node *n, IrPred *pred, IrSign *sign)
{
	*sign = IR_SIGNED;
	switch(n->type) {
	case OEQ:	*pred = IR_EQ; return 1;
	case ONEQ:	*pred = IR_NE; return 1;
	case OLT:	*pred = IR_LT; return 1;
	case OLEQ:	*pred = IR_LE; return 1;
	case OGT:	*pred = IR_GT; return 1;
	case OGEQ:	*pred = IR_GE; return 1;
	}
	*sign = IR_UNSIGNED;
	switch(n->type) {
	case OLO:	*pred = IR_LT; return 1;
	case OLOS:	*pred = IR_LE; return 1;
	case OHI:	*pred = IR_GT; return 1;
	case OHIS:	*pred = IR_GE; return 1;
	}
	return 0;
}

/* Compare n's operands; the result is an integer of type `result`. */
static int
compare(Lower *L, Node *n, IrType result)
{
	IrPred pred;
	IrSign sign;
	int x, y;
	IrType xi;

	cmppred(n, &pred, &sign);
	x = rvalue(L, n->left);
	y = rvalue(L, n->right);
	if(failed(L))
		return IR_NONE;
	xi = temptype(L, x);
	if(temptype(L, y) != xi)
		y = convert(L, y, n->right->t, xi, n->left->t);
	return ir_cmp(cur(L), pred, sign, result, x, y);
}

/* An integer 0/1 value computed through control flow. */
static int
boolean(Lower *L, Node *n)
{
	IrBlock *yes, *no, *join;
	IrType t;
	int v, one, nil0;

	t = irtype(L, n->t, n);
	if(failed(L))
		return IR_NONE;
	v = ir_temp(L->f, t);
	yes = ir_block_new(L->f);
	no = ir_block_new(L->f);
	join = ir_block_new(L->f);
	cond(L, n, yes, no);
	openblock(L, yes);
	one = ir_const_int(cur(L), t, 1);
	copy(L, v, one, t);
	jumpto(L, join);
	L->b = no;
	nil0 = ir_const_int(cur(L), t, 0);
	copy(L, v, nil0, t);
	openblock(L, join);
	return v;
}

/* Argument lists are OLIST trees of either shape. */
static int
flatten(Node *n, Node **v, int *count, int max)
{
	if(n == nil)
		return 1;
	if(n->type == OLIST)
		return flatten(n->left, v, count, max) && flatten(n->right, v, count, max);
	if(*count >= max)
		return 0;
	v[(*count)++] = n;
	return 1;
}

static int aggaddr(Lower *L, Node *n);

/*
 * A call.  An aggregate result is stored through `dest` (a fresh
 * temporary when IR_NONE), whose address is returned.
 */
static int
callinto(Lower *L, Node *n, int dest)
{
	Node *callee, *args[Maxargs];
	IrFunction *f;
	IrType ret, want;
	IrAggregate *retagg, *argagg[Maxargs];
	IrInst *in;
	Type *ct;
	int argv[Maxargs], nargs, i, fnptr, v;

	nargs = 0;
	callee = n->left;
	if(callee == nil)
		return unsupported(L, n, "call without callee");
	if(!flatten(n->right, args, &nargs, Maxargs))
		return unsupported(L, n, "too many arguments");
	/* a call lowerconc() built without a type, or typed as the array
	 * sent (sendvec's `c <-= v`): its callee's says */
	ct = n->t;
	if((ct == nil || ct->type == TARRAY) && callee->t != nil && callee->t->type == TFUNC)
		ct = callee->t->next;
	retagg = nil;
	if(isaggregate(ct)) {
		retagg = aggregate(L, ct, n);
		ret = IR_VOID;
	} else
		ret = irtype(L, ct, n);
	if(failed(L))
		return IR_NONE;
	f = nil;
	fnptr = IR_NONE;
	/* a named, non-local callee is a direct call whatever its type
	 * (docall()); only a call through an expression is indirect */
	if(callee->type == ONAME && callee->sym != nil && !islocalname(callee)) {
		/* Inf(±k) with a constant: HUGE_VAL's spelling (native
		 * intrinsic()), the infinity of the argument's sign */
		if(strcmp(callee->sym->name, "Inf") == 0 && nargs == 1 &&
		   args[0]->type == OCONST && irtype(L, ct, n) == IR_F64)
			return ir_const_float(cur(L), IR_F64, args[0]->ival >= 0 ? HUGE_VAL : -HUGE_VAL);
		/* A non-constant Inf call is an ordinary runtime call.  The old
		 * AST generators treated it as an intrinsic on some targets, but
		 * RV64's soft-float runtime itself legitimately calls Inf(sign). */
		if(strncmp(callee->sym->name, "__builtin", 9) == 0)
			return unsupported(L, n, smprint("builtin %s", callee->sym->name));
		f = function(L, callee, ct);
		if(f == nil)
			return IR_NONE;
		if(!ir_aggregate_equal(f->retaggr, retagg))
			return unsupported(L, n, "aggregate call result differs from the callee's");
		if(f->ret == IR_VOID && ret != IR_VOID) {
			/* declared void, yet its result is used (lowerconc()'s runtime
			 * calls): call the same function through its address, with
			 * the call's own type */
			fnptr = ir_address_function(cur(L), f);
			f = nil;
		}
	} else {
		fnptr = rvalue(L, callee->type == OIND ? callee->left : callee);
		if(temptype(L, fnptr) != IR_PTR)
			return unsupported(L, n, smprint("indirect call through %s (%s)",
				ir_type_name(temptype(L, fnptr)), treeop[(uchar)callee->type]));
	}
	if(nargs > 64)
		return unsupported(L, n, "more than 64 arguments");
	for(i = 0; i < nargs; i++) {
		argagg[i] = nil;
		if(args[i]->t != nil && args[i]->t->type == TARRAY &&
		   (args[i]->type == ONAME || args[i]->type == OIND)) {
			/* an array argument (lowerconc()'s channel calls) is its
			 * address, as array arguments decay in C */
			argv[i] = address(L, args[i]);
			if(failed(L))
				return IR_NONE;
			continue;
		}
		if(isvalist(args[i]->t)) {
			/* va_list is an array type: the argument is its address */
			argv[i] = valistaddr(L, args[i]);
			if(failed(L))
				return IR_NONE;
			continue;
		}
		if(isaggregate(args[i]->t)) {
			argagg[i] = aggregate(L, args[i]->t, args[i]);
			argv[i] = aggaddr(L, args[i]);
			if(failed(L))
				return IR_NONE;
			if(f != nil && i < f->nparams &&
			   !ir_aggregate_equal(argagg[i], f->paramaggr != nil ? f->paramaggr[i] : nil))
				return unsupported(L, args[i], "aggregate argument differs from the parameter");
			continue;
		}
		if(!isscalar(args[i]->t))
			return unsupported(L, args[i], "argument type");
		argv[i] = rvalue(L, args[i]);
		if(failed(L))
			return IR_NONE;
		if(f != nil && i < f->nparams && f->paramaggr != nil && f->paramaggr[i] != nil)
			return unsupported(L, args[i], "scalar for a by-value aggregate parameter");
		if(f != nil && i < f->nparams) {
			want = f->temps[f->params[i]];
			argv[i] = convert(L, argv[i], args[i]->t, want, nil);
		}
	}
	if(retagg != nil && dest == IR_NONE)
		dest = aggtemp(L, retagg);
	if(f != nil)
		v = ir_call(cur(L), f, argv, nargs);
	else
		v = ir_call_indirect(cur(L), ret, fnptr, argv, nargs);
	in = cur(L)->last;
	for(i = 0; i < nargs; i++) {
		if(argagg[i] != nil)
			ir_call_aggregate_arg(in, i, argagg[i]);
		else if(signof(args[i]->t) == IR_SIGNED)
			in->argsigned |= (uint64_t)1 << i;
	}
	if(f != nil && f->varargfrom >= 0)
		for(i = f->varargfrom; i < nargs; i++)
			if(args[i]->t != nil && args[i]->t->type == TIND && args[i]->t->next != nil &&
			   ((1 << args[i]->t->next->type) & (MFLOAT|MSFLOAT|MLFLOAT)) != 0)
				in->fltptrarg = 1;
	if(retagg != nil) {
		in->agg = retagg;
		in->b = dest;
		return dest;
	}
	/* the call node may be typed apart from the callee (lowerconc()'s
	 * runtime calls): convert as an implicit conversion would */
	if(f != nil && f->ret != ret && ret != IR_VOID)
		v = convert(L, v, callee->t->next, ret, ct);
	return v;
}

static int
call(Lower *L, Node *n)
{
	return callinto(L, n, IR_NONE);
}

/*
 * An Alef tuple constructor `(e1, e2, ...)`: a fresh aggregate of the
 * node's type, its members filled in order (filltuple()).
 */
static int
tuple(Lower *L, Node *n)
{
	Node *elems[64];
	IrAggregate *a;
	Type *m;
	IrType mt;
	int base, nelems, k, p, v;

	if(n->t == nil || !isaggregate(n->t))
		return unsupported(L, n, "tuple of this type");
	a = aggregate(L, n->t, n);
	nelems = 0;
	if(failed(L) || !flatten(n->left, elems, &nelems, nelem(elems)))
		return unsupported(L, n, "tuple shape");
	base = aggtemp(L, a);
	m = n->t->next;
	if(m == nil && n->t->type == TPOLY && polyshape != nil)
		m = polyshape->next;	/* polybox()'s (ptr, sig) pair */
	for(k = 0; k < nelems && !failed(L); k++) {
		while(m != nil && m->type == TFUNC)
			m = m->member;
		if(m == nil)
			break;
		p = ir_binary(cur(L), IR_ADD, IR_SIGNED, base, ir_const_int(cur(L), IR_I64, m->offset));
		if(isaggregate(m)) {
			IrAggregate *ma = aggregate(L, m, elems[k]);

			v = aggaddr(L, elems[k]);
			if(!failed(L))
				ir_copy(cur(L), p, v, ma);
		} else if(isscalar(m)) {
			mt = irtype(L, m, elems[k]);
			v = rvalue(L, elems[k]);
			if(!failed(L))
				ir_store(cur(L), convert(L, v, elems[k]->t, mt, m), p);
		} else
			return unsupported(L, elems[k], "tuple member type");
		m = m->member;
	}
	return base;
}

/*
 * The address of an aggregate value: an lvalue's own, or a temporary the
 * value (a call result, an assignment's) was stored in.
 */
/*
 * A member of a struct value that is not an lvalue (`f().m`, `(c ? a : b).m`):
 * tydot() keeps ODOT with the member's offset as its right operand.  The
 * value lives in memory (a call's result, a temporary): its address plus
 * the offset.
 */
static int
dotaddr(Lower *L, Node *n)
{
	int base;

	if(n->left == nil || !isaggregate(n->left->t) || n->right == nil ||
	   n->right->type != OCONST)
		return unsupported(L, n, "member of this value");
	base = aggaddr(L, n->left);
	if(failed(L))
		return IR_NONE;
	if(n->right->ival == 0)
		return base;
	return ir_binary(cur(L), IR_ADD, IR_SIGNED, base,
		ir_const_int(cur(L), IR_I64, (uvlong)n->right->ival));
}

static int
aggaddr(Lower *L, Node *n)
{
	if(failed(L))
		return IR_NONE;
	if(n == nil)
		return unsupported(L, nil, "missing aggregate");
	switch(n->type) {
	case ONAME:
	case OIND:
		return address(L, n);
	case OCALL:
		return callinto(L, n, IR_NONE);
	case ODOT:
		return dotaddr(L, n);
	case OILIST:
		return tuple(L, n);
	case OVAARG: {
		IrAggregate *a;
		IrInst *in;
		int ap, dest;

		a = aggregate(L, n->t, n);
		ap = valistaddr(L, n->left);
		if(failed(L))
			return IR_NONE;
		dest = aggtemp(L, a);
		in = ir_emit(cur(L), IR_VAARG, IR_VOID);
		in->a = ap;
		in->agg = a;
		in->b = dest;
		return dest;
	}
	case OCOMMA:
		effect(L, n->left);
		return aggaddr(L, n->right);
	case OBLOCK:
		stmt(L, n->left);
		if(blockresult(n) == nil)
			return unsupported(L, n, "block value without a result");
		return aggaddr(L, blockresult(n));
	case OASGN:
		return assign(L, n);
	case OCONV:
	case OCAST:
		if(n->left != nil && n->left->t != nil && n->t != nil &&
		   n->left->t->size == n->t->size && isaggregate(n->left->t))
			return aggaddr(L, n->left);
		break;
	}
	return unsupported(L, n, "aggregate value");
}

/*
 * Bitfields: OBITF's left is the storage word (an lvalue of the unit
 * type), aux the member type with its width and position.  Values travel
 * in the unit's own integer type (bitwork), extended by the member's
 * signedness: an 8-bit unit's fields stay 8-bit arithmetic.
 */
static Type*
bitmember(Node *bf)
{
	return bf->aux;
}

/* the type a field's value travels in: its unit's */
static IrType
bitwork(Lower *L, Node *bf)
{
	IrType u;

	u = irtype(L, bf->left->t, bf->left);
	return u == IR_I8 || u == IR_I16 || u == IR_I32 ? u : IR_I64;
}

static int
bitaddr(Lower *L, Node *bf)
{
	if(bf->left == nil || bitmember(bf) == nil)
		return unsupported(L, bf, "bitfield shape");
	return address(L, bf->left);
}

static int
bitget(Lower *L, Node *bf, int p)
{
	Type *m;
	IrType u, wt;
	IrSign sign;
	int x, w, pos, bits;

	m = bitmember(bf);
	u = irtype(L, bf->left->t, bf->left);
	if(failed(L))
		return IR_NONE;
	wt = bitwork(L, bf);
	bits = ir_type_bits(wt);
	w = m->bitw;
	pos = m->bitpos;
	sign = signof(m);
	x = ir_load(cur(L), u, p);
	if(u != wt)
		x = ir_cast(cur(L), wt, IR_UNSIGNED, x);
	if(sign == IR_SIGNED) {
		if(bits - pos - w != 0)
			x = ir_binary(cur(L), IR_SHL, IR_SIGNED, x,
				ir_const_int(cur(L), wt, bits - pos - w));
		if(bits - w == 0)
			return x;
		return ir_binary(cur(L), IR_SHR, IR_SIGNED, x, ir_const_int(cur(L), wt, bits - w));
	}
	if(pos != 0)
		x = ir_binary(cur(L), IR_SHR, IR_UNSIGNED, x, ir_const_int(cur(L), wt, pos));
	if(w < bits)
		x = ir_binary(cur(L), IR_AND, IR_UNSIGNED, x,
			ir_const_int(cur(L), wt, ((uint64_t)1 << w) - 1));
	return x;
}

/* Store v (in the field's work type, bitwork) into the field; the rest
 * of the word is kept. */
static void
bitset(Lower *L, Node *bf, int p, int v)
{
	Type *m;
	IrType u, wt;
	uint64_t mask;
	int old;

	m = bitmember(bf);
	u = irtype(L, bf->left->t, bf->left);
	if(failed(L))
		return;
	wt = bitwork(L, bf);
	mask = m->bitw >= 64 ? ~(uint64_t)0 : ((uint64_t)1 << m->bitw) - 1;
	v = ir_binary(cur(L), IR_AND, IR_UNSIGNED, v, ir_const_int(cur(L), wt, mask));
	if(m->bitpos != 0)
		v = ir_binary(cur(L), IR_SHL, IR_UNSIGNED, v, ir_const_int(cur(L), wt, m->bitpos));
	old = ir_load(cur(L), u, p);
	if(u != wt)
		old = ir_cast(cur(L), wt, IR_UNSIGNED, old);
	old = ir_binary(cur(L), IR_AND, IR_UNSIGNED, old,
		ir_const_int(cur(L), wt, ~(mask << m->bitpos)));
	v = ir_binary(cur(L), IR_OR, IR_UNSIGNED, old, v);
	if(u != wt)
		v = ir_cast(cur(L), u, IR_UNSIGNED, v);
	ir_store(cur(L), v, p);
}

/* The field's value as the node's own type. */
static int
bitvalue(Lower *L, Node *bf, int p)
{
	IrType t;
	int v;

	t = irtype(L, bf->t, bf);
	v = bitget(L, bf, p);
	if(failed(L))
		return IR_NONE;
	return t == bitwork(L, bf) ? v : ir_cast(cur(L), t, signof(bitmember(bf)), v);
}

/* A value of AST type t, for storing into field bf: in its work type. */
static int
bitoperand(Lower *L, int v, Type *t, Node *bf)
{
	if(failed(L))
		return IR_NONE;
	return convert(L, v, t, bitwork(L, bf), nil);
}

static int
incdec(Lower *L, Node *n)
{
	Node *lv;
	IrType t;
	int p, old, step, new;
	IrOp op;

	lv = n->left;
	if(lv != nil && lv->type == OBITF) {
		p = bitaddr(L, lv);
		old = bitget(L, lv, p);
		if(failed(L))
			return IR_NONE;
		new = ir_binary(cur(L), n->type == OPDEC || n->type == OEDEC ? IR_SUB : IR_ADD,
			IR_SIGNED, old, ir_const_int(cur(L), bitwork(L, lv), 1));
		bitset(L, lv, p, new);
		if(n->type == OPINC || n->type == OPDEC)
			return convert(L, old, bitmember(lv), irtype(L, n->t, n), n->t);
		return bitvalue(L, lv, p);
	}
	if(lv == nil || (lv->type != ONAME && lv->type != OIND))
		return unsupported(L, n, "increment of this lvalue");
	t = irtype(L, lv->t, lv);
	if(failed(L))
		return IR_NONE;
	p = address(L, lv);
	old = loadlvalue(L, lv, p);
	if(failed(L))
		return IR_NONE;
	op = n->type == OPDEC || n->type == OEDEC ? IR_SUB : IR_ADD;
	if(t == IR_PTR) {
		if(lv->t->next == nil || lv->t->next->size <= 0)
			return unsupported(L, n, "increment of an incomplete pointer");
		step = ir_const_int(cur(L), intptrtype(L), lv->t->next->size);
	} else if(ir_type_is_float(t))
		step = ir_const_float(cur(L), t, 1);
	else
		step = ir_const_int(cur(L), t, 1);
	new = ir_binary(cur(L), op, IR_SIGNED, old, step);
	if(t == IR_PTR && ubsan(L, SanitizePointerOverflow))
		ubpointer(L, n, op, old, step, new);
	ir_store(cur(L), new, p);
	return n->type == OPINC || n->type == OPDEC ? old : new;
}

/* `lv op= rhs`: the address is computed once. */
static int
opassign(Lower *L, Node *n)
{
	Node *storage;
	IrType st;
	int p, old, r, v;

	storage = stripconv(n->left);
	if(storage != nil && storage->type == OBITF) {
		IrType lt;

		p = bitaddr(L, storage);
		old = bitvalue(L, storage, p);
		r = rvalue(L, n->right);
		if(failed(L))
			return IR_NONE;
		lt = irtype(L, n->left->t, n->left);
		old = convert(L, old, storage->t, lt, n->left->t);
		v = arith(L, n, binop(n), old, n->left->t, r, n->right->t, n->t);
		bitset(L, storage, p, bitoperand(L, v, n->t, storage));
		return bitvalue(L, storage, p);
	}
	if(storage == nil || (storage->type != ONAME && storage->type != OIND))
		return unsupported(L, n, "compound assignment to this lvalue");
	st = irtype(L, storage->t, storage);
	if(failed(L))
		return IR_NONE;
	p = address(L, storage);
	old = loadlvalue(L, storage, p);
	r = rvalue(L, n->right);
	if(failed(L))
		return IR_NONE;
	if(n->left != storage)
		old = convert(L, old, storage->t, irtype(L, n->left->t, n->left), n->left->t);
	v = arith(L, n, binop(n), old, n->left->t, r, n->right->t, n->t);
	v = convert(L, v, n->t, st, storage->t);
	ir_store(cur(L), v, p);
	return v;
}

static int
assign(Lower *L, Node *n)
{
	Node *lv;
	IrType t;
	int p, v;

	lv = n->left;
	if(lv != nil && lv->type == OILIST) {
		/* `(a, b) = rhs`: the unpacking statements read rhs through
		 * OREGISTER */
		if(L->ntuplebase >= (int)nelem(L->tuplebase))
			return unsupported(L, n, "tuple nesting");
		p = aggaddr(L, n->right);
		if(failed(L))
			return IR_NONE;
		L->tuplebase[L->ntuplebase++] = p;
		stmt(L, lv->left);
		L->ntuplebase--;
		return p;
	}
	if(lv != nil && lv->type == OBITF) {
		p = bitaddr(L, lv);
		v = rvalue(L, n->right);
		bitset(L, lv, p, bitoperand(L, v, n->right->t, lv));
		return bitvalue(L, lv, p);
	}
	if(lv == nil || (lv->type != ONAME && lv->type != OIND))
		return unsupported(L, n, "assignment to this lvalue");
	if(isaggregate(lv->t)) {
		IrAggregate *a;

		/* the value first: it may be a call storing into a temporary */
		a = aggregate(L, lv->t, lv);
		v = aggaddr(L, n->right);
		L->ubstore = 1;
		p = address(L, lv);
		L->ubstore = 0;
		if(failed(L))
			return IR_NONE;
		ir_copy(cur(L), p, v, a);
		return p;
	}
	if(!isscalar(lv->t))
		return unsupported(L, n, "assignment of this type");
	t = irtype(L, lv->t, lv);
	if(failed(L))
		return IR_NONE;
	/* `*p = v` evaluates the pointer first, as the backends do */
	if(lv->type == OIND) {
		L->ubstore = 1;
		p = address(L, lv);
		L->ubstore = 0;
		v = rvalue(L, n->right);
	} else {
		v = rvalue(L, n->right);
		p = address(L, lv);
	}
	if(failed(L))
		return IR_NONE;
	L->ubwhere = n;
	v = convert(L, v, n->right->t, t, lv->t);
	if(n->ubmark == Ubctz || n->ubmark == Ubclz)
		ubbuiltin(L, n, v);
	ir_store(cur(L), v, p);
	return v;
}

static int
conditional(Lower *L, Node *n)
{
	IrBlock *yes, *no, *join;
	IrType t;
	int v, x;

	if(n->right == nil || n->right->left == nil || n->right->right == nil)
		return unsupported(L, n, "conditional shape");
	t = irtype(L, n->t, n);
	if(failed(L))
		return IR_NONE;
	v = t != IR_VOID ? ir_temp(L->f, t) : IR_NONE;
	yes = ir_block_new(L->f);
	no = ir_block_new(L->f);
	join = ir_block_new(L->f);
	cond(L, n->left, yes, no);
	openblock(L, yes);
	x = rvalue(L, n->right->left);
	if(v != IR_NONE && !failed(L))
		copy(L, v, convert(L, x, n->right->left->t, t, n->t), t);
	jumpto(L, join);
	L->b = no;
	x = rvalue(L, n->right->right);
	if(v != IR_NONE && !failed(L))
		copy(L, v, convert(L, x, n->right->right->t, t, n->t), t);
	openblock(L, join);
	return v;
}

static int
castvalue(Lower *L, Node *n)
{
	IrType to;
	int v;

	to = irtype(L, n->t, n);
	if(to == IR_VOID && !failed(L)) {	/* `(void)e`: e for its effects */
		effect(L, n->left);
		return IR_NONE;
	}
	v = rvalue(L, n->left);
	if(failed(L) || to == IR_VOID)
		return IR_NONE;
	L->ubwhere = n;
	if(n->left->t == nil || !isscalar(n->left->t))
		return unsupported(L, n, "conversion of an aggregate");
	/* C99 _Bool: any scalar converts by comparing unequal to zero */
	if(n->t->isbool && !n->left->t->isbool)
		return ir_cmp(cur(L), IR_NE, IR_UNSIGNED, to, v, zero(L, temptype(L, v)));
	return convert(L, v, n->left->t, to, n->t);
}

static int rvalue1(Lower *L, Node *n);

/* The value of n; an `a[i]` index (-fsanitize=bounds) checked. */
static int
rvalue(Lower *L, Node *n)
{
	int v;

	v = rvalue1(L, n);
	if(n != nil && (n->ubmark == Ubindex || n->ubmark == Ubindexaddr))
		ubindex(L, n, v);
	return v;
}

static int
rvalue1(Lower *L, Node *n)
{
	int p, v;

	if(failed(L))
		return IR_NONE;
	if(n == nil)
		return unsupported(L, nil, "missing expression");
	L->ubwhere = n;
	switch(n->type) {
	case OCONST:
		return constant(L, n);
	case ONAME:
		/* lowerpar()'s frame argument: a value, not an object */
		if(n->sym != nil && strcmp(n->sym->name, "__alef_frame") == 0)
			return framevalue(L);
		if(n->t != nil && n->t->type == TFUNC)
			return address(L, n);
		p = address(L, n);
		return failed(L) ? IR_NONE : loadlvalue(L, n, p);
	case OIND:
		p = rvalue(L, n->left);
		ubnull(L, n, p, 0);
		return failed(L) ? IR_NONE : loadlvalue(L, n, p);
	case ODOT:
		p = dotaddr(L, n);
		return failed(L) ? IR_NONE : loadlvalue(L, n, p);
	case OADDR:
		/* &*p, &p->m: an address, no access */
		if(n->left != nil && n->left->type == OIND)
			return rvalue(L, n->left->left);
		return address(L, n->left);
	case OBITF:
		p = bitaddr(L, n);
		return failed(L) ? IR_NONE : bitvalue(L, n, p);
	case OCONV:
	case OCAST:
		return castvalue(L, n);
	case OASGN:
		return assign(L, n);
	case OCOMMA:
		effect(L, n->left);
		return rvalue(L, n->right);
	case OADD: case OSUB: case OMUL: case ODIV: case OMOD:
	case OLAND: case OLOR: case OXOR:
	case OLSH: case OALSH: case ORSH: case OARSH:
		if(!isscalar(n->t))
			return unsupported(L, n, "aggregate arithmetic");
		/* unary minus is `0 - x` in the AST; for floats it must flip
		 * the sign (-0.0), as the AST backends also read it */
		if(n->type == OSUB && n->left != nil && n->left->type == OCONST &&
		   n->left->t != nil && ((1 << n->t->type) & (MFLOAT|MSFLOAT|MLFLOAT)) &&
		   (((1 << n->left->t->type) & (MFLOAT|MSFLOAT|MLFLOAT)) ? n->left->fval == 0.0 :
		    n->left->ival == 0)) {
			IrType t = irtype(L, n->t, n);
			IrInst *in;

			v = rvalue(L, n->right);
			if(failed(L))
				return IR_NONE;
			v = convert(L, v, n->right->t, t, n->t);
			in = ir_emit(cur(L), IR_NEG, t);
			in->a = v;
			in->dst = ir_temp(L->f, t);
			return in->dst;
		}
		v = rvalue(L, n->left);
		p = rvalue(L, n->right);
		if(failed(L))
			return IR_NONE;
		return arith(L, n, binop(n), v, n->left->t, p, n->right->t, n->t);
	case OEQ: case ONEQ: case OLT: case OLEQ: case OGT: case OGEQ:
	case OLO: case OLOS: case OHI: case OHIS: {
		IrType t = irtype(L, n->t, n);

		if(failed(L))
			return IR_NONE;
		if(!ir_type_is_int(t))
			return unsupported(L, n, "non-integer comparison result");
		if(n->left == nil || n->right == nil || !isscalar(n->left->t) || !isscalar(n->right->t))
			return unsupported(L, n, "comparison of aggregates");
		return compare(L, n, t);
	}
	case ONOT: {
		IrType t = irtype(L, n->t, n);

		v = rvalue(L, n->left);
		if(failed(L))
			return IR_NONE;
		if(!ir_type_is_int(t))
			return unsupported(L, n, "non-integer negation result");
		return ir_cmp(cur(L), IR_EQ, IR_UNSIGNED, t, v, zero(L, temptype(L, v)));
	}
	case OCAND:
	case OCOR:
		return boolean(L, n);
	case OCOND:
		return conditional(L, n);
	case OPINC: case OPDEC: case OEINC: case OEDEC:
		return incdec(L, n);
	case OADDEQ: case OSUBEQ: case OMULEQ: case ODIVEQ: case OMODEQ:
	case ORSHEQ: case OLSHEQ: case OANDEQ: case OOREQ: case OXOREQ:
		return opassign(L, n);
	case OCALL:
		return call(L, n);
	case OASM:
		return lowerasm(L, n);
	case OREGISTER:
		if(L->ntuplebase == 0)
			return unsupported(L, n, "OREGISTER outside tuple unpacking");
		return L->tuplebase[L->ntuplebase - 1];
	case OVLA: {
		IrInst *in;
		Node *vla;
		long esize;

		/* left: the element count, right: the VLA local */
		vla = n->right;
		if(vla == nil || vla->type != ONAME || !islocalname(vla) || !isvla(vla) ||
		   vla->t == nil || vla->t->next == nil)
			return unsupported(L, n, "VLA shape");
		esize = vla->t->next->size > 0 ? vla->t->next->size : 1;
		v = rvalue(L, n->left);
		ubvla(L, n, v, n->left->t);
		v = convert(L, v, n->left->t, IR_I64, nil);
		if(failed(L))
			return IR_NONE;
		v = ir_binary(cur(L), IR_MUL, IR_UNSIGNED, v, ir_const_int(cur(L), IR_I64, esize));
		in = ir_emit(cur(L), IR_ALLOCA, IR_PTR);
		in->a = v;
		in->dst = ir_temp(L->f, IR_PTR);
		ir_store(cur(L), in->dst, localaddr(L, vla));
		return IR_NONE;
	}
	case OBLOCK: {
		Node *y;

		stmt(L, n->left);
		y = blockresult(n);
		if(y == nil)
			return n->t == nil || n->t->type == TVOID ? IR_NONE :
				unsupported(L, n, "block value without a result");
		return rvalue(L, y);
	}
	case OVASTART:
		if(!L->f->variadic)
			return unsupported(L, n, "va_start outside a variadic function");
		p = valistaddr(L, n->left);
		if(!failed(L))
			ir_emit(cur(L), IR_VASTART, IR_VOID)->a = p;
		return IR_NONE;
	case OVAEND:
		p = valistaddr(L, n->left);
		if(!failed(L))
			ir_emit(cur(L), IR_VAEND, IR_VOID)->a = p;
		return IR_NONE;
	case OVACOPY: {
		IrInst *in;

		p = valistaddr(L, n->left);
		v = valistaddr(L, n->right);
		if(failed(L))
			return IR_NONE;
		in = ir_emit(cur(L), IR_VACOPY, IR_VOID);
		in->a = p;
		in->b = v;
		return IR_NONE;
	}
	case OVAARG: {
		IrInst *in;
		IrType t;

		if(!isscalar(n->t))
			return unsupported(L, n, "va_arg of this type");
		t = irtype(L, n->t, n);
		p = valistaddr(L, n->left);
		if(failed(L))
			return IR_NONE;
		in = ir_emit(cur(L), IR_VAARG, t);
		in->a = p;
		in->dst = ir_temp(L->f, t);
		return in->dst;
	}
	}
	return unsupported(L, n, "expression");
}

/*
 * GNU extended asm.  Generic constraint syntax is read here - outputs
 * ('='/'+'), memory ('m', 'o', 'V'), constants - and the operands' address
 * and/or value are computed; register letters stay for the target.
 */
static int
lowerasm(Lower *L, Node *n)
{
	Asm *a;
	Asmop *aop;
	IrAsm *x;
	IrAsmOperand *o;
	Node *e, *c;
	int k, nop, isout, rw, mem;

	a = n->aux;
	if(a == nil)
		return unsupported(L, n, "asm without a description");
	nop = a->nout + a->nin;
	x = ir_asm_new(a->tmpl, a->nout, a->nin, a->nclob);
	x->volatile_ = a->isvolatile;
	x->basic = a->isbasic;
	for(k = 0; k < a->nclob; k++)
		ir_asm_clobber(x, k, a->clob[k]);
	for(k = 0; k < nop && !failed(L); k++) {
		aop = a->op[k]->aux;
		e = a->op[k]->left;
		ir_asm_operand(x, k, aop->constraint, aop->name);
		o = &x->ops[k];
		if(e == nil || !isscalar(e->t)) {
			unsupported(L, n, "asm operand type");
			break;
		}
		o->type = irtype(L, e->t, e);
		o->sign = signof(e->t);
		c = stripconv(e);
		if(c != nil && c->type == ONAME && c->ti != nil && c->ti->asmreg != nil &&
		   islocalname(c))
			ir_asm_pin(x, k, c->ti->asmreg);
		isout = k < a->nout;
		rw = strchr(aop->constraint, '+') != nil;
		mem = strpbrk(aop->constraint, "moV") != nil;
		if(isout || mem) {
			if(e->type == ONAME || e->type == OIND)
				o->addr = address(L, e);
			else if(isout) {
				unsupported(L, n, "asm output that is not an lvalue");
				break;
			}
		}
		if(!isout || rw) {
			c = stripconv(e);
			if(!isout && c != nil && c->type == OCONST &&
			   ((1 << c->t->type) & MINTEGRAL) != 0) {
				o->isconst = 1;
				o->constval = c->ival;
			}
			o->value = rvalue(L, e);
		}
	}
	if(failed(L)) {
		ir_asm_free(x);
		return IR_NONE;
	}
	ir_asm(cur(L), x);
	return IR_NONE;
}

/*
 * A block used as a value: GNU `({ ...; e; })` (type.c stores e into a
 * temporary the block's result names) and the poly helpers' blocks.  The
 * statements run, then the result node is the value.
 */
static Node*
blockresult(Node *n)
{
	Node *y;

	y = n->right;
	if(y == nil && n->left != nil && n->left->ival == StmtExprInner)
		y = n->left->vlval;
	while(y != nil && y->type == OLIST)
		y = y->right;
	return y;
}

/* Evaluate n for its side effects only. */
static void
effect(Lower *L, Node *n)
{
	if(n != nil && isaggregate(n->t))
		aggaddr(L, n);
	else
		rvalue(L, n);
}

/* Branch to yes when n is nonzero, else to no. */
static void
cond(Lower *L, Node *n, IrBlock *yes, IrBlock *no)
{
	IrBlock *mid;
	IrPred pred;
	IrSign sign;
	int v, z;

	if(failed(L))
		return;
	if(n == nil) {
		jumpto(L, yes);
		return;
	}
	/* the condition's own line: a statement's node has the line its
	 * parser finished it on (an if without else, the next statement's) */
	if(n->srcline > 0)
		L->f->line = n->srcline;
	switch(n->type) {
	case OCONST:
		if(n->t != nil && isscalar(n->t) && ((1 << n->t->type) & MINTEGRAL) != 0) {
			jumpto(L, n->ival != 0 ? yes : no);
			return;
		}
		break;
	case OCAND:
		mid = ir_block_new(L->f);
		cond(L, n->left, mid, no);
		L->b = mid;
		cond(L, n->right, yes, no);
		return;
	case OCOR:
		mid = ir_block_new(L->f);
		cond(L, n->left, yes, mid);
		L->b = mid;
		cond(L, n->right, yes, no);
		return;
	case ONOT:
		cond(L, n->left, no, yes);
		return;
	default:
		if(cmppred(n, &pred, &sign) && n->left != nil && n->right != nil &&
		   isscalar(n->left->t) && isscalar(n->right->t)) {
			v = compare(L, n, truthtype(L));
			if(!failed(L))
				ir_branch(cur(L), v, yes, no);
			return;
		}
		break;
	}
	v = rvalue(L, n);
	if(failed(L))
		return;
	if(ir_type_is_float(temptype(L, v))) {
		z = zero(L, temptype(L, v));
		v = ir_cmp(cur(L), IR_NE, IR_SIGNED, truthtype(L), v, z);
	}
	if(temptype(L, v) == IR_VOID) {
		unsupported(L, n, "void condition");
		return;
	}
	ir_branch(cur(L), v, yes, no);
}

static void
pushloop(Lower *L, IrBlock *brk, IrBlock *cont)
{
	if(L->nloops >= Maxloops) {
		unsupported(L, nil, "loop nesting");
		return;
	}
	L->loops[L->nloops].brk = brk;
	L->loops[L->nloops].cont = cont;
	L->nloops++;
}

static IrBlock*
continuetarget(Lower *L)
{
	int i;

	for(i = L->nloops - 1; i >= 0; i--)
		if(L->loops[i].cont != nil)
			return L->loops[i].cont;
	return nil;
}

/* C99 case labels anywhere in the switch body, not inside nested switches. */
static void
collectcases(Node *n, Node **v, int *count, int max)
{
	if(n == nil || n->type == OSWITCH)
		return;
	if(n->type == OCASE || n->type == ODEFAULT) {
		if(*count < max)
			v[*count] = n;
		(*count)++;
		collectcases(n->right, v, count, max);
		return;
	}
	collectcases(n->left, v, count, max);
	collectcases(n->right, v, count, max);
}

static void
switchstmt(Lower *L, Node *n)
{
	enum { Maxcases = 1024 };
	Node *cases[Maxcases];
	uint64_t values[Maxcases];
	IrBlock *targets[Maxcases];
	IrBlock *end, *dflt;
	IrType t;
	int ncases, nvalues, i, v;

	ncases = 0;
	collectcases(n->right, cases, &ncases, Maxcases);
	if(ncases > Maxcases) {
		unsupported(L, n, "too many cases");
		return;
	}
	v = rvalue(L, n->left);
	if(failed(L))
		return;
	t = temptype(L, v);
	if(!ir_type_is_int(t)) {
		unsupported(L, n, "non-integer switch");
		return;
	}
	end = ir_block_new(L->f);
	dflt = end;
	for(i = 0; i < ncases; i++)
		if(cases[i]->type == ODEFAULT)
			dflt = labelblock(L, cases[i]);
	nvalues = 0;
	for(i = 0; i < ncases; i++) {
		if(cases[i]->type == ODEFAULT)
			continue;
		if(cases[i]->left == nil || cases[i]->left->type != OCONST) {
			unsupported(L, cases[i], "non-constant case");
			return;
		}
		values[nvalues] = (uvlong)(vlong)cases[i]->left->ival;
		targets[nvalues++] = labelblock(L, cases[i]);
	}
	ir_switch(cur(L), v, dflt, values, targets, nvalues);
	pushloop(L, end, nil);
	stmt(L, n->right);
	L->nloops--;
	openblock(L, end);
}

static void
ret(Lower *L, Node *n)
{
	IrType rt;
	int v;

	rt = L->f->ret;
	if(L->f->retaggr != nil) {
		if(n->left == nil) {
			unsupported(L, n, "aggregate function returns no value");
			return;
		}
		v = aggaddr(L, n->left);
		if(!failed(L))
			ir_return(cur(L), v);
		return;
	}
	if(n->left != nil) {
		v = rvalue(L, n->left);
		if(failed(L))
			return;
		if(rt == IR_VOID) {
			ir_return(cur(L), IR_NONE);
			return;
		}
		if(!isscalar(n->left->t)) {
			unsupported(L, n, "aggregate return");
			return;
		}
		ir_return(cur(L), convert(L, v, n->left->t, rt, L->rettype));
		return;
	}
	ir_return(cur(L), rt == IR_VOID ? IR_NONE : zero(L, rt));
}

/*
 * Alef `become f(args)`: a tail call when its result is this function's
 * own (no conversion between them), else an ordinary return of it.
 */
static void
become(Lower *L, Node *n)
{
	Node *c;
	IrInst *in;
	int v;

	c = n->left;
	if(c == nil || c->type != OCALL || isaggregate(c->t) || L->f->retaggr != nil) {
		unsupported(L, n, "become of this form");
		return;
	}
	v = call(L, c);
	if(failed(L))
		return;
	in = cur(L)->last;
	if(in != nil && in->op == IR_CALL && in->type == L->f->ret && in->dst == v) {
		in->tail = 1;
		ir_return(cur(L), v);
		return;
	}
	if(L->f->ret == IR_VOID)
		ir_return(cur(L), IR_NONE);
	else
		ir_return(cur(L), convert(L, v, c->t, L->f->ret, L->rettype));
}

/*
 * A statement list, in order.  Lists nest one OLIST per statement (macros
 * expand to thousands of them), so they are walked with a stack of their
 * own rather than recursion: each stmt() frame is large.
 */
static void
stmtlist(Lower *L, Node *n)
{
	Node **st, *x;
	int nst, cap;

	cap = 64;
	st = malloc(cap * sizeof st[0]);
	if(st == nil)
		fatal("IR lowering: out of memory");
	nst = 0;
	st[nst++] = n;
	while(nst > 0 && !failed(L)) {
		x = st[--nst];
		if(x == nil)
			continue;
		if(x->type != OLIST) {
			stmt(L, x);
			continue;
		}
		if(nst + 2 > cap) {
			cap *= 2;
			st = realloc(st, cap * sizeof st[0]);
			if(st == nil)
				fatal("IR lowering: out of memory");
		}
		st[nst++] = x->right;	/* after the left */
		st[nst++] = x->left;
	}
	free(st);
}

static void
stmt(Lower *L, Node *n)
{
	IrBlock *top, *body, *cont, *end, *alt;
	Node *clauses, *rest;

	if(n == nil || failed(L))
		return;
	if(n->srcline > 0 && n->type != OLIST)
		L->f->line = n->srcline;
	switch(n->type) {
	case OLIST:
		stmtlist(L, n);
		return;
	case OBLOCK:
		stmt(L, n->left);
		return;
	case OIF:
		body = ir_block_new(L->f);
		end = ir_block_new(L->f);
		if(n->right != nil && n->right->type == OELSE) {
			alt = ir_block_new(L->f);
			cond(L, n->left, body, alt);
			L->b = body;
			stmt(L, n->right->left);
			jumpto(L, end);
			L->b = alt;
			stmt(L, n->right->right);
		} else {
			cond(L, n->left, body, end);
			L->b = body;
			stmt(L, n->right);
		}
		openblock(L, end);
		return;
	case OWHILE:
		top = ir_block_new(L->f);
		body = ir_block_new(L->f);
		end = ir_block_new(L->f);
		openblock(L, top);
		cond(L, n->left, body, end);
		L->b = body;
		pushloop(L, end, top);
		stmt(L, n->right);
		L->nloops--;
		jumpto(L, top);
		L->b = end;
		return;
	case ODWHILE:
		body = ir_block_new(L->f);
		cont = ir_block_new(L->f);
		end = ir_block_new(L->f);
		openblock(L, body);
		pushloop(L, end, cont);
		stmt(L, n->right);
		L->nloops--;
		openblock(L, cont);
		cond(L, n->left, body, end);
		L->b = end;
		return;
	case OFOR:
		clauses = n->left;
		if(clauses == nil || clauses->right == nil) {
			unsupported(L, n, "for shape");
			return;
		}
		rest = clauses->right;
		stmt(L, clauses->left);
		top = ir_block_new(L->f);
		body = ir_block_new(L->f);
		cont = ir_block_new(L->f);
		end = ir_block_new(L->f);
		openblock(L, top);
		if(rest->left != nil)
			cond(L, rest->left, body, end);
		else
			jumpto(L, body);
		L->b = body;
		pushloop(L, end, cont);
		stmt(L, n->right);
		L->nloops--;
		openblock(L, cont);
		stmt(L, rest->right);
		jumpto(L, top);
		L->b = end;
		return;
	case OBREAK:
		/* Alef `break N` leaves N enclosing loops/switches (default 1) */
		if(n->ival < 1 || n->ival > L->nloops) {
			unsupported(L, n, "break outside a loop");
			return;
		}
		jumpto(L, L->loops[L->nloops - n->ival].brk);
		return;
	case OCONT:
		/* `continue N` resumes the N-th enclosing compound, a loop */
		if(n->ival != 1) {
			if(n->ival < 1 || n->ival > L->nloops || L->loops[L->nloops - n->ival].cont == nil) {
				unsupported(L, n, "continue N");
				return;
			}
			jumpto(L, L->loops[L->nloops - n->ival].cont);
			return;
		}
		if(continuetarget(L) == nil) {
			unsupported(L, n, "continue outside a loop");
			return;
		}
		jumpto(L, continuetarget(L));
		return;
	case OSWITCH:
		switchstmt(L, n);
		return;
	case OCASE:
	case ODEFAULT:
		openblock(L, labelblock(L, n));
		stmt(L, n->right);
		return;
	case OGOTO:
		if(n->sym == nil || n->left != nil) {
			unsupported(L, n, "computed goto");
			return;
		}
		jumpto(L, labelblock(L, n->sym));
		return;
	case OLABEL:
		if(n->sym == nil) {
			unsupported(L, n, "unnamed label");
			return;
		}
		openblock(L, labelblock(L, n->sym));
		stmt(L, n->left);
		return;
	case ORET:
		ret(L, n);
		return;
	case OBECOME:
		become(L, n);
		return;
	case ORESCUE: {
		/* skipped in the normal flow; `raise` jumps in */
		Node *rbody = n->left;
		IrBlock *lab, *skip;

		if(rbody != nil && rbody->type == OLABEL && rbody->sym != nil) {
			lab = labelblock(L, rbody->sym);
			rbody = rbody->left;
		} else
			lab = ir_block_new(L->f);
		skip = ir_block_new(L->f);
		jumpto(L, skip);
		L->b = lab;
		stmt(L, rbody);
		openblock(L, skip);
		L->currescue = lab;
		return;
	}
	case ORAISE:
		if(n->left != nil && n->left->sym != nil)
			jumpto(L, labelblock(L, n->left->sym));
		else if(L->currescue != nil)
			jumpto(L, L->currescue);
		else
			unsupported(L, n, "raise with no preceding rescue");
		return;
	}
	effect(L, n);
}

static void
lowerparams(Lower *L, Node *n)
{
	IrType t;
	int temp;

	if(n == nil || failed(L))
		return;
	if(n->type == OLIST) {
		lowerparams(L, n->left);
		lowerparams(L, n->right);
		return;
	}
	if(n->type == OVARARG) {
		L->f->variadic = 1;
		L->f->varargfrom = L->f->nparams;
		return;
	}
	if(n->t != nil && n->t->type == TVOID)
		return;
	if(n->type == OPROTO && n->t != nil) {
		/* an unnamed parameter: it keeps its ABI place, nothing reads it */
		if(isvalist(n->t))
			ir_param(L->f, IR_PTR);
		else if(isaggregate(n->t)) {
			IrAggregate *a = aggregate(L, n->t, n);

			if(!failed(L))
				ir_param_aggregate(L->f, a);
		} else if(isscalar(n->t)) {
			t = irtype(L, n->t, n);
			if(!failed(L))
				ir_param(L->f, t);
		} else
			unsupported(L, n, "parameter type");
		return;
	}
	if(n->type != ONAME || n->ti == nil || n->ti->class != Parameter) {
		unsupported(L, n, "parameter shape");
		return;
	}
	if(isvalist(n->t)) {
		/* decayed: a pointer to the caller's va_list */
		if(L->nvalistparams >= (int)nelem(L->valistparams)) {
			unsupported(L, n, "too many va_list parameters");
			return;
		}
		L->valistparams[L->nvalistparams++] = n->ti;
		temp = ir_param(L->f, IR_PTR);
		ir_store(cur(L), temp, localaddr(L, n));
		return;
	}
	if(isaggregate(n->t)) {
		IrAggregate *a;

		a = aggregate(L, n->t, n);
		if(failed(L))
			return;
		temp = ir_param_aggregate(L->f, a);
		ir_copy(cur(L), localaddr(L, n), temp, a);
		return;
	}
	if(!isscalar(n->t)) {
		unsupported(L, n, "parameter type");
		return;
	}
	t = irtype(L, n->t, n);
	if(failed(L))
		return;
	if(L->f->nparams >= 64) {
		unsupported(L, n, "more than 64 parameters");
		return;
	}
	if(signof(n->t) == IR_SIGNED)
		L->f->paramsigned |= (uint64_t)1 << L->f->nparams;
	temp = ir_param(L->f, t);
	ir_store(cur(L), temp, localaddr(L, n));
}

/*
 * Every block must end in a terminator.  Falling off the end returns 0 for
 * a value-returning function (C99 main(); elsewhere the value is
 * undefined); blocks reachable only by an unused label close the same way.
 */
static void
finish(Lower *L)
{
	IrBlock *b;
	IrType rt;
	int v;

	rt = L->f->ret;
	for(b = L->f->blocks; b != nil; b = b->next) {
		if(terminated(b))
			continue;
		v = IR_NONE;
		if(L->f->retaggr != nil)	/* an undefined value: fresh storage */
			v = ir_address_slot(b, ir_slot(L->f, L->f->retaggr->size,
				L->f->retaggr->align));
		else if(ir_type_is_float(rt))
			v = ir_const_float(b, rt, 0);
		else if(rt != IR_VOID)
			v = ir_const_int(b, rt, 0);
		ir_return(b, v);
	}
}

/*
 * The `par` arms lowerpar() queued while this function's concurrency was
 * lowered (nested pars included): each becomes a function of this module
 * that takes the shared frame and keeps its locals in the owner's slots.
 * They go with their owner - a failure in one is the owner's.
 */
static void
lowerarms(Lower *L)
{
	ParArm *arm;
	Lower A;
	IrFunction *f;

	for(arm = pendingpararms; arm != nil && !failed(L); arm = arm->next) {
		memset(&A, 0, sizeof A);
		A.context = L->context;
		A.m = L->m;
		A.owner = L;
		f = ir_function_find(L->m, arm->sym->name);
		if(f == nil)
			f = ir_function_new(L->m, arm->sym->name, IR_LOCAL, IR_VOID, 0);
		else if(f->blocks != nil) {
			unsupported(L, arm->body, "par arm defined twice");
			break;
		}
		ir_function_clear(f);
		f->linkage = IR_LOCAL;
		f->ret = IR_VOID;
		f->variadic = 0;
		f->frameof = L->f;
		f->line = arm->body != nil ? arm->body->srcline : 0;
		f->declline = f->line;
		A.f = f;
		A.frame = ir_param(f, IR_PTR);
		A.b = ir_block_new(f);
		stmt(&A, arm->body);
		if(!failed(&A))
			finish(&A);
		if(failed(&A))
			strcpy(L->why, A.why);
		free(A.labels);
		free(A.aggs);
	}
}

/*
 * The proc/task thunks lowerproc() queued while this function's concurrency
 * was lowered: `void thunk(void *block)` takes each argument from its
 * eight-byte slots of the block (lowerproc() stores floats and aggregates
 * as themselves, other scalars widened to long), calls the function and
 * frees the block.
 */
static void
lowerthunks(Lower *L)
{
	Thunk *th;
	Lower T;
	IrFunction *f, *callee, *release;
	IrAggregate *argagg[Maxthunkargs];
	IrInst *in;
	Node fn;
	Type *t, *slot;
	int argv[Maxthunkargs], argblock, addr, dest, i;

	slot = builtype[TLINT];
	for(th = pendingthunks; th != nil && !failed(L); th = th->next) {
		memset(&T, 0, sizeof T);
		T.context = L->context;
		T.m = L->m;
		f = ir_function_find(L->m, th->sym->name);
		if(f == nil)
			f = ir_function_new(L->m, th->sym->name, IR_LOCAL, IR_VOID, 0);
		else if(f->blocks != nil) {
			unsupported(L, nil, "proc/task thunk defined twice");
			break;
		}
		ir_function_clear(f);
		f->linkage = IR_LOCAL;
		f->ret = IR_VOID;
		f->variadic = 0;
		T.f = f;
		argblock = ir_param(f, IR_PTR);
		T.b = ir_block_new(f);
		memset(&fn, 0, sizeof fn);
		fn.type = ONAME;
		fn.sym = th->fn;
		fn.t = th->fnt;
		callee = function(&T, &fn, nil);
		for(i = 0; i < th->nargs && !failed(&T); i++) {
			t = th->t[i];
			argagg[i] = nil;
			addr = ir_binary(cur(&T), IR_ADD, IR_UNSIGNED, argblock,
				ir_const_int(cur(&T), intptrtype(&T), 8L * th->slot0[i]));
			if(isaggregate(t)) {
				argagg[i] = aggregate(&T, t, nil);
				argv[i] = addr;
				continue;
			}
			if(((1 << t->type) & (MFLOAT|MSFLOAT|MLFLOAT)) != 0)
				argv[i] = ir_load(cur(&T), irtype(&T, t, nil), addr);
			else
				argv[i] = convert(&T, ir_load(cur(&T), irtype(&T, slot, nil), addr),
					slot, irtype(&T, t, nil), t);
			if(callee != nil && i < callee->nparams)
				argv[i] = convert(&T, argv[i], t,
					callee->temps[callee->params[i]], nil);
		}
		if(failed(&T) || callee == nil) {
			strcpy(L->why, T.why[0] != 0 ? T.why : "proc/task callee");
			free(T.aggs);
			break;
		}
		dest = callee->retaggr != nil ? aggtemp(&T, callee->retaggr) : IR_NONE;
		ir_call(cur(&T), callee, argv, th->nargs);
		in = cur(&T)->last;
		for(i = 0; i < th->nargs; i++) {
			if(argagg[i] != nil)
				ir_call_aggregate_arg(in, i, argagg[i]);
			else if(signof(th->t[i]) == IR_SIGNED)
				in->argsigned |= (uint64_t)1 << i;
		}
		if(dest != IR_NONE) {
			in->agg = callee->retaggr;
			in->b = dest;
		}
		release = function(&T, unallocnode, nil);
		if(release != nil) {
			ir_call(cur(&T), release, &argblock, 1);
			ir_return(cur(&T), IR_NONE);
		}
		if(failed(&T))
			strcpy(L->why, T.why);
		free(T.aggs);
	}
}

IrModule*
lower_function(const CompilationContext *context, Node *name, Node *body, int dump)
{
	Lower L;
	Node *fn;
	IrType ret;
	char err[256];

	/* fn->t is the return type; its class is the declaration's (decl.c) */
	fn = name != nil ? name->left : nil;
	if(fn == nil || name->sym == nil || fn->t == nil)
		return nil;
	memset(&L, 0, sizeof L);
	L.context = context;
	L.m = ir_module_new(name->sym->name);
	L.rettype = fn->t;
	ret = isaggregate(fn->t) ? IR_VOID : irtype(&L, fn->t, fn);
	if(!failed(&L)) {
		L.f = ir_function_new(L.m, name->sym->name,
			fn->t->class == Internal ? IR_LOCAL : IR_EXPORT, ret, 0);
		if(isaggregate(fn->t))
			L.f->retaggr = aggregate(&L, fn->t, fn);
		L.f->retsign = signof(fn->t);
		L.f->line = name->srcline;
		L.f->declline = name->srcline;
		L.f->naked = declisnaked(name->sym->name);
		L.f->regparm = declregparm(name->sym->name);
		L.b = ir_block_new(L.f);
		lowerparams(&L, fn->left);
		stmt(&L, body);
		if(!failed(&L))
			finish(&L);
		if(!failed(&L))
			lowerarms(&L);
		if(!failed(&L))
			lowerthunks(&L);
	}
	pendingthunks = nil;
	free(L.locals);
	free(L.labels);
	free(L.aggs);
	if(dump)
		dumped = 1;
	if(failed(&L)) {
		fellback++;
		strcpy(lastwhy, L.why);
		if(dump)
			fprint(1, "ir: fallback @%s: %s\n", name->sym->name, L.why);
		ir_module_free(L.m);
		return nil;
	}
	lowered++;
	if(ir_verify(L.m, err, sizeof err) != 0)
		fatal("IR lowering of %s fails verification: %s", name->sym->name, err);
	if(dump) {
		IrFunction *f;

		for(f = L.m->funcs; f != nil; f = f->next)
			if(f->blocks != nil)
				ir_dump_function(f, stdout);
		fflush(stdout);
	}
	return L.m;
}

const char*
lower_why(void)
{
	return lastwhy;
}

static String*
dat_string(Node *n)
{
	String *s;

	while(n != nil && (n->type == OCONV || n->type == OCAST || n->type == OADDR))
		n = n->left;
	if(n == nil || n->type != ONAME)
		return nil;
	for(s = strdat; s != nil; s = s->next)
		if(s->n.sym == n->sym)
			return s;
	return nil;
}

static Node*
dat_address(Node *n, long *addend)
{
	String *s;

	*addend = 0;
	while(n != nil && (n->type == OCONV || n->type == OCAST))
		n = n->left;
	if((s = dat_string(n)) != nil)
		return &s->n;
	if(n != nil && n->type == OADDR && n->left != nil && n->left->type == ONAME)
		return n->left;
	if(n != nil && n->type == ONAME && n->t != nil &&
	   (n->t->type == TARRAY || n->t->type == TFUNC))
		return n;
	if(n != nil && n->type == OADD && n->left != nil &&
	   n->left->type == OADDR && n->left->left != nil &&
	   n->left->left->type == ONAME && n->right != nil &&
	   n->right->type == OCONST) {
		*addend = n->right->ival;
		return n->left->left;
	}
	return nil;
}

/* A brace-elided nested array list fills scalar leaves, not whole rows. */
static int
dat_flat_list(Node *n, int strrows)
{
	if(n == nil)
		return 1;
	if(n->type == OLIST)
		return dat_flat_list(n->left, strrows) && dat_flat_list(n->right, strrows);
	if(n->type == OILIST || n->type == OINDEX)
		return 0;
	/* a string is a whole row of characters, but one leaf of pointers */
	return !strrows || dat_string(n) == nil;
}

/* An array a string literal can initialize: of characters (or wide ones),
 * never of pointers, whose elements a string only initializes one by one. */
static int
dat_chararray(Type *t)
{
	return t != nil && t->type == TARRAY && t->next != nil &&
		((1 << t->next->type) & MINTEGRAL) != 0;
}

static Type*
dat_innermost_array(Type *t)
{
	while(t != nil && t->type == TARRAY && t->next != nil)
		t = t->next;
	return t;
}

static int
dat_list_count(Node *n)
{
	if(n == nil)
		return 0;
	if(n->type == OLIST)
		return dat_list_count(n->left) + dat_list_count(n->right);
	return 1;
}

static void
dat_init(Node *init, Type *t, unsigned char *bytes, Node **relocs,
	long *addends, long limit)
{
	Node **items, *v, *target;
	Type *member;
	String *s;
	long addend, pos, idx;
	int count, i, j;

	if(init == nil || t == nil || limit <= 0)
		return;
	if(dat_chararray(t) && (s = dat_string(init)) != nil) {
		for(i = 0; i < s->len && i < limit; i++)
			bytes[i] = (unsigned char)s->string[i];
		return;
	}
	if(init->type == OILIST) {
		int maxitems = dat_list_count(init->left);

		items = malloc((size_t)(maxitems > 0 ? maxitems : 1) * sizeof items[0]);
		if(items == nil)
			fatal("IR data lowering: out of memory");
		count = 0;
		if(!flatten(init->left, items, &count, maxitems))
			fatal("IR data lowering: malformed initializer list");
		if(t->type == TARRAY) {
			if(count == 1 && dat_chararray(t) && dat_string(items[0]) != nil) {
				dat_init(items[0], t, bytes, relocs, addends, limit);
				free(items);
				return;
			}
			if(t->next != nil && t->next->type == TARRAY && count > 0 &&
			   dat_flat_list(init->left, dat_chararray(t->next))) {
				Type *et = dat_innermost_array(t->next);
				long slots = et != nil && et->size > 0 ? limit / et->size : 0;

				for(i = 0; i < count && i < slots; i++)
					dat_init(items[i], et, bytes + i * et->size,
						relocs + i * et->size, addends + i * et->size,
						limit - i * et->size);
				free(items);
				return;
			}
			idx = 0;
			for(i = 0; i < count; i++) {
				v = items[i];
				if(v->type == OINDEX) {
					Node *di = stripconv(v->left);
					if(di == nil || di->type != OCONST)
						fatal("IR data lowering: non-constant array designator");
					idx = di->ival;
					v = v->right;
				}
				pos = idx * t->next->size;
				if(pos < 0 || pos + t->next->size > limit)
					fatal("IR data lowering: array initializer is out of bounds");
				dat_init(v, t->next, bytes + pos, relocs + pos,
					addends + pos, limit - pos);
				idx++;
			}
			free(items);
			return;
		}
		if(((1 << t->type) & MCOMPLEX) == 0 && t->next == nil) {
			pos = 0;
			for(i = 0; i < count && pos < limit; i++) {
				Type *et = items[i]->t != nil ? items[i]->t : t;
				long es = et->size > 0 && et->size <= limit - pos ? et->size : limit - pos;
				dat_init(items[i], et, bytes + pos, relocs + pos,
					addends + pos, limit - pos);
				pos += es;
			}
			free(items);
			return;
		}
		member = t->next;
		while(member != nil && isanonbf(member))
			member = member->member;
		for(i = 0; i < count; i++) {
			v = items[i];
			if(v->type == OINDEX && v->sym != nil) {
				for(member = t->next; member != nil; member = member->member)
					if(member->tag != nil && !strcmp(member->tag->name, v->sym->name))
						break;
				if(member == nil)
					fatal("IR data lowering: unknown designated member");
				v = v->left;
			}
			while(member != nil && (member->type == TFUNC || isanonbf(member)))
				member = member->member;
			if(member == nil)
				break;
			dat_init(v, member, bytes + member->offset, relocs + member->offset,
				addends + member->offset, limit - member->offset);
			member = member->member;
			while(member != nil && isanonbf(member))
				member = member->member;
		}
		free(items);
		return;
	}
	/* A scalar against an aggregate initializes its first scalar leaf
	 * (C brace elision), leaving all later bytes zero. */
	if(t->type == TARRAY && t->next != nil) {
		dat_init(init, t->next, bytes, relocs, addends, limit);
		return;
	}
	if(((1 << t->type) & MCOMPLEX) != 0) {
		member = t->next;
		while(member != nil && (member->type == TFUNC || isanonbf(member)))
			member = member->member;
		if(member != nil && member->offset < limit)
			dat_init(init, member, bytes + member->offset, relocs + member->offset,
				addends + member->offset, limit - member->offset);
		return;
	}
	v = stripconv(init);
	target = dat_address(v, &addend);
	if(target != nil) {
		relocs[0] = target;
		addends[0] = addend;
		return;
	}
	if(v == nil || v->type != OCONST)
		fatal("IR data lowering: initializer is not constant");
	if(((1 << t->type) & (MFLOAT|MSFLOAT|MLFLOAT)) != 0) {
		if(t->type == TLFLOAT && t->size > 8) {
			unsigned char raw[16];

			memset(raw, 0, sizeof raw);
			if(v->aux != nil && v->t != nil && v->t->type == TLFLOAT)
				memmove(raw, v->aux, sizeof raw);
			else
				dbl2ext(v->fval, raw);
			for(j = 0; j < t->size && j < limit; j++)
				bytes[j] = raw[j];
		} else if(t->type == TSFLOAT) {
			float f = (float)v->fval;

			memcpy(bytes, &f, limit < 4 ? (size_t)limit : 4);
		} else
			memcpy(bytes, &v->fval, limit < 8 ? (size_t)limit : 8);
		return;
	}
	if(t->bitw != 0 && t->bitw != BFZERO) {
		uvlong word, mask;
		long nbyte;

		word = 0;
		nbyte = t->size < limit ? t->size : limit;
		if(nbyte > (long)sizeof word)
			nbyte = sizeof word;
		memcpy(&word, bytes, (size_t)nbyte);
		mask = t->bitw >= 64 ? ~(uvlong)0 : ((uvlong)1 << t->bitw) - 1;
		mask <<= t->bitpos;
		word = (word & ~mask) | (((uvlong)v->ival << t->bitpos) & mask);
		memcpy(bytes, &word, (size_t)nbyte);
		return;
	}
	for(j = 0; j < t->size && j < limit; j++)
		bytes[j] = (unsigned char)(((uvlong)v->ival >> (8*j)) & 255);
}

static int
dat_const(Type *t)
{
	return t != nil && ((t->qual & Qconst) != 0 ||
		(t->type == TARRAY && dat_const(t->next)));
}

IrModule*
lower_global_data(const CompilationContext *context, Node *n)
{
	IrModule *m;
	IrGlobal *g;
	Node **relocs;
	long *addends;
	char *name, *target;
	int i, cls;

	USED(context);
	if(n == nil || n->sym == nil || n->t == nil || n->t->type == TFUNC)
		return nil;
	/* an initializer already found wrong (globinit) is not lowered */
	if(nerr != 0)
		return nil;
	/* Typedefs made while a struct tag was incomplete retain a TXXX shell;
	 * resolve it before the IR records the object's final size/layout. */
	if(n->t->type == TXXX)
		typesut(n->t);
	name = dataname(n);
	cls = nodeclass(n);
	m = ir_module_new(file != nil ? file : "");
	g = ir_global_new(m, name, cls == Internal ? IR_LOCAL : IR_EXPORT,
		n->t->size, alignof(n->t), nil);
	g->defined = 1;
	g->has_initializer = n->init != nil;
	g->readonly = dat_const(n->t);
	g->tls = n->t->tls || (n->ti != nil && n->ti->t != nil && n->ti->t->tls);
	if(n->t->size == 0)
		return m;
	g->init = calloc(1, n->t->size);
	relocs = calloc(n->t->size, sizeof relocs[0]);
	addends = calloc(n->t->size, sizeof addends[0]);
	if(g->init == nil || relocs == nil || addends == nil)
		fatal("IR data lowering: out of memory");
	dat_init(n->init, n->t, g->init, relocs, addends, n->t->size);
	for(i = 0; i < n->t->size; i++)
		if(relocs[i] != nil) {
			if(relocs[i]->t != nil && relocs[i]->t->type == TFUNC) {
				/* the module says which targets are code */
				target = relocs[i]->sym->name;
				if(ir_function_find(m, target) == nil)
					ir_function_new(m, target, IR_EXTERN, IR_VOID, 1);
			} else
				target = dataname(relocs[i]);
			ir_global_reloc(g, i, target, addends[i]);
			i += context->target_info->pointer_size - 1;
		}
	free(relocs);
	free(addends);
	return m;
}

IrModule*
lower_strings(const CompilationContext *context)
{
	IrModule *m;
	IrGlobal *g;
	String *s, **v;
	int n, i;

	USED(context);
	n = 0;
	for(s = strdat; s != nil && s != stringsdone; s = s->next)
		n++;
	if(n == 0)
		return nil;
	v = malloc(n * sizeof v[0]);
	if(v == nil)
		fatal("IR data lowering: out of memory");
	/* strdat is newest first */
	i = n;
	for(s = strdat; s != nil && s != stringsdone; s = s->next)
		v[--i] = s;
	stringsdone = strdat;
	m = ir_module_new(file != nil ? file : "");
	for(i = 0; i < n; i++) {
		s = v[i];
		g = ir_global_new(m, s->n.sym->name, IR_LOCAL, s->len, 1,
			(unsigned char*)s->string);
		g->defined = 1;
		g->has_initializer = 1;
		g->readonly = 1;
	}
	free(v);
	return m;
}

IrModule*
lower_unit(const CompilationContext *context)
{
	IrModule *m;
	IrSymbolAttr *a;
	char *name;
	int i, vis, ctor;

	USED(context);
	m = ir_module_new(file != nil ? file : "");
	for(i = 0; declattr(i, &name, &vis, &ctor); i++) {
		a = ir_symbol_attr(m, name);
		/* the newest explicit visibility wins */
		if(vis != 0) {
			a->hasvisibility = 1;
			switch(vis - 1) {
			case 1:	a->visibility = IR_VISIBILITY_HIDDEN; break;
			case 2:	a->visibility = IR_VISIBILITY_PROTECTED; break;
			default: a->visibility = IR_VISIBILITY_DEFAULT; break;
			}
		}
		if(ctor & Declctor)
			a->constructor = 1;
		if(ctor & Decldtor)
			a->destructor = 1;
	}
	for(i = 0; i < naliases; i++)
		ir_alias_new(m, aliases[i].name, aliases[i].target, aliases[i].weak);
	return m;
}

void
lower_finish(void)
{
	int i;

	if(dumped)
		fprint(1, "ir: %d lowered, %d fell back\n", lowered, fellback);
	for(i = 0; i < nstatics; i++)
		free(statics[i].name);
	free(statics);
	statics = nil;
	nstatics = capstatics = 0;
	stringsdone = nil;
	lowered = fellback = dumped = 0;
	while(ubnames != nil) {
		UbName *u = ubnames;

		ubnames = u->next;
		free(u->key);
		free(u->name);
		free(u);
	}
	nubdata = 0;
	while(ubsources != nil) {
		UbSource *u = ubsources;

		ubsources = u->next;
		free(u->name);
		free(u->text);
		free(u->lines);
		free(u);
	}
}
