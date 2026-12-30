/*
 * See six.h. amd64 (System V) machine-code encoder for the small
 * opcode set six.h declares. Encoding reference: Intel SDM Vol. 2 -
 * REX prefix (0100WRXB) and ModRM (mod:2 reg:3 rm:3) byte layout are
 * standard, publicly documented CPU behavior, not any third party's
 * code - the same reasoning as elf64.c's own note on encoding a
 * stable on-disk/on-CPU format by hand rather than depending on
 * something else to do it.
 */
#include <string.h>
#include <stdlib.h>

#include "six.h"

int six_pic;
char *six_picfail;
int (*six_localsym)(char *name);

/*
 * Position-independent code (six_pic): a global named by symbol is
 * addressed [rip+disp32] instead of the absolute [disp32] form, and its
 * address taken with `lea sym(%rip)` instead of `mov $sym`. Numeric
 * absolute addresses (no `sym`) are left alone.
 */
static int
ripsym(Adres *m)
{
	return six_pic && m->type == Dabs && m->sym != 0;
}

/* `mov $sym, reg` under six_pic: encoded as `lea sym(%rip), reg`; and,
 * in any mode, `mov sym@GOTPCREL(%rip), reg` when marked `got`. */
static int
leasym(Inst *in)
{
	return in->op == AMOV && in->dst.type == Dreg &&
		in->src.type == Dconst && in->src.sym != 0 && (six_pic || in->src.got);
}

/* A memory operand naming an outside symbol: gotrewrite() material. */
static int
outsidemem(Adres *m)
{
	return m->type == Dabs && m->sym != 0 && !six_localsym(m->sym);
}

static unsigned long long
gpuse(Adres *a)
{
	if(a->type == Dreg)
		return SIX_GPR(a->reg);
	if(a->type == Dmem)
		return SIX_GPR(a->reg) | (a->scale ? SIX_GPR(a->index) : 0);
	return 0;
}

static unsigned long long
xuse(Adres *a)
{
	return a->type == Dreg ? SIX_XMM(a->reg) : gpuse(a);
}

static int
iscondjump(int op)
{
	return op >= AJEQ && op <= AJHIS;
}

void
six_usedef(Inst *in, unsigned long long *usep, unsigned long long *defp)
{
	unsigned long long use, def, callergp, callerx, callargs;

	callergp = SIX_SYSV_CALLER_GP;
	callerx = SIX_SYSV_CALLER_XMM;
	callargs = SIX_GPR(Rax)|SIX_GPR(Rdi)|SIX_GPR(Rsi)|SIX_GPR(Rdx)|
		SIX_GPR(Rcx)|SIX_GPR(R8)|SIX_GPR(R9)|callerx;
	use = def = 0;
	if(in->dst.type == Dmem) use |= gpuse(&in->dst);
	if(in->src.type == Dmem) use |= gpuse(&in->src);
	switch(in->op){
	case AMOV: use |= gpuse(&in->src); if(in->dst.type==Dreg) def |= SIX_GPR(in->dst.reg); break;
	case ALEA: case ALEAPC: use |= in->op==ALEA ? gpuse(&in->src) : 0; def |= SIX_GPR(in->dst.reg); break;
	case AMOVSXD: case AMOVZXB: case AMOVZXW: case AMOVSXB: case AMOVSXW:
		use |= gpuse(&in->src); def |= SIX_GPR(in->dst.reg); break;
	case AXOR:
		if(in->width >= 4 && in->src.type == Dreg && in->src.reg == in->dst.reg) {
			def |= SIX_GPR(in->dst.reg);	/* zero, whatever it held */
			break;
		}
		/* fall through */
	case AADD: case ASUB: case AIMUL: case AAND: case AOR: case ASUBI:
		use |= gpuse(&in->dst)|gpuse(&in->src); if(in->dst.type==Dreg) def |= SIX_GPR(in->dst.reg); break;
	case ACMP: use |= gpuse(&in->dst)|gpuse(&in->src); break;
	case ACWD: use |= SIX_GPR(Rax); def |= SIX_GPR(Rdx); break;
	case AIDIV: case ADIV: use |= SIX_GPR(Rax)|SIX_GPR(Rdx)|gpuse(&in->dst); def |= SIX_GPR(Rax)|SIX_GPR(Rdx); break;
	case ASHL: case ASHR: case ASAR: use |= gpuse(&in->dst)|(in->src.type == Dconst ? 0 : SIX_GPR(Rcx)); def |= gpuse(&in->dst); break;
	case APUSH: use |= gpuse(&in->dst)|SIX_GPR(Rsp); def |= SIX_GPR(Rsp); break;
	case APOP: use |= SIX_GPR(Rsp); def |= SIX_GPR(Rsp)|gpuse(&in->dst); break;
	case AJMP: use |= in->calluse; break;
	case AJMPR: use |= gpuse(&in->dst)|in->calluse; break;
	case ACALLR: use |= gpuse(&in->dst); /* fall through */
	case ACALL: use |= SIX_GPR(Rsp)|(in->calluse ? in->calluse : callargs); def |= callergp|callerx; break;
	case ARET: use |= SIX_GPR(Rax)|SIX_GPR(Rdx)|SIX_GPR(Rsp)|SIX_XMM(0)|SIX_XMM(1); break;
	case ASYSCALL: use |= SIX_GPR(Rax)|SIX_GPR(Rdi)|SIX_GPR(Rsi)|SIX_GPR(Rdx)|SIX_GPR(R10)|SIX_GPR(R8)|SIX_GPR(R9); def |= SIX_GPR(Rax)|SIX_GPR(Rcx)|SIX_GPR(R11); break;
	case ARAW: use |= (1ULL<<24)-1; break;
	case AMOVSD: use |= xuse(&in->src); if(in->dst.type==Dreg) def |= SIX_XMM(in->dst.reg); break;
	case AADDSD: case ASUBSD: case AXORPD: case AMULSD: case ADIVSD:
	case AUCOMISD: case ACVTSS2SD: case ACVTSD2SS:
		use |= xuse(&in->dst)|xuse(&in->src); if(in->op!=AUCOMISD) def |= SIX_XMM(in->dst.reg); break;
	case ACVTSI2SD: case ACVTSI2SS: use |= gpuse(&in->src); def |= SIX_XMM(in->dst.reg); break;
	case ACVTTSD2SI: case ACVTTSS2SI: use |= xuse(&in->src); def |= SIX_GPR(in->dst.reg); break;
	default: break;
	}
	*usep = use;
	*defp = def;
}

/*
 * Backward physical-register liveness over the Six CFG. Calls fall through
 * and kill the SysV caller-saved files; direct jumps follow their label and
 * returns/indirect jumps end the current analyzable path.
 */
int
six_liveness(Inst *first)
{
	Inst *in, **v, **label;
	unsigned long long out, nin;
	int i, n, changed;

	n = 0;
	for(in = first; in != 0; in = in->next)
		n++;
	v = malloc((n ? n : 1) * sizeof *v);
	label = calloc(Maxlabels, sizeof *label);
	if(v == 0 || label == 0){
		free(v); free(label);
		return -1;
	}
	i = 0;
	for(in = first; in != 0; in = in->next){
		v[i++] = in;
		if(in->op == ALABEL && in->dst.ival >= 0 && in->dst.ival < Maxlabels)
			label[in->dst.ival] = in;
		in->use = in->def = in->livein = in->liveout = 0;
	}
	for(i = 0; i < n; i++){
		in = v[i];
		six_usedef(in, &in->use, &in->def);
	}
	do{
		changed = 0;
		for(i = n-1; i >= 0; i--){
			in = v[i]; out = 0;
			if(in->op != AJMP && in->op != AJMPR && in->op != ARET && i+1<n)
				out |= v[i+1]->livein;
			if((in->op == AJMP || iscondjump(in->op)) && in->dst.ival >= 0 && in->dst.ival < Maxlabels && label[in->dst.ival] != 0)
				out |= label[in->dst.ival]->livein;
			nin = in->use | (out & ~in->def);
			if(out != in->liveout || nin != in->livein){ in->liveout=out; in->livein=nin; changed=1; }
		}
	}while(changed);
	free(label); free(v);
	return n;
}

enum
{
	/* worst case this encoder ever produces per Inst: `MOV r64, imm64`
	 * (REX(1)+opcode(1)+imm64(8) = 10 bytes - the real 64-bit-
	 * immediate form encinst()'s own AMOV/Dconst/width==8 case now
	 * uses whenever the constant doesn't fit a sign-extending imm32,
	 * fitsimm32()'s own note) - wider than AMOVSD's own Dabs form
	 * (prefix+0F+opcode+ModRM+SIB+disp32 = 9 bytes, the previous
	 * record holder) or any other GP instruction's own REX(1)+
	 * opcode(1)+ModRM(1)+imm32(4) = 7. A real, confirmed bug this
	 * session found the hard way (glibc's own stack-protector caught
	 * it: "stack smashing detected", compiling real, unmodified Lua
	 * 5.4's lapi.c) - Maxinst stayed at the OLD 9-byte record after
	 * the movabs form was added below, one byte short of what
	 * encinst() could now actually write into `tmp[Maxinst]` (this
	 * file's own six_encode(), further down). */
	Maxinst		= 16,
	/* Maxlabels is six.h's own now - shared with six_encode()'s outlabeloff[] out-param */
};

static int
rex(int w, int rext, int bext)
{
	return 0x40 | (w?8:0) | (rext?4:0) | (bext?1:0);
}

/* The REX.X bit of a memory operand's index. */
static int
rexx(Adres *m)
{
	return m->scale != 0 && m->index >= R8 ? 2 : 0;
}

/* The byte-register codes 4..7 are SPL/BPL/SIL/DIL only with ANY REX
 * prefix; without REX they name AH/CH/DH/BH. Registers R8+ need the
 * extension bits as usual. Keep this separate from REX.W/R/B so a low
 * byte register such as AL does not acquire a useless neutral 0x40. */
static int
byterex(int reg)
{
	return reg >= Rsp;
}

/* Shared REX presence decision. X is included for indexed-memory forms,
 * even though the current Six memory operands do not carry an index yet. */
static int
rexneeded(int w, int r, int x, int b, int force)
{
	return w || r || x || b || force;
}

static int
modrm(int mod, int reg, int rm)
{
	return (mod<<6) | ((reg&7)<<3) | (rm&7);
}

/* The bytes a [base+index*scale+disp32] operand needs beyond ModRM and
 * the displacement: a SIB byte for an index, or for a base whose code
 * ModRM reads as "SIB follows" (rsp, r12). */
static int
siblen(Adres *m)
{
	return m->scale != 0 || (m->reg&7) == Rsp;
}

static void
putimm32(unsigned char *p, long v)
{
	p[0] = v;
	p[1] = v>>8;
	p[2] = v>>16;
	p[3] = v>>24;
}

static void
putimm64(unsigned char *p, long v)
{
	p[0] = v;
	p[1] = v>>8;
	p[2] = v>>16;
	p[3] = v>>24;
	p[4] = v>>32;
	p[5] = v>>40;
	p[6] = v>>48;
	p[7] = v>>56;
}

/*
 * Does a 64-bit value fit the sign-extending imm32 that `MOV r/m64,
 * imm32` (opcode 0xC7 /0) - and every other wide ALU opcode sharing
 * the same imm32 operand shape - actually encodes? The CPU always
 * sign-extends that imm32 to the full 64 bits on load, so this is
 * true only when the value's own low 32 bits, sign-extended back out
 * to 64, reproduce the value exactly - the standard "fits in a signed
 * 32-bit immediate" range check, real x86-64 assemblers all make the
 * same way.
 */
static int
fitsimm32(long v)
{
	int narrowed;

	/* The C implementation's int is the 32-bit machine integer this
	 * backend encodes as imm32.  Converting and widening it back tests
	 * exactly whether x86-64's sign extension reproduces the original
	 * value, without spelling boundary literals whose own signedness
	 * would first have to be classified correctly by the bootstrap
	 * compiler. */
	narrowed = (int)v;
	return (long)narrowed == v;
}

/*
 * mov r/m(dst), r(src) family - also used, with different opcodes, for
 * add/sub/cmp. Every one of those wide (32/64-bit) opcodes this file
 * passes in has a real byte-operand form exactly one less (0x89->
 * 0x88, 0x01->0x00, 0x29->0x28, 0x39->0x38 - Intel's own encoding,
 * not a pattern this port invented) - `width == 1` steps the caller's
 * opcode down to it. A byte operand whose low register code is 4..7
 * needs ANY REX byte to select SPL/BPL/SIL/DIL instead of AH/CH/DH/BH;
 * R8+ needs the appropriate extension bit. AL/CL/DL/BL need no REX at
 * all, so do not emit a neutral 0x40 for those common byte operations.
 */
static int
encregreg(unsigned char *p, int opcode, int width, int dst, int src)
{
	int n;

	n = 0;
	if(width == 2)
		p[n++] = 0x66;	/* operand-size override - see six.h's own word-width note */
	if(width == 1)
		opcode--;
	if(rexneeded(width == 8, src >= R8, 0, dst >= R8,
	    width == 1 && (byterex(dst) || byterex(src))))
		p[n++] = rex(width==8, src>=R8, dst>=R8);
	p[n++] = opcode;
	p[n++] = modrm(3, src, dst);
	return n;
}

/* ModRM, SIB when needed, and disp32 of [base+index*scale+disp]. */
static int
putmem(unsigned char *p, int reg, Adres *m)
{
	int n, ss;

	n = 0;
	if(siblen(m)) {
		ss = m->scale == 8 ? 3 : m->scale == 4 ? 2 : m->scale == 2 ? 1 : 0;
		p[n++] = modrm(2, reg, 4);
		p[n++] = (ss<<6) | ((m->scale ? m->index&7 : 4)<<3) | (m->reg&7);
	} else
		p[n++] = modrm(2, reg, m->reg);
	putimm32(p+n, m->ival);
	return n+4;
}

/*
 * mov reg, [base+disp] (load, opcode 0x8b) or mov [base+disp], reg
 * (store, opcode 0x89) - always mod=10 (disp32), even for a
 * displacement that would fit in a signed disp8: mod=00 with
 * rm=101(RBP, or R13 - REX.B-extended, same low 3 bits) is the RIP-
 * relative special case on amd64, not "no displacement" - using
 * disp32 unconditionally sidesteps that ambiguity entirely rather
 * than special-casing small offsets. `base` was always Rbp (a local
 * variable's own stack slot) until gen_expr()'s own OIND case
 * (select.c - a real pointer dereference, `*p`) started passing
 * whatever register the pointer value itself was computed into.
 * An index, or Rsp/R12 as the base, takes a SIB byte (putmem()).
 */
static int
encmem(unsigned char *p, int opcode, int width, int reg, Adres *m)
{
	int n;

	n = 0;
	if(width == 2)
		p[n++] = 0x66;	/* see encregreg()'s own note on this byte */
	if(width == 1)
		opcode--;	/* see encregreg()'s own note on this pattern */
	if(rexneeded(width == 8, reg >= R8, rexx(m), m->reg >= R8,
	    width == 1 && byterex(reg)))
		p[n++] = rex(width==8, reg>=R8, m->reg>=R8) | rexx(m);
	p[n++] = opcode;
	return n + putmem(p+n, reg, m);
}

/*
 * mov reg, [addr] (load, opcode 0x8b) or mov [addr], reg (store,
 * opcode 0x89) where addr is a plain, absolute 32-bit address - a
 * global variable's own fixed address (see six.h's own note on Dabs/
 * why no relocation is needed for this to be correct). mod=00 with
 * rm=100 means "SIB follows" rather than a real register operand;
 * that SIB byte's own base=101/index=100 ("no base, no index") is, in
 * turn, the one specific combination x86-64 defines as "just add
 * disp32 to nothing" - the standard encoding real non-PIE compilers
 * use for every direct global access (`mov eax, ds:0x601040`-shaped).
 * Like a real imm32, this disp32 is sign-extended when forming the
 * final 64-bit address, so it only reaches the low (or symmetrically,
 * high) 2GB - comfortably true for Elf64DataBase (elf64.c) and
 * anything realistically laid out from it at this project's current
 * scale.
 */
static int
encabs(unsigned char *p, int opcode, int width, int reg, long addr, int rip)
{
	int n;

	n = 0;
	if(width == 2)
		p[n++] = 0x66;	/* see encregreg()'s own note on this byte */
	if(width == 1)
		opcode--;	/* see encregreg()'s own note on this pattern */
	if(rexneeded(width == 8, reg >= R8, 0, 0,
	    width == 1 && byterex(reg)))
		p[n++] = rex(width==8, reg>=R8, 0);
	p[n++] = opcode;
	if(rip){
		p[n++] = modrm(0, reg, 5);	/* mod=00, rm=101: [rip+disp32] */
		putimm32(p+n, 0);
		return n+4;
	}
	p[n++] = modrm(0, reg, 4);		/* mod=00, rm=100 (SIB follows) */
	p[n++] = (0<<6) | (4<<3) | 5;		/* SIB: scale=00, index=100 (none), base=101 (none) */
	putimm32(p+n, addr);
	return n+4;
}

/*
 * The three SSE2-scalar-double counterparts of encregreg()/encmem()/
 * encabs() just above - same three addressing shapes (reg,reg / reg,
 * [rbp+disp32] / reg,[abs disp32]), but with the mandatory `prefix`
 * byte (F2 or 66 - six.h's own note on why this is never conditional
 * the way AMOV's 0x66 is) ahead of the 0F escape, and `rexw` passed in
 * directly rather than derived from `width` (CVTSI2SD/CVTTSD2SI mix
 * one GP operand, whose OWN width decides REX.W, with one XMM operand,
 * which never affects it) instead of the shared GP convention where
 * width alone always implies it. XMM0-7 (six.h's own note) never
 * needs REX.R/B on its own - only a GP-register operand sharing the
 * same ModRM/SIB field ever does.
 */
static int
encsseregreg(unsigned char *p, int prefix, int opcode2, int rexw, int reg, int rm)
{
	int n;

	n = 0;
	if(prefix)
		p[n++] = prefix;
	if(rexw || reg>=R8 || rm>=R8)
		p[n++] = rex(rexw, reg>=R8, rm>=R8);
	p[n++] = 0x0f;
	p[n++] = opcode2;
	p[n++] = modrm(3, reg, rm);
	return n;
}

static int
encssemem(unsigned char *p, int prefix, int opcode2, int rexw, int reg, Adres *m)
{
	int n;

	n = 0;
	if(prefix)
		p[n++] = prefix;
	if(rexw || reg>=R8 || m->reg>=R8 || rexx(m))
		p[n++] = rex(rexw, reg>=R8, m->reg>=R8) | rexx(m);
	p[n++] = 0x0f;
	p[n++] = opcode2;
	return n + putmem(p+n, reg, m);
}

static int
encsseabs(unsigned char *p, int prefix, int opcode2, int rexw, int reg, long addr, int rip)
{
	int n;

	n = 0;
	if(prefix)
		p[n++] = prefix;
	if(rexw || reg>=R8)
		p[n++] = rex(rexw, reg>=R8, 0);
	p[n++] = 0x0f;
	p[n++] = opcode2;
	if(rip){
		p[n++] = modrm(0, reg, 5);
		putimm32(p+n, 0);
		return n+4;
	}
	p[n++] = modrm(0, reg, 4);
	p[n++] = (0<<6) | (4<<3) | 5;
	putimm32(p+n, addr);
	return n+4;
}

/* Byte length of `in`'s encoding - independent of its final position
 * or (for a jump) its target's, since every non-elided jump here uses
 * the fixed-size rel32 form regardless of actual distance. */
static int
fallthroughjump(Inst *in)
{
	Inst *next;

	if(in->op != AJMP || in->dst.type != Dlabel)
		return 0;
	for(next = in->next; next != 0 && next->op == ALABEL; next = next->next)
		if(next->dst.ival == in->dst.ival)
			return 1;
	return 0;
}

static int
instlen(Inst *in)
{
	Adres *m;

	switch(in->op){
	case ARAW:
		return in->nraw;
	case AFOP:
		return 2;
	case AFLD:
	case AFILD:
	case AFSTP:
	case AFISTTP:
		m = (in->op == AFLD || in->op == AFILD) ? &in->src : &in->dst;
		if(m->type == Dabs)
			return ripsym(m) ? 6 : 7;	/* opcode + modrm [+ SIB] + disp32 */
		return 6 + (m->reg >= R8 || rexx(m) ? 1 : 0) + siblen(m);	/* [REX] opcode + modrm [+ SIB] + disp32 */
	case AMOV:
		/* MOV to the identical register is a no-op for byte, word and
		 * qword widths. A dword self-move is NOT removable: writing a
		 * 32-bit register zero-extends its containing 64-bit register. */
		if(in->dst.type == Dreg && in->src.type == Dreg &&
		    in->dst.reg == in->src.reg &&
		    (in->width == 1 || in->width == 2 || in->width == 8))
			return 0;
		if(leasym(in))
			return 7;			/* REX.W 8D modrm disp32 */
		if(in->dst.type == Dabs || in->src.type == Dabs)
			return (in->width==2?1:0) + (in->width==8 || (in->dst.type==Dabs?in->src.reg:in->dst.reg)>=R8 || (in->width==1 && byterex(in->dst.type==Dabs?in->src.reg:in->dst.reg)) ? 1 : 0) + 3 + 4
				- (ripsym(&in->dst) || ripsym(&in->src));
		if(in->dst.type == Dmem || in->src.type == Dmem){
			int data;

			data = in->dst.type == Dmem ? in->src.reg : in->dst.reg;
			m = in->dst.type == Dmem ? &in->dst : &in->src;
			return (in->width==2?1:0) + (in->width==8 || data>=R8 || m->reg>=R8 || rexx(m) || (in->width==1 && byterex(data)) ? 1 : 0) + 2 + siblen(m) + 4;
		}
		if(in->src.type == Dconst){
			if(in->width == 8){
				/*
				 * `MOV r/m64, imm32` (0xC7 /0 - REX+opcode+ModRM+imm32,
				 * 7 bytes) only encodes values the CPU's own sign
				 * extension reproduces exactly - see fitsimm32()'s own
				 * note. Anything wider needs the real 64-bit-immediate
				 * form instead (`MOV r64, imm64`, 0xB8+rd - REX+opcode+
				 * imm64, 10 bytes) - a real, confirmed bug this session
				 * found the hard way: ltable.c's own real trigger,
				 * unmodified Lua 5.4's `MAXASIZE` macro folding down to
				 * a single `OCONST` 0x80000000 (con()'s/tree.c's own
				 * fixes upstream already made that VALUE correct) - this
				 * encoder ALWAYS used the imm32 form regardless, so the
				 * CPU itself sign-extended a bit pattern that was never
				 * meant to be signed, turning +2147483648 into a huge
				 * negative 64-bit value at LOAD time, no earlier stage's
				 * bug to blame.
				 */
				if(fitsimm32(in->src.ival))
					return 3 + 4;
				return 1 + 1 + 8;	/* REX(always, REX.W) + opcode(0xb8+rd) + imm64 */
			}
			if(in->width == 1)
				return (byterex(in->dst.reg)?1:0) + 1 + 1;	/* optional REX + opcode(0xb0+rd) + imm8 */
			if(in->width == 2)
				return 1 + (in->dst.reg>=R8?1:0) + 1 + 2;	/* 0x66 + REX? + opcode(0xb8+rd) + imm16 */
			return ((in->dst.reg>=R8?1:0)+1) + 4;
		}
		return (in->width==2?1:0) + (in->width==8 || in->dst.reg>=R8 || in->src.reg>=R8 || (in->width==1 && (byterex(in->dst.reg)||byterex(in->src.reg))) ? 1 : 0) + 2;
	case ALEA:
		return (in->width==8 || in->dst.reg>=R8 || in->src.reg>=R8 || rexx(&in->src) ? 1 : 0) + 2 + siblen(&in->src) + 4;
	case AMOVSXD:
		return 1 + 2;	/* REX.W always set - always emitted, no conditional */
	case AMOVZXB:
	case AMOVZXW:
	case AMOVSXB:
	case AMOVSXW:
		return (in->width==8 || in->dst.reg>=R8 || in->src.reg>=R8 || ((in->op==AMOVZXB || in->op==AMOVSXB) && byterex(in->src.reg)) ? 1 : 0) + 3;
	case AADD:
	case ASUB:
	case ACMP:
	case AAND:
	case AOR:
	case AXOR:
		if(in->src.type == Dconst)	/* [REX] 81 /n imm32 */
			return (in->width==8 || in->dst.reg>=R8 ? 1 : 0) + 2 + 4;
		return (in->width==2?1:0) + (in->width==8 || in->dst.reg>=R8 || in->src.reg>=R8 || (in->width==1 && (byterex(in->dst.reg)||byterex(in->src.reg))) ? 1 : 0) + 2;
	case AIMUL:
		if(in->src.type == Dconst)	/* [REX] 69 /r imm32 */
			return (in->width==8 || in->dst.reg>=R8 ? 1 : 0) + 2 + 4;
		return (in->width==2?1:0) + (in->width==8 || in->dst.reg>=R8 || in->src.reg>=R8 ? 1 : 0) + 3;
	case ACWD:
		return (in->width==2?1:0) + (in->width==8 ? 1 : 0) + 1;
	case AIDIV:
	case ADIV:
		return (in->width==2?1:0) + (in->width==8 || in->dst.reg>=R8 ? 1 : 0) + 2;
	case ASHL:
	case ASHR:
	case ASAR:
		return (in->width==2?1:0) + (in->width==8 || in->dst.reg>=R8 ? 1 : 0) + 2
			+ (in->src.type == Dconst);	/* D3 /n, or C1 /n imm8 */
	case ASUBI:
		/* SUB r/m, imm32: optional REX + opcode + ModRM + 4-byte immediate. */
		return (in->width==8 || in->dst.reg>=R8 ? 1 : 0) +
			1 /* opcode */ + 1 /* ModRM */ + 4 /* imm32 */;
	case APUSH:
	case APOP:
		return (in->dst.reg>=R8 ? 1 : 0) + 1;
	case ARET:
		return 1;
	case ASYSCALL:
		return 2;
	case ACALL:
		return 5;
	case AJMP:
		return fallthroughjump(in) ? 0 : 5;
	case AJMPR:
	case ACALLR:
		/* FF /2, ModRM only (register-direct r/m) - REX.B only if the
		 * register itself is R8-R15, same as every other reg-only
		 * opcode-group instruction in this file (AIDIV/ASHL/.../.). */
		return (in->dst.reg>=R8 ? 1 : 0) + 2;
	case ALEAPC:
		/* REX.W(1) + 0x8D(1) + ModRM(1) + disp32(4) - REX.W is
		 * mandatory here (LEA's own result is always a real 64-bit
		 * address, never width-dependent the way AADD/... are), so
		 * unlike every other instruction in this file the REX byte
		 * itself is never optional. */
		return 7;
	case AJEQ: case AJNE: case AJP: case AJLT: case AJLE: case AJGT: case AJGE:
	case AJLO: case AJLOS: case AJHI: case AJHIS:
		return 6;
	case AMOVSD:
		/* prefix(1)+0F(1)+opcode(1)+ModRM(1) [+disp32(4) for Dmem]
		 * [+SIB(1)+disp32(4) instead, for Dabs] - REX only possibly
		 * needed for a Dmem operand's own GP base register (Xmm0-7
		 * itself never needs REX.R/B - six.h's own note); a Dabs
		 * operand has no base register encoded at all (SIB's own
		 * "none"), so never needs one either. */
		if(in->dst.type == Dabs || in->src.type == Dabs)
			return ripsym(&in->dst) || ripsym(&in->src) ? 8 : 9;
		if(in->dst.type == Dmem || in->src.type == Dmem){
			m = in->dst.type == Dmem ? &in->dst : &in->src;
			return 8 + (m->reg>=R8 || rexx(m) ? 1 : 0) + siblen(m);
		}
		return 4;
	case AUCOMISD:
		/* UCOMISS (width 4) has no mandatory prefix at all */
		return in->width == 4 ? 3 : 4;
	case AADDSD:
	case ASUBSD:
	case AXORPD:
	case AMULSD:
	case ADIVSD:
	case ACVTSS2SD:
	case ACVTSD2SS:
		/* prefix(1)+0F(1)+opcode(1)+ModRM(1), reg,reg only (six.h's
		 * own note) - REX never needed, both operands are Xmm0-7. */
		return 4;
	case ACVTSI2SD:
	case ACVTTSD2SI:
	case ACVTSI2SS:
	case ACVTTSS2SI:
		/* Same 4-byte shape, but REX.W when the GP-side operand is
		 * 64-bit (in->width==8 - six.h's own note on how these two
		 * opcodes use `width`), or REX.B if that same GP operand
		 * happens to be R8-R15 (checking both dst/src is harmless -
		 * whichever one is the XMM side is always Xmm0-7, never
		 * triggering this on its own). */
		return 4 + (in->width==8 || in->dst.reg>=R8 || in->src.reg>=R8 ? 1 : 0);
	case ALABEL:
		return 0;
	}
	return 0;
}

/*
 * Encodes `in` into `p`, given `pc` (this instruction's own start
 * offset in the final buffer) and `labeloff[0..nlabels)` (every
 * label's already-known final offset - six_encode()'s pass 1 already
 * ran by the time this is called for real, so a forward jump's target
 * is available same as a backward one). Returns -1 for a jump to an
 * id pass 1 never saw defined (ALABEL missing) UNLESS `unresolvedok`
 * says the caller already confirmed this specific id is a legitimate
 * forward reference to another object file (six_encode()'s own
 * externlabel[] check, done before this is called) - id still has to
 * be in range even then (an out-of-range id is always a real bug, no
 * exception). When unresolved-but-ok, the rel32 is simply left as 0 -
 * six_encode() itself records the relocation once it knows this
 * instruction's own final `pc` (this function has no relocs[] access
 * of its own, deliberately: it only ever computes byte layout).
 */
static int
encjump(unsigned char *p, int op, long pc, long *labeloff, int nlabels, long id, int unresolvedok)
{
	long rel;
	int n;

	if(id < 0 || id >= nlabels)
		return -1;
	if(labeloff[id] < 0 && !unresolvedok)
		return -1;
	n = (op == AJMP || op == ACALL) ? 5 : 6;
	rel = labeloff[id] < 0 ? 0 : labeloff[id] - (pc + n);
	if(op == AJMP || op == ACALL){
		p[0] = (op == ACALL) ? 0xe8 : 0xe9;
		putimm32(p+1, rel);
		return 5;
	}
	p[0] = 0x0f;
	switch(op){
	case AJEQ: p[1] = 0x84; break;
	case AJNE: p[1] = 0x85; break;
	case AJP:  p[1] = 0x8a; break;
	case AJLT: p[1] = 0x8c; break;
	case AJGE: p[1] = 0x8d; break;
	case AJLE: p[1] = 0x8e; break;
	case AJGT: p[1] = 0x8f; break;
	case AJLO:  p[1] = 0x82; break;	/* JB */
	case AJHIS: p[1] = 0x83; break;	/* JAE */
	case AJLOS: p[1] = 0x86; break;	/* JBE */
	case AJHI:  p[1] = 0x87; break;	/* JA */
	}
	putimm32(p+2, rel);
	return 6;
}

/*
 * ALEAPC's own encoder - LEA dst, [rip+disp32], disp32 computed from
 * `id`'s own labeloff[] exactly the way encjump() (just above) computes
 * a CALL/JMP's rel32 (six.h's own ALEAPC note on why these are the same
 * shape) - `unresolvedok` and the labeloff[]/nlabels bounds-checking
 * are ported verbatim from encjump() for the identical reason.
 */
static int
encleapc(unsigned char *p, long pc, long *labeloff, int nlabels, long id, int unresolvedok, int dstreg)
{
	long rel;
	int n;

	if(id < 0 || id >= nlabels)
		return -1;
	if(labeloff[id] < 0 && !unresolvedok)
		return -1;
	n = 7;
	rel = labeloff[id] < 0 ? 0 : labeloff[id] - (pc + n);
	p[0] = rex(1, dstreg>=R8, 0);
	p[1] = 0x8d;
	p[2] = modrm(0, dstreg, 5);	/* mod=00, rm=101: RIP-relative */
	putimm32(p+3, rel);
	return n;
}

/*
 * x87 memory-operand instruction: `opcode` + ModRM(/digit) + disp32, for
 * [base+disp32] (never an rsp base - select.c copies rsp to r11 first,
 * like every other Dmem user here) or the absolute [disp32] a global has
 * (mod=00 rm=100, SIB base=101). Same disp32-last layout six_encode()'s
 * relocation code relies on.
 */
static int
encx87mem(unsigned char *p, int opcode, int digit, Adres *m)
{
	int n;

	n = 0;
	if(ripsym(m)){
		p[n++] = opcode;
		p[n++] = modrm(0, digit, 5);
		putimm32(p+n, 0);
		return n+4;
	}
	if(m->type == Dabs){
		p[n++] = opcode;
		p[n++] = modrm(0, digit, 4);
		p[n++] = (0<<6) | (4<<3) | 5;
		putimm32(p+n, m->ival);
		return n+4;
	}
	if(m->reg >= R8 || rexx(m))
		p[n++] = rex(0, 0, m->reg >= R8) | rexx(m);
	p[n++] = opcode;
	return n + putmem(p+n, digit, m);
}

/* add/sub/and/or/xor/cmp: `opcode` r/m, r - or 81 /digit with a
 * sign-extended imm32 */
static int
encalu(unsigned char *p, int opcode, int digit, Inst *in)
{
	int n;

	if(in->src.type != Dconst)
		return encregreg(p, opcode, in->width, in->dst.reg, in->src.reg);
	if(in->width != 4 && in->width != 8)
		return -1;
	n = 0;
	if(in->width == 8 || in->dst.reg >= R8)
		p[n++] = rex(in->width==8, 0, in->dst.reg>=R8);
	p[n++] = 0x81;
	p[n++] = modrm(3, digit, in->dst.reg);
	putimm32(p+n, in->src.ival);
	return n+4;
}

static int
encinst(Inst *in, unsigned char *p, long pc, long *labeloff, int nlabels, int unresolvedok)
{
	int n, sse;

	switch(in->op){
	case AFOP:
		p[0] = in->src.ival >> 8;
		p[1] = in->src.ival;
		return 2;
	case AFLD:
		return encx87mem(p, in->width == 4 ? 0xd9 : in->width == 8 ? 0xdd : 0xdb,
			in->width == 16 ? 5 : 0, &in->src);
	case AFSTP:
		return encx87mem(p, in->width == 4 ? 0xd9 : in->width == 8 ? 0xdd : 0xdb,
			in->width == 16 ? 7 : 3, &in->dst);
	case AFILD:
		return encx87mem(p, in->width == 4 ? 0xdb : 0xdf, in->width == 4 ? 0 : 5, &in->src);
	case AFISTTP:
		return encx87mem(p, in->width == 4 ? 0xdb : 0xdd, 1, &in->dst);
	case AMOV:
		if(in->dst.type == Dreg && in->src.type == Dreg &&
		    in->dst.reg == in->src.reg &&
		    (in->width == 1 || in->width == 2 || in->width == 8))
			return 0;
		if(leasym(in)){
			p[0] = rex(1, in->dst.reg>=R8, 0);
			p[1] = in->src.got ? 0x8b : 0x8d;
			p[2] = modrm(0, in->dst.reg, 5);
			putimm32(p+3, 0);
			return 7;
		}
		if(in->dst.type == Dabs)
			return encabs(p, 0x89, in->width, in->src.reg, in->dst.ival, ripsym(&in->dst));
		if(in->src.type == Dabs)
			return encabs(p, 0x8b, in->width, in->dst.reg, in->src.ival, ripsym(&in->src));
		if(in->dst.type == Dmem)
			return encmem(p, 0x89, in->width, in->src.reg, &in->dst);
		if(in->src.type == Dmem)
			return encmem(p, 0x8b, in->width, in->dst.reg, &in->src);
		if(in->src.type == Dconst){
			n = 0;
			if(in->width == 8){
				/* instlen()'s own note on fitsimm32() - same two
				 * forms, same choice, here for real. */
				if(fitsimm32(in->src.ival)){
					p[n++] = rex(1, 0, in->dst.reg>=R8);
					p[n++] = 0xc7;
					p[n++] = modrm(3, 0, in->dst.reg);
					putimm32(p+n, in->src.ival);
					return n+4;
				}
				p[n++] = rex(1, 0, in->dst.reg>=R8);
				p[n++] = 0xb8 | (in->dst.reg&7);
				putimm64(p+n, in->src.ival);
				return n+8;
			}
			if(in->width == 1){
				/* Bare low-byte regs do not need REX; SPL/BPL/SIL/DIL
				 * and extended regs do. */
				if(rexneeded(0, 0, 0, in->dst.reg>=R8, byterex(in->dst.reg)))
					p[n++] = rex(0, 0, in->dst.reg>=R8);
				p[n++] = 0xb0 | (in->dst.reg&7);
				p[n++] = (unsigned char)in->src.ival;
				return n;
			}
			if(in->width == 2){
				/* MOV r16, imm16 - same 0xb8+rd shape as width 4/8, but
				 * with the 0x66 prefix (this operand IS 16-bit, not a
				 * narrowed 32-bit one) and a two-byte immediate, not
				 * four. */
				p[n++] = 0x66;
				if(in->dst.reg >= R8)
					p[n++] = rex(0, 0, 1);
				p[n++] = 0xb8 | (in->dst.reg&7);
				p[n++] = in->src.ival; p[n++] = in->src.ival>>8;
				return n;
			}
			if(in->dst.reg >= R8)
				p[n++] = rex(0, 0, 1);
			p[n++] = 0xb8 | (in->dst.reg&7);
			putimm32(p+n, in->src.ival);
			return n+4;
		}
		/* Dreg */
		return encregreg(p, 0x89, in->width, in->dst.reg, in->src.reg);

	case ALEA:
		/* Same ModRM/SIB shape as `mov reg, [mem]` (encmem()'s own
		 * 0x8b) - LEA differs only in its opcode byte (0x8d) and in
		 * never actually touching memory (computes the address,
		 * doesn't dereference it) - the selector's own OADDR case. */
		return encmem(p, 0x8d, in->width, in->dst.reg, &in->src);

	case AMOVSXD:
		/* MOVSXD dst(r64), src(r/m32) - opcode 0x63, REX.W always set. */
		p[0] = rex(1, in->dst.reg>=R8, in->src.reg>=R8);
		p[1] = 0x63;
		p[2] = modrm(3, in->dst.reg, in->src.reg);
		return 3;

	case AMOVZXB:
	case AMOVZXW:
	case AMOVSXB:
	case AMOVSXW:
		/* MOVZX/MOVSX dst(r32/64), src(r/m8/16) - opcode 0F B6/B7/BE/BF
		 * - see six.h's own note on why `width` here is the
		 * DESTINATION's (REX.W picks 32 vs 64, same as every other
		 * opcode in this file), never the source's (fixed by which of
		 * these four is picked). */
		n = 0;
		if(in->width == 8 || in->dst.reg >= R8 || in->src.reg >= R8 ||
		    ((in->op==AMOVZXB || in->op==AMOVSXB) && byterex(in->src.reg)))
			p[n++] = rex(in->width==8, in->dst.reg>=R8, in->src.reg>=R8);
		p[n++] = 0x0f;
		p[n++] = in->op==AMOVZXB ? 0xb6 : in->op==AMOVZXW ? 0xb7 :
			in->op==AMOVSXB ? 0xbe : 0xbf;
		p[n++] = modrm(3, in->dst.reg, in->src.reg);
		return n;

	case AADD:
		return encalu(p, 0x01, 0, in);

	case ASUB:
		return encalu(p, 0x29, 5, in);

	case AAND:
		return encalu(p, 0x21, 4, in);

	case AOR:
		return encalu(p, 0x09, 1, in);

	case AXOR:
		return encalu(p, 0x31, 6, in);

	case AIMUL:
		/* IMUL r, r/m - 0F AF /r - operand order is reversed from
		 * ADD/SUB's own opcode (reg field is the DESTINATION here,
		 * not the source) - can't reuse encregreg() as-is. */
		n = 0;
		if(in->src.type == Dconst) {
			/* IMUL r, r, imm32 */
			if(in->width == 8 || in->dst.reg >= R8)
				p[n++] = rex(in->width==8, in->dst.reg>=R8, in->dst.reg>=R8);
			p[n++] = 0x69;
			p[n++] = modrm(3, in->dst.reg, in->dst.reg);
			putimm32(p+n, in->src.ival);
			return n+4;
		}
		if(in->width == 2)
			p[n++] = 0x66;
		if(in->width == 8 || in->dst.reg >= R8 || in->src.reg >= R8)
			p[n++] = rex(in->width==8, in->dst.reg>=R8, in->src.reg>=R8);
		p[n++] = 0x0f;
		p[n++] = 0xaf;
		p[n++] = modrm(3, in->dst.reg, in->src.reg);
		return n;

	case ACWD:
		/* CDQ (32-bit dividend: sign-extend EAX into EDX:EAX) or CQO
		 * (64-bit: RAX into RDX:RAX) - same single opcode byte, REX.W
		 * is the only difference, same pattern as every other width-
		 * dependent instruction in this file. CWD (16-bit: AX into
		 * DX:AX) is the SAME 0x99 opcode too, just under the 0x66
		 * prefix instead of REX.W - amd64's own operand-size story is
		 * consistent here, not a special case. No operands - always
		 * implicitly RAX/RDX (or AX/DX, narrowed). */
		n = 0;
		if(in->width == 2)
			p[n++] = 0x66;
		if(in->width == 8)
			p[n++] = rex(1, 0, 0);
		p[n++] = 0x99;
		return n;

	case AIDIV:
	case ADIV:
		/* IDIV/DIV r/m - same opcode group 0xF7 (the F6/F7 "Unary
		 * Group 3"), differing only in the ModRM reg field that
		 * selects which member of the group: /7 IDIV (signed), /6 DIV
		 * (unsigned) - divides the implicit RDX:RAX pair by dst (the
		 * one explicit operand, the divisor), quotient to RAX,
		 * remainder to RDX (at width 2: DX:AX, quotient AX, remainder
		 * DX - same shape, narrower). AIDIV needs ACWD (sign-extend)
		 * run immediately before it, ADIV needs RDX genuinely zeroed
		 * instead (the selector's own ODIV/OMOD case picks the matching
		 * pair based on the operand's real signedness). */
		n = 0;
		if(in->width == 2)
			p[n++] = 0x66;
		if(in->width == 8 || in->dst.reg >= R8)
			p[n++] = rex(in->width==8, 0, in->dst.reg>=R8);
		p[n++] = 0xf7;
		p[n++] = modrm(3, in->op==AIDIV ? 7 : 6, in->dst.reg);
		return n;

	case ASHL:
	case ASHR:
	case ASAR:
		/* SHL/SHR/SAR r/m, CL - opcode group 0xD3, /4 /5 /7 respectively
		 * (Group 2 - the same family ASUBI's own 0x81 comes from, one
		 * opcode byte shared by several operations, selected by
		 * ModRM.reg) - the shift count is always CL, implicit, never
		 * encoded as an operand here (the selector's own OALSH/OARSH case
		 * is what actually gets the count into RCX beforehand). */
		n = 0;
		if(in->width == 2)
			p[n++] = 0x66;
		if(in->width == 8 || in->dst.reg >= R8)
			p[n++] = rex(in->width==8, 0, in->dst.reg>=R8);
		p[n++] = in->src.type == Dconst ? 0xc1 : 0xd3;
		p[n++] = modrm(3, in->op==ASHL ? 4 : in->op==ASHR ? 5 : 7, in->dst.reg);
		if(in->src.type == Dconst)
			p[n++] = in->src.ival;
		return n;

	case ASUBI:
		/* SUB r/m, imm32 - opcode group 0x81 /5. */
		n = 0;
		if(in->width == 8 || in->dst.reg >= R8)
			p[n++] = rex(in->width==8, 0, in->dst.reg>=R8);
		p[n++] = 0x81;
		p[n++] = modrm(3, 5, in->dst.reg);
		putimm32(p+n, in->src.ival);
		return n+4;

	case APUSH:
		n = 0;
		if(in->dst.reg >= R8)
			p[n++] = rex(0, 0, 1);
		p[n++] = 0x50 | (in->dst.reg&7);
		return n;

	case APOP:
		n = 0;
		if(in->dst.reg >= R8)
			p[n++] = rex(0, 0, 1);
		p[n++] = 0x58 | (in->dst.reg&7);
		return n;

	case ARET:
		p[0] = 0xc3;
		return 1;

	case ASYSCALL:
		p[0] = 0x0f;
		p[1] = 0x05;
		return 2;

	case ACMP:
		return encalu(p, 0x39, 7, in);

	case AJMPR:
	case ACALLR:
		/* JMP/CALL r/m64 - opcode group 0xFF /4 or /2 (the FE/FF
		 * "Group 5"), same register-
		 * direct ModRM shape as AIDIV's own 0xF7 /7 just above.
		 * Always a full 64-bit call regardless of REX.W (default
		 * operand size for CALL/JMP is already 64 bits in long mode -
		 * unlike AADD/ASUB/etc, there's no 32-bit r/m64 form to
		 * disambiguate from, so no REX.W bit is ever needed here). */
		n = 0;
		if(in->dst.reg >= R8)
			p[n++] = rex(0, 0, in->dst.reg>=R8);
		p[n++] = 0xff;
		p[n++] = modrm(3, in->op == ACALLR ? 2 : 4, in->dst.reg);
		return n;

	case ALEAPC:
		return encleapc(p, pc, labeloff, nlabels, in->src.ival, unresolvedok, in->dst.reg);

	case AMOVSD:
		sse = in->width == 4 ? 0xf3 : 0xf2;
		/* F2 0F 10 /r (load, dst=Dreg) or F2 0F 11 /r (store, src=Dreg,
		 * dst=Dmem/Dabs) - MOVSD's own two opcodes differ only in
		 * which operand is the register vs the memory operand,
		 * mirroring AMOV's own load/store pair (0x8B/0x89) exactly,
		 * just with the mandatory 0xF2 prefix ahead of the 0F escape
		 * (six.h's own note on why this one is never conditional). */
		if(in->dst.type == Dabs)
			return encsseabs(p, sse, 0x11, 0, in->src.reg, in->dst.ival, ripsym(&in->dst));
		if(in->src.type == Dabs)
			return encsseabs(p, sse, 0x10, 0, in->dst.reg, in->src.ival, ripsym(&in->src));
		if(in->dst.type == Dmem)
			return encssemem(p, sse, 0x11, 0, in->src.reg, &in->dst);
		if(in->src.type == Dmem)
			return encssemem(p, sse, 0x10, 0, in->dst.reg, &in->src);
		return encsseregreg(p, sse, 0x10, 0, in->dst.reg, in->src.reg);

	case AADDSD:
		sse = in->width == 4 ? 0xf3 : 0xf2;
		return encsseregreg(p, sse, 0x58, 0, in->dst.reg, in->src.reg);
	case ASUBSD:
		sse = in->width == 4 ? 0xf3 : 0xf2;
		return encsseregreg(p, sse, 0x5c, 0, in->dst.reg, in->src.reg);
	case AXORPD:
		return encsseregreg(p, 0x66, 0x57, 0, in->dst.reg, in->src.reg);
	case AMULSD:
		sse = in->width == 4 ? 0xf3 : 0xf2;
		return encsseregreg(p, sse, 0x59, 0, in->dst.reg, in->src.reg);
	case ADIVSD:
		sse = in->width == 4 ? 0xf3 : 0xf2;
		return encsseregreg(p, sse, 0x5e, 0, in->dst.reg, in->src.reg);
	case AUCOMISD:
		/* 66 0F 2E /r - the ONE opcode in this family whose mandatory
		 * prefix is 0x66, not 0xF2 (Intel's own encoding, not a
		 * pattern this port invented - UCOMISD/COMISD share the 0x2E/
		 * 0x2F opcode pair with the PACKED, not scalar, comparison
		 * instructions, which is what actually picks 66 here instead
		 * of F2/F3). */
		return encsseregreg(p, in->width == 4 ? 0 : 0x66, 0x2e, 0, in->dst.reg, in->src.reg);
	case ACVTSI2SD:
		sse = 0xf2;
		return encsseregreg(p, sse, 0x2a, in->width==8, in->dst.reg, in->src.reg);
	case ACVTTSD2SI:
		sse = 0xf2;
		return encsseregreg(p, sse, 0x2c, in->width==8, in->dst.reg, in->src.reg);

	case ACVTSI2SS:
		return encsseregreg(p, 0xf3, 0x2a, in->width==8, in->dst.reg, in->src.reg);
	case ACVTTSS2SI:
		return encsseregreg(p, 0xf3, 0x2c, in->width==8, in->dst.reg, in->src.reg);
	case ACVTSS2SD:
		return encsseregreg(p, 0xf3, 0x5a, 0, in->dst.reg, in->src.reg);
	case ACVTSD2SS:
		return encsseregreg(p, 0xf2, 0x5a, 0, in->dst.reg, in->src.reg);

	case AJMP:
		if(fallthroughjump(in))
			return 0;
		return encjump(p, in->op, pc, labeloff, nlabels, in->dst.ival, unresolvedok);

	case ACALL:
	case AJEQ: case AJNE: case AJP: case AJLT: case AJLE: case AJGT: case AJGE:
	case AJLO: case AJLOS: case AJHI: case AJHIS:
		return encjump(p, in->op, pc, labeloff, nlabels, in->dst.ival, unresolvedok);

	case ALABEL:
		return 0;
	}
	return 0;	/* unknown opcode - encodes to nothing, caller's byte count won't match its expectation */
}

/*
 * Two passes: the first walks the whole Inst chain purely to learn
 * where every ALABEL ends up (in byte offset terms - instlen() is the
 * same regardless of pass, see its own note on why); the second
 * actually encodes, now able to compute any jump's rel32 (forward or
 * backward - all labels are already known) in one straight walk. No
 * state survives past this call (labeloff is a local array) - still
 * the same "pure function" this always was, just two passes over the
 * input instead of one.
 *
 * entrylabel/entryoff: with more than one function sharing a single
 * Inst chain (real function calls - see select.c), the ELF entry
 * point is no longer simply "byte 0" (whichever function happened to
 * be emitted first) - it has to be wherever `main`'s own label
 * landed. Passing that label's id here (or -1 to skip this and leave
 * *entryoff untouched, e.g. every existing caller with only one
 * function) gets its resolved offset back out through *entryoff,
 * exactly the same lookup ACALL/AJMP already do internally - a
 * missing label (main's own ALABEL never emitted) is reported the
 * same way an unresolved jump target is, via a -1 return.
 *
 * externlabel[0..nextern)/externname[]/relocs[0..maxrelocs)/nrelocs:
 * see six.h's own note on these. A label id found in externlabel[]
 * that pass 1 ALSO resolved locally (both an ALABEL and a "this could
 * be extern" entry) simply encodes the LOCAL definition, same as
 * always - externlabel[] only ever matters for a label pass 1 left
 * unresolved, never overrides a real one.
 */
static int
externidx(long id, long *externlabel, int nextern)
{
	int i;

	for(i = 0; i < nextern; i++)
		if(externlabel[i] == id)
			return i;
	return -1;
}

static int
isjumpop(int op)
{
	switch(op){
	case AJMP: case ACALL:
	case AJEQ: case AJNE: case AJP: case AJLT: case AJLE: case AJGT: case AJGE:
	case AJLO: case AJLOS: case AJHI: case AJHIS:
		return 1;
	}
	return 0;
}

/*
 * six_localsym's GOT rewrite (six.h), after six_liveness(): an address
 * taken by `mov $sym, r` of an outside symbol becomes a GOT load into r
 * itself; a memory operand [sym] becomes [t], after a GOT load into a
 * register t that is neither live across the instruction nor touched
 * by it. `in` keeps its place in the chain (labels and jumps are never
 * rewritten): it turns into the load, and its old contents follow it.
 */
static int
gotrewrite(Inst *first)
{
	/* never rsp/r12 as a base (no SIB form here), nor callee-saved
	 * registers a function may not have saved */
	static int temps[] = { R11, R10, R9, R8, Rsi, Rdi, Rdx, Rcx, Rax };
	Inst *in, *moved;
	Adres *m;
	unsigned long long busy;
	char *sym;
	int k, t;

	for(in = first; in != 0; in = in->next){
		if(in->op == AMOV && in->dst.type == Dreg && in->src.type == Dconst &&
		   in->src.sym != 0 && !six_localsym(in->src.sym)){
			in->src.got = 1;
			in->width = 8;
			continue;
		}
		m = 0;
		if(outsidemem(&in->dst))
			m = &in->dst;
		else if(outsidemem(&in->src))
			m = &in->src;
		if(m == 0)
			continue;
		busy = in->livein | in->liveout | in->use | in->def;
		if(in->dst.type == Dreg || in->dst.type == Dmem)
			busy |= SIX_GPR(in->dst.reg);
		if(in->src.type == Dreg || in->src.type == Dmem)
			busy |= SIX_GPR(in->src.reg);
		t = -1;
		for(k = 0; k < (int)(sizeof temps / sizeof temps[0]); k++)
			if(!(busy & SIX_GPR(temps[k]))){
				t = temps[k];
				break;
			}
		if(t < 0){
			six_picfail = m->sym;
			return -1;
		}
		sym = m->sym;
		moved = malloc(sizeof(Inst));
		if(moved == 0)
			return -1;
		*moved = *in;
		m = m == &in->dst ? &moved->dst : &moved->src;
		m->type = Dmem;
		m->reg = t;
		m->ival = 0;
		m->scale = 0;
		m->sym = 0;
		memset(in, 0, sizeof *in);
		in->op = AMOV;
		in->width = 8;
		in->dst.type = Dreg;
		in->dst.reg = t;
		in->src.type = Dconst;
		in->src.sym = sym;
		in->src.got = 1;
		in->next = moved;
	}
	return 0;
}

int
six_prepare(Inst *first)
{
	if(six_liveness(first) < 0)
		return -1;
	if(six_localsym != 0 && gotrewrite(first) < 0)
		return -1;
	return 0;
}

long
six_encode(Inst *first, unsigned char *buf, long cap, long entrylabel, long *entryoff,
	long *externlabel, char **externname, int nextern,
	Reloc *relocs, int maxrelocs, int *nrelocs, long *outlabeloff)
{
	Inst *in;
	unsigned char tmp[Maxinst];
	long *labeloff;
	long pc, result;
	int i, len, unresolvedok, nr;
	char *symname;

	if(six_prepare(first) < 0)
		return -1;

	/* Maxlabels is large (4M); keep this off the stack — a 512KiB
	 * frame breaks the self-hosted alef-cc (null labeloff in encjump). */
	labeloff = malloc(Maxlabels * sizeof(long));
	if(labeloff == 0)
		return -1;
	for(i = 0; i < Maxlabels; i++)
		labeloff[i] = -1;

	result = -1;
	pc = 0;
	for(in = first; in != 0; in = in->next){
		if(in->op == ALABEL){
			if(in->dst.ival < 0 || in->dst.ival >= Maxlabels)
				goto out;
			labeloff[in->dst.ival] = pc;
			continue;
		}
		pc += instlen(in);
	}

	if(entrylabel >= 0){
		if(entrylabel >= Maxlabels || labeloff[entrylabel] < 0)
			goto out;
		*entryoff = labeloff[entrylabel];
	}

	nr = 0;
	pc = 0;
	for(in = first; in != 0; in = in->next){
		if(in->op == ALABEL)
			continue;

		unresolvedok = 0;
		i = -1;
		if(isjumpop(in->op) && in->dst.type == Dlabel &&
		   in->dst.ival >= 0 && in->dst.ival < Maxlabels && labeloff[in->dst.ival] < 0){
			i = externidx(in->dst.ival, externlabel, nextern);
			unresolvedok = i >= 0;
		}else if(in->op == ALEAPC && in->src.type == Dlabel &&
		   in->src.ival >= 0 && in->src.ival < Maxlabels && labeloff[in->src.ival] < 0){
			/* Same check, just keyed on `src` (ALEAPC's own label
			 * operand - `dst` is the destination REGISTER instead,
			 * six.h's own note on why this one opcode needs both). */
			i = externidx(in->src.ival, externlabel, nextern);
			unresolvedok = i >= 0;
		}

		if(in->op == ARAW){
			int k;

			if(pc + in->nraw > cap || nr + in->nrrel > maxrelocs)
				goto out;
			memcpy(buf+pc, in->raw, in->nraw);
			for(k = 0; k < in->nrrel; k++){
				if(six_pic && in->rrel[k].type == RelAbs32){
					six_picfail = in->rrel[k].name;
					goto out;
				}
				relocs[nr] = in->rrel[k];
				relocs[nr].offset += pc;
				nr++;
			}
			pc += in->nraw;
			continue;
		}

		len = encinst(in, tmp, pc, labeloff, Maxlabels, unresolvedok);
		if(len < 0 || len != instlen(in) || pc+len > cap)
			goto out;
		memcpy(buf+pc, tmp, len);

		if(i >= 0){
			if(nr >= maxrelocs)
				goto out;
			relocs[nr].offset = pc + len - 4;
			relocs[nr].name = externname[i];
			/* a call/jump out of this file: through the PLT when
			 * the callee turns out to be imported */
			relocs[nr].type = six_pic && in->op != ALEAPC ? RelPlt32 : RelPC32;
			/* position-independent: an outside function's address
			 * comes from the GOT, where the loader puts the real
			 * one - the same value a pointer to it in data gets -
			 * `mov f@GOTPCREL(%rip)`, the same bytes as the lea
			 * but for its opcode */
			if(six_pic && in->op == ALEAPC){
				buf[pc+1] = 0x8b;
				relocs[nr].type = RelGotPCRel32;
			}
			nr++;
		}

		symname = 0;
		if(in->dst.type == Dabs || in->dst.type == Dconst)
			symname = in->dst.sym;
		if(symname == 0 && (in->src.type == Dabs || in->src.type == Dconst))
			symname = in->src.sym;
		if(symname != 0){
			if(nr >= maxrelocs)
				goto out;
			/* disp32/imm32 is always the last 4 bytes - see
			 * encabs() & co. - so a PC-relative one is taken
			 * from the end of the instruction (addend -4, added
			 * by the object writer) */
			relocs[nr].offset = pc + len - 4;
			relocs[nr].name = symname;
			relocs[nr].type = leasym(in) && in->src.got ? RelGotPCRel32 : RelAbs32;
			if(six_pic){
				if(!leasym(in) && !ripsym(&in->dst) && !ripsym(&in->src)){
					six_picfail = symname;
					goto out;
				}
				relocs[nr].type = leasym(in) && in->src.got ? RelGotPCRel32 : RelPCRel32;
			}
			nr++;
		}

		pc += len;
	}
	if(nrelocs)
		*nrelocs = nr;
	if(outlabeloff)
		memcpy(outlabeloff, labeloff, Maxlabels * sizeof(long));
	result = pc;
out:
	free(labeloff);
	return result;
}
