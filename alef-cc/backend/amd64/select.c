/* amd64 backend: Alef IR instruction selection (amd64.h). */
#include "amd64.h"

/* x87 operations for C `long double` (an IR fx value): xop() */
enum
{
	X_FCHS	= 0xd9e0,
	X_FADDP	= 0xdec1,
	X_FMULP	= 0xdec9,
	X_FSUBP	= 0xdee9,
	X_FDIVP	= 0xdef9,
	X_FUCOMIP = 0xdfe9,
	X_FPOP	= 0xddd8,
};

static void xop(int code);

static int
dyndataglobal(char *name)
{
	/* an object file reaches every outside object through the GOT
	 * already (six_localsym) */
	if(curopts->object)
		return 0;
	return strcmp(name, "stdin") == 0 ||
		strcmp(name, "stdout") == 0 ||
		strcmp(name, "stderr") == 0 ||
		strcmp(name, "stdscr") == 0 ||
		strcmp(name, "curscr") == 0 ||
		strcmp(name, "newscr") == 0 ||
		strcmp(name, "COLORS") == 0 ||
		strcmp(name, "COLOR_PAIRS") == 0 ||
		strcmp(name, "COLS") == 0 ||
		strcmp(name, "LINES") == 0 ||
		strcmp(name, "ESCDELAY") == 0 ||
		strcmp(name, "TABSIZE") == 0 ||
		strcmp(name, "argv0") == 0;
}


/* Maxswitchslots bounds a jump table (a denser switch compares instead);
 * the number of cases itself is unbounded. */
enum { Maxswitchslots = 1024, Minjumpcases = 4 };


/*
 * GNU extended asm (`__asm__ __volatile__ (template : outs : ins :
 * clobbers)`, parl.y's asmstmt), an IR ASM instruction: the template,
 * with %N replaced by each operand's register (or `(%reg)` / `$imm`),
 * goes to the target's own table-driven assembler (alef-as/asmlib.c)
 * and the resulting bytes are one ARAW instruction.
 *
 * Constraint letters: a b c d S D (fixed register), r q R Q g (any free
 * register), m o V (memory: the address goes in a register and the
 * operand is spelled `(%reg)`), i n (immediate), 0-9 (same register as
 * that operand). Modifiers = + & % are accepted; every operand gets its
 * own register (except a `0`-tied input, which shares its output's),
 * which is what `&` asks for and merely conservative otherwise.
 * Clobbered registers are excluded from the pool; "memory"/"cc" need
 * nothing here (no value is cached across statements).
 */
enum { Akreg, Akmem, Akimm, Akst0, Akst1, Akxmm, Aknone };

static char *asmrn64[16] = { "rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi",
	"r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15" };
static char *asmrn32[16] = { "eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi",
	"r8d", "r9d", "r10d", "r11d", "r12d", "r13d", "r14d", "r15d" };
static char *asmrn16[16] = { "ax", "cx", "dx", "bx", "sp", "bp", "si", "di",
	"r8w", "r9w", "r10w", "r11w", "r12w", "r13w", "r14w", "r15w" };
static char *asmrn8[16] = { "al", "cl", "dl", "bl", "spl", "bpl", "sil", "dil",
	"r8b", "r9b", "r10b", "r11b", "r12b", "r13b", "r14b", "r15b" };

static int
asmregnamed(char *s)
{
	int i;

	for(i = 0; i < 16; i++)
		if(strcmp(s, asmrn64[i]) == 0 || strcmp(s, asmrn32[i]) == 0 ||
		   strcmp(s, asmrn16[i]) == 0 || strcmp(s, asmrn8[i]) == 0)
			return i;
	return -1;
}

static int
asmfixedreg(int c)
{
	switch(c){
	case 'a': return Rax;
	case 'b': return Rbx;
	case 'c': return Rcx;
	case 'd': return Rdx;
	case 'S': return Rsi;
	case 'D': return Rdi;
	}
	return -1;
}


static char*
asmregname(int reg, int width)
{
	switch(width){
	case 1: return asmrn8[reg];
	case 2: return asmrn16[reg];
	case 4: return asmrn32[reg];
	}
	return asmrn64[reg];
}


/*
 * x87 helpers. The x87 register stack is never live across anything but
 * the straight-line code of ONE IR instruction: operands are loaded from
 * their 16-byte frame slots, leaving st0 = right, st1 = left for FADDP &
 * co., and the result is stored back (the ABI wants an EMPTY x87 stack at
 * every call).
 */
static void
xop(int code)
{
	Inst *in;

	in = sixinst(AFOP, 0);
	in->src.type = Dnone;
	in->src.ival = code;
}


/*
 * Alef IR instruction selection (book Chapter 4A).  funemit() asks
 * amd64_irsupports() about every function that lowered; amd64_irfunc()
 * then generates it completely; a declined function is a compile error.
 *
 * Deliberately simple first: every IR temporary has its own 8-byte frame
 * slot, operands move through RAX/RCX/RDX and XMM0/XMM1, and no register
 * survives an IR instruction.  Narrow integers (i8/i16) may carry garbage
 * above their width in a slot or register; every operation whose result
 * depends on those bits (DIV, MOD, SHR, CMP, BRANCH, widening CAST, an
 * ABI argument or result) extends them first.  Floats sit at their own
 * precision (SS for f32, SD for f64).
 *
 * Global bytes and relocations arrive as IrGlobal records; the object
 * writer's tables are keyed by their IR names.
 */
enum { Npromote = 5 };	/* RBX, R12-R15 */

typedef struct IrSel IrSel;
typedef struct IrMode IrMode;

/* An address computed by the instructions that use it: [base+index*scale+disp] */
struct IrMode {
	int base;
	int index;		/* or IR_NONE */
	int scale;
	long disp;
};

struct IrSel {
	const IrFunction *f;
	long *toff;		/* temporary -> [RBP+toff] */
	long *soff;		/* stack slot -> [RBP+soff] */
	long *blabel;		/* block id -> label */
	long scratch;		/* one 8-byte frame word for constants */
	long sret;		/* [RBP+sret]: the caller's result buffer (MEMORY class) */
	long *parea;		/* register-passed aggregate parameter k's home */
	long vasave;		/* [RBP+vasave]: register save area (176 bytes) */
	int vagp, vafp, vastk;	/* named GP/XMM registers and stack words */
	long epilogue;
	int ismain;
	/* temporary -> its one defining CONST or slot ADDRESS: no cell, the
	 * value is recomputed where it is used (irremat()) */
	const IrInst **remat;
	/* temporary -> the address its ADD computes, when only LOADs and
	 * STOREs go through it (irmode1()); nil when it has a value */
	IrMode **mode;
	/* temporaries that went into some mode[], no cell and no code */
	char *absorbed;
	/* temporaries carried in a register from their definition to their
	 * one use, the next instruction (irchainable()) */
	char *chained;
	int carryt;		/* the carried temporary now, or IR_NONE */
	int carryreg;		/* where it is: RAX, or R11 when RAX was needed */
	const IrBlock *next;	/* the block laid out after the current one */
	/* slot -> the callee-saved register holding it, or -1 (irpromote()) */
	int *slotreg;
	int nsaved;		/* registers given to slots, saved at entry */
	/* temporary -> the register of the promoted slot it was LOADed from,
	 * still unchanged at every use; 0 = none (iralias()) */
	char *alias;
	int saved[Npromote];
	long saveoff;		/* [RBP+saveoff]: their save area */
};


static int
irwidth(IrType t)
{
	switch(t) {
	case IR_I8:	return 1;
	case IR_I16:	return 2;
	case IR_I32:	return 4;
	case IR_F32:	return 4;
	case IR_FX:	return 16;
	default:	return 8;
	}
}

/* Width of a GP operation on t: 32-bit forms for i32 and narrower. */
static int
iropw(IrType t)
{
	return irwidth(t) == 8 ? 8 : 4;
}

static int
irnarrow(IrType t)
{
	return t == IR_I8 || t == IR_I16;
}

static void
irmem(Adres *a, int base, long off)
{
	a->type = Dmem;
	a->reg = base;
	a->ival = off;
}

/* [base+off] = reg (GP), `width` bytes. */
static void
irmovmem0(int op, int width, int reg, int base, long off)
{
	Inst *in;

	in = sixinst(op, width);
	irmem(&in->dst, base, off);
	in->src.type = Dreg; in->src.reg = reg;
}

static IrType
irtemptype(IrSel *S, int t)
{
	return S->f->temps[t];
}

static void irld(IrSel *S, int reg, int t);

/*
 * Rematerialization.  A temporary assigned once, by a CONST that is not a
 * float or by the ADDRESS of a slot of this frame, never gets a cell: the
 * instruction defining it emits nothing and every use recomputes the value
 * (`mov reg,imm`, `lea reg,[rbp+slot]`).  Float operands read cells
 * directly in places, so only integer and pointer values qualify.
 */
static int
irrematerial(const IrInst *i)
{
	if(i->op == IR_CONST)
		return ir_type_is_int(i->type) || i->type == IR_PTR;
	return i->op == IR_ADDRESS && i->slot != IR_NONE && i->slotowner == nil;
}

/* The address instruction i goes through, when it is a folded one. */
static const IrMode*
irmodeof(const IrSel *S, const IrInst *i)
{
	if((i->op != IR_LOAD && i->op != IR_STORE) || S->mode == nil)
		return nil;
	return S->mode[i->a];
}

/* Whether i defines a value recomputed or read elsewhere: no code. */
static int
irsilent(const IrSel *S, const IrInst *i)
{
	if(i->dst < 0)
		return 0;
	return S->remat[i->dst] == i || S->mode[i->dst] != nil || S->absorbed[i->dst] ||
		(i->op == IR_LOAD && S->alias != nil && S->alias[i->dst]);
}

/* The instruction that emits code after i, in its block. */
static const IrInst*
irnext(const IrSel *S, const IrInst *i)
{
	do
		i = i->next;
	while(i != nil && irsilent(S, i));
	return i;
}

/* Each operand temporary of i, counted in use[]; a folded address counts
 * where it is used, not where it was written. */
static void
iruses(const IrSel *S, const IrInst *i, int *use)
{
	const IrMode *m;
	int k;

	if(i->dst >= 0 && S->mode != nil && (S->mode[i->dst] != nil || S->absorbed[i->dst]))
		return;
	m = irmodeof(S, i);
	if(m != nil) {
		use[m->base]++;
		if(m->index != IR_NONE)
			use[m->index]++;
	} else if(i->a >= 0)
		use[i->a]++;
	if(i->b >= 0)
		use[i->b]++;
	for(k = 0; k < i->nargs; k++)
		use[i->args[k]]++;
	if(i->asmx != nil)
		for(k = 0; k < i->asmx->nout + i->asmx->nin; k++) {
			if(i->asmx->ops[k].addr >= 0)
				use[i->asmx->ops[k].addr]++;
			if(i->asmx->ops[k].value >= 0)
				use[i->asmx->ops[k].value]++;
		}
}

static int
irintlike(IrType t)
{
	return ir_type_is_int(t) || t == IR_PTR;
}

/*
 * Whether `d`'s result can stay in RAX for `u`, the next instruction that
 * emits code and its one use.  Both sides are limited to selections that end by storing
 * the result through irst() (the producer) and read every integer
 * operand through irld() before anything else touches RAX (the
 * consumer); irld() moves the carried value aside if RAX is needed first.
 */
static int
irchainable(const IrSel *S, const IrInst *d, const IrInst *u)
{
	const IrFunction *f;
	const IrMode *m;
	int t, addr;

	f = S->f;
	t = d->dst;
	if(!irintlike(f->temps[t]))
		return 0;
	switch(d->op) {
	case IR_LOAD:
	case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV: case IR_MOD:
	case IR_AND: case IR_OR: case IR_XOR: case IR_SHL: case IR_SHR:
	case IR_ADDRESS:
		break;
	case IR_CMP:
	case IR_CAST:
		if(!irintlike(f->temps[d->a]))
			return 0;
		break;
	default:
		return 0;
	}
	m = irmodeof(S, u);
	addr = m != nil ? m->base == t || m->index == t : u->a == t;
	switch(u->op) {
	case IR_LOAD:
		return addr;
	case IR_BRANCH:
	case IR_SWITCH:
		return u->a == t;
	case IR_STORE:
		return addr || (u->b == t && irintlike(u->type));
	case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV: case IR_MOD:
	case IR_AND: case IR_OR: case IR_XOR: case IR_SHL: case IR_SHR:
		return irintlike(u->type) && (u->a == t || u->b == t);
	case IR_CMP:
		return irintlike(f->temps[u->a]) && (u->a == t || u->b == t);
	case IR_CAST:
		return u->a == t && irintlike(u->type);
	case IR_RETURN:
		return u->a == t && f->retaggr == nil;
	default:
		return 0;
	}
}

/* t's value when it is an integer constant, sign-extended from its type. */
static int
irconstval(const IrSel *S, int t, long *v)
{
	const IrInst *d;

	if(t < 0 || (d = S->remat[t]) == nil || d->op != IR_CONST)
		return 0;
	switch(irwidth(d->type)) {
	case 1: *v = (signed char)d->imm; break;
	case 2: *v = (short)d->imm; break;
	case 4: *v = (int)d->imm; break;
	default: *v = (long)d->imm; break;
	}
	return 1;
}

static int
irfits32(long v)
{
	return v == (long)(int)v;
}

/* Definitions and uses of every temporary, and its (last) definition. */
static void
ircount(const IrSel *S, int *ndef, int *nuse, const IrInst **def)
{
	const IrFunction *f;
	const IrBlock *b;
	const IrInst *i;
	int k;

	f = S->f;
	for(k = 0; k < f->nparams; k++)
		ndef[f->params[k]]++;
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next) {
			if(i->dst >= 0) {
				ndef[i->dst]++;
				if(def != nil)
					def[i->dst] = i;
			}
			iruses(S, i, nuse);
		}
}

/*
 * Addressing modes.  A pointer ADD whose result only LOADs and STOREs of
 * its own block go through becomes their operand,
 * [base+index*scale+disp]: `p[i].x` costs one instruction.  Every value
 * it reads is assigned once, before it, so reading it later reads the
 * same.
 */
static void
irmode1(IrSel *S, const IrInst *i, const int *ndef, const int *nuse, const IrInst **def)
{
	IrMode m, *p;
	const IrInst *d, *u;
	int eaten[4], n, k, seen, x, c;
	long v;

	seen = 0;
	for(u = i->next; u != nil && seen < nuse[i->dst]; u = u->next) {
		if(u->a == i->dst) {
			if(u->op != IR_LOAD && u->op != IR_STORE)
				return;
			seen++;
		}
		if(u->op == IR_STORE && u->b == i->dst)
			return;
	}
	if(seen != nuse[i->dst] || seen == 0)
		return;
	m.base = i->dst;
	m.index = IR_NONE;
	m.scale = 1;
	m.disp = 0;
	n = 0;
	d = i;
	for(;;) {
		/* d, a pointer ADD or SUB, computes m.base */
		if(ndef[d->a] != 1 || ndef[d->b] != 1)
			break;
		if(irconstval(S, d->b, &v)) {
			if(S->f->temps[d->b] == IR_I32 && d->sign == IR_UNSIGNED)
				v = (long)(uint32_t)v;
			else if(irnarrow(S->f->temps[d->b]))
				break;
			if(d->op == IR_SUB)
				v = -v;
			if(!irfits32(v) || !irfits32(m.disp + v))
				break;
			m.disp += v;
		} else {
			if(d->op != IR_ADD || m.index != IR_NONE ||
			   irwidth(S->f->temps[d->b]) != 8)
				break;
			m.index = d->b;
		}
		m.base = d->a;
		if(d != i)
			eaten[n++] = d->dst;
		d = def[m.base];
		if(n == 2 || d == nil || nuse[m.base] != 1 || d->type != IR_PTR ||
		   (d->op != IR_ADD && d->op != IR_SUB))
			break;
	}
	if(m.base == i->dst)
		return;
	/* index = x * 2^k, x + c */
	while(m.index != IR_NONE && n < 4) {
		d = def[m.index];
		if(d == nil || nuse[m.index] != 1 || irwidth(d->type) != 8 || d->a < 0 || d->b < 0 ||
		   ndef[d->a] != 1 || !irconstval(S, d->b, &v))
			break;
		x = d->a;
		if(d->op == IR_ADD || d->op == IR_SUB) {
			if(!irfits32(v))
				break;
			v = (d->op == IR_SUB ? -v : v) * m.scale;
			if(!irfits32(v) || !irfits32(m.disp + v))
				break;
			m.disp += v;
		} else {
			if(d->op == IR_SHL && v >= 0 && v <= 3)
				c = 1 << v;
			else if(d->op == IR_MUL && (v == 1 || v == 2 || v == 4 || v == 8))
				c = (int)v;
			else
				break;
			if(c * m.scale > 8)
				break;
			m.scale *= c;
		}
		eaten[n++] = m.index;
		m.index = x;
	}
	if(m.index != IR_NONE && S->remat[m.index] != nil && S->remat[m.index]->op != IR_CONST)
		return;
	p = malloc(sizeof *p);
	if(p == nil)
		fatal("native backend: out of memory selecting %s", S->f->name);
	*p = m;
	S->mode[i->dst] = p;
	for(k = 0; k < n; k++)
		S->absorbed[eaten[k]] = 1;
}

/* Per function: what is rematerialized and what is folded into addresses. */
static void
iranalyze(IrSel *S)
{
	const IrFunction *f;
	const IrBlock *b;
	const IrInst *i, **def;
	int *ndef, *nuse;

	f = S->f;
	S->remat = mallocz((f->ntemps + 1) * sizeof S->remat[0], 1);
	S->chained = mallocz(f->ntemps + 1, 1);
	S->mode = mallocz((f->ntemps + 1) * sizeof S->mode[0], 1);
	S->absorbed = mallocz(f->ntemps + 1, 1);
	ndef = mallocz((f->ntemps + 1) * sizeof ndef[0], 1);
	nuse = mallocz((f->ntemps + 1) * sizeof nuse[0], 1);
	def = mallocz((f->ntemps + 1) * sizeof def[0], 1);
	if(S->remat == nil || S->chained == nil || S->mode == nil || S->absorbed == nil ||
	   ndef == nil || nuse == nil || def == nil)
		fatal("native backend: out of memory selecting %s", f->name);
	S->carryt = IR_NONE;
	ircount(S, ndef, nuse, def);
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->dst >= 0 && ndef[i->dst] == 1 && irrematerial(i))
				S->remat[i->dst] = i;
	/* outermost first: an ADD absorbed by a later one has no mode */
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if((i->op == IR_ADD || i->op == IR_SUB) && i->type == IR_PTR &&
			   ndef[i->dst] == 1)
				irmode1(S, i, ndef, nuse, def);
	free(ndef);
	free(nuse);
	free(def);
}

/* What is carried in a register to the next instruction, once all that
 * emits nothing is known. */
static void
irchain(IrSel *S)
{
	const IrFunction *f;
	const IrBlock *b;
	const IrInst *i, *u;
	int *ndef, *nuse;

	f = S->f;
	ndef = mallocz((f->ntemps + 1) * sizeof ndef[0], 1);
	nuse = mallocz((f->ntemps + 1) * sizeof nuse[0], 1);
	if(ndef == nil || nuse == nil)
		fatal("native backend: out of memory selecting %s", f->name);
	ircount(S, ndef, nuse, nil);
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->dst >= 0 && ndef[i->dst] == 1 && nuse[i->dst] == 1 && !irsilent(S, i) &&
			   (u = irnext(S, i)) != nil && irchainable(S, i, u))
				S->chained[i->dst] = 1;
	free(ndef);
	free(nuse);
}

/*
 * Register allocation of locals.  A slot every access of which is a LOAD
 * or STORE of one integer or pointer type as wide as the slot - its
 * address used for nothing else - lives in a callee-saved register for
 * the whole function: RBX, R12-R15 hold the five weightiest, saved in the
 * frame at entry and restored on the way out.  Callee-saved registers are
 * never scratch for the selector or inline asm (irasmplan()) and survive
 * every call.  Not in `par` code (arms reach the owner's slots through
 * its frame) nor where setjmp could return twice.
 */
static const int irpromoteregs[Npromote] = { Rbx, R12, R13, R14, R15 };

/* The slot the rematerialized slot ADDRESS t names, or -1. */
static int
irslotof(const IrSel *S, int t)
{
	const IrInst *d;

	if(t < 0 || (d = S->remat[t]) == nil || d->op != IR_ADDRESS)
		return -1;
	return d->slot;
}

/* One operand use of temporary t by i: is it a promotable slot access? */
static void
irslotuse(IrSel *S, const IrInst *i, int t, int isaddr, IrType *type, long *weight,
	long w)
{
	const IrInst *d;
	int k;

	if(t < 0 || (d = S->remat[t]) == nil || d->op != IR_ADDRESS)
		return;
	k = d->slot;
	if(!isaddr || !irintlike(i->type) || (unsigned long)irwidth(i->type) != S->f->slots[k].size ||
	   (type[k] != IR_VOID && type[k] != i->type)) {
		weight[k] = -1;
		return;
	}
	type[k] = i->type;
	if(weight[k] >= 0)
		weight[k] += w;
}

static void
irpromote(IrSel *S)
{
	const IrFunction *f;
	const IrBlock *b, *t;
	const IrInst *i;
	const IrMode *m;
	IrType *type;
	long *weight, *bw, best;
	int k, j, n, pick;

	f = S->f;
	S->slotreg = malloc((f->nslots + 1) * sizeof S->slotreg[0]);
	weight = mallocz((f->nslots + 1) * sizeof weight[0], 1);
	type = mallocz((f->nslots + 1) * sizeof type[0], 1);
	bw = malloc((f->nblocks + 1) * sizeof bw[0]);
	if(S->slotreg == nil || weight == nil || type == nil || bw == nil)
		fatal("native backend: out of memory selecting %s", f->name);
	for(k = 0; k < f->nslots; k++) {
		S->slotreg[k] = -1;
		n = (int)f->slots[k].size;
		if(n != 1 && n != 2 && n != 4 && n != 8)
			weight[k] = -1;
	}
	S->nsaved = 0;
	if(f->frameof != nil)
		goto done;
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->op == IR_FRAME || (i->op == IR_CALL && ir_returns_twice(i->callee)))
				goto done;
	/* a block inside a loop (between a back edge's target and source)
	 * weighs 8 times more per level */
	for(b = f->blocks; b != nil; b = b->next)
		bw[b->id] = 1;
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next) {
			if(i->op != IR_JUMP && i->op != IR_BRANCH)
				continue;
			for(j = 0; j < 2; j++) {
				t = i->target[j];
				if(t == nil || t->id > b->id)
					continue;
				for(n = t->id; n <= b->id; n++)
					if(bw[n] < (1L << 24))
						bw[n] *= 8;
			}
		}
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next) {
			if(i->op == IR_ADDRESS && i->slot != IR_NONE && i->slotowner == nil &&
			   (i->dst < 0 || S->remat[i->dst] != i))
				weight[i->slot] = -1;	/* an address that is not recomputed escapes */
			if(i->dst >= 0 && (S->mode[i->dst] != nil || S->absorbed[i->dst]))
				continue;
			m = irmodeof(S, i);
			if(m != nil)
				irslotuse(S, i, m->base, 0, type, weight, bw[b->id]);
			else
				irslotuse(S, i, i->a, i->op == IR_LOAD || i->op == IR_STORE, type, weight, bw[b->id]);
			irslotuse(S, i, i->b, 0, type, weight, bw[b->id]);
			for(k = 0; k < i->nargs; k++)
				irslotuse(S, i, i->args[k], 0, type, weight, bw[b->id]);
			if(i->asmx != nil)
				for(k = 0; k < i->asmx->nout + i->asmx->nin; k++) {
					irslotuse(S, i, i->asmx->ops[k].addr, 0, type, weight, bw[b->id]);
					irslotuse(S, i, i->asmx->ops[k].value, 0, type, weight, bw[b->id]);
				}
		}
	while(S->nsaved < Npromote) {
		pick = -1;
		best = 2;	/* fewer accesses do not pay for the save and restore */
		for(k = 0; k < f->nslots; k++)
			if(S->slotreg[k] < 0 && weight[k] > best) {
				best = weight[k];
				pick = k;
			}
		if(pick < 0)
			break;
		S->slotreg[pick] = irpromoteregs[S->nsaved];
		S->saved[S->nsaved] = irpromoteregs[S->nsaved];
		S->nsaved++;
	}
done:
	free(weight);
	free(type);
	free(bw);
}

static int irslotreg(const IrSel *S, int t);

/* Whether instruction i stores into slot k. */
static int
irstoresto(const IrSel *S, const IrInst *i, int k)
{
	return i->op == IR_STORE && irslotof(S, i->a) == k;
}

/* How many times i reads temporary t. */
static int
irreads(const IrSel *S, const IrInst *i, int t)
{
	const IrMode *m;
	int n, k;

	if(i->dst >= 0 && (S->mode[i->dst] != nil || S->absorbed[i->dst]))
		return 0;
	m = irmodeof(S, i);
	n = (m != nil ? (m->base == t) + (m->index == t) : i->a == t) + (i->b == t);
	for(k = 0; k < i->nargs; k++)
		n += i->args[k] == t;
	if(i->asmx != nil)
		for(k = 0; k < i->asmx->nout + i->asmx->nin; k++)
			n += (i->asmx->ops[k].addr == t) + (i->asmx->ops[k].value == t);
	return n;
}

/*
 * A LOAD from a promoted slot need not copy the register: when its result
 * is assigned once and every use follows in the same block, before any
 * STORE to that slot, the uses read the slot's register itself.
 */
static void
iralias(IrSel *S)
{
	const IrFunction *f;
	const IrBlock *b;
	const IrInst *i, *u;
	int *ndef, *nuse, k, t, seen, ok;
	char *alias;

	f = S->f;
	alias = mallocz(f->ntemps + 1, 1);
	ndef = mallocz((f->ntemps + 1) * sizeof ndef[0], 1);
	nuse = mallocz((f->ntemps + 1) * sizeof nuse[0], 1);
	if(alias == nil || ndef == nil || nuse == nil)
		fatal("native backend: out of memory selecting %s", f->name);
	ircount(S, ndef, nuse, nil);
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next) {
			if(i->op != IR_LOAD || i->dst < 0 || ndef[i->dst] != 1 ||
			   irslotreg(S, i->a) < 0)
				continue;
			t = i->dst;
			k = irslotof(S, i->a);
			seen = 0;
			ok = 1;
			for(u = i->next; u != nil; u = u->next) {
				/* a store reads its value before it writes: a last
				 * use there is fine */
				seen += irreads(S, u, t);
				if(seen >= nuse[t])
					break;
				if(irstoresto(S, u, k)) {
					ok = 0;
					break;
				}
			}
			if(ok && seen == nuse[t] && nuse[t] > 0)
				alias[t] = (char)S->slotreg[k];
		}
	S->alias = alias;
	free(ndef);
	free(nuse);
}

/* The register a promoted slot's rematerialized ADDRESS t names, or -1. */
static int
irslotreg(const IrSel *S, int t)
{
	int k;

	k = irslotof(S, t);
	return k >= 0 ? S->slotreg[k] : -1;
}

/* Restore the promoted slots' callee-saved registers before leaving. */
static void
irrestore(IrSel *S)
{
	int k;
	Inst *in;

	for(k = 0; k < S->nsaved; k++) {
		in = sixinst(AMOV, 8);
		in->dst.type = Dreg; in->dst.reg = S->saved[k];
		irmem(&in->src, Rbp, S->saveoff + 8L*k);
	}
}

static void
irremat(IrSel *S, int reg, const IrInst *i)
{
	Inst *in;

	if(i->op == IR_CONST) {
		if(irwidth(i->type) <= 4)
			sixconst(AMOV, 4, reg, (long)(int)i->imm);
		else
			sixconst(AMOV, 8, reg, (long)i->imm);
		return;
	}
	in = sixinst(ALEA, 8);
	in->dst.type = Dreg; in->dst.reg = reg;
	irmem(&in->src, Rbp, S->soff[i->slot]);
}

/* t in a register: a promoted slot's own, else loaded into reg. */
static int
irinreg(IrSel *S, int t, int reg)
{
	if(S->remat[t] == nil && S->alias[t] != 0)
		return S->alias[t];
	irld(S, reg, t);
	return reg;
}

/*
 * The memory a pointer temporary addresses: a slot of this frame directly
 * when it is a rematerialized slot ADDRESS, a folded address (irmode1()),
 * else [reg] with the pointer loaded into reg.  An index goes in RDX.
 */
static void
iraddrmem(IrSel *S, int t, int reg, Adres *a)
{
	const IrMode *m;
	const IrInst *d;

	m = S->mode[t];
	if(m != nil)
		t = m->base;
	d = S->remat[t];
	if(d != nil && d->op == IR_ADDRESS)
		irmem(a, Rbp, S->soff[d->slot]);
	else
		irmem(a, irinreg(S, t, reg), 0);
	if(m == nil)
		return;
	a->ival += m->disp;
	if(m->index != IR_NONE) {
		a->index = irinreg(S, m->index, Rdx);
		a->scale = m->scale;
	}
}

static void
irld(IrSel *S, int reg, int t)
{
	Inst *in;

	if(S->carryt != IR_NONE) {
		if(t == S->carryt) {
			if(reg != S->carryreg)
				sixreg(AMOV, 8, reg, S->carryreg);
			S->carryt = IR_NONE;
			return;
		}
		if(reg == S->carryreg) {
			/* RAX is wanted first: the carried value waits in R11 */
			sixreg(AMOV, 8, R11, S->carryreg);
			S->carryreg = R11;
		}
	}
	if(S->remat[t] != nil) {
		irremat(S, reg, S->remat[t]);
		return;
	}
	if(S->alias != nil && S->alias[t] != 0) {
		if(reg != S->alias[t])
			sixreg(AMOV, 8, reg, S->alias[t]);
		return;
	}
	in = sixinst(AMOV, 8);
	in->dst.type = Dreg; in->dst.reg = reg;
	irmem(&in->src, Rbp, S->toff[t]);
}

static void
irst(IrSel *S, int t, int reg)
{
	Inst *in;

	if(S->remat[t] != nil || S->alias[t])
		fatal("native backend: store into rematerialized %%%d", t);
	if(S->chained[t]) {
		if(reg != Rax)
			sixreg(AMOV, 8, Rax, reg);
		S->carryt = t;
		S->carryreg = Rax;
		return;
	}
	in = sixinst(AMOV, 8);
	irmem(&in->dst, Rbp, S->toff[t]);
	in->src.type = Dreg; in->src.reg = reg;
}

static void
irldx(IrSel *S, int xreg, int t)
{
	Inst *in;

	if(S->remat[t] != nil || S->chained[t] || S->alias[t])
		fatal("native backend: float load of register-carried %%%d", t);
	in = sixinst(AMOVSD, irwidth(irtemptype(S, t)));
	in->dst.type = Dreg; in->dst.reg = xreg;
	irmem(&in->src, Rbp, S->toff[t]);
}

static void
irstx(IrSel *S, int t, int xreg)
{
	Inst *in;

	in = sixinst(AMOVSD, irwidth(irtemptype(S, t)));
	irmem(&in->dst, Rbp, S->toff[t]);
	in->src.type = Dreg; in->src.reg = xreg;
}

/*
 * fx (long double): x87 extended values in 16-byte temporaries.  The x87
 * stack holds values only within one IR instruction, empty between them
 * (and so at every call, as the ABI requires) - except st0 carrying a
 * RETURN to the epilogue.
 */
static void
irx87(int op, int width, int base, long off)
{
	Inst *in;

	in = sixinst(op, width);
	if(op == AFLD || op == AFILD)
		irmem(&in->src, base, off);
	else
		irmem(&in->dst, base, off);
}

static void
irfld(IrSel *S, int t)
{
	if(S->remat[t] != nil || S->chained[t] || S->alias[t])
		fatal("native backend: x87 load of register-carried %%%d", t);
	irx87(AFLD, 16, Rbp, S->toff[t]);
}

static void
irfstp(IrSel *S, int t)
{
	irx87(AFSTP, 16, Rbp, S->toff[t]);
}

/* A double constant onto the x87 stack, through the scratch word. */
static void
irflddouble(IrSel *S, double v)
{
	union { double d; uvlong u; } x;

	x.d = v;
	sixconst(AMOV, 8, Rax, (long)x.u);
	irmovmem0(AMOV, 8, Rax, Rbp, S->scratch);
	irx87(AFLD, 8, Rbp, S->scratch);
}

/* Extend `reg`, holding a value of IR type t, to its full 64 bits. */
static void
irext(int reg, IrType t, IrSign sign)
{
	switch(t) {
	case IR_I8:
		sixreg(sign == IR_SIGNED ? AMOVSXB : AMOVZXB, 8, reg, reg);
		break;
	case IR_I16:
		sixreg(sign == IR_SIGNED ? AMOVSXW : AMOVZXW, 8, reg, reg);
		break;
	case IR_I32:
		if(sign == IR_SIGNED)
			sixreg(AMOVSXD, 8, reg, reg);
		else
			sixreg(AMOV, 4, reg, reg);	/* a 32-bit write zero-extends */
		break;
	default:
		break;
	}
}

/* An integer or pointer temporary in `reg`, extended when narrow. */
static IrType
irldint(IrSel *S, int reg, int t, IrSign sign)
{
	IrType ty;

	ty = irtemptype(S, t);
	irld(S, reg, t);
	if(irnarrow(ty))
		irext(reg, ty, sign);
	return ty;
}

static long
irlabel(IrSel *S, IrBlock *b)
{
	return S->blabel[b->id];
}

/* Materialize 1 in `dst` when the jump `op` (just after a compare) is taken. */
static void
irsetcc(IrSel *S, int dst, int op, int op2)
{
	long yes, end;

	yes = newlabel();
	end = newlabel();
	sixjump(op, yes);
	if(op2 >= 0)
		sixjump(op2, yes);
	sixconst(AMOV, 8, Rax, 0);
	irst(S, dst, Rax);
	sixjump(AJMP, end);
	sixlabel(yes);
	sixconst(AMOV, 8, Rax, 1);
	irst(S, dst, Rax);
	sixlabel(end);
}

static IrPred
irnotpred(IrPred pred)
{
	switch(pred) {
	case IR_EQ:	return IR_NE;
	case IR_NE:	return IR_EQ;
	case IR_LT:	return IR_GE;
	case IR_LE:	return IR_GT;
	case IR_GT:	return IR_LE;
	case IR_GE:	return IR_LT;
	}
	return IR_NE;
}

/* A jump to b, left out when b is laid out next. */
static void
irjumpto(IrSel *S, IrBlock *b)
{
	if(b != S->next)
		sixjump(AJMP, irlabel(S, b));
}

/* BRANCH br on flags: `jcc` to the true target, `notjcc` to the false
 * one, whichever lets the other fall through. */
static void
ircondjump(IrSel *S, const IrInst *br, int jcc, int notjcc)
{
	if(br->target[0] == S->next && br->target[1] != S->next) {
		sixjump(notjcc, irlabel(S, br->target[1]));
		return;
	}
	sixjump(jcc, irlabel(S, br->target[0]));
	irjumpto(S, br->target[1]);
}

static int
irjcc(IrPred pred, IrSign sign)
{
	switch(pred) {
	case IR_EQ:	return AJEQ;
	case IR_NE:	return AJNE;
	case IR_LT:	return sign == IR_SIGNED ? AJLT : AJLO;
	case IR_LE:	return sign == IR_SIGNED ? AJLE : AJLOS;
	case IR_GT:	return sign == IR_SIGNED ? AJGT : AJHI;
	case IR_GE:	return sign == IR_SIGNED ? AJGE : AJHIS;
	}
	return AJEQ;
}

static void irldpair(IrSel*, int, IrSign, int, int, IrSign, int);

/* The flags of an integer comparison, narrow operands extended by sign. */
static void
ircmpint(IrSel *S, const IrInst *i, IrSign sign)
{
	IrType t;
	long v;
	int w;

	t = irtemptype(S, i->a);
	w = irnarrow(t) ? 8 : iropw(t);
	if(irconstval(S, i->b, &v)) {
		if(irnarrow(t) && sign == IR_UNSIGNED)
			v &= t == IR_I8 ? 0xff : 0xffff;
		if(irfits32(v)) {
			irldint(S, Rax, i->a, sign);
			sixconst(ACMP, w, Rax, v);
			return;
		}
	}
	irldpair(S, i->a, sign, 1, i->b, sign, 1);
	sixreg(ACMP, w, Rax, Rcx);
}

static void
ircmp(IrSel *S, const IrInst *i)
{
	IrType t;
	IrSign sign;
	long no, end;
	int w;

	t = irtemptype(S, i->a);
	if(t == IR_FX) {
		/* fucomip compares st0 with st1 like ucomisd st0, st1 */
		if(i->pred == IR_LT || i->pred == IR_LE) {
			irfld(S, i->a);
			irfld(S, i->b);
		} else {
			irfld(S, i->b);
			irfld(S, i->a);
		}
		xop(X_FUCOMIP);
		xop(X_FPOP);
		switch(i->pred) {
		case IR_EQ:
			no = newlabel();
			end = newlabel();
			sixjump(AJP, no);
			sixjump(AJNE, no);
			sixconst(AMOV, 8, Rax, 1);
			irst(S, i->dst, Rax);
			sixjump(AJMP, end);
			sixlabel(no);
			sixconst(AMOV, 8, Rax, 0);
			irst(S, i->dst, Rax);
			sixlabel(end);
			return;
		case IR_NE:
			irsetcc(S, i->dst, AJP, AJNE);
			return;
		case IR_GT:
		case IR_LT:
			irsetcc(S, i->dst, AJHI, -1);
			return;
		case IR_GE:
		case IR_LE:
			irsetcc(S, i->dst, AJHIS, -1);
			return;
		}
		return;
	}
	if(ir_type_is_float(t)) {
		w = irwidth(t);
		irldx(S, Xmm0, i->a);
		irldx(S, Xmm1, i->b);
		switch(i->pred) {
		case IR_EQ:
			/* unordered (PF) is false */
			sixreg(AUCOMISD, w, Xmm0, Xmm1);
			no = newlabel();
			end = newlabel();
			sixjump(AJP, no);
			sixjump(AJNE, no);
			sixconst(AMOV, 8, Rax, 1);
			irst(S, i->dst, Rax);
			sixjump(AJMP, end);
			sixlabel(no);
			sixconst(AMOV, 8, Rax, 0);
			irst(S, i->dst, Rax);
			sixlabel(end);
			return;
		case IR_NE:
			sixreg(AUCOMISD, w, Xmm0, Xmm1);
			irsetcc(S, i->dst, AJP, AJNE);
			return;
		case IR_GT:
		case IR_GE:
			/* CF/ZF as an unsigned compare; unordered sets CF=ZF=1 */
			sixreg(AUCOMISD, w, Xmm0, Xmm1);
			irsetcc(S, i->dst, i->pred == IR_GT ? AJHI : AJHIS, -1);
			return;
		case IR_LT:
		case IR_LE:
			sixreg(AUCOMISD, w, Xmm1, Xmm0);
			irsetcc(S, i->dst, i->pred == IR_LT ? AJHI : AJHIS, -1);
			return;
		}
		return;
	}
	sign = i->pred == IR_EQ || i->pred == IR_NE ? IR_UNSIGNED : i->sign;
	ircmpint(S, i, sign);
	irsetcc(S, i->dst, irjcc(i->pred, sign), -1);
}

/*
 * Integer operands a into RAX and b into RCX.  When b is the value
 * carried in RAX (irchainable()), it moves to RCX first, so that loading
 * a does not have to park it in R11.
 */
static void
irldpair(IrSel *S, int a, IrSign asign, int aext, int b, IrSign bsign, int bext)
{
	if(S->carryt != IR_NONE && S->carryt == b && b != a) {
		if(bext) irldint(S, Rcx, b, bsign); else irld(S, Rcx, b);
		if(aext) irldint(S, Rax, a, asign); else irld(S, Rax, a);
		return;
	}
	if(aext) irldint(S, Rax, a, asign); else irld(S, Rax, a);
	if(bext) irldint(S, Rcx, b, bsign); else irld(S, Rcx, b);
}

/* log2 of a power of two, else -1. */
static int
irlog2(uvlong v)
{
	int k;

	if(v == 0 || (v & (v - 1)) != 0)
		return -1;
	for(k = 0; (v >> k) != 1; k++)
		;
	return k;
}

/*
 * An integer operation with a constant operand, in the immediate form or
 * a cheaper equivalent; 0 when there is none (nothing was emitted).
 */
static int
irbinimm(IrSel *S, const IrInst *i, int op)
{
	IrType t;
	uvlong u;
	long v;
	int a, w, k;

	t = i->type;
	w = t == IR_PTR ? 8 : iropw(t);
	a = i->a;
	if(!irconstval(S, i->b, &v)) {
		if(t == IR_PTR || (i->op != IR_ADD && i->op != IR_MUL && i->op != IR_AND &&
		   i->op != IR_OR && i->op != IR_XOR) || !irconstval(S, i->a, &v))
			return 0;
		a = i->b;
	}
	u = (uvlong)v;
	if(irwidth(irtemptype(S, i->b)) < 8)
		u &= ((uvlong)1 << (8 * irwidth(irtemptype(S, i->b)))) - 1;
	switch(i->op) {
	case IR_SHL:
	case IR_SHR:
		/* the machine counts modulo the width it shifts */
		if(i->op == IR_SHR) {
			irldint(S, Rax, a, i->sign);
			if(irnarrow(t))
				w = 8;
		} else
			irld(S, Rax, a);
		v &= w == 8 ? 63 : 31;
		if(v != 0)
			sixconst(i->op == IR_SHL ? ASHL : i->sign == IR_SIGNED ? ASAR : ASHR, w, Rax, v);
		break;
	case IR_MUL:
		k = irlog2(u);
		if(k < 0 && !irfits32(v))
			return 0;
		irld(S, Rax, a);
		if(k > 0)
			sixconst(ASHL, w, Rax, k);
		else if(k < 0)
			sixconst(AIMUL, w, Rax, v);
		break;
	case IR_DIV:
	case IR_MOD:
		k = irlog2(u);
		if(i->sign == IR_SIGNED || k < 0 || (i->op == IR_MOD && k > 31))
			return 0;
		irldint(S, Rax, a, IR_UNSIGNED);
		if(i->op == IR_MOD)
			/* k == 31 or less: the mask is a positive imm32 */
			sixconst(AAND, w, Rax, ((long)1 << k) - 1);
		else if(k > 0)
			sixconst(ASHR, w, Rax, k);
		break;
	default:
		if(t == IR_PTR && i->sign == IR_UNSIGNED)
			v = (long)u;
		if(!irfits32(v))
			return 0;
		irld(S, Rax, a);
		sixconst(op, w, Rax, v);
		break;
	}
	irst(S, i->dst, Rax);
	return 1;
}

static void
irbinary(IrSel *S, const IrInst *i)
{
	static int iop[IR_NOPS] = {
		[IR_ADD] = AADD, [IR_SUB] = ASUB, [IR_MUL] = AIMUL,
		[IR_AND] = AAND, [IR_OR] = AOR, [IR_XOR] = AXOR,
	};
	static int fop[IR_NOPS] = {
		[IR_ADD] = AADDSD, [IR_SUB] = ASUBSD, [IR_MUL] = AMULSD, [IR_DIV] = ADIVSD,
	};
	IrType t;
	int w;

	t = i->type;
	if(t == IR_FX) {
		irfld(S, i->a);
		irfld(S, i->b);
		xop(i->op == IR_ADD ? X_FADDP : i->op == IR_SUB ? X_FSUBP :
			i->op == IR_MUL ? X_FMULP : X_FDIVP);
		irfstp(S, i->dst);
		return;
	}
	if(ir_type_is_float(t)) {
		irldx(S, Xmm0, i->a);
		irldx(S, Xmm1, i->b);
		sixreg(fop[i->op], irwidth(t), Xmm0, Xmm1);
		irstx(S, i->dst, Xmm0);
		return;
	}
	if(irbinimm(S, i, iop[i->op]))
		return;
	if(t == IR_PTR) {
		/* ptr ± integer offset (bytes) */
		irldpair(S, i->a, 0, 0, i->b, i->sign, 1);
		if(irtemptype(S, i->b) == IR_I32)
			irext(Rcx, IR_I32, i->sign);
		sixreg(iop[i->op], 8, Rax, Rcx);
		irst(S, i->dst, Rax);
		return;
	}
	w = iropw(t);
	switch(i->op) {
	case IR_DIV:
	case IR_MOD:
		irldpair(S, i->a, i->sign, 1, i->b, i->sign, 1);
		if(irnarrow(t))
			w = 8;	/* extended above; 64-bit division is exact */
		if(i->sign == IR_SIGNED) {
			sixinst(ACWD, w);
			sixreg(AIDIV, w, Rcx, Rcx);
		} else {
			zero_gpr(4, Rdx);
			sixreg(ADIV, w, Rcx, Rcx);
		}
		irst(S, i->dst, i->op == IR_DIV ? Rax : Rdx);
		return;
	case IR_SHL:
		irldpair(S, i->a, 0, 0, i->b, 0, 0);
		sixreg(ASHL, w, Rax, Rax);
		irst(S, i->dst, Rax);
		return;
	case IR_SHR:
		irldpair(S, i->a, i->sign, 1, i->b, 0, 0);
		if(irnarrow(t))
			w = 8;
		sixreg(i->sign == IR_SIGNED ? ASAR : ASHR, w, Rax, Rax);
		irst(S, i->dst, Rax);
		return;
	default:
		irldpair(S, i->a, 0, 0, i->b, 0, 0);
		sixreg(iop[i->op], w, Rax, Rcx);
		irst(S, i->dst, Rax);
		return;
	}
}

/* 2^63 at precision w (4 or 8) into xmm register x, through the scratch word. */
static void
irpow63(IrSel *S, int x, int w)
{
	Inst *in;

	sixconst(AMOV, 8, Rax, w == 4 ? 0x5f000000L : 0x43e0000000000000L);
	in = sixinst(AMOV, 8);
	irmem(&in->dst, Rbp, S->scratch);
	in->src.type = Dreg; in->src.reg = Rax;
	in = sixinst(AMOVSD, w);
	in->dst.type = Dreg; in->dst.reg = x;
	irmem(&in->src, Rbp, S->scratch);
}

/* Conversions to and from fx, through the x87 stack. */
static void
ircastfx(IrSel *S, const IrInst *i, IrType from, IrType to)
{
	long big, done;

	if(from == to) {
		irfld(S, i->a);
		irfstp(S, i->dst);
		return;
	}
	if(to == IR_FX) {
		if(ir_type_is_float(from))
			irx87(AFLD, irwidth(from), Rbp, S->toff[i->a]);
		else {
			/* the integer side's sign extends it to 64 bits; fild is
			 * signed, so an unsigned value with bit 63 set gets 2^64 */
			irldint(S, Rax, i->a, i->sign);
			if(from == IR_I32)
				irext(Rax, IR_I32, i->sign);
			irmovmem0(AMOV, 8, Rax, Rbp, S->scratch);
			irx87(AFILD, 8, Rbp, S->scratch);
			if(from == IR_I64 && i->sign == IR_UNSIGNED) {
				done = newlabel();
				sixconst(AMOV, 8, Rcx, 0);
				sixreg(ACMP, 8, Rax, Rcx);
				sixjump(AJGE, done);
				irflddouble(S, 18446744073709551616.0);
				xop(X_FADDP);
				sixlabel(done);
			}
		}
		irfstp(S, i->dst);
		return;
	}
	irfld(S, i->a);
	if(ir_type_is_float(to)) {
		irx87(AFSTP, irwidth(to), Rbp, S->toff[i->dst]);
		return;
	}
	if(to == IR_I64 && i->sign == IR_UNSIGNED) {
		/* at or above 2^63: subtract it, convert, set bit 63 back */
		big = newlabel();
		done = newlabel();
		irflddouble(S, 9223372036854775808.0);
		xop(X_FUCOMIP);			/* c vs x, pops c: st0 = x */
		sixjump(AJLOS, big);		/* c <= x */
		irx87(AFISTTP, 8, Rbp, S->scratch);
		irmovmem(AMOV, 8, Rax, Rbp, S->scratch, 1);
		sixjump(AJMP, done);
		sixlabel(big);
		irflddouble(S, 9223372036854775808.0);
		xop(X_FSUBP);			/* st0 = x - c */
		irx87(AFISTTP, 8, Rbp, S->scratch);
		irmovmem(AMOV, 8, Rax, Rbp, S->scratch, 1);
		sixconst(AMOV, 8, Rcx, (long)0x8000000000000000ULL);
		sixreg(AXOR, 8, Rax, Rcx);
		sixlabel(done);
	} else {
		irx87(AFISTTP, 8, Rbp, S->scratch);	/* truncating, as C casts */
		irmovmem(AMOV, 8, Rax, Rbp, S->scratch, 1);
	}
	irst(S, i->dst, Rax);
}

static void
ircast(IrSel *S, const IrInst *i)
{
	IrType from, to;
	long big, end;
	int fw4, tw;

	from = irtemptype(S, i->a);
	to = i->type;
	if(from == IR_FX || to == IR_FX) {
		ircastfx(S, i, from, to);
		return;
	}
	if(from == to) {
		if(ir_type_is_float(to)) {
			irldx(S, Xmm0, i->a);
			irstx(S, i->dst, Xmm0);
		} else {
			irld(S, Rax, i->a);
			irst(S, i->dst, Rax);
		}
		return;
	}
	if(!ir_type_is_float(from) && !ir_type_is_float(to)) {
		irld(S, Rax, i->a);
		if(irwidth(to) > irwidth(from))
			irext(Rax, from, i->sign);
		irst(S, i->dst, Rax);
		return;
	}
	if(ir_type_is_float(from) && ir_type_is_float(to)) {
		irldx(S, Xmm0, i->a);
		sixreg(from == IR_F32 ? ACVTSS2SD : ACVTSD2SS, 0, Xmm0, Xmm0);
		irstx(S, i->dst, Xmm0);
		return;
	}
	tw = irwidth(to);
	if(!ir_type_is_float(from)) {
		/* integer -> float: the integer side's sign extends it to 64 bits */
		irldint(S, Rax, i->a, i->sign);
		if(from == IR_I32)
			irext(Rax, IR_I32, i->sign);
		if(from == IR_I64 && i->sign == IR_UNSIGNED) {
			/* above 2^63: halve with the low bit kept sticky, double back */
			big = newlabel();
			end = newlabel();
			sixconst(AMOV, 8, Rcx, 0);
			sixreg(ACMP, 8, Rax, Rcx);
			sixjump(AJLT, big);
			sixreg(tw == 4 ? ACVTSI2SS : ACVTSI2SD, 8, Xmm0, Rax);
			sixjump(AJMP, end);
			sixlabel(big);
			sixreg(AMOV, 8, Rdx, Rax);
			sixconst(AMOV, 8, Rcx, 1);
			sixreg(AAND, 8, Rdx, Rcx);
			sixreg(ASHR, 8, Rax, Rax);
			sixreg(AOR, 8, Rax, Rdx);
			sixreg(tw == 4 ? ACVTSI2SS : ACVTSI2SD, 8, Xmm0, Rax);
			sixreg(AADDSD, tw, Xmm0, Xmm0);
			sixlabel(end);
		} else
			sixreg(tw == 4 ? ACVTSI2SS : ACVTSI2SD, 8, Xmm0, Rax);
		irstx(S, i->dst, Xmm0);
		return;
	}
	/* float -> integer, truncating; the result's sign picks the range */
	fw4 = irwidth(from) == 4;
	irldx(S, Xmm0, i->a);
	if(to == IR_I64 && i->sign == IR_UNSIGNED) {
		big = newlabel();
		end = newlabel();
		irpow63(S, Xmm1, irwidth(from));
		sixreg(AUCOMISD, irwidth(from), Xmm0, Xmm1);
		sixjump(AJHIS, big);
		sixreg(fw4 ? ACVTTSS2SI : ACVTTSD2SI, 8, Rax, Xmm0);
		sixjump(AJMP, end);
		sixlabel(big);
		sixreg(ASUBSD, irwidth(from), Xmm0, Xmm1);
		sixreg(fw4 ? ACVTTSS2SI : ACVTTSD2SI, 8, Rax, Xmm0);
		sixconst(AMOV, 8, Rcx, (long)0x8000000000000000ULL);
		sixreg(AXOR, 8, Rax, Rcx);
		sixlabel(end);
	} else
		sixreg(fw4 ? ACVTTSS2SI : ACVTTSD2SI, 8, Rax, Xmm0);
	irst(S, i->dst, Rax);
}

/*
 * The current thread's address of a thread-local variable into RAX:
 * __alef_tlsaddr - local-exec when this object defines it
 * and ends up in the executable, initial-exec otherwise.
 */
static void
irtlsaddr(char *tname)
{
	static unsigned char le[] = {
		0x64, 0x48, 0x8b, 0x04, 0x25, 0, 0, 0, 0,	/* mov %fs:0, %rax */
		0x48, 0x8d, 0x80, 0, 0, 0, 0,			/* lea tpoff(%rax), %rax */
	};
	static unsigned char ie[] = {
		0x64, 0x48, 0x8b, 0x04, 0x25, 0, 0, 0, 0,	/* mov %fs:0, %rax */
		0x48, 0x03, 0x05, 0, 0, 0, 0,			/* add sym@gottpoff(%rip), %rax */
	};
	int useie;
	Inst *in;

	useie = (curopts->pic != 0 && curopts->pie == 0) ||
		(curopts->object && !tlsdefinedhere(tname));
	in = sixinst(ARAW, 0);
	in->raw = malloc(sizeof le);
	memmove(in->raw, useie ? ie : le, sizeof le);
	in->nraw = sizeof le;
	in->rrel = malloc(sizeof(Reloc));
	in->rrel[0].name = strdup(tname);
	in->rrel[0].type = useie ? RelGotTpoff32 : RelTpoff32;
	in->rrel[0].offset = 12;
	in->nrrel = 1;
}

/*
 * Slot offsets of the last function selected without a frame owner: its
 * `par` arms, selected right after it, address its slots from its RBP.
 */
static const IrFunction *irowner;
static long *irownersoff;

static long
irownerslot(const IrFunction *owner, int slot)
{
	if(owner != irowner || irownersoff == nil)
		fatal("native backend: par arm selected away from its function");
	return irownersoff[slot];
}

static void
iraddress(IrSel *S, const IrInst *i)
{
	const IrGlobal *g;
	Inst *in, *in2;
	long addr;

	if(i->slotowner != nil) {
		/* a `par` arm's local: the owner's slot in its frame */
		irld(S, Rax, i->a);
		sixconst(AMOV, 8, Rcx, irownerslot(i->slotowner, i->slot));
		sixreg(AADD, 8, Rax, Rcx);
	} else if(i->slot != IR_NONE) {
		in = sixinst(ALEA, 8);
		in->dst.type = Dreg; in->dst.reg = Rax;
		irmem(&in->src, Rbp, S->soff[i->slot]);
	} else if(i->callee != nil) {
		in = sixinst(ALEAPC, 8);
		in->dst.type = Dreg; in->dst.reg = Rax;
		in->src.type = Dlabel; in->src.ival = funclabel(i->callee->name);
	} else {
		g = i->global;
		if(g->tls)
			irtlsaddr(g->name);
		else if(g->linkage != IR_EXTERN) {
			/* this unit's: laid out here */
			addr = globaladdr(g);
			in = sixconst(AMOV, 8, Rax, 0);
			dataref(&in->src, globals[globalbyname(g->name)].name, addr);
		} else {
			/* another unit's: the link resolves it; dynamic data goes
			 * through its GOT slot */
			in = sixinst(AMOV, 8);
			in->dst.type = Dreg; in->dst.reg = Rax;
			in->src.type = Dconst; in->src.sym = strdup(g->name);
			if(!curopts->staticlibc && dyndataglobal(g->name)) {
				in2 = sixinst(AMOV, 8);
				in2->dst.type = Dreg; in2->dst.reg = Rax;
				irmem(&in2->src, Rax, 0);
			}
		}
	}
	irst(S, i->dst, Rax);
}

static void
irload(IrSel *S, const IrInst *i)
{
	Inst *in;
	Adres m;
	int r;

	if((r = irslotreg(S, i->a)) >= 0) {
		sixreg(AMOV, 8, Rax, r);
		irst(S, i->dst, Rax);
		return;
	}
	memset(&m, 0, sizeof m);
	iraddrmem(S, i->a, Rcx, &m);
	if(i->type == IR_FX) {
		in = sixinst(AFLD, 16);
		in->src = m;
		irfstp(S, i->dst);
		return;
	}
	r = ir_type_is_float(i->type);
	in = sixinst(r ? AMOVSD : AMOV, irwidth(i->type));
	in->dst.type = Dreg; in->dst.reg = r ? Xmm0 : Rax;
	in->src = m;
	if(r)
		irstx(S, i->dst, Xmm0);
	else
		irst(S, i->dst, Rax);
}

static void
irstore(IrSel *S, const IrInst *i)
{
	Inst *in;
	Adres m;
	int r;

	if((r = irslotreg(S, i->a)) >= 0) {
		irld(S, r, i->b);
		return;
	}
	memset(&m, 0, sizeof m);
	iraddrmem(S, i->a, Rcx, &m);
	if(i->type == IR_FX) {
		irfld(S, i->b);
		in = sixinst(AFSTP, 16);
		in->dst = m;
		return;
	}
	r = ir_type_is_float(i->type);
	if(r)
		irldx(S, Xmm0, i->b);
	else
		irld(S, Rax, i->b);
	in = sixinst(r ? AMOVSD : AMOV, irwidth(i->type));
	in->dst = m;
	in->src.type = Dreg; in->src.reg = r ? Xmm0 : Rax;
}

/*
 * System V eightbyte classes of a by-value aggregate: 0 when it is MEMORY class - over 16 bytes or described by
 * size alone - else the number of eightbytes, each IrInt or IrSse.
 */
enum { IrClsNone, IrClsInt, IrClsSse };

static int
irclassify(const IrAggregate *a, int cls[2])
{
	int k, j, lo, hi, c, n;

	cls[0] = cls[1] = IrClsNone;
	if(a->size == 0 || a->size > 16 || a->nfields == 0)
		return 0;
	for(k = 0; k < a->nfields; k++) {
		if(a->fields[k].type == IR_FX)
			return 0;	/* X87 class: in memory */
		c = ir_type_is_float(a->fields[k].type) ? IrClsSse : IrClsInt;
		lo = a->fields[k].offset / 8;
		hi = (a->fields[k].offset + irwidth(a->fields[k].type) - 1) / 8;
		for(j = lo; j <= hi && j < 2; j++)
			if(c == IrClsInt || cls[j] == IrClsNone)
				cls[j] = c;
	}
	n = (int)((a->size + 7) / 8);
	for(j = 0; j < n; j++)
		if(cls[j] == IrClsNone)
			cls[j] = IrClsInt;
	return n;
}

/* Width read for eightbyte j of an n-byte aggregate. */
static int
irtail(unsigned long size, int j)
{
	long rem;

	rem = (long)size - 8L*j;
	if(rem > 4)
		return 8;
	if(rem > 2)
		return 4;
	return rem == 2 ? 2 : 1;
}

void
irmovmem(int op, int width, int reg, int base, long off, int load)
{
	Inst *in;

	in = sixinst(op, width);
	if(load) {
		in->dst.type = Dreg; in->dst.reg = reg;
		irmem(&in->src, base, off);
	} else {
		irmem(&in->dst, base, off);
		in->src.type = Dreg; in->src.reg = reg;
	}
}

/* Store the low `rem` bytes of GP `reg` at [base+off], never beyond. */
static void
irstorebytes(int base, long off, int reg, long rem)
{
	int w;

	while(rem > 0) {
		w = rem >= 8 ? 8 : rem >= 4 ? 4 : rem >= 2 ? 2 : 1;
		irmovmem(AMOV, w, reg, base, off, 0);
		off += w;
		rem -= w;
		if(rem > 0) {
			sixconst(AMOV, 8, Rcx, w * 8);
			sixreg(ASHR, 8, reg, reg);
		}
	}
}

/* Copy `size` bytes from [src] to [dst] through RAX. */
static void
irmemcpy(int dst, int src, unsigned long size)
{
	unsigned long off;
	int w;

	for(off = 0; off < size; off += w) {
		w = size - off >= 8 ? 8 : size - off >= 4 ? 4 : size - off >= 2 ? 2 : 1;
		irmovmem(AMOV, w, Rax, src, (long)off, 1);
		irmovmem(AMOV, w, Rax, dst, (long)off, 0);
	}
}

/*
 * System V va_list: { u32 gp_offset; u32 fp_offset; void *overflow_arg_area;
 * void *reg_save_area; } - registers spill to a 176-byte area (6 GP words,
 * then 8 XMM slots of 16 bytes) in the prologue of a function that calls
 * va_start.
 */
static void
irvastart(IrSel *S, const IrInst *i)
{
	Inst *in;

	irld(S, Rcx, i->a);
	sixconst(AMOV, 4, Rax, 8L*S->vagp);
	irmovmem(AMOV, 4, Rax, Rcx, 0, 0);
	sixconst(AMOV, 4, Rax, 48 + 16L*S->vafp);
	irmovmem(AMOV, 4, Rax, Rcx, 4, 0);
	in = sixinst(ALEA, 8);
	in->dst.type = Dreg; in->dst.reg = Rax;
	irmem(&in->src, Rbp, 16 + 8L*S->vastk);
	irmovmem(AMOV, 8, Rax, Rcx, 8, 0);
	in = sixinst(ALEA, 8);
	in->dst.type = Dreg; in->dst.reg = Rax;
	irmem(&in->src, Rbp, S->vasave);
	irmovmem(AMOV, 8, Rax, Rcx, 16, 0);
}

/*
 * va_arg of an aggregate (System V): a register-class one comes from the
 * register save area when all its eightbytes still fit there, else - and
 * a MEMORY-class one always - from the overflow area.  R9 = ap, R10 =
 * the save area, R11 = the destination.
 */
static void
irvaargagg(IrSel *S, const IrInst *i)
{
	const IrAggregate *a;
	int n, cls[2], j, ni, ns, ki, ks;
	long over, done, rem;

	a = i->agg;
	n = irclassify(a, cls);
	over = newlabel();
	done = newlabel();
	irld(S, R9, i->a);
	irld(S, R11, i->b);
	ni = ns = 0;
	for(j = 0; j < n; j++)
		cls[j] == IrClsSse ? ns++ : ni++;
	if(n > 0) {
		if(ni > 0) {
			irmovmem(AMOV, 4, Rax, R9, 0, 1);
			sixconst(AMOV, 4, Rdx, 48 - 8L*ni);
			sixreg(ACMP, 4, Rax, Rdx);
			sixjump(AJHI, over);
		}
		if(ns > 0) {
			irmovmem(AMOV, 4, Rax, R9, 4, 1);
			sixconst(AMOV, 4, Rdx, 176 - 16L*ns);
			sixreg(ACMP, 4, Rax, Rdx);
			sixjump(AJHI, over);
		}
		irmovmem(AMOV, 8, R10, R9, 16, 1);
		ki = ks = 0;
		for(j = 0; j < n; j++) {
			rem = (long)a->size - 8L*j;
			if(rem > 8)
				rem = 8;
			irmovmem(AMOV, 4, Rax, R9, cls[j] == IrClsSse ? 4 : 0, 1);
			sixreg(AMOV, 8, Rdx, R10);
			sixreg(AADD, 8, Rdx, Rax);
			if(cls[j] == IrClsSse) {
				irmovmem(AMOVSD, rem <= 4 ? 4 : 8, Xmm0, Rdx, 16L*ks++, 1);
				irmovmem(AMOVSD, rem <= 4 ? 4 : 8, Xmm0, R11, 8L*j, 0);
			} else {
				irmovmem(AMOV, 8, R8, Rdx, 8L*ki++, 1);
				irstorebytes(R11, 8L*j, R8, rem);
			}
		}
		if(ni > 0) {
			irmovmem(AMOV, 4, Rax, R9, 0, 1);
			sixconst(AMOV, 4, Rdx, 8L*ni);
			sixreg(AADD, 4, Rax, Rdx);
			irmovmem(AMOV, 4, Rax, R9, 0, 0);
		}
		if(ns > 0) {
			irmovmem(AMOV, 4, Rax, R9, 4, 1);
			sixconst(AMOV, 4, Rdx, 16L*ns);
			sixreg(AADD, 4, Rax, Rdx);
			irmovmem(AMOV, 4, Rax, R9, 4, 0);
		}
		sixjump(AJMP, done);
	}
	sixlabel(over);
	irmovmem(AMOV, 8, Rsi, R9, 8, 1);
	if(a->align > 8) {
		sixconst(AMOV, 8, Rax, 15);
		sixreg(AADD, 8, Rsi, Rax);
		sixconst(AMOV, 8, Rax, -16);
		sixreg(AAND, 8, Rsi, Rax);
	}
	sixreg(AMOV, 8, Rdi, R11);
	irmemcpy(Rdi, Rsi, a->size);
	sixconst(AMOV, 8, Rax, (long)((a->size + 7) & ~7UL));
	sixreg(AADD, 8, Rsi, Rax);
	irmovmem(AMOV, 8, Rsi, R9, 8, 0);
	sixlabel(done);
}

static void
irvaarg(IrSel *S, const IrInst *i)
{
	long over, done;
	int flt;

	if(i->agg != nil) {
		irvaargagg(S, i);
		return;
	}

	if(i->type == IR_FX) {
		/* always in the overflow area, 16-byte aligned */
		irld(S, Rcx, i->a);
		irmovmem(AMOV, 8, Rdx, Rcx, 8, 1);
		sixconst(AMOV, 8, Rax, 15);
		sixreg(AADD, 8, Rdx, Rax);
		sixconst(AMOV, 8, Rax, -16);
		sixreg(AAND, 8, Rdx, Rax);
		irx87(AFLD, 16, Rdx, 0);
		sixconst(AMOV, 8, Rax, 16);
		sixreg(AADD, 8, Rdx, Rax);
		irmovmem(AMOV, 8, Rdx, Rcx, 8, 0);
		irfstp(S, i->dst);
		return;
	}
	flt = ir_type_is_float(i->type);
	over = newlabel();
	done = newlabel();
	irld(S, Rcx, i->a);
	/* in the register save area while the offset is below its end */
	irmovmem(AMOV, 4, Rax, Rcx, flt ? 4 : 0, 1);
	sixconst(AMOV, 4, Rdx, flt ? 176 : 48);
	sixreg(ACMP, 4, Rax, Rdx);
	sixjump(AJHIS, over);
	irmovmem(AMOV, 8, Rdx, Rcx, 16, 1);
	sixreg(AADD, 8, Rdx, Rax);
	if(flt)
		irmovmem(AMOVSD, 8, Xmm0, Rdx, 0, 1);
	else
		irmovmem(AMOV, irwidth(i->type), R8, Rdx, 0, 1);
	sixconst(AMOV, 4, Rdx, flt ? 16 : 8);
	sixreg(AADD, 4, Rax, Rdx);
	irmovmem(AMOV, 4, Rax, Rcx, flt ? 4 : 0, 0);
	sixjump(AJMP, done);
	/* else in the overflow area, one word each */
	sixlabel(over);
	irmovmem(AMOV, 8, Rdx, Rcx, 8, 1);
	if(flt)
		irmovmem(AMOVSD, 8, Xmm0, Rdx, 0, 1);
	else
		irmovmem(AMOV, irwidth(i->type), R8, Rdx, 0, 1);
	sixconst(AMOV, 8, Rax, 8);
	sixreg(AADD, 8, Rdx, Rax);
	irmovmem(AMOV, 8, Rdx, Rcx, 8, 0);
	sixlabel(done);
	if(flt) {
		/* variadic floats arrive promoted to double */
		if(i->type == IR_F32)
			sixreg(ACVTSD2SS, 0, Xmm0, Xmm0);
		irstx(S, i->dst, Xmm0);
	} else
		irst(S, i->dst, R8);
}

static void
irvacopy(IrSel *S, const IrInst *i)
{
	irld(S, Rdi, i->a);
	irld(S, Rsi, i->b);
	irmemcpy(Rdi, Rsi, 24);
}

static void
ircopy(IrSel *S, const IrInst *i)
{
	irld(S, Rdi, i->a);
	irld(S, Rsi, i->b);
	irmemcpy(Rdi, Rsi, i->agg->size);
}

/* Load aggregate `a` at [base] into its eightbyte registers. */
static void
irloadeightbytes(const IrAggregate *a, const int cls[2], int n, int base,
	const int *gp, const int *xmm)
{
	int j, ni, nf;

	ni = nf = 0;
	for(j = 0; j < n; j++) {
		if(cls[j] == IrClsSse)
			irmovmem(AMOVSD, irtail(a->size, j) <= 4 ? 4 : 8, xmm[nf++], base, 8L*j, 1);
		else
			irmovmem(AMOV, irtail(a->size, j), gp[ni++], base, 8L*j, 1);
	}
}

static int irinlineexit(const IrInst*);

typedef struct IrArg IrArg;
struct IrArg {
	int kind;		/* IrAInt, IrAFlt, IrAStk, IrAAgg, IrAAggStk */
	int reg, freg;		/* first GP / XMM register */
	int slot;		/* first stack word */
	int nslots;		/* stack words */
	int n, cls[2];		/* register aggregate: eightbytes */
};
enum { IrAInt, IrAFlt, IrAStk, IrAAgg, IrAAggStk };

static const int irretgp[2] = { Rax, Rdx };
static const int irretxmm[2] = { Xmm0, Xmm1 };

/* System V: integer/pointer arguments in argregs[], floats in XMM0-7,
 * aggregates by eightbyte class, the rest on the stack in order; a
 * MEMORY-class result takes a hidden first argument; AL counts the
 * vector registers. */
static void
ircall(IrSel *S, const IrInst *i)
{
	const IrAggregate *a;
	IrArg *arg;
	int k, j, nint, nflt, nstk, ni, ns, memret, rn, rcls[2], gp[2], xr[2];
	IrType t;
	IrSign sign;
	Inst *in;

	if(irinlineexit(i)) {
		if(i->nargs == 0)
			zero_gpr(4, Rdi);
		else
			irldint(S, Rdi, i->args[0], IR_SIGNED);
		sixconst(AMOV, 4, Rax, 231);	/* exit_group */
		sixinst(ASYSCALL, 0);
		return;
	}
	arg = malloc((i->nargs + 1) * sizeof arg[0]);
	if(arg == nil)
		fatal("native backend: out of memory for a call");
	rn = i->agg != nil ? irclassify(i->agg, rcls) : 0;
	memret = i->agg != nil && rn == 0;
	nint = memret ? 1 : 0;
	nflt = nstk = 0;
	for(k = 0; k < i->nargs; k++) {
		a = i->argaggr != nil ? i->argaggr[k] : nil;
		t = irtemptype(S, i->args[k]);
		arg[k].nslots = 1;
		if(a != nil) {
			arg[k].n = irclassify(a, arg[k].cls);
			ni = ns = 0;
			for(j = 0; j < arg[k].n; j++)
				arg[k].cls[j] == IrClsSse ? ns++ : ni++;
			if(arg[k].n > 0 && nint + ni <= 6 && nflt + ns <= 8) {
				arg[k].kind = IrAAgg;
				arg[k].reg = nint;
				arg[k].freg = nflt;
				nint += ni;
				nflt += ns;
			} else {
				arg[k].kind = IrAAggStk;
				if(a->align > 8 && (nstk & 1))
					nstk++;	/* a 16-byte-aligned argument word */
				arg[k].slot = nstk;
				arg[k].nslots = (int)((a->size + 7) / 8);
				nstk += arg[k].nslots;
			}
		} else if(t == IR_FX) {
			/* X87 class: two stack words, 16-byte aligned */
			if(nstk & 1)
				nstk++;
			arg[k].kind = IrAStk;
			arg[k].slot = nstk;
			arg[k].nslots = 2;
			nstk += 2;
		} else if(ir_type_is_float(t)) {
			if(nflt < 8) {
				arg[k].kind = IrAFlt;
				arg[k].freg = nflt++;
			} else {
				arg[k].kind = IrAStk;
				arg[k].slot = nstk++;
			}
		} else if(nint < 6) {
			arg[k].kind = IrAInt;
			arg[k].reg = nint++;
		} else {
			arg[k].kind = IrAStk;
			arg[k].slot = nstk++;
		}
	}
	if(nstk & 1)
		sixconst(ASUBI, 8, Rsp, 8);
	/* stack words from the last down; padding words are pushed too */
	for(j = nstk - 1; j >= 0; j--) {
		for(k = 0; k < i->nargs; k++)
			if((arg[k].kind == IrAStk || arg[k].kind == IrAAggStk) &&
			   j >= arg[k].slot && j < arg[k].slot + arg[k].nslots)
				break;
		if(k == i->nargs) {
			sixreg(APUSH, 0, Rax, 0);	/* padding: any value */
			continue;
		}
		if(arg[k].kind == IrAAggStk) {
			a = i->argaggr[k];
			irld(S, Rcx, i->args[k]);
			irmovmem(AMOV, irtail(a->size, j - arg[k].slot), Rax, Rcx,
				8L*(j - arg[k].slot), 1);
			sixreg(APUSH, 0, Rax, 0);
			continue;
		}
		t = irtemptype(S, i->args[k]);
		sign = (i->argsigned >> k) & 1 ? IR_SIGNED : IR_UNSIGNED;
		if(t == IR_FX)
			irmovmem(AMOV, 8, Rax, Rbp, S->toff[i->args[k]] + 8L*(j - arg[k].slot), 1);
		else if(ir_type_is_float(t))
			irld(S, Rax, i->args[k]);	/* the slot's bits */
		else
			irldint(S, Rax, i->args[k], sign);
		sixreg(APUSH, 0, Rax, 0);
	}
	for(k = 0; k < i->nargs; k++) {
		sign = (i->argsigned >> k) & 1 ? IR_SIGNED : IR_UNSIGNED;
		switch(arg[k].kind) {
		case IrAInt:
			irldint(S, argregs[arg[k].reg], i->args[k], sign);
			break;
		case IrAFlt:
			irldx(S, floatargregs[arg[k].freg], i->args[k]);
			break;
		case IrAAgg:
			irld(S, R11, i->args[k]);
			irloadeightbytes(i->argaggr[k], arg[k].cls, arg[k].n, R11,
				&argregs[arg[k].reg], &floatargregs[arg[k].freg]);
			break;
		}
	}
	if(memret)
		irld(S, argregs[0], i->b);
	if(i->callee == nil)
		irld(S, R10, i->a);
	sixconst(AMOV, 1, Rax, nflt < 8 ? nflt : 8);
	if(i->tail && nstk == 0 && !memret && !S->ismain && S->f->retaggr == nil) {
		/* Alef `become`: this frame is done - the callee returns for us */
		irrestore(S);
		sixreg(AMOV, 8, Rsp, Rbp);
		sixreg(APOP, 0, Rbp, 0);
		if(i->callee == nil) {
			in = sixinst(AJMPR, 8);
			in->dst.type = Dreg; in->dst.reg = R10;
		} else
			sixjump(AJMP, funclabel(i->callee->name));
		free(arg);
		return;
	}
	if(i->callee == nil) {
		in = sixinst(ACALLR, 0);
		in->dst.type = Dreg; in->dst.reg = R10;
	} else
		sixjump(ACALL, funclabel(i->callee->name));
	if(nstk > 0)
		sixconst(ASUBI, 8, Rsp, -(8L * nstk + ((nstk & 1) ? 8 : 0)));
	free(arg);
	if(i->agg != nil) {
		if(memret)
			return;
		/* RAX/RDX and XMM0/XMM1 in eightbyte order, stored exactly */
		irld(S, R11, i->b);
		ni = ns = 0;
		for(j = 0; j < rn; j++) {
			if(rcls[j] == IrClsSse)
				irmovmem(AMOVSD, irtail(i->agg->size, j) <= 4 ? 4 : 8,
					irretxmm[ns++], R11, 8L*j, 0);
			else {
				gp[0] = irretgp[ni++];
				irstorebytes(R11, 8L*j, gp[0], (long)i->agg->size - 8L*j < 8 ?
					(long)i->agg->size - 8L*j : 8);
			}
		}
		USED(xr);
		return;
	}
	if(i->type == IR_FX) {
		/* st0; a discarded long double result still has to be popped */
		if(i->dst != IR_NONE)
			irfstp(S, i->dst);
		else
			xop(X_FPOP);
		return;
	}
	if(i->dst == IR_NONE)
		return;
	if(ir_type_is_float(i->type))
		irstx(S, i->dst, Xmm0);
	else
		irst(S, i->dst, Rax);
}

static void
irreturn(IrSel *S, const IrInst *i)
{
	IrType t;
	Inst *in;
	int n, cls[2];

	if(S->f->retaggr != nil) {
		n = irclassify(S->f->retaggr, cls);
		if(n == 0) {
			/* MEMORY class: into the caller's buffer, whose address returns */
			irld(S, Rsi, i->a);
			in = sixinst(AMOV, 8);
			in->dst.type = Dreg; in->dst.reg = Rdi;
			irmem(&in->src, Rbp, S->sret);
			irmemcpy(Rdi, Rsi, S->f->retaggr->size);
			in = sixinst(AMOV, 8);
			in->dst.type = Dreg; in->dst.reg = Rax;
			irmem(&in->src, Rbp, S->sret);
		} else {
			irld(S, R11, i->a);
			irloadeightbytes(S->f->retaggr, cls, n, R11, irretgp, irretxmm);
		}
		sixjump(AJMP, S->epilogue);
		return;
	}
	if(i->a != IR_NONE) {
		t = irtemptype(S, i->a);
		if(t == IR_FX)
			irfld(S, i->a);		/* returned in st0 */
		else if(ir_type_is_float(t))
			irldx(S, Xmm0, i->a);
		else
			irldint(S, Rax, i->a, S->f->retsign);
	}
	sixjump(AJMP, S->epilogue);
}

/* RSP moves down by the size rounded to 16; the IR path addresses its
 * frame through RBP, so nothing else moves with it (OVLA). */
static void
iralloca(IrSel *S, const IrInst *i)
{
	irldint(S, Rax, i->a, IR_UNSIGNED);
	if(irtemptype(S, i->a) == IR_I32)
		irext(Rax, IR_I32, IR_UNSIGNED);
	sixconst(AMOV, 8, Rcx, 15);
	sixreg(AADD, 8, Rax, Rcx);
	sixconst(AMOV, 8, Rcx, -16);
	sixreg(AAND, 8, Rax, Rcx);
	sixreg(ASUB, 8, Rsp, Rax);
	irst(S, i->dst, Rsp);
}

static void
irneg(IrSel *S, const IrInst *i)
{
	if(i->type == IR_FX) {
		irfld(S, i->a);
		xop(X_FCHS);
		irfstp(S, i->dst);
		return;
	}
	if(ir_type_is_float(i->type)) {
		/* flip the sign bit: -0.0 stays distinct */
		sixconst(AMOV, 8, Rax, i->type == IR_F32 ? 0x80000000L : (long)0x8000000000000000ULL);
		irmovmem0(AMOV, 8, Rax, Rbp, S->scratch);
		irmovmem(AMOVSD, 8, Xmm1, Rbp, S->scratch, 1);
		irldx(S, Xmm0, i->a);
		sixreg(AXORPD, 8, Xmm0, Xmm1);
		irstx(S, i->dst, Xmm0);
		return;
	}
	irld(S, Rcx, i->a);
	sixconst(AMOV, 8, Rax, 0);
	sixreg(ASUB, iropw(i->type), Rax, Rcx);
	irst(S, i->dst, Rax);
}

/* A case value as the signed integer of its type's width. */
static long
ircaseval(uint64_t v, IrType t)
{
	int bits;

	bits = irwidth(t) * 8;
	if(bits < 64 && ((v >> (bits - 1)) & 1))
		v |= ~(uint64_t)0 << bits;
	return (long)v;
}

/*
 * An i32/i64 switch with at least
 * Minjumpcases cases spanning at most twice their count jumps through a
 * table of near JMPs; anything else compares in case order.
 */
static void
irswitch(IrSel *S, const IrInst *i)
{
	long targets[Maxswitchslots], min, max, v, tablelbl, miss;
	IrType t;
	int k, w, dense;
	Inst *in;

	t = irtemptype(S, i->a);
	w = irwidth(t);
	miss = irlabel(S, i->target[0]);
	irld(S, Rax, i->a);
	dense = (w == 4 || w == 8) && i->ncases >= Minjumpcases;
	min = max = 0;
	for(k = 0; dense && k < i->ncases; k++) {
		v = ircaseval(i->cases[k], t);
		if(k == 0 || v < min)
			min = v;
		if(k == 0 || v > max)
			max = v;
	}
	if(dense && (min < -2147483647L-1 || min > 2147483647L ||
	   max > min+Maxswitchslots-1 || max-min+1 > 2L*i->ncases))
		dense = 0;
	if(dense) {
		if(min != 0)
			sixconst(ASUBI, w, Rax, min);
		sixconst(AMOV, w, Rcx, max-min);
		sixreg(ACMP, w, Rax, Rcx);
		sixjump(AJHI, miss);
		sixconst(AMOV, w, Rcx, 5);
		sixreg(AIMUL, w, Rax, Rcx);
		tablelbl = newlabel();
		in = sixinst(ALEAPC, 8);
		in->dst.type = Dreg; in->dst.reg = Rcx;
		in->src.type = Dlabel; in->src.ival = tablelbl;
		sixreg(AADD, 8, Rax, Rcx);
		in = sixinst(AJMPR, 8);
		in->dst.type = Dreg; in->dst.reg = Rax;
		for(v = min; v <= max; v++)
			targets[v-min] = miss;
		for(k = 0; k < i->ncases; k++)
			targets[ircaseval(i->cases[k], t)-min] = irlabel(S, i->casetargets[k]);
		sixlabel(tablelbl);
		for(v = min; v <= max; v++)
			sixjump(AJMP, targets[v-min]);
		return;
	}
	if(irnarrow(t))
		irext(Rax, t, IR_UNSIGNED);
	for(k = 0; k < i->ncases; k++) {
		sixconst(AMOV, 8, Rcx, irnarrow(t) ? (long)i->cases[k] : ircaseval(i->cases[k], t));
		sixreg(ACMP, irnarrow(t) ? 8 : iropw(t), Rax, Rcx);
		sixjump(AJEQ, irlabel(S, i->casetargets[k]));
	}
	sixjump(AJMP, miss);
}

static void
irbranch(IrSel *S, const IrInst *i)
{
	IrType t;

	t = irldint(S, Rax, i->a, IR_UNSIGNED);
	sixconst(ACMP, irnarrow(t) ? 8 : iropw(t), Rax, 0);
	ircondjump(S, i, AJNE, AJEQ);
}

/* An integer CMP whose one use is the BRANCH right after it: cmp, jcc. */
static void
ircmpbranch(IrSel *S, const IrInst *c, const IrInst *br)
{
	IrSign sign;

	sign = c->pred == IR_EQ || c->pred == IR_NE ? IR_UNSIGNED : c->sign;
	ircmpint(S, c, sign);
	ircondjump(S, br, irjcc(c->pred, sign), irjcc(irnotpred(c->pred), sign));
}

static void
irconst(IrSel *S, const IrInst *i)
{
	union { double d; float f; uvlong u; uint u32; } v;
	uvlong lo, hi;
	int k;

	if(i->type == IR_FX) {
		if(i->fxbits == nil) {
			irflddouble(S, i->fimm);
			irfstp(S, i->dst);
			return;
		}
		lo = hi = 0;
		for(k = 7; k >= 0; k--)
			lo = lo << 8 | i->fxbits[k];
		for(k = 15; k >= 8; k--)
			hi = hi << 8 | i->fxbits[k];
		sixconst(AMOV, 8, Rax, (long)lo);
		irmovmem0(AMOV, 8, Rax, Rbp, S->toff[i->dst]);
		sixconst(AMOV, 8, Rax, (long)hi);
		irmovmem0(AMOV, 8, Rax, Rbp, S->toff[i->dst] + 8);
		return;
	}
	if(i->type == IR_F64) {
		v.d = i->fimm;
		sixconst(AMOV, 8, Rax, (long)v.u);
	} else if(i->type == IR_F32) {
		v.u = 0;
		v.f = (float)i->fimm;
		sixconst(AMOV, 8, Rax, (long)v.u32);
	} else
		sixconst(AMOV, 8, Rax, (long)i->imm);
	irst(S, i->dst, Rax);
}

/*
 * Inline asm (constraint letters as described above).  Operands are loaded
 * from their frame words straight into the registers they get, so there
 * is no ordering problem; outputs are stored back through their
 * addresses.  Callee-saved registers are refused: the IR path saves none.
 */
typedef struct IrAop IrAop;
struct IrAop {
	int kind;	/* Akreg, Akimm, Akmem, Akxmm, Akst0, Akst1, Aknone */
	int reg;
	int width;
	int isout, rw, tie, preload;
};

static int
ircalleesaved(int r)
{
	return r == Rbx || r == Rsp || r == Rbp || r >= R12;
}

/* Assign every operand; 0 when this asm cannot be selected. */
static int
irasmplan(const IrSel *S, const IrAsm *x, IrAop *op)
{
	int used[Nreg6], pool[9], i, k, nop, nxmm, hasfp;
	const IrAsmOperand *o;
	char *c;

	nop = x->nout + x->nin;
	if(nop > 30)
		return 0;
	memset(used, 0, sizeof used);
	memset(op, 0, (nop + 1) * sizeof op[0]);
	for(i = 0; i < x->nclobbers; i++) {
		k = asmregnamed(x->clobbers[i]);
		if(k >= 0) {
			if(ircalleesaved(k))
				return 0;
			used[k] = 1;
		}
	}
	nxmm = hasfp = 0;
	for(i = 0; i < nop; i++) {
		int fixed, anyreg, mem, imm;

		o = &x->ops[i];
		op[i].isout = i < x->nout;
		op[i].tie = -1;
		op[i].kind = -1;
		fixed = -1;
		anyreg = mem = imm = 0;
		for(c = o->constraint; *c; c++) {
			if(*c == '=' || *c == '&' || *c == '%')
				;
			else if(*c == '+')
				op[i].rw = 1;
			else if(*c >= '0' && *c <= '9')
				op[i].tie = *c - '0';
			else if(asmfixedreg(*c) >= 0) {
				if(fixed < 0)
					fixed = asmfixedreg(*c);
			} else if(strchr("rqRQg", *c))
				anyreg = 1;
			else if(*c == 't')
				op[i].kind = Akst0;
			else if(*c == 'u')
				op[i].kind = Akst1;
			else if(*c == 'x')
				op[i].kind = Akxmm;
			else if(*c == 'X')
				op[i].kind = Aknone;
			else if(strchr("moV", *c))
				mem = 1;
			else if(strchr("inN", *c))
				imm = 1;
			else
				return 0;
		}
		if(op[i].kind == Akst0 || op[i].kind == Akst1) {
			if(!ir_type_is_float(o->type))
				return 0;
			hasfp = 1;
			continue;
		}
		if(op[i].kind == Akxmm) {
			if(o->type != IR_F32 && o->type != IR_F64)
				return 0;
			hasfp = 1;
			continue;
		}
		if(op[i].kind == Aknone) {
			hasfp = 1;
			continue;
		}
		if(ir_type_is_float(o->type))
			return 0;
		op[i].width = irwidth(o->type);
		op[i].reg = -1;
		if(op[i].tie >= 0)
			op[i].kind = Akreg;
		else if(fixed >= 0) {
			if(ircalleesaved(fixed))
				return 0;
			op[i].kind = Akreg;
			op[i].reg = fixed;
			used[fixed] = 1;
		} else if(anyreg && !op[i].isout && o->pinreg != nil &&
			  asmregnamed(o->pinreg) >= 0) {
			/* a register-pinned local */
			fixed = asmregnamed(o->pinreg);
			if(ircalleesaved(fixed))
				return 0;
			op[i].kind = Akreg;
			op[i].reg = fixed;
			used[fixed] = 1;
		} else if(imm && !op[i].isout && o->isconst)
			op[i].kind = Akimm;
		else if(anyreg)
			op[i].kind = Akreg;
		else if(mem && o->addr != IR_NONE)
			op[i].kind = Akmem;
		else
			return 0;
		if((op[i].kind == Akreg || op[i].kind == Akmem) && op[i].isout && o->addr == IR_NONE)
			return 0;
	}
	pool[0] = Rax; pool[1] = Rcx; pool[2] = Rdx; pool[3] = Rsi; pool[4] = Rdi;
	pool[5] = R8; pool[6] = R9; pool[7] = R10; pool[8] = R11;
	if(hasfp)
		used[R11] = 1;	/* the base for storing float outputs */
	for(i = 0; i < nop; i++) {
		if(op[i].kind == Akxmm) {
			if(nxmm >= 8)
				return 0;
			op[i].reg = nxmm++;
			continue;
		}
		if(op[i].kind != Akreg && op[i].kind != Akmem)
			continue;
		if(op[i].reg >= 0 || op[i].tie >= 0)
			continue;
		for(k = 0; k < 9 && used[pool[k]]; k++)
			;
		if(k == 9)
			return 0;
		op[i].reg = pool[k];
		used[pool[k]] = 1;
	}
	for(i = 0; i < nop; i++) {
		if(op[i].tie < 0)
			continue;
		if(op[i].tie >= nop || op[op[i].tie].reg < 0 || op[op[i].tie].kind != Akreg)
			return 0;
		op[i].reg = op[op[i].tie].reg;
		op[i].kind = Akreg;
	}
	for(i = 0; i < nop; i++) {
		op[i].preload = op[i].kind == Akmem ||
			(op[i].kind == Akreg && (!op[i].isout || op[i].rw));
		if(op[i].tie >= 0)
			op[i].preload = !op[i].isout;
		if(op[i].preload && op[i].kind == Akreg && x->ops[i].value == IR_NONE)
			return 0;
		if(!op[i].isout || op[i].rw)
			if((op[i].kind == Akxmm || op[i].kind == Akst0 || op[i].kind == Akst1) &&
			   x->ops[i].value == IR_NONE)
				return 0;
	}
	USED(S);
	return 1;
}

static void
irasmtext(char *out, int cap, const IrAsmOperand *o, const IrAop *a, int mod)
{
	char tmp[64];
	int w;

	switch(a->kind) {
	case Akimm:
		snprint(tmp, sizeof tmp, "$%lld", (vlong)o->constval);
		break;
	case Akmem:
		snprint(tmp, sizeof tmp, "(%%%s)", asmrn64[a->reg]);
		break;
	case Akst0:
		snprint(tmp, sizeof tmp, "%%st");
		break;
	case Akst1:
		snprint(tmp, sizeof tmp, "%%st(1)");
		break;
	case Akxmm:
		snprint(tmp, sizeof tmp, "%%xmm%d", a->reg);
		break;
	case Aknone:
		tmp[0] = 0;
		break;
	default:
		w = a->width;
		if(mod == 'k') w = 4;
		else if(mod == 'w') w = 2;
		else if(mod == 'b') w = 1;
		else if(mod == 'q') w = 8;
		snprint(tmp, sizeof tmp, "%%%s", asmregname(a->reg, w));
	}
	if(strlen(out) + strlen(tmp) + 1 >= (size_t)cap)
		fatal("native backend: inline asm template too large");
	strcat(out, tmp);
}

/* A float operand onto the x87 stack. */
static void
irasmfld(IrSel *S, const IrAsmOperand *o)
{
	if(o->type == IR_FX)
		irfld(S, o->value);
	else
		irx87(AFLD, irwidth(o->type), Rbp, S->toff[o->value]);
}

static void
irasm(IrSel *S, const IrInst *ins)
{
	const IrAsm *x;
	const IrAsmOperand *o;
	IrAop op[32];
	char text[4096], *t;
	static unsigned char code[4096];
	Obj6Sym syms[32];
	Obj6Reloc relocs[32];
	int nop, i, j, pass, nsyms, nrelocs, len, mod, idx;
	Inst *in;

	x = ins->asmx;
	nop = x->nout + x->nin;
	if(!irasmplan(S, x, op))
		fatal("native backend: inline asm selected without a plan");
	/* x87 inputs: st1 ('u') pushed first, so 't' ends in st0 */
	for(pass = 1; pass >= 0; pass--)
		for(i = 0; i < nop; i++)
			if(op[i].kind == (pass == 0 ? Akst0 : Akst1) && (!op[i].isout || op[i].rw))
				irasmfld(S, &x->ops[i]);
	for(i = 0; i < nop; i++) {
		o = &x->ops[i];
		if(op[i].kind == Akxmm && (!op[i].isout || op[i].rw))
			irldx(S, op[i].reg, o->value);
		else if(op[i].preload && op[i].kind == Akmem)
			irld(S, op[i].reg, o->addr);
		else if(op[i].preload)
			irldint(S, op[i].reg, o->value, o->sign);
	}
	text[0] = 0;
	for(t = x->tmpl; *t; t++) {
		if(*t == ';') {
			strcat(text, "\n");
			continue;
		}
		if(*t != '%') {
			char one[2];

			one[0] = *t;
			one[1] = 0;
			if(strlen(text) + 2 >= sizeof text)
				fatal("native backend: inline asm template too large");
			strcat(text, one);
			continue;
		}
		t++;
		if(*t == '%') {
			strcat(text, "%");
			continue;
		}
		mod = 0;
		if(*t == 'k' || *t == 'w' || *t == 'b' || *t == 'q')
			mod = *t++;
		if(*t == '[') {
			char nm[64];

			j = 0;
			for(t++; *t && *t != ']' && j < 63; t++)
				nm[j++] = *t;
			nm[j] = 0;
			idx = -1;
			for(i = 0; i < nop; i++)
				if(x->ops[i].name != nil && strcmp(x->ops[i].name, nm) == 0)
					idx = i;
			if(idx < 0)
				fatal("native backend: unknown symbolic operand [%s] in inline asm", nm);
		} else if(*t >= '0' && *t <= '9') {
			idx = 0;
			while(*t >= '0' && *t <= '9')
				idx = idx*10 + (*t++ - '0');
			t--;
			if(idx >= nop)
				fatal("native backend: %%%d out of range for %d inline asm operands", idx, nop);
		} else
			fatal("native backend: unknown '%%%c' in inline asm template \"%s\"", *t, x->tmpl);
		irasmtext(text, sizeof text, &x->ops[idx], &op[idx], mod);
	}
	nsyms = nrelocs = 0;
	len = as_assemble_text(NativeTarget->arch, "asm inline", text, code, sizeof code,
		syms, 32, &nsyms, relocs, 32, &nrelocs);
	in = sixinst(ARAW, 0);
	in->raw = malloc(len > 0 ? len : 1);
	memmove(in->raw, code, len);
	in->nraw = len;
	if(nrelocs > 0) {
		in->rrel = malloc(nrelocs * sizeof(Reloc));
		for(i = 0; i < nrelocs; i++) {
			if(relocs[i].addend != 0)
				fatal("native backend: inline asm relocation with addend not yet supported");
			in->rrel[i].name = strdup(relocs[i].name);
			in->rrel[i].type = relocs[i].type;
			in->rrel[i].offset = relocs[i].offset;
		}
		in->nrrel = nrelocs;
	}
	/* outputs: GP registers saved first, then float ones stored through
	 * R11, then the GP ones popped and stored */
	for(i = 0; i < x->nout; i++)
		if(op[i].kind == Akreg)
			sixreg(APUSH, 0, op[i].reg, 0);
	for(i = 0; i < x->nout; i++) {
		o = &x->ops[i];
		if(op[i].kind == Akxmm) {
			irld(S, R11, o->addr);
			irmovmem(AMOVSD, irwidth(o->type), op[i].reg, R11, 0, 0);
		} else if(op[i].kind == Akst0) {
			irld(S, R11, o->addr);
			irx87(AFSTP, irwidth(o->type), R11, 0);
		}
	}
	for(i = x->nout - 1; i >= 0; i--)
		if(op[i].kind == Akreg) {
			sixreg(APOP, 0, Rax, 0);
			irld(S, Rcx, x->ops[i].addr);
			irmovmem(AMOV, op[i].width, Rax, Rcx, 0, 0);
		}
}

/* Callees handled inline rather than called; `_exit` is inlined below. */
static int
irspecialcallee(const char *name)
{
	return strcmp(name, "__alef_tlsaddr") == 0 || strcmp(name, "Inf") == 0 ||
		strcmp(name, "infinity") == 0;
}

/* `_exit(n)`: the raw exit_group syscall when hosted. */
static int
irinlineexit(const IrInst *i)
{
	return i->callee != nil && strcmp(i->callee->name, "_exit") == 0 &&
		!curtarget->caps.freestanding && !curopts->staticlibc && i->nargs <= 1;
}

/*
 * Whether every return of `f` follows a call that never returns: Alef's `void main` then needs no implicit
 * terminate() - a link without the runtime (tests/link/) must not
 * reference it.
 */
static int
irendsnoreturn(const IrFunction *f)
{
	static char *noret[] = { "_exit", "_Exit", "exit", "exits", "_exits",
		"terminate", "abort", "sysfatal", "fatal", nil };
	const IrBlock *b;
	const IrInst *i, *prev;
	int k, any, ok;

	any = 0;
	for(b = f->blocks; b != nil; b = b->next) {
		prev = nil;
		for(i = b->first; i != nil && i->next != nil; i = i->next)
			prev = i;
		if(i == nil || i->op != IR_RETURN)
			continue;
		any = 1;
		ok = 0;
		if(prev != nil && prev->op == IR_CALL && prev->callee != nil)
			for(k = 0; noret[k] != nil; k++)
				if(strcmp(prev->callee->name, noret[k]) == 0)
					ok = 1;
		if(!ok)
			return 0;
	}
	return any;
}

/* Everything this selector cannot do yet: asked before anything is emitted. */
int
amd64_irsupports(const CompilationContext *c, const IrFunction *f)
{
	const IrBlock *b;
	const IrInst *i;

	setunit(c);
	if(f->blocks == nil)
		return 0;

	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next) {
			switch(i->op) {
			case IR_ASM: {
				IrAop op[32];

				if(!irasmplan(nil, i->asmx, op))
					return 0;
				break;
			}
			case IR_CALL:
				if(i->nargs > 256)
					return 0;
				if(i->callee != nil && irspecialcallee(i->callee->name))
					return 0;
				break;
			default:
				break;
			}
		}
	return 1;
}

void
amd64_irfunc(const CompilationContext *c, const IrFunction *f)
{
	IrSel S;
	const IrBlock *b;
	const IrInst *i;
	long size, framesize, label, celllo, cellhi;
	Inst *entry;
	int k, nint, nflt, nstk, cls[2];
	Inst *in;

	setunit(c);
	if(!amd64_irsupports(c, f))
		fatal("native backend: IR for '%s' offered without support", f->name);
	ir_optimize((IrFunction*)f, 64);
	memset(&S, 0, sizeof S);
	S.f = f;
	S.toff = malloc((f->ntemps + 1) * sizeof S.toff[0]);
	S.soff = malloc((f->nslots + 1) * sizeof S.soff[0]);
	S.blabel = malloc((f->nblocks + 1) * sizeof S.blabel[0]);
	S.parea = malloc((f->nparams + 1) * sizeof S.parea[0]);
	if(S.toff == nil || S.soff == nil || S.blabel == nil || S.parea == nil)
		fatal("native backend: out of memory selecting %s", f->name);
	iranalyze(&S);
	irpromote(&S);
	iralias(&S);
	irchain(&S);
	/* [RBP-size]: slots at their alignment, then one word per temporary
	 * that is not rematerialized */
	size = 0;
	for(k = 0; k < f->nslots; k++) {
		size += f->slots[k].size;
		size = (size + f->slots[k].align - 1) & ~(long)(f->slots[k].align - 1);
		S.soff[k] = -size;
	}
	size = (size + 7) & ~7L;
	cellhi = -size;
	for(k = 0; k < f->ntemps; k++) {
		S.toff[k] = 0;
		if(S.remat[k] != nil || S.chained[k] || S.alias[k] || S.mode[k] != nil || S.absorbed[k])
			continue;
		if(f->temps[k] == IR_FX) {
			size = (size + 16 + 15) & ~15L;
			S.toff[k] = -size;
			continue;
		}
		size += 8;
		S.toff[k] = -size;
	}
	celllo = -size;
	size += 8;
	S.scratch = -size;
	size += 8;
	S.sret = -size;
	S.vasave = 0;
	for(b = f->blocks; b != nil && S.vasave == 0; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->op == IR_VASTART) {
				size = (size + 176 + 15) & ~15L;
				S.vasave = -size;
				break;
			}
	/* a register-passed aggregate parameter is stored back to memory */
	for(k = 0; k < f->nparams; k++)
		if(f->paramaggr != nil && f->paramaggr[k] != nil) {
			size += 16;
			S.parea[k] = -size;
		}
	size += 8L * S.nsaved;
	S.saveoff = -size;
	framesize = (size + (NativeTarget->info->stackalign - 1)) &
		~(long)(NativeTarget->info->stackalign - 1);
	for(k = 0; k < f->nblocks; k++)
		S.blabel[k] = newlabel();
	S.ismain = strcmp(f->name, "main") == 0 && f->ret == IR_VOID;

	label = funclabel(f->name);
	markdefined(f->name, f->linkage != IR_LOCAL);
	if(S.ismain) {
		if(mainlabel >= 0)
			fatal("native backend: 'main' emitted more than once");
		mainlabel = label;
	}
	entry = sixlabel(label);
	recordline(f->declline);
	if(S.ismain && curtarget->caps.freestanding && curopts->stackset)
		sixconst(AMOV, 8, Rsp, curopts->stacktop);	/* -mstack=ADDR */
	sixreg(APUSH, 0, Rbp, 0);
	sixreg(AMOV, 8, Rbp, Rsp);
	if(framesize > 0)
		sixconst(ASUBI, 8, Rsp, framesize);
	for(k = 0; k < S.nsaved; k++)
		irmovmem0(AMOV, 8, S.saved[k], Rbp, S.saveoff + 8L*k);
	if(S.vasave != 0) {
		for(k = 0; k < 6; k++)
			irmovmem(AMOV, 8, argregs[k], Rbp, S.vasave + 8L*k, 0);
		for(k = 0; k < 8; k++)
			irmovmem(AMOVSD, 8, floatargregs[k], Rbp, S.vasave + 48 + 16L*k, 0);
	}
	/* SysV: the first 6 integer and 8 float parameters arrive in
	 * registers, the rest in order at [RBP+16], one word each; a
	 * MEMORY-class result's buffer comes first, in RDI */
	nint = nflt = nstk = 0;
	if(f->retaggr != nil && irclassify(f->retaggr, cls) == 0) {
		irmovmem(AMOV, 8, argregs[0], Rbp, S.sret, 0);
		nint = 1;
	}
	for(k = 0; k < f->nparams; k++) {
		if(f->paramaggr != nil && f->paramaggr[k] != nil) {
			const IrAggregate *a = f->paramaggr[k];
			int n, j, ni, ns;

			n = irclassify(a, cls);
			ni = ns = 0;
			for(j = 0; j < n; j++)
				cls[j] == IrClsSse ? ns++ : ni++;
			in = sixinst(ALEA, 8);
			in->dst.type = Dreg; in->dst.reg = Rax;
			if(n > 0 && nint + ni <= 6 && nflt + ns <= 8) {
				for(j = 0; j < n; j++) {
					if(cls[j] == IrClsSse)
						irmovmem(AMOVSD, 8, floatargregs[nflt++], Rbp,
							S.parea[k] + 8L*j, 0);
					else
						irmovmem(AMOV, 8, argregs[nint++], Rbp,
							S.parea[k] + 8L*j, 0);
				}
				irmem(&in->src, Rbp, S.parea[k]);
			} else {
				/* passed in memory: the callee's copy is the caller's */
				if(a->align > 8 && (nstk & 1))
					nstk++;
				irmem(&in->src, Rbp, 16 + 8L*nstk);
				nstk += (int)((a->size + 7) / 8);
			}
			irst(&S, f->params[k], Rax);
			continue;
		}
		if(f->temps[f->params[k]] == IR_FX) {
			if(nstk & 1)
				nstk++;
			irx87(AFLD, 16, Rbp, 16 + 8L*nstk);
			irfstp(&S, f->params[k]);
			nstk += 2;
			continue;
		}
		if(ir_type_is_float(f->temps[f->params[k]])) {
			if(nflt < 8) {
				irstx(&S, f->params[k], floatargregs[nflt++]);
				continue;
			}
		} else if(nint < 6) {
			irst(&S, f->params[k], argregs[nint++]);
			continue;
		}
		in = sixinst(AMOV, 8);
		in->dst.type = Dreg; in->dst.reg = Rax;
		irmem(&in->src, Rbp, 16 + 8L*nstk++);
		irst(&S, f->params[k], Rax);
	}
	S.vagp = nint;
	S.vafp = nflt;
	S.vastk = nstk;
	S.epilogue = newlabel();
	for(b = f->blocks; b != nil; b = b->next) {
		sixlabel(S.blabel[b->id]);
		S.next = b->next;
		for(i = b->first; i != nil; i = i->next) {
			if(i->line > 0)
				recordline(i->line);
			if(irsilent(&S, i))
				continue;
			if(i->op == IR_CMP && S.chained[i->dst] && irnext(&S, i)->op == IR_BRANCH) {
				ircmpbranch(&S, i, irnext(&S, i));
				i = irnext(&S, i);
				continue;
			}
			switch(i->op) {
			case IR_CONST:		irconst(&S, i); break;
			case IR_ADDRESS:	iraddress(&S, i); break;
			case IR_LOAD:		irload(&S, i); break;
			case IR_STORE:		irstore(&S, i); break;
			case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV: case IR_MOD:
			case IR_AND: case IR_OR: case IR_XOR: case IR_SHL: case IR_SHR:
				irbinary(&S, i);
				break;
			case IR_CMP:		ircmp(&S, i); break;
			case IR_CAST:		ircast(&S, i); break;
			case IR_BRANCH:		irbranch(&S, i); break;
			case IR_JUMP:		irjumpto(&S, i->target[0]); break;
			case IR_CALL:		ircall(&S, i); break;
			case IR_RETURN:		irreturn(&S, i); break;
			case IR_SWITCH:		irswitch(&S, i); break;
			case IR_COPY:		ircopy(&S, i); break;
			case IR_VASTART:	irvastart(&S, i); break;
			case IR_VAARG:		irvaarg(&S, i); break;
			case IR_VAEND:		break;
			case IR_VACOPY:		irvacopy(&S, i); break;
			case IR_NEG:		irneg(&S, i); break;
			case IR_ASM:		irasm(&S, i); break;
			case IR_ALLOCA:		iralloca(&S, i); break;
			case IR_FRAME:		irst(&S, i->dst, Rbp); break;
			case IR_NOPS:		break;
			}
			/* only what this instruction just made may wait in a register */
			if(S.carryt != IR_NONE && S.carryt != i->dst)
				fatal("native backend: %s: %%%d carried past its use",
					f->name, S.carryt);
		}
	}
	sixlabel(S.epilogue);
	if(S.ismain && curtarget->caps.freestanding) {
		/* Bare metal: nothing to exit to - park the CPU. */
		long park = newlabel();

		sixlabel(park);
		sixjump(AJMP, park);
	} else if(S.ismain && irendsnoreturn(f)) {
		/* the body never returns: nothing to terminate */
	} else if(S.ismain) {
		/* Falling off Alef's `void main` terminates */
		zero_gpr(4, Rdi);
		sixconst(AMOV, 1, Rax, 0);
		sixjump(ACALL, funclabel(curopts->staticlibc ? "exit" : "terminate"));
	} else {
		irrestore(&S);
		sixreg(AMOV, 8, Rsp, Rbp);
		sixreg(APOP, 0, Rbp, 0);
		in = sixinst(ARET, 0);
		USED(in);
	}
	/* RAX even in a void function: inline asm may have left a result */
	if(!f->naked)
		amd64_peep(entry, celllo, cellhi, f->retaggr != nil ?
			SIX_GPR(Rax)|SIX_GPR(Rdx)|SIX_XMM(0)|SIX_XMM(1) : SIX_GPR(Rax)|SIX_XMM(0));
	free(S.toff);
	for(k = 0; k < f->ntemps; k++)
		free(S.mode[k]);
	free(S.mode);
	free(S.absorbed);
	free(S.remat);
	free(S.chained);
	free(S.slotreg);
	free(S.alias);
	if(f->frameof == nil) {
		/* kept for this function's par arms */
		free(irownersoff);
		irowner = f;
		irownersoff = S.soff;
	} else
		free(S.soff);
	free(S.blabel);
	free(S.parea);
}
