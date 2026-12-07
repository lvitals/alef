/*
 * IR verifier: every module handed to a backend must pass it.  It checks
 * ownership (each object points back to its owner), block structure
 * (non-empty, exactly one terminator, at the end), branch destinations
 * (blocks of the same function), operand ranges and the typing rules
 * documented in ir.h.
 */
#include "ir.h"

#include <stdarg.h>
#include <string.h>

typedef struct Verifier {
	const IrModule *m;
	const IrFunction *f;
	const IrBlock *b;
	int index;		/* instruction index in b */
	const IrInst *i;
	char *err;
	size_t n;
	int problems;
} Verifier;

static void
problem(Verifier *v, const char *fmt, ...)
{
	va_list ap;
	size_t used;

	if(v->problems++ != 0 || v->err == NULL || v->n == 0)
		return;
	used = 0;
	if(v->f != NULL && v->i != NULL)
		used = (size_t)snprintf(v->err, v->n, "@%s b%d #%d %s: ", v->f->name,
			v->b->id, v->index, ir_op_name(v->i->op));
	else if(v->f != NULL && v->b != NULL)
		used = (size_t)snprintf(v->err, v->n, "@%s b%d: ", v->f->name, v->b->id);
	else if(v->f != NULL)
		used = (size_t)snprintf(v->err, v->n, "@%s: ", v->f->name);
	if(used >= v->n)
		return;
	va_start(ap, fmt);
	vsnprintf(v->err + used, v->n - used, fmt, ap);
	va_end(ap);
}

static int
valid_type(IrType t)
{
	return t >= IR_VOID && t <= IR_FX;
}

static int
power_of_two(unsigned long x)
{
	return x != 0 && (x & (x - 1)) == 0;
}

/* Type of operand temporary t, or IR_VOID after reporting a bad index. */
static IrType
operand(Verifier *v, int t, const char *what)
{
	if(t == IR_NONE) {
		problem(v, "missing %s", what);
		return IR_VOID;
	}
	if(t < 0 || t >= v->f->ntemps) {
		problem(v, "%s %%%d is not a temporary of this function", what, t);
		return IR_VOID;
	}
	return v->f->temps[t];
}

static void
want_type(Verifier *v, IrType got, IrType want, const char *what)
{
	if(got != IR_VOID && got != want)
		problem(v, "%s is %s, expected %s", what, ir_type_name(got), ir_type_name(want));
}

static int
produces_value(const IrInst *i)
{
	switch(i->op) {
	case IR_STORE:
	case IR_BRANCH:
	case IR_JUMP:
	case IR_RETURN:
	case IR_SWITCH:
	case IR_COPY:
	case IR_VASTART:
	case IR_VAEND:
	case IR_VACOPY:
	case IR_ASM:
		return 0;
	case IR_CALL:
		return i->type != IR_VOID;
	case IR_VAARG:
		return i->agg == NULL;
	default:
		return 1;
	}
}

static void
check_target(Verifier *v, const IrBlock *t)
{
	if(t == NULL)
		problem(v, "missing branch target");
	else if(t->func != v->f)
		problem(v, "branch target b%d belongs to another function", t->id);
}

static int
owned_aggregate(const IrModule *m, const IrAggregate *a)
{
	const IrAggregate *x;

	for(x = m->aggregates; x != NULL; x = x->next)
		if(x == a)
			return 1;
	return 0;
}

static void
check_aggregate_ref(Verifier *v, const IrAggregate *a, const char *what)
{
	if(a == NULL)
		problem(v, "%s has no aggregate", what);
	else if(!owned_aggregate(v->m, a))
		problem(v, "%s aggregate belongs to another module", what);
}

static void
check_call(Verifier *v, const IrInst *i)
{
	const IrFunction *callee;
	IrType t;
	int k, fixed;

	callee = i->callee;
	if(callee != NULL) {
		if(callee->module != v->m)
			problem(v, "callee @%s belongs to another module", callee->name);
		if(i->a != IR_NONE)
			problem(v, "direct call also names a function pointer");
		if(i->type != callee->ret)
			problem(v, "result is %s, @%s returns %s", ir_type_name(i->type),
				callee->name, ir_type_name(callee->ret));
		fixed = callee->nparams;
		if(i->nargs < fixed || (i->nargs > fixed && !callee->variadic)) {
			problem(v, "@%s takes %d argument%s, given %d", callee->name, fixed,
				fixed == 1 ? "" : "s", i->nargs);
			return;
		}
	} else {
		want_type(v, operand(v, i->a, "function pointer"), IR_PTR, "function pointer");
		fixed = 0;
	}
	if(i->nargs < 0 || (i->nargs > 0 && i->args == NULL)) {
		problem(v, "malformed argument list");
		return;
	}
	for(k = 0; k < i->nargs; k++) {
		const IrAggregate *ag;

		t = operand(v, i->args[k], "argument");
		ag = i->argaggr != NULL ? i->argaggr[k] : NULL;
		if(ag != NULL) {
			check_aggregate_ref(v, ag, "argument");
			want_type(v, t, IR_PTR, "aggregate argument");
		}
		if(k < fixed) {
			want_type(v, t, callee->temps[callee->params[k]], "argument");
			if(!ir_aggregate_equal(ag, callee->paramaggr != NULL ? callee->paramaggr[k] : NULL))
				problem(v, "argument %d does not match @%s's by-value parameter", k,
					callee->name);
		}
	}
	if(i->agg != NULL) {
		check_aggregate_ref(v, i->agg, "result");
		if(i->type != IR_VOID)
			problem(v, "aggregate result with a value type");
		want_type(v, operand(v, i->b, "result address"), IR_PTR, "result address");
	}
	if(callee != NULL && !ir_aggregate_equal(i->agg, callee->retaggr))
		problem(v, "result does not match @%s's aggregate result", callee->name);
}

static void
check_binary(Verifier *v, const IrInst *i)
{
	IrType a, b;

	a = operand(v, i->a, "left operand");
	b = operand(v, i->b, "right operand");
	if(a == IR_VOID || b == IR_VOID)
		return;
	if((i->op == IR_ADD || i->op == IR_SUB) && a == IR_PTR) {
		if(!ir_type_is_int(b))
			problem(v, "pointer offset is %s, expected an integer", ir_type_name(b));
		want_type(v, i->type, IR_PTR, "result");
		return;
	}
	if(a != b) {
		problem(v, "operands are %s and %s", ir_type_name(a), ir_type_name(b));
		return;
	}
	want_type(v, i->type, a, "result");
	switch(i->op) {
	case IR_ADD:
	case IR_SUB:
	case IR_MUL:
	case IR_DIV:
		if(!ir_type_is_int(a) && !ir_type_is_float(a))
			problem(v, "operands are %s, expected integer or float", ir_type_name(a));
		break;
	default:
		if(!ir_type_is_int(a))
			problem(v, "operands are %s, expected integer", ir_type_name(a));
		break;
	}
}

static void
check_inst(Verifier *v, const IrInst *i)
{
	IrType a, b;
	int sources;

	if(i->block != v->b)
		problem(v, "instruction is not owned by this block");
	if((int)i->op < 0 || i->op >= IR_NOPS) {
		problem(v, "invalid opcode %d", (int)i->op);
		return;
	}
	if(!valid_type(i->type)) {
		problem(v, "invalid type %d", (int)i->type);
		return;
	}
	if(i->sign != IR_SIGNED && i->sign != IR_UNSIGNED)
		problem(v, "invalid signedness");
	if(produces_value(i)) {
		if(i->type == IR_VOID)
			problem(v, "value of type void");
		else if(operand(v, i->dst, "destination") != i->type &&
		        i->dst >= 0 && i->dst < v->f->ntemps)
			problem(v, "destination %%%d is %s, result is %s", i->dst,
				ir_type_name(v->f->temps[i->dst]), ir_type_name(i->type));
	} else if(i->dst != IR_NONE)
		problem(v, "instruction produces no value but names %%%d", i->dst);

	switch(i->op) {
	case IR_CONST:
		if(ir_type_is_int(i->type)) {
			unsigned bits = ir_type_bits(i->type);

			if(bits < 64 && (i->imm >> bits) != 0)
				problem(v, "constant does not fit %s", ir_type_name(i->type));
		} else if(!ir_type_is_float(i->type) && i->type != IR_PTR)
			problem(v, "constant of type %s", ir_type_name(i->type));
		break;
	case IR_ADDRESS:
		want_type(v, i->type, IR_PTR, "address");
		sources = (i->global != NULL) + (i->callee != NULL) + (i->slot != IR_NONE);
		if(sources != 1)
			problem(v, "address needs exactly one global, function or slot");
		else if(i->global != NULL && i->global->module != v->m)
			problem(v, "@%s belongs to another module", i->global->name);
		else if(i->callee != NULL && i->callee->module != v->m)
			problem(v, "@%s belongs to another module", i->callee->name);
		else if(i->slotowner != NULL) {
			if(i->slotowner->module != v->m || i->slotowner != v->f->frameof)
				problem(v, "slot owner @%s is not this function's frame", i->slotowner->name);
			else if(i->slot < 0 || i->slot >= i->slotowner->nslots)
				problem(v, "$%d is not a slot of @%s", i->slot, i->slotowner->name);
			want_type(v, operand(v, i->a, "frame"), IR_PTR, "frame");
		} else if(i->slot != IR_NONE && (i->slot < 0 || i->slot >= v->f->nslots))
			problem(v, "$%d is not a slot of this function", i->slot);
		break;
	case IR_LOAD:
		want_type(v, operand(v, i->a, "address"), IR_PTR, "address");
		break;
	case IR_STORE:
		want_type(v, operand(v, i->a, "address"), IR_PTR, "address");
		if(i->type == IR_VOID)
			problem(v, "store of type void");
		want_type(v, operand(v, i->b, "stored value"), i->type, "stored value");
		break;
	case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV: case IR_MOD:
	case IR_AND: case IR_OR: case IR_XOR: case IR_SHL: case IR_SHR:
		check_binary(v, i);
		break;
	case IR_CMP:
		if((int)i->pred < IR_EQ || i->pred > IR_GE)
			problem(v, "invalid predicate");
		if(!ir_type_is_int(i->type))
			problem(v, "comparison result is %s, expected integer", ir_type_name(i->type));
		a = operand(v, i->a, "left operand");
		b = operand(v, i->b, "right operand");
		if(a != IR_VOID && b != IR_VOID && a != b)
			problem(v, "operands are %s and %s", ir_type_name(a), ir_type_name(b));
		break;
	case IR_CAST:
		a = operand(v, i->a, "operand");
		if(a == IR_VOID)
			break;
		if((a == IR_PTR && ir_type_is_float(i->type)) ||
		   (ir_type_is_float(a) && i->type == IR_PTR))
			problem(v, "cast between %s and %s", ir_type_name(a), ir_type_name(i->type));
		break;
	case IR_BRANCH:
		a = operand(v, i->a, "condition");
		if(a != IR_VOID && !ir_type_is_int(a) && a != IR_PTR)
			problem(v, "condition is %s, expected integer or pointer", ir_type_name(a));
		check_target(v, i->target[0]);
		check_target(v, i->target[1]);
		break;
	case IR_JUMP:
		check_target(v, i->target[0]);
		break;
	case IR_SWITCH:
		a = operand(v, i->a, "switch value");
		if(a != IR_VOID && !ir_type_is_int(a))
			problem(v, "switch value is %s, expected integer", ir_type_name(a));
		check_target(v, i->target[0]);
		if(i->ncases < 0 || (i->ncases > 0 && (i->cases == NULL || i->casetargets == NULL))) {
			problem(v, "malformed case list");
			break;
		}
		for(sources = 0; sources < i->ncases; sources++) {
			int k;
			unsigned bits = ir_type_bits(a);

			check_target(v, i->casetargets[sources]);
			if(a != IR_VOID && bits < 64 && (i->cases[sources] >> bits) != 0)
				problem(v, "case value does not fit %s", ir_type_name(a));
			for(k = 0; k < sources; k++)
				if(i->cases[k] == i->cases[sources])
					problem(v, "duplicate case value");
		}
		break;
	case IR_CALL:
		check_call(v, i);
		if(i->tail && (i->next == NULL || i->next->op != IR_RETURN ||
		   i->next->a != i->dst || i->agg != NULL))
			problem(v, "tail call not followed by the return of its result");
		break;
	case IR_VASTART:
		if(!v->f->variadic)
			problem(v, "va_start in a function without variable arguments");
		want_type(v, operand(v, i->a, "va_list address"), IR_PTR, "va_list address");
		break;
	case IR_VAARG:
		if(i->agg != NULL) {
			check_aggregate_ref(v, i->agg, "va_arg");
			want_type(v, operand(v, i->b, "va_arg destination"), IR_PTR,
				"va_arg destination");
		}
		want_type(v, operand(v, i->a, "va_list address"), IR_PTR, "va_list address");
		break;
	case IR_VAEND:
		want_type(v, operand(v, i->a, "va_list address"), IR_PTR, "va_list address");
		break;
	case IR_ASM: {
		const IrAsm *x = i->asmx;
		int k;

		if(x == NULL || x->tmpl == NULL || x->nout < 0 || x->nin < 0 ||
		   (x->nout + x->nin > 0 && x->ops == NULL)) {
			problem(v, "malformed asm");
			break;
		}
		for(k = 0; k < x->nout + x->nin; k++) {
			if(x->ops[k].constraint == NULL)
				problem(v, "asm operand %d has no constraint", k);
			if(x->ops[k].addr != IR_NONE)
				want_type(v, operand(v, x->ops[k].addr, "asm operand address"), IR_PTR,
					"asm operand address");
			if(x->ops[k].value != IR_NONE)
				want_type(v, operand(v, x->ops[k].value, "asm operand value"),
					x->ops[k].type, "asm operand value");
			if(k < x->nout && x->ops[k].addr == IR_NONE)
				problem(v, "asm output %d has no address", k);
		}
		break;
	}
	case IR_FRAME:
		want_type(v, i->type, IR_PTR, "frame");
		break;
	case IR_ALLOCA:
		a = operand(v, i->a, "size");
		if(a != IR_VOID && !ir_type_is_int(a))
			problem(v, "alloca size is %s, expected integer", ir_type_name(a));
		want_type(v, i->type, IR_PTR, "alloca result");
		break;
	case IR_NEG:
		a = operand(v, i->a, "operand");
		if(a != IR_VOID && !ir_type_is_int(a) && !ir_type_is_float(a))
			problem(v, "negation of %s", ir_type_name(a));
		want_type(v, a, i->type, "operand");
		break;
	case IR_VACOPY:
		want_type(v, operand(v, i->a, "va_list address"), IR_PTR, "va_list address");
		want_type(v, operand(v, i->b, "va_list address"), IR_PTR, "va_list address");
		break;
	case IR_COPY:
		want_type(v, operand(v, i->a, "destination"), IR_PTR, "destination");
		want_type(v, operand(v, i->b, "source"), IR_PTR, "source");
		check_aggregate_ref(v, i->agg, "copy");
		break;
	case IR_RETURN:
		if(v->f->retaggr != NULL) {
			want_type(v, operand(v, i->a, "returned aggregate"), IR_PTR,
				"returned aggregate");
			break;
		}
		if(v->f->ret == IR_VOID) {
			if(i->a != IR_NONE)
				problem(v, "void function returns a value");
		} else
			want_type(v, operand(v, i->a, "return value"), v->f->ret, "return value");
		break;
	case IR_NOPS:
		break;
	}
}

static void
check_block(Verifier *v)
{
	const IrInst *i;

	if(v->b->func != v->f)
		problem(v, "block is not owned by this function");
	if(v->b->first == NULL) {
		problem(v, "empty block");
		return;
	}
	v->index = 0;
	for(i = v->b->first; i != NULL; i = i->next, v->index++) {
		v->i = i;
		check_inst(v, i);
		if(ir_is_terminator(i->op) && i->next != NULL)
			problem(v, "terminator is not the last instruction");
		if(i->next == NULL && !ir_is_terminator(i->op))
			problem(v, "block does not end in a terminator");
	}
	if(v->b->last != NULL && v->b->last->next != NULL)
		problem(v, "block's last instruction is not the end of its list");
	v->i = NULL;
}

static void
check_function(Verifier *v)
{
	const IrFunction *f;
	const IrBlock *b;
	int k, id;

	f = v->f;
	if(f->module != v->m)
		problem(v, "function is not owned by this module");
	if(!valid_type(f->ret))
		problem(v, "invalid return type");
	for(k = 0; k < f->ntemps; k++)
		if(!valid_type(f->temps[k]) || f->temps[k] == IR_VOID)
			problem(v, "temporary %%%d has no value type", k);
	for(k = 0; k < f->nparams; k++) {
		if(f->params[k] < 0 || f->params[k] >= f->ntemps) {
			problem(v, "parameter %d is not a temporary", k);
			continue;
		}
		if(f->paramaggr != NULL && f->paramaggr[k] != NULL) {
			check_aggregate_ref(v, f->paramaggr[k], "parameter");
			if(f->temps[f->params[k]] != IR_PTR)
				problem(v, "by-value parameter %d is not a ptr", k);
		}
	}
	if(f->retaggr != NULL) {
		check_aggregate_ref(v, f->retaggr, "result");
		if(f->ret != IR_VOID)
			problem(v, "aggregate result with a value type");
	}
	for(k = 0; k < f->nslots; k++)
		if(!power_of_two(f->slots[k].align))
			problem(v, "slot $%d alignment %u is not a power of two", k,
				f->slots[k].align);
	if(f->blocks == NULL) {
		if(f->linkage != IR_EXTERN)
			problem(v, "function without blocks must be extern");
		return;
	}
	if(f->linkage == IR_EXTERN)
		problem(v, "extern function has a body");
	id = 0;
	for(b = f->blocks; b != NULL; b = b->next, id++) {
		v->b = b;
		if(b->id != id)
			problem(v, "block numbered b%d at position %d", b->id, id);
		check_block(v);
	}
	v->b = NULL;
	if(id != f->nblocks)
		problem(v, "function counts %d blocks, has %d", f->nblocks, id);
}

static int
name_taken(const IrModule *m, const char *name, const void *self)
{
	const IrGlobal *g;
	const IrFunction *f;

	for(g = m->globals; g != NULL; g = g->next)
		if((const void *)g != self && strcmp(g->name, name) == 0)
			return 1;
	for(f = m->funcs; f != NULL; f = f->next)
		if((const void *)f != self && strcmp(f->name, name) == 0)
			return 1;
	return 0;
}

int
ir_verify(const IrModule *m, char *err, size_t n)
{
	Verifier v;
	const IrGlobal *g;
	const IrFunction *f;
	const IrSymbolAttr *a, *b;
	const IrAlias *l;
	int i, j;

	memset(&v, 0, sizeof v);
	v.m = m;
	v.err = err;
	v.n = n;
	if(err != NULL && n > 0)
		err[0] = 0;
	for(g = m->globals; g != NULL; g = g->next) {
		if(g->module != m)
			problem(&v, "global @%s is not owned by this module", g->name);
		if(g->name[0] == 0)
			problem(&v, "unnamed global");
		else if(name_taken(m, g->name, g))
			problem(&v, "@%s is defined more than once", g->name);
		if(!power_of_two(g->align))
			problem(&v, "global @%s alignment %u is not a power of two", g->name, g->align);
		if(g->linkage == IR_EXTERN &&
		    (g->init != NULL || g->nrelocs != 0 || g->has_initializer))
			problem(&v, "extern global @%s has an initializer", g->name);
		for(i = 0; i < g->nrelocs; i++) {
			if(g->relocs[i].offset >= g->size)
				problem(&v, "global @%s relocation offset %lu is outside size %lu",
					g->name, g->relocs[i].offset, g->size);
			if(g->relocs[i].target == NULL || g->relocs[i].target[0] == 0)
				problem(&v, "global @%s has an unnamed relocation", g->name);
			for(j = 0; j < i; j++)
				if(g->relocs[j].offset == g->relocs[i].offset)
					problem(&v, "global @%s has duplicate relocation at offset %lu",
						g->name, g->relocs[i].offset);
		}
	}
	for(f = m->funcs; f != NULL; f = f->next) {
		v.f = NULL;
		if(f->name[0] == 0)
			problem(&v, "unnamed function");
		else if(name_taken(m, f->name, f))
			problem(&v, "@%s is defined more than once", f->name);
		v.f = f;
		check_function(&v);
	}
	v.f = NULL;
	for(a = m->attrs; a != NULL; a = a->next) {
		if(a->name[0] == 0)
			problem(&v, "attributes of an unnamed symbol");
		for(b = a->next; b != NULL; b = b->next)
			if(strcmp(a->name, b->name) == 0)
				problem(&v, "@%s has attributes twice", a->name);
	}
	for(l = m->aliases; l != NULL; l = l->next) {
		if(l->name[0] == 0 || l->target[0] == 0)
			problem(&v, "unnamed alias or alias target");
		else if(strcmp(l->name, l->target) == 0)
			problem(&v, "@%s is an alias of itself", l->name);
	}
	return v.problems;
}
