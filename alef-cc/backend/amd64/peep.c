/*
 * amd64 backend: cleanup of one function's instructions (peep.c).
 *
 * The selector (select.c) computes in RAX/RCX/RDX and gives a temporary
 * that outlives one instruction a word of the frame, so its output is
 * full of moves.  Here, over the finished Inst chain of the function:
 *
 *   - a register that is a copy of another is read from the original, and
 *     one that holds a constant becomes an immediate (copies());
 *   - a frame word is read from the register it was stored from, and a
 *     word nothing reads is not stored (cells());
 *   - a word used only inside one block moves to a free register
 *     (cellregs());
 *   - `mov B,A` after which A is dead makes the instructions that computed
 *     A compute B (rename1());
 *   - an instruction whose result is dead goes (dead()).
 *
 * Only the words of temporaries are touched: the selector is the one that
 * names them, always as [rbp+off], and no pointer reaches them.  Every
 * other memory access stays, in its order.
 *
 * A basic block starts at a label some jump names; the labels of the line
 * table are not boundaries.  The flags need no care: only ACMP and
 * AUCOMISD write flags that are read, by the jumps right after them.
 */
#include "amd64.h"

typedef unsigned long long Regs;

#define ALLREGS (~0ULL)
#define FRAMEREGS (SIX_GPR(Rsp)|SIX_GPR(Rbp))

typedef struct Peep Peep;
struct Peep {
	Inst **v;
	int n;
	char *leader;		/* instruction k starts a block */
	int *target;		/* the index a direct jump goes to, or -1 */
	Regs *use, *def, *out;
	Regs result;		/* the registers a return hands back */
	long lo, hi;		/* [RBP+lo, RBP+hi): the temporaries' words */
	int ncell;
	char *cell;		/* what is known of each word: C... */
};

enum {
	CNone,			/* not seen */
	CGpr,			/* 8-byte integer moves only */
	CXmm4, CXmm8,		/* scalar moves of one precision only */
	CMixed
};

static int
isjcc(int op)
{
	return op >= AJEQ && op <= AJHIS;
}

/* What instruction k reads and writes, with what liveness needs beyond
 * six_usedef(): a return reads what the caller expects preserved. */
static void
usedef(Peep *P, int k)
{
	Inst *in;

	in = P->v[k];
	if(in->op == ALABEL) {
		P->use[k] = P->def[k] = 0;
		return;
	}
	six_usedef(in, &P->use[k], &P->def[k]);
	if(in->op == ARET)
		P->use[k] = P->result | SIX_SYSV_CALLEE_GP;
}

/* Takes instruction k out: a label nothing names. */
static void
drop(Peep *P, int k)
{
	Inst *in;

	in = P->v[k];
	in->op = ALABEL;
	in->dst.type = Dlabel;
	in->dst.ival = -1;
	in->src.type = Dnone;
	P->use[k] = P->def[k] = 0;
}

static void
liveness(Peep *P)
{
	Regs out, in;
	Regs *livein;
	int k, changed;

	livein = mallocz((P->n + 1) * sizeof livein[0], 1);
	if(livein == nil)
		fatal("native backend: out of memory");
	for(k = 0; k < P->n; k++) {
		usedef(P, k);
		P->out[k] = 0;
	}
	livein[P->n] = ALLREGS;
	do {
		changed = 0;
		for(k = P->n - 1; k >= 0; k--) {
			switch(P->v[k]->op) {
			case AJMP:
				out = P->target[k] >= 0 ? livein[P->target[k]] : ALLREGS;
				break;
			case AJMPR:
				out = ALLREGS;
				break;
			case ARET:
				out = 0;
				break;
			default:
				out = livein[k+1];
				if(isjcc(P->v[k]->op))
					out |= P->target[k] >= 0 ? livein[P->target[k]] : ALLREGS;
			}
			in = P->use[k] | (out & ~P->def[k]);
			if(out != P->out[k] || in != livein[k]) {
				P->out[k] = out;
				livein[k] = in;
				changed = 1;
			}
		}
	} while(changed);
	free(livein);
}

/* The temporary's word `a` names, or -1. */
static int
cellof(Peep *P, Adres *a)
{
	if(a->type != Dmem || a->reg != Rbp || a->scale != 0 || a->ival < P->lo || a->ival >= P->hi)
		return -1;
	return (int)((a->ival - P->lo) / 8);
}

/* How `in` accesses the word c, of which it names an address. */
static int
cellkind(Peep *P, Inst *in, Adres *a)
{
	if((a->ival - P->lo) % 8 != 0)
		return CMixed;
	if(in->op == AMOV && in->width == 8 && (a == &in->src ? in->dst.type : in->src.type) == Dreg)
		return CGpr;
	if(in->op == AMOVSD)
		return in->width == 4 ? CXmm4 : CXmm8;
	return CMixed;
}

static void
classify(Peep *P)
{
	Inst *in;
	Adres *a;
	int k, c, s, kind;

	memset(P->cell, CNone, P->ncell);
	for(k = 0; k < P->n; k++) {
		in = P->v[k];
		for(s = 0; s < 2; s++) {
			a = s ? &in->src : &in->dst;
			if((c = cellof(P, a)) < 0)
				continue;
			kind = cellkind(P, in, a);
			if(P->cell[c] != CNone && P->cell[c] != kind)
				kind = CMixed;
			P->cell[c] = kind;
			/* an extended value covers two words, however it is named */
			if(in->width == 16 && c + 1 < P->ncell)
				P->cell[c+1] = CMixed;
		}
	}
}

/* Registers that instruction k reads without naming them. */
static Regs
implicit(Inst *in)
{
	switch(in->op) {
	case ACWD:
	case AIDIV:
	case ADIV:
		return SIX_GPR(Rax)|SIX_GPR(Rdx);
	case ASHL:
	case ASHR:
	case ASAR:
		return in->src.type == Dconst ? 0 : SIX_GPR(Rcx);
	case ACALL:
	case ACALLR:
	case AJMPR:
	case ASYSCALL:
	case ARAW:
	case ARET:
	case AJMP:
		return ALLREGS;
	}
	return 0;
}

/* Whether the register in in->src is a general one. */
static int
gprsrc(Inst *in)
{
	switch(in->op) {
	case AMOV: case AMOVSXD: case AMOVZXB: case AMOVZXW: case AMOVSXB: case AMOVSXW:
	case AADD: case ASUB: case AIMUL: case AAND: case AOR: case AXOR: case ACMP:
	case ACVTSI2SD: case ACVTSI2SS:
		return in->src.type == Dreg;
	}
	return 0;
}

/* Whether in->dst is a general register the instruction writes. */
static int
gprdst(Inst *in)
{
	switch(in->op) {
	case AMOV: case ALEA: case ALEAPC:
	case AMOVSXD: case AMOVZXB: case AMOVZXW: case AMOVSXB: case AMOVSXW:
	case AADD: case ASUB: case AIMUL: case AAND: case AOR: case AXOR: case ASUBI:
	case ASHL: case ASHR: case ASAR:
	case ACVTTSD2SI: case ACVTTSS2SI:
		return in->dst.type == Dreg;
	}
	return 0;
}

/* The result is written without reading what the register held. */
static int
fulldef(Inst *in)
{
	switch(in->op) {
	case AMOV: case ALEA: case ALEAPC:
	case AMOVSXD: case AMOVZXB: case AMOVZXW: case AMOVSXB: case AMOVSXW:
	case ACVTTSD2SI: case ACVTTSS2SI:
		return in->dst.type == Dreg;
	}
	return 0;
}

static int
regmove(Inst *in)
{
	return in->op == AMOV && in->width == 8 && in->dst.type == Dreg && in->src.type == Dreg;
}

/* Copies and constants, forward through each block. */
static int
copies(Peep *P)
{
	Inst *in;
	int cp[Nreg6], known[Nreg6];
	long val[Nreg6], v;
	int k, r, s, any;
	Regs def;
	Adres *a;

	any = 0;
	for(r = 0; r < Nreg6; r++) {
		cp[r] = -1;
		known[r] = 0;
	}
	for(k = 0; k < P->n; k++) {
		in = P->v[k];
		if(P->leader[k])
			for(r = 0; r < Nreg6; r++) {
				cp[r] = -1;
				known[r] = 0;
			}
		if(in->op == ALABEL)
			continue;
		for(s = 0; s < 2; s++) {
			a = s ? &in->src : &in->dst;
			if(a->type != Dmem)
				continue;
			if(cp[(int)a->reg] >= 0) {
				a->reg = cp[(int)a->reg];
				any = 1;
			}
			if(a->scale != 0 && cp[(int)a->index] >= 0) {
				a->index = cp[(int)a->index];
				any = 1;
			}
		}
		if(gprsrc(in) && cp[(int)in->src.reg] >= 0 &&
		   !(in->op == AXOR && in->dst.reg == in->src.reg)) {
			in->src.reg = cp[(int)in->src.reg];
			any = 1;
		}
		if((in->op == ACMP || in->op == APUSH || in->op == AIDIV || in->op == ADIV ||
		    in->op == ACALLR) && in->dst.type == Dreg && cp[(int)in->dst.reg] >= 0) {
			in->dst.reg = cp[(int)in->dst.reg];
			any = 1;
		}
		if(gprsrc(in) && known[(int)in->src.reg] && (in->width == 4 || in->width == 8) &&
		   (in->op == AADD || in->op == ASUB || in->op == AIMUL || in->op == AAND ||
		    in->op == AOR || in->op == AXOR || in->op == ACMP) &&
		   !(in->op == AXOR && in->dst.reg == in->src.reg)) {
			v = val[(int)in->src.reg];
			if(in->width == 4)
				v = (long)(int)v;
			if(v == (long)(int)v) {
				in->src.type = Dconst;
				in->src.reg = 0;
				in->src.ival = v;
				any = 1;
			}
		}
		six_usedef(in, &P->use[k], &def);
		if(in->op == ARAW)
			def = ALLREGS;
		for(r = 0; r < Nreg6; r++)
			if((def & SIX_GPR(r)) || (cp[r] >= 0 && (def & SIX_GPR(cp[r])))) {
				cp[r] = -1;
				if(def & SIX_GPR(r))
					known[r] = 0;
			}
		if(regmove(in) && in->dst.reg != in->src.reg &&
		   !((SIX_GPR(in->dst.reg)|SIX_GPR(in->src.reg)) & FRAMEREGS))
			cp[(int)in->dst.reg] = in->src.reg;
		if(in->op == AMOV && in->dst.type == Dreg && in->src.type == Dconst &&
		   in->src.sym == nil && (in->width == 4 || in->width == 8)) {
			known[(int)in->dst.reg] = 1;
			val[(int)in->dst.reg] = in->width == 4 ? (long)(unsigned int)in->src.ival : in->src.ival;
		}
	}
	return any;
}

/* A word read back from the register that still holds it, and the stores
 * of words nothing reads. */
static int
cells(Peep *P)
{
	Inst *in;
	int *held;		/* word -> register that holds it, or -1 */
	int *loads;
	int *touched, nt;	/* words with a register now */
	int k, c, r, j, x, any;
	Regs def;

	any = 0;
	held = malloc((P->ncell + 1) * sizeof held[0]);
	touched = malloc((P->ncell + 1) * sizeof touched[0]);
	loads = mallocz((P->ncell + 1) * sizeof loads[0], 1);
	if(held == nil || touched == nil || loads == nil)
		fatal("native backend: out of memory");
	for(c = 0; c < P->ncell; c++)
		held[c] = -1;
	nt = 0;
	for(k = 0; k < P->n; k++) {
		in = P->v[k];
		if(P->leader[k]) {
			for(j = 0; j < nt; j++)
				held[touched[j]] = -1;
			nt = 0;
		}
		if(in->op == ALABEL)
			continue;
		c = cellof(P, &in->src);
		if(c >= 0 && P->cell[c] != CMixed && held[c] >= 0) {
			in->src.type = Dreg;
			in->src.reg = held[c];
			in->src.ival = 0;
			any = 1;
			c = -1;
		}
		six_usedef(in, &P->use[k], &def);
		if(in->op == ARAW)
			def = ALLREGS;
		if(def != 0)
			for(j = 0; j < nt; ) {
				x = touched[j];
				r = held[x] + (P->cell[x] == CGpr ? 0 : 16);
				if(def & (1ULL << r)) {
					held[x] = -1;
					touched[j] = touched[--nt];
				} else
					j++;
			}
		if(c < 0) {
			c = cellof(P, &in->dst);
			r = in->src.reg;
		} else {
			loads[c]++;
			r = in->dst.reg;
		}
		if(c >= 0 && P->cell[c] != CMixed) {
			if(held[c] < 0)
				touched[nt++] = c;
			held[c] = r;
		}
	}
	for(k = 0; k < P->n; k++) {
		in = P->v[k];
		c = cellof(P, &in->dst);
		if(c >= 0 && P->cell[c] != CMixed && loads[c] == 0) {
			drop(P, k);
			any = 1;
		}
	}
	free(held);
	free(touched);
	free(loads);
	return any;
}

/*
 * A word whose accesses all fall in one block, the first a store, moves
 * to a register nothing touches or keeps live from there to its last use.
 */
static int
cellregs(Peep *P)
{
	/* RAX and RCX last: the selector's own, free only by luck */
	static const char gpr[] = { R8, R9, R10, Rsi, Rdi, R11, Rdx, Rcx };
	static const char xmm[] = { Xmm2, Xmm3, Xmm4, Xmm5, Xmm6, Xmm7 };
	int *first, *last, *blk;
	int k, c, b, j, m, r, n, any;
	Inst *in;
	Adres *a;
	Regs busy, bit;

	any = 0;
	first = malloc((P->ncell + 1) * sizeof first[0]);
	last = malloc((P->ncell + 1) * sizeof last[0]);
	blk = malloc((P->ncell + 1) * sizeof blk[0]);
	if(first == nil || last == nil || blk == nil)
		fatal("native backend: out of memory");
	for(c = 0; c < P->ncell; c++)
		first[c] = -1;
	b = 0;
	for(k = 0; k < P->n; k++) {
		in = P->v[k];
		if(P->leader[k])
			b++;
		for(j = 0; j < 2; j++) {
			a = j ? &in->src : &in->dst;
			if((c = cellof(P, a)) < 0 || P->cell[c] == CMixed)
				continue;
			if(first[c] == -1) {
				first[c] = j ? -2 : k;	/* read before written */
				blk[c] = b;
			} else if(blk[c] != b)
				first[c] = -2;
			last[c] = k;
		}
	}
	for(k = 0; k < P->n; k++) {
		c = cellof(P, &P->v[k]->dst);
		if(c < 0 || P->cell[c] == CMixed || first[c] != k || last[c] == k)
			continue;
		busy = P->out[k];
		for(m = k + 1; m < last[c]; m++) {
			if(P->v[m]->op == ARAW)
				busy = ALLREGS;
			busy |= P->use[m] | P->def[m] | P->out[m];
		}
		busy |= P->use[m];
		n = P->cell[c] == CGpr ? (int)sizeof gpr : (int)sizeof xmm;
		for(j = 0; j < n; j++) {
			r = P->cell[c] == CGpr ? gpr[j] : xmm[j];
			bit = P->cell[c] == CGpr ? SIX_GPR(r) : SIX_XMM(r);
			if(!(busy & bit))
				break;
		}
		if(j == n)
			continue;
		for(m = k; m <= last[c]; m++) {
			in = P->v[m];
			for(j = 0; j < 2; j++) {
				a = j ? &in->src : &in->dst;
				if(cellof(P, a) != c)
					continue;
				a->type = Dreg;
				a->reg = r;
				a->ival = 0;
				usedef(P, m);
			}
			if(m < last[c])
				P->out[m] |= bit;
		}
		any = 1;
	}
	free(first);
	free(last);
	free(blk);
	return any;
}

static void
renamereg(Adres *a, int from, int to, int isgpr)
{
	if(a->type == Dreg && isgpr && a->reg == from)
		a->reg = to;
	if(a->type == Dmem) {
		if(a->reg == from)
			a->reg = to;
		if(a->scale != 0 && a->index == from)
			a->index = to;
	}
}

/*
 * v[k] is `mov B,A` and A is dead after it.  Back to the instruction that
 * gave A its value, if nothing between touches B: compute in B instead.
 */
static int
rename1(Peep *P, int k)
{
	Inst *in;
	int a, b, j, m;
	Regs abit, bbit;

	in = P->v[k];
	a = in->src.reg;
	b = in->dst.reg;
	abit = SIX_GPR(a);
	bbit = SIX_GPR(b);
	if(a == b || ((abit | bbit) & FRAMEREGS) || (P->out[k] & abit))
		return 0;
	if(P->leader[k])
		return 0;
	for(j = k - 1; ; j--) {
		if(j < 0)
			return 0;
		in = P->v[j];
		if(in->op != ALABEL) {
			if(isjcc(in->op))
				return 0;
			if(implicit(in) & (abit | bbit))
				return 0;
			if((P->def[j] & abit) && !(P->use[j] & abit) && fulldef(in) && in->dst.reg == a) {
				if(P->def[j] & bbit)
					return 0;
				break;
			}
			if((P->def[j] & abit) && !gprdst(in))
				return 0;
			if((P->use[j] | P->def[j]) & bbit)
				return 0;
		}
		if(P->leader[j])
			return 0;
	}
	P->v[j]->dst.reg = b;
	usedef(P, j);
	for(m = j + 1; m < k; m++) {
		in = P->v[m];
		if(!((P->use[m] | P->def[m]) & abit))
			continue;
		renamereg(&in->dst, a, b, gprdst(in) || in->op == ACMP || in->op == APUSH ||
			in->op == AIDIV || in->op == ADIV);
		renamereg(&in->src, a, b, gprsrc(in));
		usedef(P, m);
	}
	for(m = j; m < k; m++)
		P->out[m] = (P->out[m] & ~abit) | bbit;
	drop(P, k);
	return 1;
}

static int
renames(Peep *P)
{
	int k, any;

	any = 0;
	for(k = 0; k < P->n; k++)
		if(regmove(P->v[k]))
			any |= rename1(P, k);
	return any;
}

/* Results nothing reads. */
static int
dead(Peep *P)
{
	Inst *in;
	int k, any;

	any = 0;
	for(k = P->n - 1; k >= 0; k--) {
		in = P->v[k];
		if(in->op == ALABEL)
			continue;
		if(regmove(in) && in->dst.reg == in->src.reg) {
			drop(P, k);
			any = 1;
			continue;
		}
		if(gprdst(in)) {
			if(in->dst.reg == Rsp || in->dst.reg == Rbp)
				continue;
		} else if(in->op != AMOVSD || in->dst.type != Dreg)
			continue;
		if(P->def[k] == 0 || (P->def[k] & P->out[k]))
			continue;
		/* a load from anywhere else may be from a volatile object */
		if(in->src.type == Dabs || (in->op != ALEA && in->src.type == Dmem &&
		   cellof(P, &in->src) < 0))
			continue;
		drop(P, k);
		any = 1;
	}
	return any;
}

/* Which labels are jumped to, where each direct jump goes. */
static void
blocks(Peep *P)
{
	Inst *in;
	long lab, min, max;
	int *at, k;

	/* but the function's own, given out at the first call to it */
	min = max = -1;
	for(k = 1; k < P->n; k++)
		if(P->v[k]->op == ALABEL && P->v[k]->dst.ival >= 0) {
			lab = P->v[k]->dst.ival;
			if(min < 0 || lab < min)
				min = lab;
			if(lab > max)
				max = lab;
		}
	if(min < 0)
		min = max = 0;
	at = malloc((max - min + 1) * sizeof at[0]);
	if(at == nil)
		fatal("native backend: out of memory");
	for(lab = min; lab <= max; lab++)
		at[lab - min] = -1;
	for(k = 1; k < P->n; k++)
		if(P->v[k]->op == ALABEL && P->v[k]->dst.ival >= 0)
			at[P->v[k]->dst.ival - min] = k;
	memset(P->leader, 0, P->n);
	P->leader[0] = 1;
	for(k = 0; k < P->n; k++) {
		in = P->v[k];
		P->target[k] = -1;
		if(in->op == ALEAPC)
			lab = in->src.ival;
		else if(in->op == AJMP || in->op == ACALL || isjcc(in->op))
			lab = in->dst.ival;
		else
			continue;
		if(lab < min || lab > max || at[lab - min] < 0)
			continue;
		P->leader[at[lab - min]] = 1;
		if(in->op != ALEAPC && in->op != ACALL)
			P->target[k] = at[lab - min];
	}
	free(at);
}

/*
 * Cleans up the instructions from `first`, a function's label, to the end
 * of the chain.  Its temporaries' words are [RBP+lo, RBP+hi); `result`
 * is the set of registers its return hands back.
 */
void
amd64_peep(Inst *first, long lo, long hi, unsigned long long result)
{
	Peep P;
	Inst *in, *prev;
	int k, round, any;

	memset(&P, 0, sizeof P);
	for(in = first; in != nil; in = in->next)
		P.n++;
	P.lo = lo;
	P.result = result;
	P.hi = hi;
	P.ncell = (int)((hi - lo) / 8);
	P.v = malloc((P.n + 1) * sizeof P.v[0]);
	P.leader = malloc(P.n + 1);
	P.target = malloc((P.n + 1) * sizeof P.target[0]);
	P.use = mallocz((P.n + 1) * sizeof P.use[0], 1);
	P.def = mallocz((P.n + 1) * sizeof P.def[0], 1);
	P.out = mallocz((P.n + 1) * sizeof P.out[0], 1);
	P.cell = malloc(P.ncell + 1);
	if(P.v == nil || P.leader == nil || P.target == nil || P.use == nil ||
	   P.def == nil || P.out == nil || P.cell == nil)
		fatal("native backend: out of memory");
	k = 0;
	for(in = first; in != nil; in = in->next)
		P.v[k++] = in;
	blocks(&P);
	classify(&P);
	for(round = 0; round < 8; round++) {
		any = copies(&P);
		any |= cells(&P);
		liveness(&P);
		any |= dead(&P);
		liveness(&P);
		any |= renames(&P);
		liveness(&P);
		any |= cellregs(&P);
		if(!any)
			break;
	}
	/* the dropped ones leave the chain; the first is the function's label */
	prev = first;
	for(k = 1; k < P.n; k++) {
		if(P.v[k]->op == ALABEL && P.v[k]->dst.ival < 0) {
			prev->next = P.v[k]->next;
			free(P.v[k]);
		} else
			prev = P.v[k];
	}
	sixlast = prev;
	free(P.v);
	free(P.leader);
	free(P.target);
	free(P.use);
	free(P.def);
	free(P.out);
	free(P.cell);
}
