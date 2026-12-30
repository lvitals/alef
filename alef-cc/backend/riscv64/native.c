#include <u.h>
#include <libc.h>
#include <bio.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "../backend.h"
#include "../../middle/ir.h"
#include "../../../isa/isa_target.h"

/* Unit being compiled: set by every dispatcher entry point. */
static const Target *curtarget;
static const CodegenOptions *curopts;
static const TargetArch *curisaarch;
static const IsaTarget *curisa;

/*
 * RV64I backend: Alef IR -> assembly text for alef-as.  Every IR
 * temporary lives in an eight-byte cell of the frame; `a0`/`a1` are the
 * instruction scratch registers (and the first argument/result registers
 * of the RISC-V psABI, isa/tables/riscv64.tab's `.ABI CALL_INT`/
 * `RET_INT`), `s0` the frame pointer and `sp` free for pushes.  Floating
 * point goes through the soft-float runtime.  Global, string and static
 * addresses are `lui`+`addi` (RelRiscvHi20/Lo12I), or `auipc`+`addi` for
 * position-independent code.  Hosted `main` ends with the Linux exit
 * system call (`a7=93`, `ecall`); bare `main` halts.
 *
 * `alef-as`'s own operand syntax for `ld`/`sd` matters here and is
 * easy to get backwards: `isa/tables/riscv64.tab`'s own ARGS is a
 * plain comma list (`ld rd,rs1,imm12` / `sd rs1,rs2,imm12`), NOT real
 * RISC-V assembler's conventional `ld rd,imm(rs1)` paren syntax - so
 * `ld a0,s0,16` loads a0 from [s0+16], and `sd s0,a0,16` (base FIRST,
 * value SECOND - `sd`'s own ARGS names its first operand `rs1`, the
 * base) stores a0 to [s0+16].
 */

static char *textbuf;
static long textlen, textcap;
static char *databuf;
static long datalen, datacap;
static long nextlabel;
static int hasmain;
static char *argregs[8] = { "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7" };

static void emit(char *fmt, ...);
static void emitdata(char *fmt, ...);
static long newlabel(void) { return nextlabel++; }
static void label(long n) { emit("__rv_L%ld:\n", n); }
static void jump(char *op, long n) { emit("\t%s __rv_L%ld\n", op, n); }
static void push(char *reg) { emit("\taddi sp,sp,-8\n\tsd sp,%s,0\n", reg); }
static void pop(char *reg) { emit("\tld %s,sp,0\n\taddi sp,sp,8\n", reg); }

/*
 * Address of a named symbol into `rd`: absolute via lui+addi, or - for
 * position-independent code (-fPIC/-fPIE) - PC-relative via auipc+addi.
 * alef-as turns the bare label immediates into RelRiscvHi20/Lo12I or
 * RelRiscvPcrelHi20/Lo12I; alef-ld patches the split
 * (objfmt/riscv_reloc.h). RV64I has no single address load - these pairs
 * ARE the idiom.
 */
static void
loadaddr(char *rd, char *name)
{
	/* bare metal: RAM may sit above 2 GiB, which lui, sign-extended,
	 * cannot name */
	emit(curopts->pic || curtarget->caps.freestanding ? "\tauipc %s,%s\n" : "\tlui %s,%s\n", rd, name);
	emit("\taddi %s,%s,%s\n", rd, rd, name);
}

/*
 * A static position-independent executable has no loader to apply its
 * R_X86_64_RELATIVE-style table (__alef_rela_start..end, one Elf64_Rela
 * per pointer in data), and main is the entry: it does so first, with
 * the load bias read off __alef_rela_base (a word holding its own link-
 * time address). Every other link leaves the range empty. Scratch
 * registers only, before main's own frame exists.
 */
static void
selfrelocate(void)
{
	long loop, done;

	loop = newlabel();
	done = newlabel();
	loadaddr("t0", "__alef_rela_start");
	loadaddr("t1", "__alef_rela_end");
	emit("\tbeq t0,t1,__rv_L%ld\n", done);
	loadaddr("t2", "__alef_rela_base");
	emit("\tld t3,t2,0\n\tsub t2,t2,t3\n");
	label(loop);
	emit("\tld t3,t0,0\n\tadd t3,t3,t2\n");
	emit("\tld t4,t0,16\n\tadd t4,t4,t2\n");
	emit("\tsd t3,t4,0\n\taddi t0,t0,24\n");
	emit("\tbltu t0,t1,__rv_L%ld\n", loop);
	label(done);
}

static void loadconstinto(char *reg, vlong v);

/* An instruction's displacement is 12 bits, signed; a frame larger than
 * 2 KiB has offsets beyond it, which go through t6 (used for nothing
 * else). */
static int
near12(long v)
{
	return v >= -2048 && v <= 2047;
}

/* rd = rs + v */
static void
addimm(char *rd, char *rs, long v)
{
	if(near12(v)) {
		emit("\taddi %s,%s,%ld\n", rd, rs, v);
		return;
	}
	loadconstinto("t6", v);
	emit("\tadd %s,%s,t6\n", rd, rs);
}

/* the base and displacement to write for [base+*off] */
static char*
nearbase(char *base, long *off)
{
	if(near12(*off))
		return base;
	loadconstinto("t6", *off);
	emit("\tadd t6,t6,%s\n", base);
	*off = 0;
	return "t6";
}

/* the doubleword reg to [base+off] */
static void
storereg(char *base, char *reg, long off)
{
	base = nearbase(base, &off);
	emit("\tsd %s,%s,%ld\n", base, reg, off);
}

/* Width-correct load from [basereg+off] into a0. */
static void
loadmem(char *basereg, long off, int size, int isunsigned)
{
	basereg = nearbase(basereg, &off);
	switch(size) {
	case 1:
		emit(isunsigned ? "\tlbu a0,%s,%ld\n" : "\tlb a0,%s,%ld\n", basereg, off);
		break;
	case 2:
		emit(isunsigned ? "\tlhu a0,%s,%ld\n" : "\tlh a0,%s,%ld\n", basereg, off);
		break;
	case 4:
		emit(isunsigned ? "\tlwu a0,%s,%ld\n" : "\tlw a0,%s,%ld\n", basereg, off);
		break;
	default:
		emit("\tld a0,%s,%ld\n", basereg, off);
		break;
	}
}

/* Width-correct store of a0 into [basereg+off]. */
static void
storemem(char *basereg, long off, int size)
{
	basereg = nearbase(basereg, &off);
	switch(size) {
	case 1:
		emit("\tsb %s,a0,%ld\n", basereg, off);
		break;
	case 2:
		emit("\tsh %s,a0,%ld\n", basereg, off);
		break;
	case 4:
		emit("\tsw %s,a0,%ld\n", basereg, off);
		break;
	default:
		emit("\tsd %s,a0,%ld\n", basereg, off);
		break;
	}
}

/*
 * Same encoding as loadconst()'s own first two cases (12-bit addi,
 * 32-bit lui+addi), parameterized on the destination register instead
 * of hardcoded to a0 - binaryregs()'s own constant-right fast path
 * below is the only caller, and only for values that fit here (it
 * falls back to loadconst()+push()/pop() for anything wider, rather
 * than duplicating loadconst()'s own 64-bit build-high/shift/OR
 * sequence, which already uses a0/the stack as its OWN scratch and so
 * can't safely target an arbitrary register this way).
 */
static void
loadconstinto(char *reg, vlong v)
{
	long hi, lo;

	if(v >= -2048 && v <= 2047) {
		emit("\taddi %s,zero,%ld\n", reg, (long)v);
		return;
	}
	hi = (long)((v + 0x800) >> 12);
	lo = (long)(v - ((vlong)hi << 12));
	emit("\tlui %s,%ld\n", reg, hi & 0xfffffL);
	if(lo != 0)
		emit("\taddi %s,%s,%ld\n", reg, reg, lo);
}

/* Bare metal: the image entry is `main`, so the initial stack pointer
 * (-mstack=ADDR) is set at its top.  RAM often sits above 2 GiB
 * (0x80000000 on QEMU virt), where a sign-extending lui+addi would give
 * a wrong address, so a wide value is built from two 32-bit halves. */
static void
setstackpointer(vlong v)
{
	long lo12, hi20;
	vlong rest;

	if(v == (vlong)(int)v) {
		loadconstinto("sp", v);
		return;
	}
	lo12 = (long)(v & 0xfff);
	if(lo12 >= 0x800)
		lo12 -= 0x1000;
	rest = v - lo12;
	hi20 = (long)((rest >> 12) & 0xfffff);
	loadconstinto("sp", (vlong)(rest >> 32));
	emit("\tslli sp,sp,32\n");
	emit("\tlui t0,%ld\n\tslli t0,t0,32\n\tsrli t0,t0,32\n", hi20);
	emit("\tor sp,sp,t0\n");
	if(lo12 != 0)
		emit("\taddi sp,sp,%ld\n", lo12);
}

/* No OS to exit to: park the hart. */
static void
emithalt(void)
{
	long l = newlabel();

	label(l);
	emit("\tjal zero,__rv_L%ld\n", l);
}

/*
 * Materialize a (possibly wide) integer constant into a0.
 * 12-bit: plain addi. 32-bit signed: lui+addi with +0x800 rounding.
 * Wider: build high 32, slli 32, OR in low 32 (via t0).
 */
static void
loadconst(vlong v)
{
	long hi, lo;
	vlong high;

	if(v >= -2048 && v <= 2047) {
		emit("\taddi a0,zero,%ld\n", (long)v);
		return;
	}
	/* Fits in signed 32-bit: one lui+addi pair (signed +0x800 split). */
	if(v == (vlong)(int)v) {
		hi = (long)((v + 0x800) >> 12);
		lo = (long)(v - ((vlong)hi << 12));
		emit("\tlui a0,%ld\n", hi & 0xfffffL);
		if(lo != 0)
			emit("\taddi a0,a0,%ld\n", lo);
		return;
	}
	/*
	 * Full 64-bit: high half << 32 | low half.
	 * Treat bits as unsigned so sign-bit constants (e.g. IEEE
	 * masks) don't arithmetic-shift into a recursive mess, and
	 * zero-extend the low half: `(vlong)(int)low` would turn
	 * 0xFFFFFFFF into -1 and `addi a0,zero,-1` then ORs all ones.
	 */
	{
		uvlong u;
		ulong low32;

		u = (uvlong)v;
		low32 = (ulong)(u & 0xffffffffULL);
		high = (vlong)(u >> 32);
		loadconst(high);
		emit("\tslli a0,a0,32\n");
		push("a0");
		if(low32 <= 0x7fffffffUL) {
			loadconst((vlong)low32);
		}else{
			/* Signed 32-bit materialize, then zero-extend. */
			loadconst((vlong)(int)low32);
			emit("\tslli a0,a0,32\n");
			emit("\tsrli a0,a0,32\n");
		}
		pop("t0");
		emit("\tor a0,t0,a0\n");
	}
}

/* append to *buf, growing it: a unit's text has no fixed limit */
static void
append(char **buf, long *len, long *cap, char *fmt, va_list ap)
{
	va_list again;
	long n;

	va_copy(again, ap);
	n = vsnprintf(*buf != nil ? *buf + *len : nil, *cap - *len, fmt, ap);
	if(n >= 0 && *len + n >= *cap) {
		*cap = (*len + n + 1) * 2;
		*buf = realloc(*buf, *cap);
		if(*buf == nil)
			fatal("RV64 backend: out of memory");
		n = vsnprintf(*buf + *len, *cap - *len, fmt, again);
	}
	va_end(again);
	if(n < 0)
		fatal("RV64 backend: cannot format assembly");
	*len += n;
}

static void
emit(char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	append(&textbuf, &textlen, &textcap, fmt, ap);
	va_end(ap);
}

static void
emitdata(char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	append(&databuf, &datalen, &datacap, fmt, ap);
	va_end(ap);
}

/* Every entry point first: the unit's target and options. */
static void
setunit(const CompilationContext *c)
{
	curtarget = c->target;
	curopts = &c->codegen;
}

/* The unit's symbol attributes and aliases have no RV64 output form yet. */
static void
riscv64_print(const CompilationContext *c, const IrModule *unit, char *path)
{
	FILE *f;

	USED(unit);
	setunit(c);
	f = fopen(path, "w");
	if(f == nil) fatal("RV64 backend: cannot create '%s'", path);
	/*
	 * No leading `jal zero,main` - that is a CP/M/.com need (Z80's
	 * own z80_print(): a raw binary has no ELF e_entry, so execution
	 * starts at the first byte). Linux RV64 ELF sets e_entry from the
	 * `main` symbol via alef-ld; a leading jump in EVERY translation
	 * unit also makes library objects (musl's strlen.c, no `main`)
	 * fail assemble with "undefined/external ... main" - real
	 * evidence compiling libc/src/string/strlen.c for ARCH=riscv64.
	 */
	fputs(".text\n", f);
	/* Bare metal raw image: execution starts at the first byte, so the
	 * object that defines main begins with a jump to it. */
	if(curtarget->caps.freestanding && hasmain)
		fputs("\tjal zero,main\n", f);
	if(textlen > 0)
		fwrite(textbuf, 1, textlen, f);
	if(datalen > 0)
		fwrite(databuf, 1, datalen, f);
	if(fclose(f) != 0) fatal("RV64 backend: error writing '%s'", path);
	target_asm_name_cache_clear(curisa);
	curisa = nil;
	curisaarch = nil;
}

/* Alef IR -> RV64I.  Values live in eight-byte frame cells; a0/a1 are
 * instruction scratch and the ABI argument/result registers. */
typedef struct RvSel RvSel;
struct RvSel {
	const IrFunction *f;
	long *toff, *soff, *blabel;
	long framesize, epilogue, regsave, overflow;
	int ismain;
	/* temporary -> its one defining CONST or slot ADDRESS: no cell, the
	 * value is recomputed where it is used (rvrematfind()) */
	const IrInst **remat;
};

static int
rvsize(IrType t)
{
	switch(t) {
	case IR_I8: return 1;
	case IR_I16: return 2;
	case IR_I32: case IR_F32: return 4;
	case IR_I64: case IR_F64: case IR_PTR: return 8;
	default: return 0;
	}
}

/*
 * Rematerialization, as in the AMD64 selector: a temporary assigned once,
 * by an integer CONST that `lui`+`addi` reach (wider ones need t0, which
 * callers of rvld() may hold) or by the ADDRESS of a slot of this frame,
 * has no cell; rvld() recomputes it and LOAD/STORE through such an address
 * use the slot directly.
 */
static int
rvrematerial(const IrInst *i)
{
	if(i->op == IR_CONST)
		return (ir_type_is_int(i->type) || i->type == IR_PTR) &&
			(vlong)i->imm == (vlong)(int)i->imm;
	return i->op == IR_ADDRESS && i->slot != IR_NONE && i->slotowner == nil;
}

static void
rvrematfind(RvSel *s)
{
	const IrFunction *f;
	const IrBlock *b;
	const IrInst *i;
	int *ndef, k;

	f = s->f;
	s->remat = calloc(f->ntemps + 1, sizeof s->remat[0]);
	ndef = calloc(f->ntemps + 1, sizeof ndef[0]);
	if(s->remat == nil || ndef == nil)
		fatal("RV64 backend: out of memory");
	for(k = 0; k < f->nparams; k++)
		ndef[f->params[k]]++;
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->dst >= 0)
				ndef[i->dst]++;
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->dst >= 0 && ndef[i->dst] == 1 && rvrematerial(i))
				s->remat[i->dst] = i;
	free(ndef);
}

/* The frame offset of the slot a rematerialized ADDRESS t names, or 0. */
static int
rvslotaddr(RvSel *s, int t, long *off)
{
	const IrInst *d;

	d = s->remat[t];
	if(d == nil || d->op != IR_ADDRESS)
		return 0;
	*off = s->soff[d->slot];
	return 1;
}

static void
rvld(RvSel *s, int t)
{
	const IrInst *d;

	if((d = s->remat[t]) != nil) {
		if(d->op == IR_CONST)
			loadconst((vlong)d->imm);
		else
			addimm("a0", "s0", s->soff[d->slot]);
		return;
	}
	loadmem("s0", s->toff[t], rvsize(s->f->temps[t]), 1);
}

static void
rvst(RvSel *s, int t)
{
	if(s->remat[t] != nil)
		fatal("RV64 backend: store into rematerialized %%%d", t);
	storemem("s0", s->toff[t], rvsize(s->f->temps[t]));
}

static void
rvext(IrType t, IrSign sign)
{
	int sh;

	if(t == IR_PTR || ir_type_is_float(t) || rvsize(t) == 8)
		return;
	sh = 64 - 8 * rvsize(t);
	emit("\tslli a0,a0,%d\n", sh);
	emit(sign == IR_SIGNED ? "\tsrai a0,a0,%d\n" : "\tsrli a0,a0,%d\n", sh);
}

/* an argument or result as the psABI passes it: a narrower integer
 * extended by its own sign to 32 bits, then by bit 31 to 64 */
static void
rvabiext(IrType t, IrSign sign)
{
	rvext(t, rvsize(t) == 4 ? IR_SIGNED : sign);
}

static char*
rvirname(const char *name)
{
	char *mapped;

	if(curisa == nil || curisaarch != curtarget->arch) {
		curisa = target_load(curtarget->arch->name);
		curisaarch = curtarget->arch;
	}
	mapped = target_asm_name_cached(curisa, name);
	if(mapped == nil)
		fatal("RV64 backend: cannot map assembler symbol '%s'", name);
	return mapped;
}

static char*
rvfuncname(const IrFunction *f)
{
	return rvirname(f->name);
}

static char*
rvglobalname(const IrGlobal *g)
{
	return rvirname(g->name);
}

static void
riscv64_irglobal(const CompilationContext *c, const IrGlobal *g)
{
	IrGlobal ref;
	const IrReloc *r;
	char *name;
	unsigned long p;
	int k;

	setunit(c);
	if(g == nil || !g->defined)
		return;
	name = rvglobalname(g);
	emitdata(".data\n");
	if(g->linkage != IR_LOCAL)
		emitdata(".globl %s\n", name);
	emitdata("%s:\n", name);
	for(p = 0; p < g->size; ) {
		r = nil;
		for(k = 0; k < g->nrelocs; k++)
			if(g->relocs[k].offset == p) {
				r = &g->relocs[k];
				break;
			}
		if(r != nil) {
			memset(&ref, 0, sizeof ref);
			ref.name = r->target;
			emitdata("\t.quad %s", rvglobalname(&ref));
			if(r->addend != 0)
				emitdata("%+ld", r->addend);
			emitdata("\n");
			p += 8;
		} else {
			emitdata("\t.byte %u\n", g->init != nil ? g->init[p] : 0);
			p++;
		}
	}
}

/* the last function selected that owns a frame, and its slots' offsets:
 * where its `par` arms, selected right after it, find their locals */
static const IrFunction *rvowner;
static long *rvownersoff;

static void
rvaddr(RvSel *s, const IrInst *i)
{
	if(i->slotowner != nil) {
		/* a `par` arm's local: the owner's slot in its frame (a) */
		if(i->slotowner != rvowner || rvownersoff == nil)
			fatal("RV64 backend: par arm selected away from its function");
		rvld(s, i->a);
		loadconstinto("t0", rvownersoff[i->slot]);
		emit("\tadd a0,a0,t0\n");
	} else if(i->slot != IR_NONE)
		addimm("a0", "s0", s->soff[i->slot]);
	else
		loadaddr("a0", i->callee != nil ? rvfuncname(i->callee) : rvglobalname(i->global));
	rvst(s, i->dst);
}

static void
rvcopyregs(long n)
{
	long l, done;

	if(n >= 8) {
		loadconstinto("t0", n / 8);
		l = newlabel(); done = newlabel(); label(l);
		emit("\tbeq t0,zero,__rv_L%ld\n\tld t1,a1,0\n\tsd a0,t1,0\n", done);
		emit("\taddi a0,a0,8\n\taddi a1,a1,8\n\taddi t0,t0,-1\n");
		jump("jal zero,", l); label(done); n %= 8;
	}
	while(n-- > 0) {
		emit("\tlbu t1,a1,0\n\tsb a0,t1,0\n\taddi a0,a0,1\n\taddi a1,a1,1\n");
	}
}

static void
rvbinary(RvSel *s, const IrInst *i)
{
	char *op;

	/* a narrow value's upper bits are not its own (an argument comes
	 * sign-extended, a sum may carry out): the operations that read
	 * them extend it by the operation's sign first */
	rvld(s, i->b);
	if(!ir_type_is_float(i->type) && (i->op == IR_DIV || i->op == IR_MOD))
		rvext(s->f->temps[i->b], i->sign);
	emit("\taddi a1,a0,0\n");
	rvld(s, i->a);
	if(!ir_type_is_float(i->type) && (i->op == IR_DIV || i->op == IR_MOD || i->op == IR_SHR))
		rvext(s->f->temps[i->a], i->sign);
	if(ir_type_is_float(i->type)) {
		switch(i->op) {
		case IR_ADD: op = "__rv_dadd"; break;
		case IR_SUB: op = "__rv_dsub"; break;
		case IR_MUL: op = "__rv_dmul"; break;
		case IR_DIV: op = "__rv_ddiv"; break;
		default: fatal("RV64 backend: invalid floating binary IR"); return;
		}
		emit("\tjal ra,%s\n", op);
	} else switch(i->op) {
	case IR_ADD: emit("\tadd a0,a0,a1\n"); break;
	case IR_SUB: emit("\tsub a0,a0,a1\n"); break;
	case IR_MUL: emit("\tmul a0,a0,a1\n"); break;
	case IR_DIV: emit(i->sign == IR_SIGNED ? "\tdiv a0,a0,a1\n" : "\tdivu a0,a0,a1\n"); break;
	case IR_MOD: emit(i->sign == IR_SIGNED ? "\trem a0,a0,a1\n" : "\tremu a0,a0,a1\n"); break;
	case IR_AND: emit("\tand a0,a0,a1\n"); break;
	case IR_OR: emit("\tor a0,a0,a1\n"); break;
	case IR_XOR: emit("\txor a0,a0,a1\n"); break;
	case IR_SHL: emit("\tsll a0,a0,a1\n"); break;
	case IR_SHR: emit(i->sign == IR_SIGNED ? "\tsra a0,a0,a1\n" : "\tsrl a0,a0,a1\n"); break;
	default: fatal("RV64 backend: invalid binary IR");
	}
	rvst(s, i->dst);
}

static void
rvcmp(RvSel *s, const IrInst *i)
{
	long yes, done, unordered;
	char *br;
	int fcmp;

	rvld(s, i->b);
	if(!ir_type_is_float(s->f->temps[i->b]))
		rvext(s->f->temps[i->b], i->sign);
	emit("\taddi a1,a0,0\n"); rvld(s, i->a);
	if(!ir_type_is_float(s->f->temps[i->a]))
		rvext(s->f->temps[i->a], i->sign);
	fcmp = ir_type_is_float(s->f->temps[i->a]);
	if(fcmp) {
		emit("\tjal ra,__rv_dcmp\n");
		loadconstinto("a1", 0);
	}
	switch(i->pred) {
	case IR_EQ: br = "beq"; break;
	case IR_NE: br = "bne"; break;
	case IR_LT: br = i->sign == IR_SIGNED ? "blt" : "bltu"; break;
	case IR_LE: br = i->sign == IR_SIGNED ? "bge" : "bgeu"; { char *x; x="a0"; USED(x); } break;
	case IR_GT: br = i->sign == IR_SIGNED ? "blt" : "bltu"; break;
	default: br = i->sign == IR_SIGNED ? "bge" : "bgeu"; break;
	}
	yes = newlabel(); done = newlabel(); unordered = newlabel();
	if(fcmp && i->pred != IR_EQ && i->pred != IR_NE) {
		loadconstinto("t0", 2);
		emit("\tbeq a0,t0,__rv_L%ld\n", unordered);
	}
	if(i->pred == IR_LE || i->pred == IR_GT)
		emit("\t%s a1,a0,__rv_L%ld\n", br, yes);
	else
		emit("\t%s a0,a1,__rv_L%ld\n", br, yes);
	loadconstinto("a0", 0); jump("jal zero,", done); label(yes);
	loadconstinto("a0", 1); jump("jal zero,", done);
	label(unordered); loadconstinto("a0", 0);
	label(done); rvst(s, i->dst);
}

static void
rvcast(RvSel *s, const IrInst *i)
{
	IrType from = s->f->temps[i->a];

	rvld(s, i->a);
	if(ir_type_is_float(from) && !ir_type_is_float(i->type))
		emit("\tjal ra,__rv_d2i\n");
	else if(!ir_type_is_float(from) && ir_type_is_float(i->type)) {
		rvext(from, i->sign); emit("\tjal ra,__rv_i2d\n");
	} else if(!ir_type_is_float(from))
		rvext(from, i->sign);
	rvst(s, i->dst);
}

static void
rvcall(RvSel *s, const IrInst *i)
{
	long bytes;
	int k;

	/* The hosted RV64 test/runtime contract has no libc startup: exit is
	 * the Linux syscall, as it was in the AST selector. */
	if(!curtarget->caps.freestanding && i->callee != nil &&
	   strcmp(i->callee->name, "exit") == 0) {
		if(i->nargs > 0)
			rvld(s, i->args[0]);
		emit("\taddi a7,zero,93\n\tecall\n");
		return;
	}
	bytes = i->nargs > 8 ? (long)(i->nargs - 8) * 8 : 0;
	bytes = (bytes + 15) & ~15L;
	if(bytes) addimm("sp", "sp", -bytes);
	for(k = i->nargs - 1; k >= 8; k--) {
		rvld(s, i->args[k]);
		rvabiext(s->f->temps[i->args[k]], (i->argsigned & ((uint64_t)1 << k)) ? IR_SIGNED : IR_UNSIGNED);
		storereg("sp", "a0", (k - 8) * 8);
	}
	if(i->callee == nil) { rvld(s, i->a); emit("\taddi t2,a0,0\n"); }
	for(k = (i->nargs < 8 ? i->nargs : 8) - 1; k >= 0; k--) {
		rvld(s, i->args[k]);
		rvabiext(s->f->temps[i->args[k]], (i->argsigned & ((uint64_t)1 << k)) ? IR_SIGNED : IR_UNSIGNED);
		emit("\taddi %s,a0,0\n", argregs[k]);
	}
	if(i->callee != nil)
		emit("\tjal ra,%s\n", rvfuncname(i->callee));
	else
		emit("\tjalr ra,t2,0\n");
	if(bytes) addimm("sp", "sp", bytes);
	if(i->dst != IR_NONE) rvst(s, i->dst);
}

static void
rvvaarg(RvSel *s, const IrInst *i)
{
	long over = newlabel(), done = newlabel();
	int width = i->agg != nil ? (int)i->agg->size : rvsize(i->type);

	rvld(s, i->a); emit("\taddi t2,a0,0\n\tlwu t0,t2,0\n\taddi t1,zero,64\n");
	emit("\tbgeu t0,t1,__rv_L%ld\n\tld t1,t2,16\n\tadd t1,t1,t0\n", over);
	if(i->agg != nil) {
		rvld(s, i->b); emit("\taddi a1,t1,0\n"); rvcopyregs(width);
	} else loadmem("t1", 0, width, i->sign == IR_UNSIGNED);
	emit("\taddi t0,t0,8\n\tsw t2,t0,0\n"); jump("jal zero,", done);
	label(over); emit("\tld t1,t2,8\n");
	if(i->agg != nil) {
		rvld(s, i->b); emit("\taddi a1,t1,0\n"); rvcopyregs(width);
	} else loadmem("t1", 0, width, i->sign == IR_UNSIGNED);
	emit("\taddi t1,t1,8\n\tsd t2,t1,8\n"); label(done);
	if(i->agg == nil) rvst(s, i->dst);
}

static int
riscv64_irsupports(const CompilationContext *c, const IrFunction *f)
{
	const IrBlock *b; const IrInst *i; int k;
	setunit(c);
	if(f->blocks == nil || f->retaggr != nil)
		return 0;
	for(k=0; k<f->ntemps; k++)
		if(f->temps[k] == IR_FX || (f->temps[k] != IR_VOID && rvsize(f->temps[k]) == 0)) return 0;
	for(k=0; k<f->nparams; k++) if(f->paramaggr != nil && f->paramaggr[k] != nil) return 0;
	for(b=f->blocks; b!=nil; b=b->next) for(i=b->first; i!=nil; i=i->next) {
		if(i->op == IR_ASM || (i->op == IR_ADDRESS && i->global != nil && i->global->tls)) return 0;
		if(i->op == IR_CALL && (i->agg != nil || i->tail)) return 0;
		for(k=0; i->op == IR_CALL && k<i->nargs; k++) if(i->argaggr != nil && i->argaggr[k] != nil) return 0;
	}
	return 1;
}

static void
riscv64_irfunc(const CompilationContext *c, const IrFunction *f)
{
	RvSel s; const IrBlock *b; const IrInst *i; long off, locals; int k;
	char *name;

	setunit(c); memset(&s,0,sizeof s); s.f=f; s.ismain=!strcmp(f->name,"main");
	s.toff=malloc(sizeof(long)*(f->ntemps+1)); s.soff=malloc(sizeof(long)*(f->nslots+1));
	s.blabel=malloc(sizeof(long)*(f->nblocks+1));
	if(s.toff==nil||s.soff==nil||s.blabel==nil) fatal("RV64 backend: out of memory");
	off=16;
	if(f->variadic) { s.regsave=off; off+=64; }
	rvrematfind(&s);
	for(k=0;k<f->ntemps;k++) { s.toff[k]=off; if(s.remat[k]==nil) off+=8; }
	for(k=0;k<f->nslots;k++) { off=(off+f->slots[k].align-1)&~((long)f->slots[k].align-1); s.soff[k]=off; off+=f->slots[k].size ? f->slots[k].size : 1; }
	s.framesize=(off+15)&~15L; s.overflow=s.framesize + (f->nparams>8 ? (f->nparams-8)*8 : 0);
	locals=s.framesize; USED(locals);
	for(b=f->blocks;b!=nil;b=b->next)
		s.blabel[b->id]=newlabel();
	s.epilogue=newlabel();
	name=rvfuncname(f); if(s.ismain) hasmain=1;
	emit(".text\n"); if(f->linkage!=IR_LOCAL) emit(".globl %s\n",name); emit("%s:\n",name);
	if(curtarget->caps.freestanding && curopts->stackset && s.ismain) setstackpointer((vlong)curopts->stacktop);
	if(!curtarget->caps.freestanding && curopts->pie && s.ismain) selfrelocate();
	addimm("sp","sp",-s.framesize); emit("\tsd sp,ra,0\n\tsd sp,s0,8\n\taddi s0,sp,0\n");
	if(f->variadic) for(k=0;k<8;k++) storereg("s0",argregs[k],s.regsave+8*k);
	for(k=0;k<f->nparams;k++) {
		if(k<8) storereg("s0",argregs[k],s.toff[f->params[k]]);
		else { loadmem("s0",s.framesize+8*(k-8),8,1); rvst(&s,f->params[k]); }
	}
	for(b=f->blocks;b!=nil;b=b->next) { label(s.blabel[b->id]); for(i=b->first;i!=nil;i=i->next) if(i->dst<0 || s.remat[i->dst]!=i) switch(i->op) {
	case IR_CONST:
		if(ir_type_is_float(i->type)){ union { double d; uvlong u; } u; u.d=i->fimm; loadconst((vlong)u.u); } else loadconst((vlong)i->imm); rvst(&s,i->dst); break;
	case IR_ADDRESS: rvaddr(&s,i); break;
	case IR_FRAME: emit("\taddi a0,s0,0\n"); rvst(&s,i->dst); break;	/* `par`: the frame its arms share */
	case IR_LOAD:
		if(rvslotaddr(&s,i->a,&off)) loadmem("s0",off,rvsize(i->type),i->sign==IR_UNSIGNED);
		else { rvld(&s,i->a); loadmem("a0",0,rvsize(i->type),i->sign==IR_UNSIGNED); }
		rvst(&s,i->dst); break;
	case IR_STORE:
		if(rvslotaddr(&s,i->a,&off)) { rvld(&s,i->b); storemem("s0",off,rvsize(i->type)); }
		else { rvld(&s,i->a); emit("\taddi a1,a0,0\n"); rvld(&s,i->b); storemem("a1",0,rvsize(i->type)); }
		break;
	case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV: case IR_MOD: case IR_AND: case IR_OR: case IR_XOR: case IR_SHL: case IR_SHR: rvbinary(&s,i); break;
	case IR_CMP: rvcmp(&s,i); break;
	case IR_CAST: rvcast(&s,i); break;
	case IR_NEG: rvld(&s,i->a); if(ir_type_is_float(i->type)) emit("\tjal ra,__rv_dneg\n"); else emit("\tsub a0,zero,a0\n"); rvst(&s,i->dst); break;
	case IR_BRANCH: rvld(&s,i->a); emit("\tbne a0,zero,__rv_L%ld\n",s.blabel[i->target[0]->id]); if(b->next!=i->target[1]) jump("jal zero,",s.blabel[i->target[1]->id]); break;
	case IR_JUMP: if(b->next!=i->target[0]) jump("jal zero,",s.blabel[i->target[0]->id]); break;
	case IR_SWITCH:
		rvld(&s,i->a);
		/* Keep conditional branches local: a large switch can put its
		 * case blocks outside RV64's branch displacement. */
		for(k=0;k<i->ncases;k++) {
			long no = newlabel();
			loadconstinto("a1",(vlong)i->cases[k]);
			emit("\tbne a0,a1,__rv_L%ld\n", no);
			jump("jal zero,",s.blabel[i->casetargets[k]->id]);
			label(no);
		}
		jump("jal zero,",s.blabel[i->target[0]->id]);
		break;
	case IR_CALL: rvcall(&s,i); break;
	case IR_RETURN: if(i->a!=IR_NONE){rvld(&s,i->a);rvabiext(f->ret,f->retsign);} else if(s.ismain) loadconstinto("a0",0); jump("jal zero,",s.epilogue); break;
	case IR_COPY: rvld(&s,i->a); emit("\taddi t2,a0,0\n"); rvld(&s,i->b); emit("\taddi a1,a0,0\n\taddi a0,t2,0\n"); rvcopyregs(i->agg->size); break;
	case IR_VASTART: rvld(&s,i->a); loadconstinto("t0",f->nparams<8?f->nparams*8:64); emit("\tsw a0,t0,0\n\taddi t0,zero,64\n\tsw a0,t0,4\n"); addimm("t0","s0",s.framesize); emit("\tsd a0,t0,8\n"); addimm("t0","s0",s.regsave); emit("\tsd a0,t0,16\n"); break;
	case IR_VAARG: rvvaarg(&s,i); break;
	case IR_VACOPY: rvld(&s,i->b); emit("\taddi a1,a0,0\n"); rvld(&s,i->a); emit("\tld t0,a1,0\n\tsd a0,t0,0\n\tld t0,a1,8\n\tsd a0,t0,8\n\tld t0,a1,16\n\tsd a0,t0,16\n"); break;
	case IR_VAEND: break;
	case IR_ALLOCA: rvld(&s,i->a); emit("\taddi a0,a0,15\n\tandi a0,a0,-16\n\tsub sp,sp,a0\n\taddi a0,sp,0\n"); rvst(&s,i->dst); break;
	default: fatal("RV64 backend: IR %s is not selected",ir_op_name(i->op));
	} }
	label(s.epilogue); if(s.ismain){ if(curtarget->caps.freestanding) emithalt(); else emit("\taddi a7,zero,93\n\tecall\n"); } else { emit("\tld ra,s0,0\n\taddi sp,s0,0\n\tld s0,sp,8\n"); addimm("sp","sp",s.framesize); emit("\tjalr zero,ra,0\n"); }
	free(s.toff);free(s.blabel);free(s.remat);
	if(f->frameof == nil) {
		/* kept for this function's par arms */
		free(rvownersoff);
		rvowner = f;
		rvownersoff = s.soff;
	} else
		free(s.soff);
}

const Backend riscv64_backend = {
	TARGET_ARCH_RISCV64,
	riscv64_irsupports,
	riscv64_irfunc,
	riscv64_irglobal,
	nil,
	riscv64_print,
	nil,	/* no file-scope asm yet */
	0	/* inlines */
};
