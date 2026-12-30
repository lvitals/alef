/*
 * Inlining of small functions, over the Alef IR.
 *
 * A direct call of a function whose body is at hand and small becomes
 * that body: its temporaries, slots and blocks are added to the caller's,
 * a parameter is a copy of its argument and a RETURN a copy into the
 * call's result.  A body of one block goes in place, so that what follows
 * the call stays in the caller's block; else the block is cut in two at
 * the call and the body goes between the halves.
 *
 * Whoever calls ir_inline() says which bodies are at hand.  Bodies come
 * from other modules of the unit, so what they name (functions, data) is
 * declared again in the caller's.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ir.h"

enum {
	Maxinsts = 40,		/* of the function inlined */
	Maxblocks = 6,
	Maxgrown = 2000,	/* instructions the caller may gain */
	Maxdepth = 3		/* calls inside what was inlined */
};

static void *
grow(void *p, size_t n)
{
	p = realloc(p, n ? n : 1);
	if(p == NULL) {
		fputs("alef ir: out of memory\n", stderr);
		abort();
	}
	return p;
}

/* Instructions of g, or -1 when it cannot be inlined anywhere. */
static int
cost(const IrFunction *g)
{
	const IrFunction *o;
	const IrBlock *b;
	const IrInst *i;
	int n, k;

	if(g->blocks == NULL || g->variadic || g->naked || g->regparm != 0 ||
	   g->retaggr != NULL || g->frameof != NULL || g->nblocks > Maxblocks)
		return -1;
	/* `par` arms run on this function's frame */
	for(o = g->module->funcs; o != NULL; o = o->next)
		if(o != g && o->blocks != NULL)
			return -1;
	for(k = 0; k < g->nparams; k++)
		if(g->paramaggr != NULL && g->paramaggr[k] != NULL)
			return -1;
	n = 0;
	for(b = g->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next) {
			switch(i->op) {
			case IR_ASM:
			case IR_ALLOCA:
			case IR_FRAME:
			case IR_VASTART:
				return -1;
			case IR_CALL:
				if(i->tail || i->callee == NULL || ir_returns_twice(i->callee) ||
				   strcmp(i->callee->name, g->name) == 0)
					return -1;
				break;
			default:
				break;
			}
			if(++n > Maxinsts)
				return -1;
		}
	return n;
}

/* The call passes what g takes and uses what g gives. */
static int
matches(const IrFunction *f, const IrInst *call, const IrFunction *g)
{
	int k;

	if(call->tail || call->agg != NULL || call->nargs != g->nparams)
		return 0;
	for(k = 0; k < g->nparams; k++)
		if((call->argaggr != NULL && call->argaggr[k] != NULL) ||
		   f->temps[call->args[k]] != g->temps[g->params[k]])
			return 0;
	return call->dst == IR_NONE || (call->type == g->ret && f->temps[call->dst] == g->ret);
}

static IrGlobal *
globalin(IrModule *m, const IrGlobal *g)
{
	IrGlobal *n;

	n = ir_global_find(m, g->name);
	if(n != NULL)
		return n;
	n = ir_global_new(m, g->name, g->linkage, g->size, g->align, NULL);
	n->readonly = g->readonly;
	n->tls = g->tls;
	return n;
}

static IrFunction *
functionin(IrModule *m, const IrFunction *g)
{
	IrFunction *n;

	n = ir_function_find(m, g->name);
	if(n != NULL)
		return n;
	n = ir_function_new(m, g->name, IR_EXTERN, g->ret, g->variadic);
	n->varargfrom = g->varargfrom;
	n->retsign = g->retsign;
	n->regparm = g->regparm;
	return n;
}

static void
copyto(IrBlock *b, int dst, int src, long line)
{
	IrInst *i;

	i = ir_emit(b, IR_CAST, b->func->temps[dst]);
	i->sign = IR_UNSIGNED;
	i->dst = dst;
	i->a = src;
	i->line = line;
}

/* g's instruction i, with g's temporaries and slots renumbered. */
static void
clone(IrBlock *b, const IrInst *i, int temp0, int slot0, IrBlock **map, long line)
{
	IrInst *n;
	int k;

	n = ir_emit(b, i->op, i->type);
	*n = *i;
	n->block = b;
	n->next = NULL;
	n->line = line;
	if(n->dst >= 0)
		n->dst += temp0;
	if(n->a >= 0)
		n->a += temp0;
	if(n->b >= 0)
		n->b += temp0;
	if(n->slot != IR_NONE)
		n->slot += slot0;
	if(i->global != NULL)
		n->global = globalin(b->func->module, i->global);
	if(i->callee != NULL)
		n->callee = functionin(b->func->module, i->callee);
	if(i->fxbits != NULL) {
		n->fxbits = grow(NULL, 16);
		memcpy(n->fxbits, i->fxbits, 16);
	}
	if(i->args != NULL) {
		n->args = grow(NULL, (size_t)i->nargs * sizeof n->args[0]);
		for(k = 0; k < i->nargs; k++)
			n->args[k] = i->args[k] + temp0;
	}
	if(i->cases != NULL) {
		n->cases = grow(NULL, (size_t)i->ncases * sizeof n->cases[0]);
		memcpy(n->cases, i->cases, (size_t)i->ncases * sizeof n->cases[0]);
		n->casetargets = grow(NULL, (size_t)i->ncases * sizeof n->casetargets[0]);
		for(k = 0; k < i->ncases; k++)
			n->casetargets[k] = map[i->casetargets[k]->id];
	}
	for(k = 0; k < 2; k++)
		if(i->target[k] != NULL)
			n->target[k] = map[i->target[k]->id];
}

/* g names an aggregate, which belongs to its own module. */
static int
aggregates(const IrFunction *g)
{
	const IrBlock *b;
	const IrInst *i;

	for(b = g->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next)
			if(i->agg != NULL || i->argaggr != NULL)
				return 1;
	return 0;
}

/*
 * Replaces `call`, the instruction of b after prev (or its first), by g's
 * body.  What followed it is left in the block returned.
 */
static IrBlock *
expand(IrFunction *f, IrBlock *b, IrInst *prev, IrInst *call, const IrFunction *g)
{
	IrBlock *cont, *after, *lastold, *nb, **map;
	const IrBlock *gb;
	const IrInst *i;
	IrInst *rest, *last;
	int temp0, slot0, k;

	temp0 = f->ntemps;
	slot0 = f->nslots;
	for(k = 0; k < g->ntemps; k++)
		ir_temp(f, g->temps[k]);
	for(k = 0; k < g->nslots; k++)
		ir_slot(f, g->slots[k].size, g->slots[k].align);
	map = grow(NULL, (size_t)(g->nblocks + 1) * sizeof map[0]);
	rest = call->next;
	last = b->last;
	if(prev != NULL)
		prev->next = NULL;
	else
		b->first = NULL;
	b->last = prev;
	for(k = 0; k < g->nparams; k++)
		copyto(b, g->params[k] + temp0, call->args[k], call->line);

	cont = b;
	if(g->nblocks > 1) {
		after = b->next;
		lastold = f->lastblock;
		for(gb = g->blocks; gb != NULL; gb = gb->next)
			map[gb->id] = gb == g->blocks ? b : ir_block_new(f);
		cont = ir_block_new(f);
		/* the new blocks, at the end of the list, go right after b */
		if(lastold != b) {
			b->next = lastold->next;
			lastold->next = NULL;
			cont->next = after;
			f->lastblock = lastold;
		}
	} else
		map[g->blocks->id] = b;
	for(gb = g->blocks; gb != NULL; gb = gb->next) {
		nb = map[gb->id];
		for(i = gb->first; i != NULL; i = i->next) {
			if(i->op != IR_RETURN) {
				clone(nb, i, temp0, slot0, map, call->line);
				continue;
			}
			if(call->dst != IR_NONE && i->a != IR_NONE)
				copyto(nb, call->dst, i->a + temp0, call->line);
			if(cont != b)
				ir_jump(nb, cont);
		}
	}
	if(cont->last != NULL)
		cont->last->next = rest;
	else
		cont->first = rest;
	cont->last = last;
	for(; rest != NULL; rest = rest->next)
		rest->block = cont;
	k = 0;
	for(nb = f->blocks; nb != NULL; nb = nb->next)
		nb->id = k++;
	free(map);
	free(call->args);
	free(call->argaggr);
	free(call);
	return cont;
}

/* The entry block of g is jumped to: it cannot be merged into the caller's. */
static int
entryloop(const IrFunction *g)
{
	const IrBlock *b;
	const IrInst *i;
	int k;

	for(b = g->blocks; b != NULL; b = b->next) {
		i = b->last;
		if(i->target[0] == g->blocks || i->target[1] == g->blocks)
			return 1;
		for(k = 0; k < i->ncases; k++)
			if(i->casetargets[k] == g->blocks)
				return 1;
	}
	return 0;
}

/* The body `call` can be replaced by, when that is worth it. */
static const IrFunction *
candidate(const IrFunction *f, const IrInst *call, const IrFunction *(*body)(const char*),
	int *grown)
{
	const IrFunction *g;
	int n;

	if(call->op != IR_CALL || call->callee == NULL || (g = body(call->callee->name)) == NULL ||
	   g == f || !matches(f, call, g))
		return NULL;
	n = cost(g);
	if(n < 0 || *grown + n > Maxgrown || aggregates(g) || entryloop(g))
		return NULL;
	*grown += n;
	return g;
}

void
ir_inline(IrFunction *f, const IrFunction *(*body)(const char *name))
{
	const IrFunction *g;
	IrBlock *b;
	IrInst *i, *prev, *next, *x;
	int depth, grown, any;

	if(f->blocks == NULL || f->naked || f->frameof != NULL)
		return;
	/* `par` arms address this function's slots by number */
	for(g = f->module->funcs; g != NULL; g = g->next)
		if(g != f && g->blocks != NULL)
			return;
	grown = 0;
	for(depth = 0; depth < Maxdepth; depth++) {
		any = 0;
		for(b = f->blocks; b != NULL; b = b->next) {
			prev = NULL;
			i = b->first;
			while(i != NULL) {
				next = i->next;
				g = candidate(f, i, body, &grown);
				if(g == NULL) {
					prev = i;
					i = next;
					continue;
				}
				any = 1;
				/* on with what followed the call: calls in the body
				 * wait for the next round */
				b = expand(f, b, prev, i, g);
				prev = NULL;
				for(x = b->first; x != next; x = x->next)
					prev = x;
				i = next;
			}
		}
		if(!any)
			break;
	}
}
