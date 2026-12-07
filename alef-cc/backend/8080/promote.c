#include <stdlib.h>
#include <string.h>
#include "../../middle/ir.h"

/*
 * Slots to temporaries.  The lowering gives every local variable a stack
 * slot, read and written through its ADDRESS.  A slot whose address only
 * ever serves its own LOADs and STOREs, all of one scalar type as wide as
 * the slot, is a temporary instead: each LOAD becomes a copy from it, each
 * STORE a copy into it.  The backend then keeps it like any temporary -
 * a cell shared with others whose lives do not cross, its value reused
 * from a register.
 *
 * A parameter copied into the variable at the very start, and read nowhere
 * else, is the variable itself: the copy goes, the variable lives where the
 * argument arrived.
 *
 * Not for functions whose slots another one reaches through their frame
 * (Alef `par` arms).
 */

static int
typesize(IrType t)
{
	switch(t) {
	case IR_I8: return 1;
	case IR_I16: return 2;
	case IR_PTR: return 2;	/* the Z80 family's */
	case IR_I32: case IR_F32: return 4;
	case IR_I64: case IR_F64: return 8;
	default: return 0;
	}
}

/* every temporary instruction i reads, through fn */
static void
eachread(IrInst *i, void (*fn)(IrInst*, int*, void*), void *arg)
{
	int k;

	if(i->a >= 0)
		fn(i, &i->a, arg);
	if(i->b >= 0)
		fn(i, &i->b, arg);
	for(k = 0; k < i->nargs; k++)
		fn(i, &i->args[k], arg);
	if(i->op == IR_ASM && i->asmx != NULL)
		for(k = 0; k < i->asmx->nout + i->asmx->nin; k++) {
			if(i->asmx->ops[k].addr >= 0)
				fn(i, &i->asmx->ops[k].addr, arg);
			if(i->asmx->ops[k].value >= 0)
				fn(i, &i->asmx->ops[k].value, arg);
		}
}

typedef struct {
	int *slotof;	/* temporary -> the slot it is the ADDRESS of, or -1 */
	int *bad;	/* slot -> not promotable */
	IrType *type;	/* slot -> the type of its accesses (IR_VOID: none yet) */
	int *uses;	/* temporary -> reads */
	const IrFunction *f;
} Scan;

static void
scanread(IrInst *i, int *t, void *arg)
{
	Scan *s = arg;
	int slot = s->slotof[*t];
	IrType ty;

	s->uses[*t]++;
	if(slot < 0)
		return;
	/* the address itself, as the operand of a LOAD or STORE */
	if(i->op == IR_LOAD && t == &i->a)
		ty = i->type;
	else if(i->op == IR_STORE && t == &i->a && i->b >= 0)
		ty = s->f->temps[i->b];
	else {
		s->bad[slot] = 1;	/* the address escapes */
		return;
	}
	if(typesize(ty) == 0 || (unsigned long)typesize(ty) != s->f->slots[slot].size ||
	   (s->type[slot] != IR_VOID && s->type[slot] != ty))
		s->bad[slot] = 1;
	else
		s->type[slot] = ty;
}

typedef struct {
	int from, to;
} Rename;

static void
renameread(IrInst *i, int *t, void *arg)
{
	Rename *r = arg;

	(void)i;
	if(*t == r->from)
		*t = r->to;
}

static void
dropinst(IrBlock *b, IrInst *i)
{
	IrInst *p;

	if(b->first == i)
		b->first = i->next;
	else {
		for(p = b->first; p != NULL && p->next != i; p = p->next)
			;
		if(p != NULL)
			p->next = i->next;
		if(b->last == i)
			b->last = p;
	}
	if(b->last == i)
		b->last = NULL;
}

void
ir_promote_slots(IrFunction *f)
{
	const IrFunction *g;
	IrBlock *b;
	IrInst *i, *next;
	Scan s;
	int *temp, *defs, *isparam, k, nt;

	if(f->naked || f->frameof != NULL || f->nslots == 0 || f->blocks == NULL)
		return;
	for(g = f->module != NULL ? f->module->funcs : NULL; g != NULL; g = g->next)
		if(g->frameof == f)
			return;
	nt = f->ntemps;
	memset(&s, 0, sizeof s);
	s.f = f;
	s.slotof = malloc((nt + 1) * sizeof *s.slotof);
	s.uses = calloc(nt + 1, sizeof *s.uses);
	s.bad = calloc(f->nslots + 1, sizeof *s.bad);
	s.type = calloc(f->nslots + 1, sizeof *s.type);
	temp = malloc((f->nslots + 1) * sizeof *temp);
	defs = calloc(nt + 1, sizeof *defs);
	isparam = calloc(nt + 1, sizeof *isparam);
	if(!s.slotof || !s.uses || !s.bad || !s.type || !temp || !defs || !isparam)
		abort();
	for(k = 0; k < nt; k++)
		s.slotof[k] = -1;
	for(k = 0; k < f->nslots; k++)
		s.type[k] = IR_VOID;
	for(k = 0; k < f->nparams; k++)
		isparam[f->params[k]] = 1;

	/* the addresses of slots, and what reads them */
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next) {
			if(i->dst >= 0)
				defs[i->dst]++;
			if(i->op == IR_ADDRESS && i->slot >= 0) {
				if(i->slotowner != NULL || i->a >= 0)
					s.bad[i->slot] = 1;
				else if(i->dst >= 0)
					s.slotof[i->dst] = i->slot;
			}
		}
	for(k = 0; k < nt; k++)
		if(s.slotof[k] >= 0 && (defs[k] != 1 || isparam[k]))
			s.bad[s.slotof[k]] = 1;
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next)
			eachread(i, scanread, &s);

	/* a temporary for each promoted slot; its LOADs and STOREs become copies */
	for(k = 0; k < f->nslots; k++)
		temp[k] = !s.bad[k] && s.type[k] != IR_VOID ? ir_temp(f, s.type[k]) : -1;
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = next) {
			next = i->next;
			if(i->op == IR_ADDRESS && i->slot >= 0 && i->dst >= 0 && i->dst < nt &&
			   s.slotof[i->dst] >= 0 && temp[i->slot] >= 0) {
				dropinst(b, i);	/* nothing reads the address anymore */
				continue;
			}
			if(i->op == IR_LOAD && i->a >= 0 && i->a < nt && s.slotof[i->a] >= 0 &&
			   temp[s.slotof[i->a]] >= 0) {
				i->op = IR_CAST;
				i->a = temp[s.slotof[i->a]];
				i->sign = IR_UNSIGNED;
			} else if(i->op == IR_STORE && i->a >= 0 && i->a < nt && s.slotof[i->a] >= 0 &&
			          temp[s.slotof[i->a]] >= 0) {
				IrType ty = f->temps[i->b];

				i->op = IR_CAST;
				i->dst = temp[s.slotof[i->a]];
				i->a = i->b;
				i->b = IR_NONE;
				i->type = ty;
				i->sign = IR_UNSIGNED;
			}
		}

	/* a parameter copied into a variable at the start, and read nowhere
	 * else: the variable is the parameter */
	b = f->blocks;
	for(i = b->first; i != NULL; i = next) {
		Rename r;
		IrBlock *bb;
		IrInst *j;

		next = i->next;
		if(i->op == IR_ADDRESS || i->op == IR_CONST)
			continue;
		if(i->op != IR_CAST || i->a < 0 || i->a >= nt || !isparam[i->a] ||
		   s.uses[i->a] != 1 || defs[i->a] != 0 || i->dst < nt ||
		   f->temps[i->dst] != f->temps[i->a] ||
		   (f->paramaggr != NULL && 0))
			break;	/* the copies come first; stop at anything else */
		r.from = i->dst;
		r.to = i->a;
		dropinst(b, i);
		for(bb = f->blocks; bb != NULL; bb = bb->next)
			for(j = bb->first; j != NULL; j = j->next) {
				eachread(j, renameread, &r);
				if(j->dst == r.from)
					j->dst = r.to;
			}
	}

	free(s.slotof);
	free(s.uses);
	free(s.bad);
	free(s.type);
	free(temp);
	free(defs);
	free(isparam);
}

/*
 * A call's arguments are pushed from the last to the first; computed in
 * the source's order, each value waits in a cell for the ones after it.
 * The instructions just before a call that have no effect but their
 * result (no store, no call, no asm; a temporary defined only there) and
 * serve one argument only are put in the order the arguments are pushed,
 * so each value is ready right when it is pushed.  What serves more than
 * one argument, or anything else, stays first.
 */

static int
pureop(const IrInst *i)
{
	switch(i->op) {
	case IR_CONST: case IR_ADDRESS: case IR_LOAD: case IR_CAST:
	case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV: case IR_MOD:
	case IR_AND: case IR_OR: case IR_XOR: case IR_SHL: case IR_SHR:
	case IR_NEG: case IR_CMP:
		return 1;
	default:
		return 0;
	}
}

typedef struct {
	int *count;
} Counts;

static void
countread(IrInst *i, int *t, void *arg)
{
	(void)i;
	((Counts*)arg)->count[*t]++;
}

/* owner of instruction n of the region: the one argument its result
 * serves, or -1 */
static int
argowner(IrInst **v, int n, int c, const int *owner, const int *uses)
{
	IrInst *call = v[c];
	int t = v[n]->dst, own = -2, k, m, seen = 0;

	if(t < 0)
		return -1;
	for(m = n + 1; m < c; m++) {
		IrInst *u = v[m];
		int r = (u->a == t) + (u->b == t);

		for(k = 0; k < u->nargs; k++)
			r += u->args[k] == t;
		if(r == 0)
			continue;
		seen += r;
		if(own == -2)
			own = owner[m];
		else if(own != owner[m])
			own = -1;
	}
	if(call->a == t || call->b == t)
		return -1;
	for(k = 0; k < call->nargs; k++)
		if(call->args[k] == t) {
			seen++;
			if(own == -2)
				own = k;
			else if(own != k)
				own = -1;
		}
	if(seen != uses[t] || own == -2)
		return -1;	/* read after the call too */
	return own;
}

void
ir_order_call_args(IrFunction *f)
{
	IrBlock *b;
	IrInst *i, **v, **out;
	int *defs, *owner, n, nv, cap, c, r, k, m, no;
	Counts cnt;

	defs = calloc(f->ntemps + 1, sizeof *defs);
	cnt.count = calloc(f->ntemps + 1, sizeof *cnt.count);
	cap = 64;
	v = malloc(cap * sizeof *v);
	out = malloc(cap * sizeof *out);
	owner = malloc(cap * sizeof *owner);
	if(defs == NULL || cnt.count == NULL || v == NULL || out == NULL || owner == NULL)
		abort();
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next) {
			if(i->dst >= 0)
				defs[i->dst]++;
			eachread(i, countread, &cnt);
		}
	for(n = 0; n < f->nparams; n++)
		defs[f->params[n]]++;	/* a parameter arrives defined */
	for(b = f->blocks; b != NULL; b = b->next) {
		nv = 0;
		for(i = b->first; i != NULL; i = i->next) {
			if(nv == cap) {
				cap *= 2;
				v = realloc(v, cap * sizeof *v);
				out = realloc(out, cap * sizeof *out);
				owner = realloc(owner, cap * sizeof *owner);
				if(v == NULL || out == NULL || owner == NULL)
					abort();
			}
			v[nv++] = i;
		}
		for(c = 0; c < nv; c++) {
			if(v[c]->op != IR_CALL || v[c]->nargs < 2)
				continue;
			for(r = c; r > 0 && pureop(v[r - 1]) && v[r - 1]->dst >= 0 &&
			    defs[v[r - 1]->dst] == 1; r--)
				;
			if(c - r < 2)
				continue;
			for(n = c - 1; n >= r; n--)
				owner[n] = argowner(v, n, c, owner, cnt.count);
			no = 0;
			for(n = r; n < c; n++)
				if(owner[n] < 0)
					out[no++] = v[n];
			for(k = v[c]->nargs - 1; k >= 0; k--)
				for(n = r; n < c; n++)
					if(owner[n] == k)
						out[no++] = v[n];
			for(m = 0; m < no; m++)
				v[r + m] = out[m];
		}
		for(m = 0; m < nv; m++)
			v[m]->next = m + 1 < nv ? v[m + 1] : NULL;
		if(nv > 0) {
			b->first = v[0];
			b->last = v[nv - 1];
		}
	}
	free(defs);
	free(cnt.count);
	free(v);
	free(out);
	free(owner);
}

/*
 * Copies: t = v of one type, t defined there only, is v itself where v
 * cannot change before t is read - v never assigned (a parameter), or
 * every read of t after the copy in its block with no assignment of v
 * between.  The variable promoted from a slot is copied at each of its
 * reads; a wide one through the soft runtime.
 */
static int
readsof(IrInst *i, int t)
{
	int k, n;

	n = (i->a == t) + (i->b == t);
	for(k = 0; k < i->nargs; k++)
		n += i->args[k] == t;
	if(i->op == IR_ASM && i->asmx != NULL)
		for(k = 0; k < i->asmx->nout + i->asmx->nin; k++)
			n += (i->asmx->ops[k].addr == t) + (i->asmx->ops[k].value == t);
	return n;
}

void
ir_propagate_copies(IrFunction *f)
{
	IrBlock *b, *bb;
	IrInst *i, *j, *next;
	int *defs, t, v, n;
	Counts cnt;
	Rename r;

	defs = calloc(f->ntemps + 1, sizeof *defs);
	cnt.count = calloc(f->ntemps + 1, sizeof *cnt.count);
	if(defs == NULL || cnt.count == NULL)
		abort();
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next) {
			if(i->dst >= 0)
				defs[i->dst]++;
			eachread(i, countread, &cnt);
		}
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = next) {
			next = i->next;
			if(i->op != IR_CAST || i->dst < 0 || i->a < 0 || i->dst == i->a ||
			   f->temps[i->dst] != f->temps[i->a] || defs[i->dst] != 1)
				continue;
			t = i->dst;
			v = i->a;
			if(defs[v] != 0) {
				/* its reads all below, in this block, v kept */
				n = 0;
				for(j = i->next; j != NULL && n < cnt.count[t]; j = j->next) {
					n += readsof(j, t);
					if(j->dst == v && n < cnt.count[t])
						break;
				}
				if(n != cnt.count[t])
					continue;
			}
			r.from = t;
			r.to = v;
			for(bb = f->blocks; bb != NULL; bb = bb->next)
				for(j = bb->first; j != NULL; j = j->next)
					eachread(j, renameread, &r);
			cnt.count[v] += cnt.count[t] - 1;
			cnt.count[t] = 0;
			defs[t] = 0;
			dropinst(b, i);
		}
	free(defs);
	free(cnt.count);
}

/*
 * A value computed and at once copied into a variable -
 *	x = a op b;  v = x;  ... x ...
 * With the other readers of x below the copy in its block, v unchanged
 * until the last of them, the operation defines v and they read it:
 *	v = a op b;  ... v ...
 */
void
ir_coalesce_copies(IrFunction *f)
{
	IrBlock *b;
	IrInst *i, *c, *j;
	int *defs, x, v, n;
	Counts cnt;
	Rename r;

	defs = calloc(f->ntemps + 1, sizeof *defs);
	cnt.count = calloc(f->ntemps + 1, sizeof *cnt.count);
	if(defs == NULL || cnt.count == NULL)
		abort();
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next) {
			if(i->dst >= 0)
				defs[i->dst]++;
			eachread(i, countread, &cnt);
		}
	for(n = 0; n < f->nparams; n++)
		defs[f->params[n]]++;	/* a parameter arrives defined */
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next) {
			c = i->next;
			if(c == NULL || c->op != IR_CAST || i->dst < 0 || c->a != i->dst ||
			   c->dst < 0 || c->dst == i->dst || defs[i->dst] != 1 ||
			   f->temps[c->dst] != f->temps[i->dst])
				continue;
			switch(i->op) {
			case IR_CONST: case IR_LOAD: case IR_ADD: case IR_SUB: case IR_MUL:
			case IR_AND: case IR_OR: case IR_XOR: case IR_SHL: case IR_SHR:
			case IR_CMP: case IR_CAST: case IR_NEG:
				break;
			default:
				continue;
			}
			x = i->dst;
			v = c->dst;
			n = 1;
			for(j = c->next; j != NULL && n < cnt.count[x]; j = j->next) {
				n += readsof(j, x);
				if(j->dst == v && n < cnt.count[x])
					break;
			}
			if(n != cnt.count[x])
				continue;
			i->dst = v;
			r.from = x;
			r.to = v;
			for(j = c->next; j != NULL; j = j->next)
				eachread(j, renameread, &r);
			dropinst(b, c);
			cnt.count[v] += cnt.count[x] - 1;
			cnt.count[x] = 0;
			defs[x] = 0;
		}
	free(defs);
	free(cnt.count);
}

/*
 * A variable read and then stepped (v++, v--, *p++): the lowering copies
 * it, steps it and uses the copy -
 *	t = v;  v = t + k;  ... t ...
 * With the readers of t all below the step in its block, and v and k left
 * alone until the last of them, the step moves below them and they read v:
 *	... v ...;  v = v + k
 * The copy and its cell go.
 */
void
ir_postincrement(IrFunction *f)
{
	IrBlock *b;
	IrInst *i, *j, *st, *last, *next;
	int *defs, t, v, k, n;
	Counts cnt;
	Rename r;

	defs = calloc(f->ntemps + 1, sizeof *defs);
	cnt.count = calloc(f->ntemps + 1, sizeof *cnt.count);
	if(defs == NULL || cnt.count == NULL)
		abort();
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next) {
			if(i->dst >= 0)
				defs[i->dst]++;
			eachread(i, countread, &cnt);
		}
	for(n = 0; n < f->nparams; n++)
		defs[f->params[n]]++;	/* a parameter arrives defined */
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = next) {
			next = i->next;
			if(i->op != IR_CAST || i->dst < 0 || i->a < 0 || i->dst == i->a ||
			   f->temps[i->dst] != f->temps[i->a] || defs[i->dst] != 1)
				continue;
			t = i->dst;
			v = i->a;
			/* the step: the next definition of v */
			n = 0;
			for(st = i->next; st != NULL && st->dst != v; st = st->next)
				n += readsof(st, t);
			if(st == NULL || (st->op != IR_ADD && st->op != IR_SUB))
				continue;
			if(st->a == t)
				k = st->b;
			else if(st->op == IR_ADD && st->b == t)
				k = st->a;
			else
				continue;
			if(k < 0 || k == t || k == v || readsof(st, v) != 0)
				continue;
			n += readsof(st, t);
			last = NULL;
			for(j = st->next; j != NULL && n < cnt.count[t]; j = j->next) {
				if(j->dst == v || j->dst == k || j->dst == t || readsof(j, v) != 0 ||
				   j->op == IR_ASM)
					break;
				if(readsof(j, t) != 0) {
					n += readsof(j, t);
					last = j;
				}
			}
			if(n != cnt.count[t] || last == NULL || last->next == NULL ||
			   (last->op == IR_CALL && last->tail))
				continue;	/* a reader elsewhere, the block's last, or a
						 * call the next instruction returns from */
			r.from = t;
			r.to = v;
			for(j = b->first; j != NULL; j = j->next)
				eachread(j, renameread, &r);
			dropinst(b, st);
			st->next = last->next;
			last->next = st;
			dropinst(b, i);
			cnt.count[v] += cnt.count[t] - 1;
			cnt.count[t] = 0;
			defs[t] = 0;
			next = b->first;
		}
	free(defs);
	free(cnt.count);
}

/*
 * A byte extended to 16 bits for one reader further down its block:
 * the extension moves down to that reader.  Next to it, the backend
 * leaves the byte as it is and the reader takes it (a comparison of two
 * bytes, an operation whose result is kept as a byte); extended early,
 * the word has to be kept while what lies between is computed.
 */
void
ir_sink_extensions(IrFunction *f)
{
	IrBlock *b;
	IrInst *i, **v;
	int *defs, n, m, k, nv, cap;
	Counts cnt;

	defs = calloc(f->ntemps + 1, sizeof *defs);
	cnt.count = calloc(f->ntemps + 1, sizeof *cnt.count);
	cap = 64;
	v = malloc(cap * sizeof *v);
	if(defs == NULL || cnt.count == NULL || v == NULL)
		abort();
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next) {
			if(i->dst >= 0)
				defs[i->dst]++;
			eachread(i, countread, &cnt);
		}
	for(n = 0; n < f->nparams; n++)
		defs[f->params[n]]++;	/* a parameter arrives defined */
	for(b = f->blocks; b != NULL; b = b->next) {
		nv = 0;
		for(i = b->first; i != NULL; i = i->next) {
			if(nv == cap) {
				cap *= 2;
				v = realloc(v, cap * sizeof *v);
				if(v == NULL)
					abort();
			}
			v[nv++] = i;
		}
		/* from the last: one moved down passes only those already seen */
		for(n = nv - 2; n >= 0; n--) {
			i = v[n];
			if(i->op != IR_CAST || i->dst < 0 || i->a < 0 || defs[i->dst] != 1 ||
			   cnt.count[i->dst] != 1 || defs[i->a] != 1 ||
			   typesize(f->temps[i->a]) != 1 || typesize(i->type) != 2)
				continue;
			for(m = n + 1; m < nv && readsof(v[m], i->dst) == 0; m++)
				;
			if(m == nv || m == n + 1 || v[m]->op == IR_ASM)
				continue;	/* read in another block, or already next */
			for(k = n; k < m - 1; k++)
				v[k] = v[k + 1];
			v[m - 1] = i;
		}
		for(m = 0; m < nv; m++)
			v[m]->next = m + 1 < nv ? v[m + 1] : NULL;
		if(nv > 0) {
			b->first = v[0];
			b->last = v[nv - 1];
		}
	}
	free(defs);
	free(cnt.count);
	free(v);
}
