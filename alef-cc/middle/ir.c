#include "ir.h"

#include <stdlib.h>
#include <string.h>
#include <inttypes.h>

static void *
ir_alloc(size_t n)
{
	void *p;

	p = calloc(1, n != 0 ? n : 1);
	if(p == NULL) {
		fputs("alef ir: out of memory\n", stderr);
		abort();
	}
	return p;
}

static void *
ir_grow(void *p, int *cap, int need, size_t elem)
{
	int ncap;

	if(need <= *cap)
		return p;
	ncap = *cap != 0 ? *cap * 2 : 8;
	while(ncap < need)
		ncap *= 2;
	p = realloc(p, (size_t)ncap * elem);
	if(p == NULL) {
		fputs("alef ir: out of memory\n", stderr);
		abort();
	}
	*cap = ncap;
	return p;
}

static char *
ir_strdup(const char *s)
{
	char *p;

	p = ir_alloc(strlen(s) + 1);
	strcpy(p, s);
	return p;
}

IrModule *
ir_module_new(const char *name)
{
	IrModule *m;

	m = ir_alloc(sizeof *m);
	m->name = ir_strdup(name != NULL ? name : "");
	return m;
}

void
ir_asm_free(IrAsm *x)
{
	int k;

	if(x == NULL)
		return;
	for(k = 0; k < x->nout + x->nin; k++) {
		free(x->ops[k].constraint);
		free(x->ops[k].name);
		free(x->ops[k].pinreg);
	}
	for(k = 0; k < x->nclobbers; k++)
		free(x->clobbers[k]);
	free(x->ops);
	free(x->clobbers);
	free(x->tmpl);
	free(x);
}

void
ir_function_clear(IrFunction *f)
{
	IrBlock *b, *nb;
	IrInst *i, *ni;

	for(b = f->blocks; b != NULL; b = nb) {
		nb = b->next;
		for(i = b->first; i != NULL; i = ni) {
			ni = i->next;
			free(i->args);
			free(i->cases);
			free(i->casetargets);
			free(i->argaggr);
			free(i->fxbits);
			ir_asm_free(i->asmx);
			free(i);
		}
		free(b);
	}
	free(f->temps);
	free(f->params);
	free(f->paramaggr);
	free(f->slots);
	f->paramaggr = NULL;
	f->retaggr = NULL;
	f->blocks = f->lastblock = NULL;
	f->nblocks = 0;
	f->temps = NULL;
	f->ntemps = f->captemps = 0;
	f->params = NULL;
	f->nparams = f->capparams = 0;
	f->slots = NULL;
	f->nslots = f->capslots = 0;
}

static void
free_function(IrFunction *f)
{
	ir_function_clear(f);
	free(f->name);
	free(f);
}

void
ir_module_free(IrModule *m)
{
	IrGlobal *g, *ng;
	IrFunction *f, *nf;
	IrAggregate *a, *na;
	int k;

	if(m == NULL)
		return;
	for(a = m->aggregates; a != NULL; a = na) {
		na = a->next;
		free(a->fields);
		free(a);
	}
	for(g = m->globals; g != NULL; g = ng) {
		ng = g->next;
		for(k = 0; k < g->nrelocs; k++)
			free(g->relocs[k].target);
		free(g->relocs);
		free(g->name);
		free(g->init);
		free(g);
	}
	for(f = m->funcs; f != NULL; f = nf) {
		nf = f->next;
		free_function(f);
	}
	while(m->attrs != NULL) {
		IrSymbolAttr *nattr = m->attrs->next;

		free(m->attrs->name);
		free(m->attrs);
		m->attrs = nattr;
	}
	while(m->aliases != NULL) {
		IrAlias *nl = m->aliases->next;

		free(m->aliases->name);
		free(m->aliases->target);
		free(m->aliases);
		m->aliases = nl;
	}
	free(m->name);
	free(m);
}

void
ir_global_reloc(IrGlobal *g, unsigned long offset, const char *target, long addend)
{
	IrReloc *r;

	g->relocs = realloc(g->relocs, (size_t)(g->nrelocs + 1) * sizeof g->relocs[0]);
	if(g->relocs == NULL) {
		fputs("alef ir: out of memory\n", stderr);
		abort();
	}
	r = &g->relocs[g->nrelocs++];
	r->offset = offset;
	r->target = ir_strdup(target);
	r->addend = addend;
}

IrGlobal *
ir_global_new(IrModule *m, const char *name, IrLinkage linkage,
	unsigned long size, unsigned align, const unsigned char *init)
{
	IrGlobal *g;

	g = ir_alloc(sizeof *g);
	g->module = m;
	g->name = ir_strdup(name);
	g->linkage = linkage;
	g->size = size;
	g->align = align;
	if(init != NULL) {
		g->init = ir_alloc(size);
		memcpy(g->init, init, size);
	}
	if(m->lastglobal != NULL)
		m->lastglobal->next = g;
	else
		m->globals = g;
	m->lastglobal = g;
	return g;
}

IrFunction *
ir_function_new(IrModule *m, const char *name, IrLinkage linkage,
	IrType ret, int variadic)
{
	IrFunction *f;

	f = ir_alloc(sizeof *f);
	f->module = m;
	f->name = ir_strdup(name);
	f->linkage = linkage;
	f->ret = ret;
	f->variadic = variadic != 0;
	f->varargfrom = -1;
	if(m->lastfunc != NULL)
		m->lastfunc->next = f;
	else
		m->funcs = f;
	m->lastfunc = f;
	return f;
}

IrFunction *
ir_function_find(const IrModule *m, const char *name)
{
	IrFunction *f;

	for(f = m->funcs; f != NULL; f = f->next)
		if(strcmp(f->name, name) == 0)
			return f;
	return NULL;
}

IrGlobal *
ir_global_find(const IrModule *m, const char *name)
{
	IrGlobal *g;

	for(g = m->globals; g != NULL; g = g->next)
		if(strcmp(g->name, name) == 0)
			return g;
	return NULL;
}

const IrSymbolAttr *
ir_symbol_attr_find(const IrModule *m, const char *name)
{
	const IrSymbolAttr *a;

	for(a = m->attrs; a != NULL; a = a->next)
		if(strcmp(a->name, name) == 0)
			return a;
	return NULL;
}

IrSymbolAttr *
ir_symbol_attr(IrModule *m, const char *name)
{
	IrSymbolAttr *a;

	for(a = m->attrs; a != NULL; a = a->next)
		if(strcmp(a->name, name) == 0)
			return a;
	a = ir_alloc(sizeof *a);
	a->name = ir_strdup(name);
	if(m->lastattr != NULL)
		m->lastattr->next = a;
	else
		m->attrs = a;
	m->lastattr = a;
	return a;
}

IrAlias *
ir_alias_new(IrModule *m, const char *name, const char *target, int weak)
{
	IrAlias *l;

	l = ir_alloc(sizeof *l);
	l->name = ir_strdup(name);
	l->target = ir_strdup(target);
	l->weak = weak != 0;
	if(m->lastalias != NULL)
		m->lastalias->next = l;
	else
		m->aliases = l;
	m->lastalias = l;
	return l;
}

int
ir_temp(IrFunction *f, IrType type)
{
	f->temps = ir_grow(f->temps, &f->captemps, f->ntemps + 1, sizeof f->temps[0]);
	f->temps[f->ntemps] = type;
	return f->ntemps++;
}

int
ir_param(IrFunction *f, IrType type)
{
	int t, cap;

	t = ir_temp(f, type);
	cap = f->capparams;
	f->params = ir_grow(f->params, &f->capparams, f->nparams + 1, sizeof f->params[0]);
	if(f->paramaggr != NULL || cap != f->capparams) {
		f->paramaggr = realloc(f->paramaggr, (size_t)f->capparams * sizeof f->paramaggr[0]);
		if(f->paramaggr == NULL) {
			fputs("alef ir: out of memory\n", stderr);
			abort();
		}
	}
	f->paramaggr[f->nparams] = NULL;
	f->params[f->nparams++] = t;
	return t;
}

int
ir_param_aggregate(IrFunction *f, IrAggregate *agg)
{
	int t;

	t = ir_param(f, IR_PTR);
	f->paramaggr[f->nparams - 1] = agg;
	return t;
}

IrAggregate *
ir_aggregate_new(IrModule *m, unsigned long size, unsigned align,
	const IrField *fields, int n)
{
	IrAggregate *a;

	a = ir_alloc(sizeof *a);
	a->id = m->naggregates++;
	a->size = size;
	a->align = align;
	if(n > 0) {
		a->fields = ir_alloc((size_t)n * sizeof a->fields[0]);
		memcpy(a->fields, fields, (size_t)n * sizeof a->fields[0]);
	}
	a->nfields = n;
	if(m->lastaggregate != NULL)
		m->lastaggregate->next = a;
	else
		m->aggregates = a;
	m->lastaggregate = a;
	return a;
}

int
ir_aggregate_equal(const IrAggregate *a, const IrAggregate *b)
{
	int k;

	if(a == b)
		return 1;
	if(a == NULL || b == NULL || a->size != b->size || a->align != b->align ||
	   a->nfields != b->nfields)
		return 0;
	for(k = 0; k < a->nfields; k++)
		if(a->fields[k].offset != b->fields[k].offset || a->fields[k].type != b->fields[k].type)
			return 0;
	return 1;
}

int
ir_slot(IrFunction *f, unsigned long size, unsigned align)
{
	f->slots = ir_grow(f->slots, &f->capslots, f->nslots + 1, sizeof f->slots[0]);
	f->slots[f->nslots].size = size;
	f->slots[f->nslots].align = align;
	return f->nslots++;
}

IrBlock *
ir_block_new(IrFunction *f)
{
	IrBlock *b;

	b = ir_alloc(sizeof *b);
	b->func = f;
	b->id = f->nblocks++;
	if(f->lastblock != NULL)
		f->lastblock->next = b;
	else
		f->blocks = b;
	f->lastblock = b;
	return b;
}

IrInst *
ir_emit(IrBlock *b, IrOp op, IrType type)
{
	IrInst *i;

	i = ir_alloc(sizeof *i);
	i->block = b;
	i->op = op;
	i->type = type;
	i->dst = IR_NONE;
	i->a = IR_NONE;
	i->b = IR_NONE;
	i->slot = IR_NONE;
	i->line = b->func->line;
	if(b->last != NULL)
		b->last->next = i;
	else
		b->first = i;
	b->last = i;
	return i;
}

static IrInst *
emit_value(IrBlock *b, IrOp op, IrType type)
{
	IrInst *i;

	i = ir_emit(b, op, type);
	i->dst = ir_temp(b->func, type);
	return i;
}

static uint64_t
truncate_bits(IrType type, uint64_t value)
{
	unsigned bits;

	bits = ir_type_bits(type);
	if(bits == 0 || bits >= 64)
		return value;
	return value & (((uint64_t)1 << bits) - 1);
}

int
ir_const_int(IrBlock *b, IrType type, uint64_t value)
{
	IrInst *i;

	i = emit_value(b, IR_CONST, type);
	i->imm = truncate_bits(type, value);
	return i->dst;
}

int
ir_const_float(IrBlock *b, IrType type, double value)
{
	IrInst *i;

	i = emit_value(b, IR_CONST, type);
	i->fimm = type == IR_F32 ? (double)(float)value : value;
	return i->dst;
}

int
ir_const_fx(IrBlock *b, double value, const unsigned char *bits)
{
	IrInst *i;

	i = emit_value(b, IR_CONST, IR_FX);
	i->fimm = value;
	if(bits != NULL) {
		i->fxbits = ir_alloc(16);
		memcpy(i->fxbits, bits, 16);
	}
	return i->dst;
}

int
ir_address_global(IrBlock *b, IrGlobal *g)
{
	IrInst *i;

	i = emit_value(b, IR_ADDRESS, IR_PTR);
	i->global = g;
	return i->dst;
}

int
ir_address_slot(IrBlock *b, int slot)
{
	IrInst *i;

	i = emit_value(b, IR_ADDRESS, IR_PTR);
	i->slot = slot;
	return i->dst;
}

int
ir_address_function(IrBlock *b, IrFunction *f)
{
	IrInst *i;

	i = emit_value(b, IR_ADDRESS, IR_PTR);
	i->callee = f;
	return i->dst;
}

int
ir_load(IrBlock *b, IrType type, int ptr)
{
	IrInst *i;

	i = emit_value(b, IR_LOAD, type);
	i->a = ptr;
	return i->dst;
}

static IrType
temp_type(const IrFunction *f, int t)
{
	if(t < 0 || t >= f->ntemps)
		return IR_VOID;
	return f->temps[t];
}

void
ir_store(IrBlock *b, int value, int ptr)
{
	IrInst *i;

	i = ir_emit(b, IR_STORE, temp_type(b->func, value));
	i->a = ptr;
	i->b = value;
}

int
ir_binary(IrBlock *b, IrOp op, IrSign sign, int x, int y)
{
	IrInst *i;

	i = emit_value(b, op, temp_type(b->func, x));
	i->sign = sign;
	i->a = x;
	i->b = y;
	return i->dst;
}

int
ir_cmp(IrBlock *b, IrPred pred, IrSign sign, IrType result, int x, int y)
{
	IrInst *i;

	i = emit_value(b, IR_CMP, result);
	i->pred = pred;
	i->sign = sign;
	i->a = x;
	i->b = y;
	return i->dst;
}

int
ir_cast(IrBlock *b, IrType type, IrSign sign, int value)
{
	IrInst *i;

	i = emit_value(b, IR_CAST, type);
	i->sign = sign;
	i->a = value;
	return i->dst;
}

void
ir_branch(IrBlock *b, int cond, IrBlock *iftrue, IrBlock *iffalse)
{
	IrInst *i;

	i = ir_emit(b, IR_BRANCH, IR_VOID);
	i->a = cond;
	i->target[0] = iftrue;
	i->target[1] = iffalse;
}

void
ir_jump(IrBlock *b, IrBlock *target)
{
	IrInst *i;

	i = ir_emit(b, IR_JUMP, IR_VOID);
	i->target[0] = target;
}

void
ir_switch(IrBlock *b, int value, IrBlock *dflt, const uint64_t *values,
	IrBlock *const *targets, int n)
{
	IrInst *i;
	int k;

	i = ir_emit(b, IR_SWITCH, IR_VOID);
	i->a = value;
	i->target[0] = dflt;
	i->ncases = n;
	if(n > 0) {
		i->cases = ir_alloc((size_t)n * sizeof i->cases[0]);
		i->casetargets = ir_alloc((size_t)n * sizeof i->casetargets[0]);
		for(k = 0; k < n; k++) {
			i->cases[k] = truncate_bits(temp_type(b->func, value), values[k]);
			i->casetargets[k] = targets[k];
		}
	}
}

static IrInst *
emit_call(IrBlock *b, IrType ret, const int *args, int nargs)
{
	IrInst *i;

	i = ret == IR_VOID ? ir_emit(b, IR_CALL, IR_VOID) : emit_value(b, IR_CALL, ret);
	if(nargs > 0) {
		i->args = ir_alloc((size_t)nargs * sizeof i->args[0]);
		memcpy(i->args, args, (size_t)nargs * sizeof i->args[0]);
	}
	i->nargs = nargs;
	return i;
}

int
ir_call(IrBlock *b, IrFunction *callee, const int *args, int nargs)
{
	IrInst *i;

	i = emit_call(b, callee->ret, args, nargs);
	i->callee = callee;
	return i->dst;
}

int
ir_call_indirect(IrBlock *b, IrType ret, int fnptr, const int *args, int nargs)
{
	IrInst *i;

	i = emit_call(b, ret, args, nargs);
	i->a = fnptr;
	return i->dst;
}

void
ir_return(IrBlock *b, int value)
{
	IrInst *i;

	i = ir_emit(b, IR_RETURN, IR_VOID);
	i->a = value;
}

void
ir_copy(IrBlock *b, int dst, int src, IrAggregate *agg)
{
	IrInst *i;

	i = ir_emit(b, IR_COPY, IR_VOID);
	i->a = dst;
	i->b = src;
	i->agg = agg;
}

IrAsm *
ir_asm_new(const char *tmpl, int nout, int nin, int nclobbers)
{
	IrAsm *x;
	int k;

	x = ir_alloc(sizeof *x);
	x->tmpl = ir_strdup(tmpl);
	x->nout = nout;
	x->nin = nin;
	x->ops = ir_alloc((size_t)(nout + nin + 1) * sizeof x->ops[0]);
	for(k = 0; k < nout + nin; k++) {
		x->ops[k].addr = IR_NONE;
		x->ops[k].value = IR_NONE;
	}
	x->clobbers = ir_alloc((size_t)(nclobbers + 1) * sizeof x->clobbers[0]);
	x->nclobbers = nclobbers;
	return x;
}

void
ir_asm_operand(IrAsm *x, int k, const char *constraint, const char *name)
{
	x->ops[k].constraint = ir_strdup(constraint);
	x->ops[k].name = name != NULL ? ir_strdup(name) : NULL;
}

void
ir_asm_pin(IrAsm *x, int k, const char *reg)
{
	x->ops[k].pinreg = ir_strdup(reg);
}

void
ir_asm_clobber(IrAsm *x, int k, const char *reg)
{
	x->clobbers[k] = ir_strdup(reg);
}

IrInst *
ir_asm(IrBlock *b, IrAsm *x)
{
	IrInst *i;

	i = ir_emit(b, IR_ASM, IR_VOID);
	i->asmx = x;
	return i;
}

void
ir_call_aggregate_arg(IrInst *call, int k, IrAggregate *agg)
{
	int j;

	if(call->argaggr == NULL) {
		call->argaggr = ir_alloc((size_t)(call->nargs > 0 ? call->nargs : 1) * sizeof call->argaggr[0]);
		for(j = 0; j < call->nargs; j++)
			call->argaggr[j] = NULL;
	}
	call->argaggr[k] = agg;
}

const char *
ir_type_name(IrType t)
{
	static const char *names[] = {
		"void", "i8", "i16", "i32", "i64", "f32", "f64", "ptr", "fx"
	};

	if((int)t < 0 || (size_t)t >= sizeof names / sizeof names[0])
		return "?";
	return names[t];
}

const char *
ir_op_name(IrOp op)
{
	static const char *names[IR_NOPS] = {
		"const", "address", "load", "store", "add", "sub", "mul", "div",
		"mod", "and", "or", "xor", "shl", "shr", "cmp", "cast", "br",
		"jump", "call", "ret", "switch", "copy", "va_start", "va_arg",
		"va_end", "va_copy", "neg", "asm", "alloca", "frame"
	};

	if((int)op < 0 || op >= IR_NOPS)
		return "?";
	return names[op];
}

int
ir_type_is_int(IrType t)
{
	return t == IR_I8 || t == IR_I16 || t == IR_I32 || t == IR_I64;
}

int
ir_type_is_float(IrType t)
{
	return t == IR_F32 || t == IR_F64 || t == IR_FX;
}

unsigned
ir_type_bits(IrType t)
{
	switch(t) {
	case IR_I8:	return 8;
	case IR_I16:	return 16;
	case IR_I32:	return 32;
	case IR_I64:	return 64;
	case IR_F32:	return 32;
	case IR_F64:	return 64;
	default:	return 0;
	}
}

int
ir_is_terminator(IrOp op)
{
	return op == IR_BRANCH || op == IR_JUMP || op == IR_RETURN || op == IR_SWITCH;
}

/* Dump. */

static const char *
linkage_name(IrLinkage l)
{
	switch(l) {
	case IR_LOCAL:	return "local";
	case IR_EXPORT:	return "export";
	case IR_EXTERN:	return "extern";
	}
	return "?";
}

static const char *
pred_name(IrPred p)
{
	static const char *names[] = { "eq", "ne", "lt", "le", "gt", "ge" };

	if((int)p < 0 || (size_t)p >= sizeof names / sizeof names[0])
		return "?";
	return names[p];
}

static int
signed_op(const IrInst *i)
{
	switch(i->op) {
	case IR_DIV:
	case IR_MOD:
	case IR_SHR:
	case IR_CAST:
		return 1;
	case IR_CMP:
		return i->pred != IR_EQ && i->pred != IR_NE;
	default:
		return 0;
	}
}

/* An integer constant printed as its value in the constant's width. */
static void
dump_int(FILE *out, IrType type, uint64_t v)
{
	unsigned bits;

	bits = ir_type_bits(type);
	if(type == IR_PTR || bits == 0) {
		fprintf(out, "0x%" PRIx64, v);
		return;
	}
	if(bits < 64 && (v >> (bits - 1)) & 1)
		v |= ~(uint64_t)0 << bits;
	fprintf(out, "%" PRId64, (int64_t)v);
}

static void
dump_temp(FILE *out, int t)
{
	if(t == IR_NONE)
		fputs("_", out);
	else
		fprintf(out, "%%%d", t);
}

static void
dump_block_ref(FILE *out, const IrBlock *b)
{
	if(b == NULL)
		fputs("b?", out);
	else
		fprintf(out, "b%d", b->id);
}

static void
dump_string(FILE *out, const char *s)
{
	fputc('"', out);
	for(; *s; s++) {
		if(*s == '"' || *s == '\\')
			fprintf(out, "\\%c", *s);
		else if(*s == '\n')
			fputs("\\n", out);
		else if(*s == '\t')
			fputs("\\t", out);
		else
			fputc(*s, out);
	}
	fputc('"', out);
}

static void
dump_asm(FILE *out, const IrAsm *x)
{
	int k;
	const IrAsmOperand *o;

	if(x == NULL)
		return;
	fputs(x->volatile_ ? " volatile " : " ", out);
	dump_string(out, x->tmpl);
	for(k = 0; k < x->nout + x->nin; k++) {
		o = &x->ops[k];
		fputs(k == 0 ? " (" : ", ", out);
		if(k == x->nout)
			fputs(k == 0 ? "; " : "; ", out);
		dump_string(out, o->constraint);
		fprintf(out, ":%s", ir_type_name(o->type));
		if(o->addr != IR_NONE)
			fprintf(out, " @%%%d", o->addr);
		if(o->value != IR_NONE)
			fprintf(out, " %%%d", o->value);
		if(o->isconst)
			fprintf(out, " =%lld", (long long)o->constval);
		if(o->pinreg != NULL)
			fprintf(out, " pin %s", o->pinreg);
	}
	if(x->nout + x->nin > 0)
		fputs(")", out);
	for(k = 0; k < x->nclobbers; k++) {
		fputs(k == 0 ? " clobber " : ", ", out);
		dump_string(out, x->clobbers[k]);
	}
}

static void
dump_inst(FILE *out, const IrInst *i)
{
	int k;

	fputs("\t", out);
	if(i->dst != IR_NONE)
		fprintf(out, "%%%d:%s = ", i->dst, ir_type_name(i->type));
	fputs(ir_op_name(i->op), out);
	if(i->op == IR_CMP)
		fprintf(out, ".%s", pred_name(i->pred));
	if(signed_op(i))
		fputs(i->sign == IR_SIGNED ? ".s" : ".u", out);
	switch(i->op) {
	case IR_CONST:
		fputs(" ", out);
		if(i->type == IR_FX && i->fxbits != NULL) {
			fputs("bits:", out);
			for(k = 15; k >= 0; k--)
				fprintf(out, "%02x", i->fxbits[k]);
		} else if(ir_type_is_float(i->type))
			fprintf(out, "%a", i->fimm);
		else
			dump_int(out, i->type, i->imm);
		break;
	case IR_ADDRESS:
		if(i->global != NULL)
			fprintf(out, " @%s", i->global->name);
		else if(i->callee != NULL)
			fprintf(out, " @%s", i->callee->name);
		else if(i->slotowner != NULL) {
			fprintf(out, " @%s$%d in ", i->slotowner->name, i->slot);
			dump_temp(out, i->a);
		} else
			fprintf(out, " $%d", i->slot);
		break;
	case IR_STORE:
		fprintf(out, ".%s ", ir_type_name(i->type));
		dump_temp(out, i->b);
		fputs(", ", out);
		dump_temp(out, i->a);
		break;
	case IR_BRANCH:
		fputs(" ", out);
		dump_temp(out, i->a);
		fputs(", ", out);
		dump_block_ref(out, i->target[0]);
		fputs(", ", out);
		dump_block_ref(out, i->target[1]);
		break;
	case IR_JUMP:
		fputs(" ", out);
		dump_block_ref(out, i->target[0]);
		break;
	case IR_SWITCH:
		fputs(" ", out);
		dump_temp(out, i->a);
		fputs(", ", out);
		dump_block_ref(out, i->target[0]);
		fputs(" [", out);
		for(k = 0; k < i->ncases; k++) {
			if(k > 0)
				fputs(", ", out);
			dump_int(out, temp_type(i->block->func, i->a), i->cases[k]);
			fputs(": ", out);
			dump_block_ref(out, i->casetargets[k]);
		}
		fputs("]", out);
		break;
	case IR_CALL:
		if(i->tail)
			fputs(" tail", out);
		if(i->callee != NULL)
			fprintf(out, " @%s(", i->callee->name);
		else {
			fputs(" *", out);
			dump_temp(out, i->a);
			fputs("(", out);
		}
		for(k = 0; k < i->nargs; k++) {
			if(k > 0)
				fputs(", ", out);
			dump_temp(out, i->args[k]);
			if(i->argaggr != NULL && i->argaggr[k] != NULL)
				fprintf(out, " byval &%d", i->argaggr[k]->id);
		}
		fputs(")", out);
		if(i->agg != NULL) {
			fprintf(out, " -> &%d into ", i->agg->id);
			dump_temp(out, i->b);
		}
		break;
	case IR_ASM:
		dump_asm(out, i->asmx);
		break;
	case IR_VAARG:
		fputs(" ", out);
		dump_temp(out, i->a);
		if(i->agg != NULL) {
			fprintf(out, " -> &%d into ", i->agg->id);
			dump_temp(out, i->b);
		}
		break;
	case IR_COPY:
		fputs(" ", out);
		dump_temp(out, i->a);
		fputs(", ", out);
		dump_temp(out, i->b);
		fprintf(out, ", &%d", i->agg != NULL ? i->agg->id : -1);
		break;
	case IR_RETURN:
		if(i->a != IR_NONE) {
			fputs(" ", out);
			dump_temp(out, i->a);
		}
		break;
	default:
		if(i->a != IR_NONE) {
			fputs(" ", out);
			dump_temp(out, i->a);
		}
		if(i->b != IR_NONE) {
			fputs(", ", out);
			dump_temp(out, i->b);
		}
		break;
	}
	fputs("\n", out);
}

void
ir_dump_function(const IrFunction *f, FILE *out)
{
	const IrBlock *b;
	const IrInst *i;
	int k;

	fprintf(out, "func %s @%s(", linkage_name(f->linkage), f->name);
	for(k = 0; k < f->nparams; k++) {
		if(k > 0)
			fputs(", ", out);
		fprintf(out, "%%%d:%s", f->params[k], ir_type_name(f->temps[f->params[k]]));
		if(f->paramaggr != NULL && f->paramaggr[k] != NULL)
			fprintf(out, " byval &%d", f->paramaggr[k]->id);
	}
	if(f->variadic)
		fputs(f->nparams > 0 ? ", ..." : "...", out);
	if(f->retaggr != NULL)
		fprintf(out, ") &%d", f->retaggr->id);
	else
		fprintf(out, ") %s", ir_type_name(f->ret));
	if(f->frameof != NULL)
		fprintf(out, " frameof @%s", f->frameof->name);
	if(f->blocks == NULL) {
		fputs("\n", out);
		return;
	}
	fputs(" {\n", out);
	for(k = 0; k < f->nslots; k++)
		fprintf(out, "\tslot $%d size %lu align %u\n", k,
			f->slots[k].size, f->slots[k].align);
	for(b = f->blocks; b != NULL; b = b->next) {
		fprintf(out, "b%d:\n", b->id);
		for(i = b->first; i != NULL; i = i->next)
			dump_inst(out, i);
	}
	fputs("}\n", out);
}

void
ir_dump_aggregates(const IrModule *m, FILE *out)
{
	const IrAggregate *a;
	int k;

	for(a = m->aggregates; a != NULL; a = a->next) {
		fprintf(out, "aggregate &%d size %lu align %u {", a->id, a->size, a->align);
		for(k = 0; k < a->nfields; k++)
			fprintf(out, "%s %lu:%s", k > 0 ? "," : "", a->fields[k].offset,
				ir_type_name(a->fields[k].type));
		fputs(" }\n", out);
	}
}

static const char *
visibility_name(IrVisibility v)
{
	switch(v) {
	case IR_VISIBILITY_DEFAULT:	return "default";
	case IR_VISIBILITY_HIDDEN:	return "hidden";
	case IR_VISIBILITY_PROTECTED:	return "protected";
	}
	return "?";
}

void
ir_dump(const IrModule *m, FILE *out)
{
	const IrGlobal *g;
	const IrFunction *f;
	const IrSymbolAttr *a;
	const IrAlias *l;
	int r;
	unsigned long k;

	fprintf(out, "module \"%s\"\n", m->name);
	ir_dump_aggregates(m, out);
	for(g = m->globals; g != NULL; g = g->next) {
		fprintf(out, "global %s%s%s%s%s @%s size %lu align %u",
			linkage_name(g->linkage), g->defined ? " defined" : "",
			g->has_initializer ? " initialized" : "",
			g->readonly ? " readonly" : "", g->tls ? " tls" : "",
			g->name, g->size, g->align);
		if(g->init != NULL) {
			fputs(" = {", out);
			for(k = 0; k < g->size; k++)
				fprintf(out, " %02x", g->init[k]);
			fputs(" }", out);
		}
		for(r = 0; r < g->nrelocs; r++)
			fprintf(out, " reloc %lu:@%s%+ld", g->relocs[r].offset,
				g->relocs[r].target, g->relocs[r].addend);
		fputs("\n", out);
	}
	for(f = m->funcs; f != NULL; f = f->next)
		ir_dump_function(f, out);
	for(a = m->attrs; a != NULL; a = a->next) {
		fprintf(out, "attr @%s", a->name);
		if(a->hasvisibility)
			fprintf(out, " visibility %s", visibility_name(a->visibility));
		if(a->constructor)
			fputs(" constructor", out);
		if(a->destructor)
			fputs(" destructor", out);
		fputs("\n", out);
	}
	for(l = m->aliases; l != NULL; l = l->next)
		fprintf(out, "alias%s @%s = @%s\n", l->weak ? " weak" : "", l->name,
			l->target);
}
