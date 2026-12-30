/* Alef IR: construction, deterministic dump and verifier, with no frontend
 * or backend linked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../alef-cc/middle/ir.h"

static int checks;
static int failures;

static void
check(int condition, const char *message)
{
	checks++;
	if(!condition) {
		fprintf(stderr, "FAIL: %s\n", message);
		failures++;
	}
}

static char *
dump(const IrModule *m)
{
	FILE *f;
	long n;
	char *s;

	f = tmpfile();
	if(f == NULL) {
		perror("tmpfile");
		exit(2);
	}
	ir_dump(m, f);
	n = ftell(f);
	rewind(f);
	s = malloc((size_t)n + 1);
	if(s == NULL || fread(s, 1, (size_t)n, f) != (size_t)n) {
		fprintf(stderr, "cannot read dump\n");
		exit(2);
	}
	s[n] = 0;
	fclose(f);
	return s;
}

static int
verifies(const IrModule *m)
{
	char err[256];
	int n;

	n = ir_verify(m, err, sizeof err);
	if(n != 0)
		fprintf(stderr, "  verifier: %s\n", err);
	return n == 0;
}

/* The verifier must reject m with a message containing `want`. */
static void
rejects(IrModule *m, const char *want, const char *message)
{
	char err[256];
	int n;

	n = ir_verify(m, err, sizeof err);
	check(n > 0, message);
	if(n > 0 && strstr(err, want) == NULL) {
		fprintf(stderr, "FAIL: %s: got \"%s\", want \"%s\"\n", message, err, want);
		failures++;
	}
	ir_module_free(m);
}

/* int max(int a, int b) { if(a > b) return a; return b; } */
static IrModule *
build_max(void)
{
	IrModule *m;
	IrFunction *f;
	IrBlock *entry, *yes, *no;
	int a, b, c;

	m = ir_module_new("max");
	f = ir_function_new(m, "max", IR_EXPORT, IR_I32, 0);
	a = ir_param(f, IR_I32);
	b = ir_param(f, IR_I32);
	entry = ir_block_new(f);
	yes = ir_block_new(f);
	no = ir_block_new(f);
	c = ir_cmp(entry, IR_GT, IR_SIGNED, IR_I32, a, b);
	ir_branch(entry, c, yes, no);
	ir_return(yes, a);
	ir_return(no, b);
	return m;
}

static void
test_max(void)
{
	static const char want[] =
		"module \"max\"\n"
		"func export @max(%0:i32, %1:i32) i32 {\n"
		"b0:\n"
		"\t%2:i32 = cmp.gt.s %0, %1\n"
		"\tbr %2, b1, b2\n"
		"b1:\n"
		"\tret %0\n"
		"b2:\n"
		"\tret %1\n"
		"}\n";
	IrModule *m, *again;
	char *s, *t;

	m = build_max();
	check(verifies(m), "max verifies");
	s = dump(m);
	check(strcmp(s, want) == 0, "max dump is exact");
	if(strcmp(s, want) != 0)
		fprintf(stderr, "got:\n%s", s);
	t = dump(m);
	check(strcmp(s, t) == 0, "dump is repeatable");
	again = build_max();
	free(t);
	t = dump(again);
	check(strcmp(s, t) == 0, "same construction, same dump");
	free(s);
	free(t);
	ir_module_free(m);
	ir_module_free(again);
}

/*
 * The whole first subset on a 16-bit model (Z80-shaped: i16 int, ptr
 * width left to the target), including memory, calls and casts.
 */
static void
test_subset(void)
{
	static const unsigned char counter_init[] = { 0x2a, 0x00 };
	static const char want[] =
		"module \"subset\"\n"
		"global export @counter size 2 align 2 = { 2a 00 }\n"
		"global local @buffer size 16 align 1\n"
		"func extern @putc(%0:i16) i16\n"
		"func extern @printf(%0:ptr, ...) i16\n"
		"func export @step(%0:i16, %1:ptr) i16 {\n"
		"\tslot $0 size 2 align 2\n"
		"b0:\n"
		"\t%2:ptr = address @counter\n"
		"\t%3:i16 = load %2\n"
		"\t%4:i16 = const -1\n"
		"\t%5:i16 = add %3, %4\n"
		"\tstore.i16 %5, %2\n"
		"\t%6:ptr = address $0\n"
		"\tstore.i16 %0, %6\n"
		"\t%7:i16 = sub %5, %0\n"
		"\t%8:i16 = mul %7, %7\n"
		"\t%9:i16 = div.s %8, %0\n"
		"\t%10:i16 = mod.u %8, %0\n"
		"\t%11:i16 = and %9, %10\n"
		"\t%12:i16 = or %11, %9\n"
		"\t%13:i16 = xor %12, %10\n"
		"\t%14:i16 = shl %13, %4\n"
		"\t%15:i16 = shr.u %14, %4\n"
		"\t%16:i32 = cast.s %15\n"
		"\t%17:f64 = cast.s %16\n"
		"\t%18:f64 = const 0x1.8p+0\n"
		"\t%19:f64 = add %17, %18\n"
		"\t%20:i8 = cast.u %19\n"
		"\t%21:ptr = address @buffer\n"
		"\t%22:ptr = add %21, %4\n"
		"\tstore.i8 %20, %22\n"
		"\t%23:i16 = call @putc(%15)\n"
		"\t%24:i16 = call @printf(%1, %23, %16)\n"
		"\t%25:ptr = address @putc\n"
		"\t%26:i16 = call *%25(%24)\n"
		"\t%27:i16 = cmp.ne %26, %4\n"
		"\tbr %27, b1, b2\n"
		"b1:\n"
		"\tjump b2\n"
		"b2:\n"
		"\tret %26\n"
		"}\n";
	IrModule *m;
	IrGlobal *counter, *buffer;
	IrFunction *putc_, *printf_, *f;
	IrBlock *b, *loop, *done;
	int x, fmt, p, v, minus, slot, sp, d, q, r, t, wide, fl, half, sum, low;
	int buf, at, ch, n, fp, res, ne;
	int args[3];
	char *s;

	m = ir_module_new("subset");
	counter = ir_global_new(m, "counter", IR_EXPORT, 2, 2, counter_init);
	buffer = ir_global_new(m, "buffer", IR_LOCAL, 16, 1, NULL);
	putc_ = ir_function_new(m, "putc", IR_EXTERN, IR_I16, 0);
	ir_param(putc_, IR_I16);
	printf_ = ir_function_new(m, "printf", IR_EXTERN, IR_I16, 1);
	ir_param(printf_, IR_PTR);

	f = ir_function_new(m, "step", IR_EXPORT, IR_I16, 0);
	x = ir_param(f, IR_I16);
	fmt = ir_param(f, IR_PTR);
	slot = ir_slot(f, 2, 2);
	b = ir_block_new(f);
	loop = ir_block_new(f);
	done = ir_block_new(f);

	p = ir_address_global(b, counter);
	v = ir_load(b, IR_I16, p);
	minus = ir_const_int(b, IR_I16, (uint64_t)-1);
	v = ir_binary(b, IR_ADD, IR_SIGNED, v, minus);
	ir_store(b, v, p);
	sp = ir_address_slot(b, slot);
	ir_store(b, x, sp);
	d = ir_binary(b, IR_SUB, IR_SIGNED, v, x);
	d = ir_binary(b, IR_MUL, IR_SIGNED, d, d);
	q = ir_binary(b, IR_DIV, IR_SIGNED, d, x);
	r = ir_binary(b, IR_MOD, IR_UNSIGNED, d, x);
	t = ir_binary(b, IR_AND, IR_SIGNED, q, r);
	t = ir_binary(b, IR_OR, IR_SIGNED, t, q);
	t = ir_binary(b, IR_XOR, IR_SIGNED, t, r);
	t = ir_binary(b, IR_SHL, IR_SIGNED, t, minus);
	t = ir_binary(b, IR_SHR, IR_UNSIGNED, t, minus);
	wide = ir_cast(b, IR_I32, IR_SIGNED, t);
	fl = ir_cast(b, IR_F64, IR_SIGNED, wide);
	half = ir_const_float(b, IR_F64, 1.5);
	sum = ir_binary(b, IR_ADD, IR_SIGNED, fl, half);
	low = ir_cast(b, IR_I8, IR_UNSIGNED, sum);
	buf = ir_address_global(b, buffer);
	at = ir_binary(b, IR_ADD, IR_SIGNED, buf, minus);
	ir_store(b, low, at);
	ch = ir_call(b, putc_, &t, 1);
	args[0] = fmt;
	args[1] = ch;
	args[2] = wide;
	n = ir_call(b, printf_, args, 3);
	fp = ir_address_function(b, putc_);
	res = ir_call_indirect(b, IR_I16, fp, &n, 1);
	ne = ir_cmp(b, IR_NE, IR_SIGNED, IR_I16, res, minus);
	ir_branch(b, ne, loop, done);
	ir_jump(loop, done);
	ir_return(done, res);

	check(verifies(m), "first subset verifies");
	s = dump(m);
	check(strcmp(s, want) == 0, "first subset dump is exact");
	if(strcmp(s, want) != 0)
		fprintf(stderr, "got:\n%s", s);
	free(s);
	ir_module_free(m);
}

static void
test_constants(void)
{
	IrModule *m;
	IrFunction *f;
	IrBlock *b;

	m = ir_module_new("k");
	f = ir_function_new(m, "k", IR_LOCAL, IR_VOID, 0);
	b = ir_block_new(f);
	ir_const_int(b, IR_I8, 0x1ff);
	check(b->last->imm == 0xff, "integer constant is truncated to its type");
	ir_const_int(b, IR_I64, UINT64_MAX);
	check(b->last->imm == UINT64_MAX, "i64 keeps all bits");
	ir_const_float(b, IR_F32, 0.1);
	check(b->last->fimm == (double)0.1f, "f32 constant is rounded to float");
	ir_return(b, IR_NONE);
	check(verifies(m), "constants verify");
	ir_module_free(m);

	check(ir_type_bits(IR_PTR) == 0, "pointer width is not an IR property");
	check(ir_type_bits(IR_I16) == 16 && ir_type_bits(IR_F64) == 64, "type widths");
	check(ir_is_terminator(IR_BRANCH) && !ir_is_terminator(IR_CALL), "terminators");
	check(strcmp(ir_op_name(IR_RETURN), "ret") == 0, "op names");
}

static void
test_lookup_and_clear(void)
{
	IrModule *m;
	IrFunction *f;
	IrBlock *b;
	IrGlobal *g;

	m = ir_module_new("lookup");
	g = ir_global_new(m, "g", IR_EXTERN, 4, 4, NULL);
	f = ir_function_new(m, "f", IR_EXPORT, IR_I32, 0);
	ir_param(f, IR_I32);
	ir_slot(f, 8, 8);
	b = ir_block_new(f);
	ir_return(b, f->params[0]);
	check(ir_function_find(m, "f") == f && ir_function_find(m, "g") == NULL,
		"function lookup");
	check(ir_global_find(m, "g") == g && ir_global_find(m, "f") == NULL,
		"global lookup");
	check(verifies(m), "lookup module verifies");
	ir_function_clear(f);
	check(f->blocks == NULL && f->ntemps == 0 && f->nparams == 0 && f->nslots == 0,
		"clear drops the body");
	f->linkage = IR_EXTERN;
	check(verifies(m), "a cleared function is a declaration");
	ir_module_free(m);
}

/* A fresh one-function module whose single block is open: `*bp`. */
static IrModule *
skeleton(IrFunction **fp, IrBlock **bp, IrType ret)
{
	IrModule *m;

	m = ir_module_new("bad");
	*fp = ir_function_new(m, "f", IR_EXPORT, ret, 0);
	*bp = ir_block_new(*fp);
	return m;
}

static void
test_rejections(void)
{
	IrModule *m, *other;
	IrFunction *f, *g, *callee;
	IrGlobal *glob;
	IrBlock *b, *b2;
	IrInst *i;
	int x, y, p;

	m = skeleton(&f, &b, IR_VOID);
	rejects(m, "empty block", "empty block");

	m = skeleton(&f, &b, IR_VOID);
	ir_const_int(b, IR_I32, 1);
	rejects(m, "does not end in a terminator", "missing terminator");

	m = skeleton(&f, &b, IR_VOID);
	ir_return(b, IR_NONE);
	ir_const_int(b, IR_I32, 1);
	ir_return(b, IR_NONE);
	rejects(m, "terminator is not the last", "terminator in the middle");

	m = skeleton(&f, &b, IR_VOID);
	g = ir_function_new(m, "g", IR_LOCAL, IR_VOID, 0);
	b2 = ir_block_new(g);
	ir_return(b2, IR_NONE);
	ir_jump(b, b2);
	rejects(m, "belongs to another function", "jump into another function");

	m = skeleton(&f, &b, IR_VOID);
	x = ir_const_int(b, IR_I32, 1);
	ir_branch(b, x, b, NULL);
	rejects(m, "missing branch target", "missing branch target");

	m = skeleton(&f, &b, IR_VOID);
	x = ir_const_int(b, IR_I32, 1);
	y = ir_const_int(b, IR_I64, 1);
	ir_binary(b, IR_ADD, IR_SIGNED, x, y);
	ir_return(b, IR_NONE);
	rejects(m, "operands are i32 and i64", "mixed operand types");

	m = skeleton(&f, &b, IR_VOID);
	x = ir_const_int(b, IR_I32, 1);
	i = ir_emit(b, IR_ADD, IR_I32);
	i->a = x;
	i->b = x;
	i->dst = ir_temp(f, IR_I16);
	ir_return(b, IR_NONE);
	rejects(m, "destination %1 is i16, result is i32", "destination type mismatch");

	m = skeleton(&f, &b, IR_VOID);
	x = ir_const_float(b, IR_F64, 1);
	ir_binary(b, IR_MOD, IR_SIGNED, x, x);
	ir_return(b, IR_NONE);
	rejects(m, "expected integer", "float modulo");

	m = skeleton(&f, &b, IR_VOID);
	x = ir_const_int(b, IR_PTR, 0);
	y = ir_const_float(b, IR_F32, 1);
	ir_binary(b, IR_ADD, IR_SIGNED, x, y);
	ir_return(b, IR_NONE);
	rejects(m, "pointer offset is f32", "pointer plus float");

	m = skeleton(&f, &b, IR_VOID);
	x = ir_const_int(b, IR_I32, 1);
	ir_load(b, IR_I32, x);
	ir_return(b, IR_NONE);
	rejects(m, "address is i32, expected ptr", "load through an integer");

	m = skeleton(&f, &b, IR_VOID);
	p = ir_address_slot(b, ir_slot(f, 4, 4));
	x = ir_const_int(b, IR_I32, 1);
	i = ir_emit(b, IR_STORE, IR_I16);
	i->a = p;
	i->b = x;
	ir_return(b, IR_NONE);
	rejects(m, "stored value is i32, expected i16", "store type mismatch");

	m = skeleton(&f, &b, IR_VOID);
	ir_address_slot(b, 3);
	ir_return(b, IR_NONE);
	rejects(m, "$3 is not a slot", "slot out of range");

	m = skeleton(&f, &b, IR_VOID);
	x = ir_const_int(b, IR_I32, 1);
	ir_cmp(b, IR_LT, IR_SIGNED, IR_F32, x, x);
	ir_return(b, IR_NONE);
	rejects(m, "comparison result is f32", "float comparison result");

	m = skeleton(&f, &b, IR_VOID);
	i = ir_emit(b, IR_CONST, IR_I8);
	i->dst = ir_temp(f, IR_I8);
	i->imm = 0x100;
	ir_return(b, IR_NONE);
	rejects(m, "does not fit i8", "oversized constant");

	m = skeleton(&f, &b, IR_VOID);
	x = ir_const_int(b, IR_PTR, 0);
	ir_cast(b, IR_F64, IR_SIGNED, x);
	ir_return(b, IR_NONE);
	rejects(m, "cast between ptr and f64", "pointer to float cast");

	m = skeleton(&f, &b, IR_VOID);
	callee = ir_function_new(m, "h", IR_EXTERN, IR_I32, 0);
	ir_param(callee, IR_I32);
	ir_call(b, callee, NULL, 0);
	ir_return(b, IR_NONE);
	rejects(m, "takes 1 argument, given 0", "call arity");

	m = skeleton(&f, &b, IR_VOID);
	callee = ir_function_new(m, "h", IR_EXTERN, IR_VOID, 0);
	ir_param(callee, IR_I32);
	x = ir_const_int(b, IR_I16, 1);
	ir_call(b, callee, &x, 1);
	ir_return(b, IR_NONE);
	rejects(m, "argument is i16, expected i32", "call argument type");

	m = skeleton(&f, &b, IR_VOID);
	other = ir_module_new("other");
	callee = ir_function_new(other, "h", IR_EXTERN, IR_VOID, 0);
	ir_call(b, callee, NULL, 0);
	ir_return(b, IR_NONE);
	rejects(m, "belongs to another module", "call into another module");
	ir_module_free(other);

	m = skeleton(&f, &b, IR_VOID);
	x = ir_const_int(b, IR_I32, 1);
	ir_return(b, x);
	rejects(m, "void function returns a value", "void returns a value");

	m = skeleton(&f, &b, IR_I32);
	ir_return(b, IR_NONE);
	rejects(m, "missing return value", "missing return value");

	m = skeleton(&f, &b, IR_I32);
	x = ir_const_int(b, IR_I16, 1);
	ir_return(b, x);
	rejects(m, "return value is i16, expected i32", "return type mismatch");

	m = skeleton(&f, &b, IR_VOID);
	ir_return(b, IR_NONE);
	f->linkage = IR_EXTERN;
	rejects(m, "extern function has a body", "extern with body");

	m = ir_module_new("bad");
	ir_function_new(m, "f", IR_EXPORT, IR_VOID, 0);
	rejects(m, "without blocks must be extern", "definition without body");

	m = ir_module_new("bad");
	ir_global_new(m, "x", IR_EXPORT, 4, 4, NULL);
	ir_function_new(m, "x", IR_EXTERN, IR_VOID, 0);
	rejects(m, "@x is defined more than once", "duplicate symbol");

	m = ir_module_new("bad");
	ir_global_new(m, "x", IR_EXPORT, 4, 3, NULL);
	rejects(m, "alignment 3 is not a power of two", "bad global alignment");

	m = ir_module_new("bad");
	glob = ir_global_new(m, "x", IR_EXPORT, 4, 4, NULL);
	ir_global_reloc(glob, 4, "y", 0);
	rejects(m, "relocation offset 4 is outside size 4", "global relocation bounds");

	m = ir_module_new("bad");
	glob = ir_global_new(m, "x", IR_EXPORT, 8, 8, NULL);
	ir_global_reloc(glob, 0, "y", 0);
	ir_global_reloc(glob, 0, "z", 0);
	rejects(m, "duplicate relocation at offset 0", "duplicate global relocation");

	m = ir_module_new("bad");
	glob = ir_global_new(m, "x", IR_EXTERN, 8, 8, NULL);
	ir_global_reloc(glob, 0, "y", 0);
	rejects(m, "extern global @x has an initializer", "extern global relocation");

	m = skeleton(&f, &b, IR_VOID);
	i = ir_emit(b, IR_LOAD, IR_I32);
	i->dst = ir_temp(f, IR_I32);
	i->a = 42;
	ir_return(b, IR_NONE);
	rejects(m, "address %42 is not a temporary", "temporary out of range");

	m = skeleton(&f, &b, IR_VOID);
	x = ir_const_int(b, IR_I32, 1);
	b->first->block = NULL;
	ir_return(b, IR_NONE);
	rejects(m, "not owned by this block", "instruction ownership");
}

static void
test_switch(void)
{
	static const char want[] =
		"module \"sw\"\n"
		"func export @pick(%0:i8) i32 {\n"
		"b0:\n"
		"\tswitch %0, b3 [-1: b1, 7: b2]\n"
		"b1:\n"
		"\t%1:i32 = const 10\n"
		"\tret %1\n"
		"b2:\n"
		"\t%2:i32 = const 20\n"
		"\tret %2\n"
		"b3:\n"
		"\t%3:i32 = const 0\n"
		"\tret %3\n"
		"}\n";
	IrModule *m;
	IrFunction *f;
	IrBlock *b, *x, *y, *d, *targets[2];
	uint64_t values[2];
	int v;
	char *got;

	m = ir_module_new("sw");
	f = ir_function_new(m, "pick", IR_EXPORT, IR_I32, 0);
	v = ir_param(f, IR_I8);
	b = ir_block_new(f);
	x = ir_block_new(f);
	y = ir_block_new(f);
	d = ir_block_new(f);
	values[0] = (uint64_t)-1;
	values[1] = 7;
	targets[0] = x;
	targets[1] = y;
	ir_switch(b, v, d, values, targets, 2);
	check(b->last->cases[0] == 0xff, "case values are truncated to the switch type");
	ir_return(x, ir_const_int(x, IR_I32, 10));
	ir_return(y, ir_const_int(y, IR_I32, 20));
	ir_return(d, ir_const_int(d, IR_I32, 0));
	check(verifies(m), "switch verifies");
	got = dump(m);
	check(strcmp(got, want) == 0, "switch dump is exact");
	if(strcmp(got, want) != 0)
		fprintf(stderr, "got:\n%s", got);
	free(got);
	ir_module_free(m);

	m = ir_module_new("sw");
	f = ir_function_new(m, "f", IR_EXPORT, IR_VOID, 0);
	v = ir_param(f, IR_I8);
	b = ir_block_new(f);
	d = ir_block_new(f);
	ir_return(d, IR_NONE);
	values[0] = (uint64_t)-1;
	values[1] = 0xff;
	targets[0] = targets[1] = d;
	ir_switch(b, v, d, values, targets, 2);
	rejects(m, "duplicate case value", "duplicate switch case");

	m = ir_module_new("sw");
	f = ir_function_new(m, "f", IR_EXPORT, IR_VOID, 0);
	b = ir_block_new(f);
	v = ir_const_float(b, IR_F64, 1);
	ir_switch(b, v, b, NULL, NULL, 0);
	rejects(m, "switch value is f64", "float switch");
}

/* struct P { long a; double b; } id(struct P p) { struct P q = p; return q; } */
static void
test_aggregates(void)
{
	static const char want[] =
		"module \"agg\"\n"
		"aggregate &0 size 16 align 8 { 0:i64, 8:f64 }\n"
		"func export @id(%0:ptr byval &0) &0 {\n"
		"\tslot $0 size 16 align 8\n"
		"b0:\n"
		"\t%1:ptr = address $0\n"
		"\tcopy %1, %0, &0\n"
		"\tret %1\n"
		"}\n"
		"func export @use() void {\n"
		"\tslot $0 size 16 align 8\n"
		"\tslot $1 size 16 align 8\n"
		"b0:\n"
		"\t%0:ptr = address $0\n"
		"\t%1:ptr = address $1\n"
		"\tcall @id(%0 byval &0) -> &0 into %1\n"
		"\tret\n"
		"}\n";
	static const IrField pf[] = { { 0, IR_I64 }, { 8, IR_F64 } };
	IrModule *m;
	IrAggregate *P, *Q;
	IrFunction *id, *use;
	IrBlock *b;
	IrInst *call;
	int p, q, x, y;
	char *got;

	m = ir_module_new("agg");
	P = ir_aggregate_new(m, 16, 8, pf, 2);
	id = ir_function_new(m, "id", IR_EXPORT, IR_VOID, 0);
	id->retaggr = P;
	p = ir_param_aggregate(id, P);
	b = ir_block_new(id);
	q = ir_address_slot(b, ir_slot(id, 16, 8));
	ir_copy(b, q, p, P);
	ir_return(b, q);
	use = ir_function_new(m, "use", IR_EXPORT, IR_VOID, 0);
	x = ir_slot(use, 16, 8);
	y = ir_slot(use, 16, 8);
	b = ir_block_new(use);
	x = ir_address_slot(b, x);
	y = ir_address_slot(b, y);
	ir_call(b, id, &x, 1);
	call = b->last;
	ir_call_aggregate_arg(call, 0, P);
	call->agg = P;
	call->b = y;
	ir_return(b, IR_NONE);
	check(verifies(m), "aggregates verify");
	got = dump(m);
	check(strcmp(got, want) == 0, "aggregate dump is exact");
	if(strcmp(got, want) != 0)
		fprintf(stderr, "got:\n%s", got);
	free(got);
	Q = ir_aggregate_new(m, 16, 8, NULL, 0);
	check(!ir_aggregate_equal(P, Q) && ir_aggregate_equal(P, P), "aggregate equality is structural");
	call->argaggr[0] = Q;
	rejects(m, "does not match @id's by-value parameter", "by-value argument mismatch");

	m = ir_module_new("agg");
	P = ir_aggregate_new(m, 16, 8, pf, 2);
	id = ir_function_new(m, "id", IR_EXPORT, IR_VOID, 0);
	id->retaggr = P;
	b = ir_block_new(id);
	ir_return(b, ir_const_int(b, IR_I64, 0));
	rejects(m, "returned aggregate is i64, expected ptr", "aggregate return through a value");

	m = ir_module_new("agg");
	P = ir_aggregate_new(m, 16, 8, pf, 2);
	use = ir_function_new(m, "use", IR_EXPORT, IR_VOID, 0);
	b = ir_block_new(use);
	x = ir_const_int(b, IR_I64, 0);
	ir_copy(b, x, x, P);
	ir_return(b, IR_NONE);
	rejects(m, "destination is i64, expected ptr", "copy through an integer");
}

/* Unit-wide symbol attributes and aliases: what the backends' finish gets. */
static void
test_unit(void)
{
	static const char want[] =
		"module \"unit\"\n"
		"global local defined @x size 4 align 4\n"
		"attr @f visibility hidden constructor\n"
		"attr @g destructor\n"
		"alias weak @h = @f\n"
		"alias @y = @x\n";
	IrModule *m;
	IrGlobal *g;
	IrSymbolAttr *a;
	char *got;

	m = ir_module_new("unit");
	g = ir_global_new(m, "x", IR_LOCAL, 4, 4, NULL);
	g->defined = 1;
	a = ir_symbol_attr(m, "f");
	a->hasvisibility = 1;
	a->visibility = IR_VISIBILITY_HIDDEN;
	check(ir_symbol_attr(m, "f") == a, "attributes are one record per name");
	a->constructor = 1;
	ir_symbol_attr(m, "g")->destructor = 1;
	ir_alias_new(m, "h", "f", 1);
	ir_alias_new(m, "y", "x", 0);
	check(ir_symbol_attr_find(m, "f") == a && ir_symbol_attr_find(m, "x") == NULL,
		"attribute lookup");
	check(verifies(m), "unit attributes verify");
	got = dump(m);
	check(strcmp(got, want) == 0, "unit dump is exact");
	if(strcmp(got, want) != 0)
		fprintf(stderr, "got:\n%s", got);
	free(got);
	ir_alias_new(m, "z", "z", 0);
	rejects(m, "@z is an alias of itself", "self alias");
}

/* How many instructions of kind op f has. */
static int
ops(const IrFunction *f, IrOp op)
{
	const IrBlock *b;
	const IrInst *i;
	int n;

	n = 0;
	for(b = f->blocks; b != NULL; b = b->next)
		for(i = b->first; i != NULL; i = i->next)
			n += i->op == op;
	return n;
}

static void
test_optimize(void)
{
	IrModule *m;
	IrFunction *f;
	IrBlock *b;
	IrInst *last;
	IrGlobal *g;
	int p, s, k, x, y, a;

	/* (p + 2*3) computed twice, 2*3 folded, (p + 6) * 1 and an unused / */
	m = ir_module_new("opt");
	f = ir_function_new(m, "f", IR_EXPORT, IR_I32, 0);
	p = ir_param(f, IR_I32);
	b = ir_block_new(f);
	k = ir_binary(b, IR_MUL, IR_SIGNED, ir_const_int(b, IR_I32, 2), ir_const_int(b, IR_I32, 3));
	x = ir_binary(b, IR_ADD, IR_SIGNED, p, k);
	y = ir_binary(b, IR_ADD, IR_SIGNED, ir_const_int(b, IR_I32, 6), p);
	y = ir_binary(b, IR_MUL, IR_SIGNED, y, ir_const_int(b, IR_I32, 1));
	ir_binary(b, IR_DIV, IR_SIGNED, x, p);
	ir_return(b, ir_binary(b, IR_XOR, IR_SIGNED, x, y));
	ir_optimize(f, 64);
	check(verifies(m), "optimized function verifies");
	check(ops(f, IR_MUL) == 0 && ops(f, IR_ADD) == 1, "constants fold, the sum is computed once");
	check(ops(f, IR_DIV) == 0 && ops(f, IR_CONST) == 1, "what nothing reads goes");
	last = b->last;
	check(last->op == IR_RETURN, "the terminator stays");
	ir_module_free(m);

	/* a signed shift of a constant, a trapping division */
	m = ir_module_new("opt2");
	f = ir_function_new(m, "f", IR_EXPORT, IR_I64, 0);
	b = ir_block_new(f);
	x = ir_binary(b, IR_SHR, IR_SIGNED, ir_const_int(b, IR_I64, (uint64_t)-64), ir_const_int(b, IR_I64, 3));
	y = ir_binary(b, IR_DIV, IR_SIGNED, x, ir_const_int(b, IR_I64, 0));
	ir_return(b, y);
	ir_optimize(f, 64);
	check(ops(f, IR_SHR) == 0 && b->first->imm == (uint64_t)-8, "a signed shift keeps the sign");
	check(ops(f, IR_DIV) == 1, "a division by zero is left to trap");
	ir_module_free(m);

	/* a slot of this function against memory anything may write */
	m = ir_module_new("opt3");
	g = ir_global_new(m, "g", IR_EXPORT, 4, 4, NULL);
	f = ir_function_new(m, "f", IR_EXPORT, IR_I32, 0);
	p = ir_param(f, IR_I32);
	s = ir_slot(f, 4, 4);
	b = ir_block_new(f);
	ir_store(b, p, ir_address_slot(b, s));
	x = ir_load(b, IR_I32, ir_address_slot(b, s));
	a = ir_address_global(b, g);
	y = ir_binary(b, IR_ADD, IR_SIGNED, ir_load(b, IR_I32, a), ir_load(b, IR_I32, a));
	ir_return(b, ir_binary(b, IR_ADD, IR_SIGNED, x, y));
	ir_optimize(f, 64);
	check(verifies(m), "optimized memory accesses verify");
	check(ops(f, IR_STORE) == 0, "a private slot is its value");
	check(ops(f, IR_LOAD) == 2, "loads of a global stay: it may be volatile");
	ir_module_free(m);
}

static const IrFunction *callee;

static const IrFunction *
bodyof(const char *name)
{
	return strcmp(name, callee->name) == 0 ? callee : NULL;
}

static void
test_inline(void)
{
	IrModule *lib, *m;
	IrFunction *f, *g;
	IrBlock *b, *yes, *no;
	int x, y, args[2], k;

	/* int max(int, int), of two results, called twice in one block */
	lib = ir_module_new("lib");
	callee = g = ir_function_new(lib, "max", IR_LOCAL, IR_I32, 0);
	x = ir_param(g, IR_I32);
	y = ir_param(g, IR_I32);
	b = ir_block_new(g);
	yes = ir_block_new(g);
	no = ir_block_new(g);
	ir_branch(b, ir_cmp(b, IR_GT, IR_SIGNED, IR_I32, x, y), yes, no);
	ir_return(yes, x);
	ir_return(no, y);
	m = ir_module_new("main");
	f = ir_function_new(m, "f", IR_EXPORT, IR_I32, 0);
	args[0] = ir_param(f, IR_I32);
	args[1] = ir_param(f, IR_I32);
	b = ir_block_new(f);
	g = ir_function_new(m, "max", IR_EXTERN, IR_I32, 0);
	args[0] = ir_call(b, g, args, 2);
	args[0] = ir_call(b, g, args, 2);
	ir_return(b, args[0]);
	ir_inline(f, bodyof);
	check(verifies(m), "a function with inlined calls verifies");
	check(ops(f, IR_CALL) == 0 && ops(f, IR_CMP) == 2, "both calls became the body");
	check(f->nblocks == 7 && ops(f, IR_RETURN) == 1, "the body's returns became jumps");
	k = 0;
	for(b = f->blocks; b != NULL; b = b->next)
		check(b->id == k++, "blocks are numbered in order");
	ir_module_free(m);

	/* the wrong number of arguments: the call stays */
	m = ir_module_new("main2");
	f = ir_function_new(m, "f", IR_EXPORT, IR_I32, 0);
	args[0] = ir_param(f, IR_I32);
	b = ir_block_new(f);
	ir_return(b, ir_call(b, ir_function_new(m, "max", IR_EXTERN, IR_I32, 0), args, 1));
	ir_inline(f, bodyof);
	check(ops(f, IR_CALL) == 1, "a call that does not match is not inlined");
	ir_module_free(m);
	ir_module_free(lib);
}

int
main(void)
{
	test_max();
	test_subset();
	test_constants();
	test_lookup_and_clear();
	test_switch();
	test_aggregates();
	test_rejections();
	test_unit();
	test_optimize();
	test_inline();
	printf("test_ir: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
