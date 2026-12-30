/*
 * Local optimization of the Alef IR, for a backend that asks for it
 * (ir_optimize()): constant operations are folded, a pure operation
 * already computed in the same block is not computed again, and one whose
 * result nothing reads is dropped.
 *
 * The IR is not SSA, so everything here is about temporaries assigned
 * once: such a temporary holds one value from its definition on, and two
 * operations of the same kind on the same ones give the same result.
 *
 * Memory is left alone, but for the slots no address of which escapes
 * (private slots): only this function's LOADs and STOREs reach them.  The
 * IR does not say what is volatile, so every other LOAD stays.
 */
#include <stdlib.h>
#include <string.h>

#include "ir.h"

typedef struct Opt Opt;
struct Opt {
	IrFunction *f;
	int *ndef;
	int *nuse;
	IrInst **def;		/* the definition of a temporary assigned once */
	int *same;		/* the temporary that already holds its value */
	unsigned char *private;	/* slot -> only loaded and stored whole */
	int *held;		/* slot -> the temporary its last STORE in this block
				 * stored, for a slot one block uses; else IR_NONE */
	unsigned char *local;	/* private slot -> all of it in one block */
	int ptrbits;
};

static void *
zalloc(size_t n)
{
	void *p;

	p = calloc(1, n ? n : 1);
	if(p == NULL)
		abort();
	return p;
}

/* fn(&t) for every temporary i reads. */
static void
eachuse(IrInst *i, void (*fn)(Opt*, int*), Opt *o)
{
	int k;

	if(i->a >= 0)
		fn(o, &i->a);
	if(i->b >= 0)
		fn(o, &i->b);
	for(k = 0; k < i->nargs; k++)
		fn(o, &i->args[k]);
	if(i->asmx != NULL)
		for(k = 0; k < i->asmx->nout + i->asmx->nin; k++) {
			if(i->asmx->ops[k].addr >= 0)
				fn(o, &i->asmx->ops[k].addr);
			if(i->asmx->ops[k].value >= 0)
				fn(o, &i->asmx->ops[k].value);
		}
}

static void
adduse(Opt *o, int *t)
{
	o->nuse[*t]++;
}

static void
dropuse(Opt *o, int *t)
{
	o->nuse[*t]--;
}

static void
rename1(Opt *o, int *t)
{
	*t = o->same[*t];
}

static int
bits(const Opt *o, IrType t)
{
	return t == IR_PTR ? o->ptrbits : (int)ir_type_bits(t);
}

static int
intlike(IrType t)
{
	return ir_type_is_int(t) || t == IR_PTR;
}

static uint64_t
truncto(uint64_t v, int n)
{
	return n >= 64 ? v : v & (((uint64_t)1 << n) - 1);
}

static int64_t
signedof(uint64_t v, int n)
{
	if(n < 64 && ((v >> (n - 1)) & 1))
		v |= ~(uint64_t)0 << n;
	return (int64_t)v;
}

/* t is an integer constant: its bits, truncated to its type. */
static int
constof(const Opt *o, int t, uint64_t *v)
{
	const IrInst *d;

	d = o->def[t];
	if(d == NULL || d->op != IR_CONST || !intlike(d->type))
		return 0;
	*v = d->imm;
	return 1;
}

static void
makeconst(Opt *o, IrInst *i, uint64_t v)
{
	eachuse(i, dropuse, o);
	i->op = IR_CONST;
	i->a = i->b = IR_NONE;
	i->imm = truncto(v, bits(o, i->type));
}

/* i's result is t, unchanged. */
static void
makecopy(Opt *o, IrInst *i, int t)
{
	eachuse(i, dropuse, o);
	i->op = IR_CAST;
	i->sign = IR_UNSIGNED;
	i->a = t;
	i->b = IR_NONE;
	o->nuse[t]++;
}

static void
foldcmp(Opt *o, IrInst *i, uint64_t x, uint64_t y)
{
	int64_t sx, sy;
	int n, lt, eq, r;

	n = bits(o, o->f->temps[i->a]);
	sx = signedof(x, n);
	sy = signedof(y, n);
	lt = i->sign == IR_SIGNED ? sx < sy : x < y;
	eq = x == y;
	r = 0;
	switch(i->pred) {
	case IR_EQ:	r = eq; break;
	case IR_NE:	r = !eq; break;
	case IR_LT:	r = lt; break;
	case IR_LE:	r = lt || eq; break;
	case IR_GT:	r = !lt && !eq; break;
	case IR_GE:	r = !lt; break;
	}
	makeconst(o, i, (uint64_t)r);
}

/* An operation on constants, or one that changes nothing. */
static void
fold(Opt *o, IrInst *i)
{
	uint64_t x, y, r;
	int64_t sx, sy;
	int n, kx, ky, t;

	if(i->dst < 0 || i->a < 0 || !intlike(i->type) || !intlike(o->f->temps[i->a]))
		return;
	kx = constof(o, i->a, &x);
	n = bits(o, i->type);
	if(i->op == IR_CAST) {
		if(!kx)
			return;
		if(i->sign == IR_SIGNED)
			x = (uint64_t)signedof(x, bits(o, o->f->temps[i->a]));
		makeconst(o, i, x);
		return;
	}
	if(i->op == IR_NEG) {
		if(kx)
			makeconst(o, i, 0 - x);
		return;
	}
	if(i->b < 0 || !intlike(o->f->temps[i->b]))
		return;
	ky = constof(o, i->b, &y);
	if(i->op == IR_CMP) {
		if(kx && ky)
			foldcmp(o, i, x, y);
		return;
	}
	/* a constant on the left of a commutative operation goes right */
	if(kx && !ky && i->type != IR_PTR && (i->op == IR_ADD || i->op == IR_MUL ||
	   i->op == IR_AND || i->op == IR_OR || i->op == IR_XOR)) {
		t = i->a;
		i->a = i->b;
		i->b = t;
		y = x;
		kx = 0;
		ky = 1;
	}
	if(!ky)
		return;
	if(!kx) {
		if(o->f->temps[i->a] != i->type || o->ndef[i->a] != 1)
			return;
		if((y == 0 && (i->op == IR_ADD || i->op == IR_SUB || i->op == IR_OR ||
		    i->op == IR_XOR || i->op == IR_SHL || i->op == IR_SHR)) ||
		   (y == 1 && (i->op == IR_MUL || i->op == IR_DIV)))
			makecopy(o, i, i->a);
		return;
	}
	if(i->type == IR_PTR)
		return;		/* the offset's extension is the target's concern */
	sx = signedof(x, n);
	sy = signedof(y, n);
	switch(i->op) {
	case IR_ADD:	r = x + y; break;
	case IR_SUB:	r = x - y; break;
	case IR_MUL:	r = x * y; break;
	case IR_AND:	r = x & y; break;
	case IR_OR:	r = x | y; break;
	case IR_XOR:	r = x ^ y; break;
	case IR_SHL:
		if(y >= (uint64_t)n)
			return;
		r = x << y;
		break;
	case IR_SHR:
		if(y >= (uint64_t)n)
			return;
		if(i->sign == IR_SIGNED) {
			r = x >> y;
			if(sx < 0 && y > 0)
				r |= ~(uint64_t)0 << (n - (int)y);
		} else
			r = x >> y;
		break;
	case IR_DIV:
	case IR_MOD:
		/* what traps still traps */
		if(y == 0 || (i->sign == IR_SIGNED && sy == -1))
			return;
		if(i->sign == IR_SIGNED)
			r = (uint64_t)(i->op == IR_DIV ? sx / sy : sx % sy);
		else
			r = i->op == IR_DIV ? x / y : x % y;
		break;
	default:
		return;
	}
	makeconst(o, i, r);
}

/* A result that depends on nothing but the operands. */
static int
pure(const Opt *o, const IrInst *i)
{
	switch(i->op) {
	case IR_CONST:
	case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV: case IR_MOD:
	case IR_AND: case IR_OR: case IR_XOR: case IR_SHL: case IR_SHR:
	case IR_CMP: case IR_CAST: case IR_NEG:
		return 1;
	case IR_ADDRESS:
		return i->global == NULL || !i->global->tls;
	case IR_LOAD:
		return o->def[i->a] != NULL && o->def[i->a]->op == IR_ADDRESS &&
			o->def[i->a]->slot != IR_NONE && o->def[i->a]->slotowner == NULL &&
			o->private[o->def[i->a]->slot];
	default:
		return 0;
	}
}

/* The slot a LOAD or STORE through a private slot's address names, or -1. */
static int
slotof(const Opt *o, const IrInst *i)
{
	const IrInst *d;

	if((i->op != IR_LOAD && i->op != IR_STORE) || (d = o->def[i->a]) == NULL)
		return -1;
	if(d->op != IR_ADDRESS || d->slot == IR_NONE || d->slotowner != NULL || !o->private[d->slot])
		return -1;
	return d->slot;
}

int
ir_returns_twice(const IrFunction *callee)
{
	const char *s;

	if(callee == NULL)
		return 0;
	s = callee->name;
	return strstr(s, "setjmp") != NULL || strstr(s, "getcontext") != NULL ||
		strstr(s, "savectx") != NULL || strcmp(s, "vfork") == 0;
}

/* i reads t: a slot's address used for anything but a whole access ends
 * its privacy. */
static void
escape(Opt *o, const IrInst *i, int t, int isaddr)
{
	const IrInst *d;

	d = o->def[t];
	if(d == NULL || d->op != IR_ADDRESS || d->slot == IR_NONE || d->slotowner != NULL)
		return;
	if(!isaddr || i->type == IR_FX || (unsigned long)bits(o, i->type) / 8 != o->f->slots[d->slot].size)
		o->private[d->slot] = 0;
}

static IrInst *escaping;

static void
escapeuse(Opt *o, int *t)
{
	escape(o, escaping, *t, t == &escaping->a &&
		(escaping->op == IR_LOAD || escaping->op == IR_STORE));
}

static void
privateslots(Opt *o)
{
	IrFunction *f;
	IrBlock *b;
	IrInst *i;
	IrType *type;
	int k, s;

	f = o->f;
	o->private = zalloc(f->nslots + 1);
	if(f->frameof != NULL)
		return;
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next)
			if(i->op == IR_FRAME || (i->op == IR_CALL && ir_returns_twice(i->callee)))
				return;
	type = zalloc((f->nslots + 1) * sizeof type[0]);
	memset(o->private, 1, f->nslots + 1);
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next) {
			/* an address some path may not have set is no name */
			if(i->op == IR_ADDRESS && i->slot != IR_NONE && i->slotowner == NULL &&
			   o->def[i->dst] != i)
				o->private[i->slot] = 0;
			escaping = i;
			eachuse(i, escapeuse, o);
		}
	/* one type throughout, so that a LOAD gives what a STORE put */
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next)
			if((s = slotof(o, i)) >= 0) {
				if(type[s] != IR_VOID && type[s] != i->type)
					o->private[s] = 0;
				type[s] = i->type;
			}
	for(k = 0; k < f->nslots; k++)
		if(type[k] == IR_VOID)
			o->private[k] = 0;
	free(type);
}

/* Which private slots one block alone reads and writes. */
static void
localslots(Opt *o)
{
	IrBlock *b, **at;
	IrInst *i;
	int k, s;

	o->local = zalloc(o->f->nslots + 1);
	o->held = zalloc((o->f->nslots + 1) * sizeof o->held[0]);
	at = zalloc((o->f->nslots + 1) * sizeof at[0]);
	for(k = 0; k < o->f->nslots; k++)
		o->local[k] = o->private[k];
	for(b = o->f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next)
			if((s = slotof(o, i)) >= 0) {
				if(at[s] != NULL && at[s] != b)
					o->local[s] = 0;
				at[s] = b;
			}
	free(at);
}

static int
samevalue(const IrInst *x, const IrInst *y)
{
	if(x->op != y->op || x->type != y->type || x->a != y->a || x->b != y->b)
		return 0;
	switch(x->op) {
	case IR_CONST:
		return x->imm == y->imm && memcmp(&x->fimm, &y->fimm, sizeof x->fimm) == 0 &&
			x->fxbits == NULL && y->fxbits == NULL;
	case IR_ADDRESS:
		return x->global == y->global && x->callee == y->callee &&
			x->slot == y->slot && x->slotowner == y->slotowner;
	case IR_CMP:
		return x->pred == y->pred && x->sign == y->sign;
	default:
		return x->sign == y->sign;
	}
}

static unsigned
hash(const IrInst *i)
{
	return ((unsigned)i->op * 31 + (unsigned)i->a) * 1000003u + (unsigned)i->b * 257u +
		(unsigned)i->imm + (unsigned)(i->slot + 1) * 7u;
}

enum { Nhash = 256 };

/* A value available in the block being read. */
typedef struct Avail Avail;
struct Avail {
	IrInst *i;
	Avail *next;
};

static int
operandsonce(const Opt *o, const IrInst *i)
{
	return (i->a < 0 || o->ndef[i->a] == 1) && (i->b < 0 || o->ndef[i->b] == 1);
}

/*
 * Fold, and find what the block already computed: t's uses become uses
 * of the first temporary with its value.  A copy is its source.
 */
static void
values(Opt *o, IrBlock *b)
{
	Avail *table[Nhash], *pool, *v, **p;
	IrInst *i;
	unsigned h;
	int n, s;

	n = 0;
	for(i = b->first; i != NULL; i = i->next)
		n++;
	pool = zalloc((n + 1) * sizeof pool[0]);
	memset(table, 0, sizeof table);
	for(s = 0; s < o->f->nslots; s++)
		o->held[s] = IR_NONE;
	n = 0;
	for(i = b->first; i != NULL; i = i->next) {
		eachuse(i, dropuse, o);
		eachuse(i, rename1, o);
		eachuse(i, adduse, o);
		fold(o, i);
		if(i->op == IR_STORE && (s = slotof(o, i)) >= 0) {
			/* what was loaded from the slot is old */
			for(h = 0; h < Nhash; h++)
				for(p = &table[h]; *p != NULL; )
					if(slotof(o, (*p)->i) == s)
						*p = (*p)->next;
					else
						p = &(*p)->next;
			o->held[s] = o->local[s] && o->ndef[i->b] == 1 ? i->b : IR_NONE;
			continue;
		}
		if(i->dst < 0 || o->ndef[i->dst] != 1 || !pure(o, i) || !operandsonce(o, i))
			continue;
		if(i->op == IR_LOAD && (s = slotof(o, i)) >= 0 && o->held[s] != IR_NONE) {
			o->same[i->dst] = o->held[s];
			continue;
		}
		if(i->op == IR_CAST && o->f->temps[i->a] == i->type) {
			o->same[i->dst] = i->a;
			continue;
		}
		h = hash(i) % Nhash;
		for(v = table[h]; v != NULL; v = v->next)
			if(samevalue(v->i, i))
				break;
		if(v != NULL) {
			o->same[i->dst] = v->i->dst;
			continue;
		}
		v = &pool[n++];
		v->i = i;
		v->next = table[h];
		table[h] = v;
	}
	free(pool);
}

/* Pure instructions whose result nothing reads, and STOREs to private
 * slots nothing loads. */
static void
dead(Opt *o)
{
	IrBlock *b;
	IrInst *i, *prev, *next, **v;
	int n, k, s, any, *loads;

	loads = zalloc((o->f->nslots + 1) * sizeof loads[0]);
	do {
		any = 0;
		memset(loads, 0, (o->f->nslots + 1) * sizeof loads[0]);
		for(b = o->f->blocks; b != NULL; b = b->next)
			for(i = b->first; i != NULL; i = i->next)
				if(i->op == IR_LOAD && (s = slotof(o, i)) >= 0)
					loads[s]++;
		for(b = o->f->blocks; b != NULL; b = b->next) {
			n = 0;
			for(i = b->first; i != NULL; i = i->next)
				n++;
			v = zalloc((n + 1) * sizeof v[0]);
			n = 0;
			for(i = b->first; i != NULL; i = i->next)
				v[n++] = i;
			for(k = n - 1; k >= 0; k--) {
				i = v[k];
				if(i->op == IR_STORE) {
					if((s = slotof(o, i)) < 0 || loads[s] != 0)
						continue;
				} else if(i->dst < 0 || o->nuse[i->dst] != 0 || !pure(o, i))
					continue;
				eachuse(i, dropuse, o);
				i->op = IR_NOPS;
				any = 1;
			}
			free(v);
			prev = NULL;
			for(i = b->first; i != NULL; i = next) {
				next = i->next;
				if(i->op != IR_NOPS) {
					prev = i;
					continue;
				}
				if(i->dst >= 0 && o->def[i->dst] == i)
					o->def[i->dst] = NULL;
				if(prev == NULL)
					b->first = next;
				else
					prev->next = next;
				if(b->last == i)
					b->last = prev;
				free(i->fxbits);
				free(i);
			}
		}
	} while(any);
	free(loads);
}

void
ir_optimize(IrFunction *f, int ptrbits)
{
	Opt o;
	IrBlock *b;
	IrInst *i;
	int k;

	if(f->blocks == NULL || f->naked)
		return;
	memset(&o, 0, sizeof o);
	o.f = f;
	o.ptrbits = ptrbits;
	o.ndef = zalloc((f->ntemps + 1) * sizeof o.ndef[0]);
	o.nuse = zalloc((f->ntemps + 1) * sizeof o.nuse[0]);
	o.def = zalloc((f->ntemps + 1) * sizeof o.def[0]);
	o.same = zalloc((f->ntemps + 1) * sizeof o.same[0]);
	for(k = 0; k < f->ntemps; k++)
		o.same[k] = k;
	for(k = 0; k < f->nparams; k++)
		o.ndef[f->params[k]]++;
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next) {
			eachuse(i, adduse, &o);
			if(i->dst >= 0) {
				o.ndef[i->dst]++;
				o.def[i->dst] = i;
			}
		}
	for(k = 0; k < f->ntemps; k++)
		if(o.ndef[k] != 1)
			o.def[k] = NULL;
	privateslots(&o);
	localslots(&o);
	for(b = f->blocks; b != NULL; b = b->next)
		values(&o, b);
	/* a use in an earlier block of the list than the copy's */
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next) {
			eachuse(i, dropuse, &o);
			eachuse(i, rename1, &o);
			eachuse(i, adduse, &o);
		}
	dead(&o);
	free(o.ndef);
	free(o.nuse);
	free(o.def);
	free(o.same);
	free(o.private);
	free(o.local);
	free(o.held);
}
