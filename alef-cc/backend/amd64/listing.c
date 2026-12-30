/* amd64 backend: assembly text for alef-as (amd64.h). */
#include "amd64.h"

/*
 * ==== the table-driven toolchain, the implementation: AssemblyPrinter ====
 *
 * six_print() walks the exact same `sixfirst` Inst chain six_encode()
 * would (built by the SAME, unmodified instruction-selection code
 * throughout the rest of this file - nothing above this point knows
 * or cares whether its own output ends up encoded to bytes directly
 * or printed as text) and writes alef-as's own .s syntax instead.
 * Deliberately NOT sharing code with asm6.c's own encinst() - the two
 * are independent implementations of "what does this Inst mean",
 * exactly like alef-as/encode.c is independent of asm6.c (
 * shared pipeline) - the whole POINT of the implementation is having two
 * paths to cross-check against each other (semantic_parity/
 * object_parity/byte_parity, the table-driven toolchain), which a
 * shared helper would quietly defeat.
 */

static char *gp64name[] = {
	"rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi",
	"r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15",
};
static char *gp32name[] = {
	"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi",
	"r8d", "r9d", "r10d", "r11d", "r12d", "r13d", "r14d", "r15d",
};
static char *gp16name[] = {
	"ax", "cx", "dx", "bx", "sp", "bp", "si", "di",
	"r8w", "r9w", "r10w", "r11w", "r12w", "r13w", "r14w", "r15w",
};
static char *gp8name[] = {
	"al", "cl", "dl", "bl", "spl", "bpl", "sil", "dil",
	"r8b", "r9b", "r10b", "r11b", "r12b", "r13b", "r14b", "r15b",
};
static char *xmmname[] = {
	"xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7",
};

/*
 * A label id's own printable name: a real function's own NAME if this
 * id is funcs[i].label (regardless of `defined` - alef-as's own
 * parser resolves an undefined-in-this-file name as an external
 * relocation automatically, exactly the same way six_encode()'s own
 * externlabel[]/externname[] already did), else a synthetic "L<id>" -
 * a pure function of `id`, so a use site and its own ALABEL definition
 * always agree without a lookup table of their own.
 */
static char*
plabelname(long id, char *buf, size_t bufsz)
{
	int i;

	i = labelfunc(id);
	if(i >= 0)
		return funcs[i].name;
	snprint(buf, bufsz, "L%ld", id);
	return buf;
}

/*
 * Prints one Adres operand as alef-as .s text. `width` selects which
 * GP register name table a Dreg operand uses (4/8; 1/2 for the
 * movzx/movsx family's own fixed-width SOURCE - see pwidereg() below,
 * the one caller that ever passes those); `isxmm` overrides to the
 * XMM name table instead (six.h's own float-opcode note: dst/src are
 * always Xmm0-7 for the scalar-double family, a completely separate
 * numbering from Rax..R15 reusing the same small integers).
 *
 * `.sym` on a Dconst operand means "this symbol's own ADDRESS as a
 * value" (movabs/lea role - dataref()'s own Dconst branch, an IR
 * ADDRESS of an extern) - printed as the bare name. `.sym`
 * on a Dabs operand means "dereference this global" (dataref()'s own
 * Dabs branch, every ordinary read/write of a global's VALUE) -
 * printed as `[name]` (parse.h's own OP_RIPMEM - see its note on why
 * the two spellings are kept syntactically distinct, never
 * interchangeable). nativeobjmode is unconditionally 1 while six_print()
 * runs (main.c's own note on `-6 -S`), so dataref() always takes the
 * symbolic branch - a Dabs with no `.sym` here would mean the OTHER,
 * direct-absolute-address branch dataref() only takes when NOT in
 * object mode, which can't happen on this path; treated as an
 * internal-bug fatal(), not guessed at.
 */
static char*
poperand(Adres *a, char *buf, size_t bufsz, int width, int isxmm)
{
	switch(a->type){
	case Dreg:
		if(isxmm)
			return xmmname[(int)a->reg];
		switch(width){
		case 1: return gp8name[(int)a->reg];
		case 2: return gp16name[(int)a->reg];
		case 4: return gp32name[(int)a->reg];
		default: return gp64name[(int)a->reg];
		}
	case Dconst:
		if(a->sym && a->got){
			/* six_prepare(): the address comes from the GOT */
			snprint(buf, bufsz, "[%s@GOTPCREL]", a->sym);
			return buf;
		}
		if(a->sym){
			snprint(buf, bufsz, "%s", a->sym);
			return buf;
		}
		snprint(buf, bufsz, "%ld", a->ival);
		return buf;
	case Dmem:
		/*
		 * `a->reg`, NOT a hardcoded "rbp" - a real, confirmed bug
		 * found running the implementation against real compiler output
		 * (the table-driven toolchain): six.h's own Adres comment
		 * ("Dmem: base register (always Rbp today)") describes every
		 * case that PORT had built so far, not a real invariant this
		 * printer can assume - a pointer DEREFERENCE (`*p = n;`)
		 * genuinely uses whatever GP register `p` was loaded into as
		 * the base, e.g. `mov [rcx],eax`, never `[rbp+...]` at all.
		 * Hardcoding "rbp" here silently printed a completely
		 * different memory location - `[rbp+0]`, the saved-RBP slot
		 * itself, corrupting the frame pointer the instant such a
		 * store executed (comma_and.l's own `(*p = n, 1)` is the
		 * exact trigger that surfaced this).
		 */
		if(a->scale){
			snprint(buf, bufsz, "[%s+%s*%d%s%ld]", gp64name[(int)a->reg],
				gp64name[(int)a->index], a->scale, a->ival < 0 ? "" : "+", a->ival);
			return buf;
		}
		snprint(buf, bufsz, "[%s%s%ld]", gp64name[(int)a->reg], a->ival < 0 ? "" : "+", a->ival);
		return buf;
	case Dabs:
		if(!a->sym)
			fatal("native backend (six_print): absolute address with no symbol "
				"(native backend internal bug - assembly text is always "
				"relocatable)");
		snprint(buf, bufsz, "[%s]", a->sym);
		return buf;
	default:
		fatal("native backend (six_print): unexpected Adres operand (type %d)", a->type);
		return buf;
	}
}

static void
p2(FILE *f, char *mnem, Inst *in, int isxmm)
{
	char b1[128], b2[128];

	fprintf(f, "\t%s %s,%s\n", mnem,
		poperand(&in->dst, b1, sizeof b1, in->width, isxmm),
		poperand(&in->src, b2, sizeof b2, in->width, isxmm));
}

static void
p1w(FILE *f, char *mnem, Inst *in, int width)
{
	char b1[128];

	fprintf(f, "\t%s %s\n", mnem, poperand(&in->dst, b1, sizeof b1, width, 0));
}

static void
p1(FILE *f, char *mnem, Inst *in)
{
	p1w(f, mnem, in, in->width);
}

static void
p0(FILE *f, char *mnem)
{
	fprintf(f, "\t%s\n", mnem);
}

static void
pjump(FILE *f, char *mnem, Inst *in)
{
	char buf[64];
	int i, plt;

	/* position-independent code: a call leaving this object - to an
	 * outside function, or to one of its own a shared object may see
	 * interposed - goes through the PLT */
	plt = 0;
	if(six_pic && (in->op == ACALL || in->op == AJMP)){
		i = labelfunc(in->dst.ival);
		if(i >= 0)
			plt = !funcs[i].defined || (curopts->pie == 0 && funcs[i].global &&
				symvis(funcs[i].name) == Obj6Default);
	}
	fprintf(f, "\t%s %s%s\n", mnem, plabelname(in->dst.ival, buf, sizeof buf),
		plt ? "@PLT" : "");
}

/* x87 memory operands are plain addresses, so the mnemonic says their
 * size, spelled as in isa/tables/x86_64.tab */
static void
px87(FILE *f, char *mnem, Adres *m)
{
	char b[128];

	fprintf(f, "\t%s %s\n", mnem, poperand(m, b, sizeof b, 8, 0));
}

static char*
x87name(long code)
{
	switch(code){
	case 0xd9e0: return "fchs";
	case 0xdec1: return "faddp";
	case 0xdec9: return "fmulp";
	/* with operands: alone they would be AT&T's, which swaps them with
	 * fsubrp and fdivrp */
	case 0xdee9: return "fsubp st1,st0";
	case 0xdef9: return "fdivp st1,st0";
	case 0xdfe9: return "fucomip st0,st1";
	case 0xddd8: return "fstp st0";
	}
	fatal("native backend (six_print): unexpected x87 instruction (%lx)", code);
	return nil;
}

static void
pinst(FILE *f, Inst *in)
{
	char b1[128], b2[128], b3[64];

	switch(in->op){
	case ALABEL:
		fprintf(f, "%s:\n", plabelname(in->dst.ival, b1, sizeof b1));
		break;
	case AMOV:
		if(six_pic && in->dst.type == Dreg && in->src.type == Dconst &&
		   in->src.sym != nil && !in->src.got){
			/* a symbol's address, rip-relative */
			fprintf(f, "\tlea %s,[%s]\n", gp64name[(int)in->dst.reg], in->src.sym);
			break;
		}
		/* no instruction: asm6.c leaves it out too (instlen()) */
		if(in->dst.type == Dreg && in->src.type == Dreg &&
		   in->dst.reg == in->src.reg && in->width != 4)
			break;
		p2(f, "mov", in, 0);
		break;
	case ALEA:
		p2(f, "lea", in, 0);
		break;
	case AMOVSXD:
		/* dst always reg64 (that's the whole point of this opcode -
		 * 32->64 sign-extend), src always reg32 (fixed by the opcode,
		 * never Inst.width) - the one case p2()'s "same width for
		 * both operands" assumption is wrong for, so spelled out by
		 * hand instead of reused. */
		fprintf(f, "\tmovsxd %s,%s\n",
			poperand(&in->dst, b1, sizeof b1, 8, 0),
			poperand(&in->src, b2, sizeof b2, 4, 0));
		break;
	case AMOVZXB:
	case AMOVSXB:
	case AMOVZXW:
	case AMOVSXW:
		/* dst uses Inst.width (4 or 8 - the DESTINATION's, six.h's
		 * own note); src is fixed 8-bit (...B) or 16-bit (...W) by
		 * the opcode itself, never Inst.width - same "not a uniform
		 * p2() shape" reasoning as AMOVSXD just above. */
		fprintf(f, "\t%s %s,%s\n",
			in->op == AMOVZXB ? "movzx" : in->op == AMOVSXB ? "movsx" :
			in->op == AMOVZXW ? "movzx" : "movsx",
			poperand(&in->dst, b1, sizeof b1, in->width, 0),
			poperand(&in->src, b2, sizeof b2,
				(in->op == AMOVZXB || in->op == AMOVSXB) ? 1 : 2, 0));
		break;
	case AADD: p2(f, "add", in, 0); break;
	case ASUB: p2(f, "sub", in, 0); break;
	case AIMUL: p2(f, "imul", in, 0); break;
	case AAND: p2(f, "and", in, 0); break;
	case AOR: p2(f, "or", in, 0); break;
	case AXOR: p2(f, "xor", in, 0); break;
	case ACWD:
		/* mnemonic itself picks the width (six.h's own note: "CDQ for
		 * a 32-bit dividend, CQO for 64-bit - same opcode, REX.W is
		 * the only difference") - no operands either way. */
		p0(f, in->width == 8 ? "cqo" : "cdq");
		break;
	case AIDIV: p1(f, "idiv", in); break;
	case ADIV: p1(f, "div", in); break;
	/* by CL, which the one-operand form leaves unsaid, or by a constant */
	case ASHL: in->src.type == Dconst ? p2(f, "shl", in, 0) : p1(f, "shl", in); break;
	case ASHR: in->src.type == Dconst ? p2(f, "shr", in, 0) : p1(f, "shr", in); break;
	case ASAR: in->src.type == Dconst ? p2(f, "sar", in, 0) : p1(f, "sar", in); break;
	case ASUBI: p2(f, "sub", in, 0); break;
	case APUSH:
		/* Always a full 64-bit register on x86-64 - there is no
		 * 32-bit push/pop in long mode at all, regardless of
		 * Inst.width (this table has no `push reg32`/`pop reg32`
		 * record to match one anyway, on purpose). */
		p1w(f, "push", in, 8);
		break;
	case APOP:
		p1w(f, "pop", in, 8);
		break;
	case ARET: p0(f, "ret"); break;
	case ASYSCALL: p0(f, "syscall"); break;
	case ARAW: {
		int k;

		fprintf(f, "\t.byte");
		for(k = 0; k < in->nraw; k++)
			fprintf(f, "%s%d", k ? "," : " ", in->raw[k]);
		fprintf(f, "\n");
		break;
	}
	case ACMP: p2(f, "cmp", in, 0); break;
	case AJMP: pjump(f, "jmp", in); break;
	case AJMPR: p1w(f, "jmp", in, 8); break;
	case ACALL: pjump(f, "call", in); break;
	case ACALLR:
		/* dst: a function POINTER, always a full 64-bit GP register -
		 * same reasoning as APUSH/APOP just above. */
		p1w(f, "call", in, 8);
		break;
	case ALEAPC:
		/* dst: reg64 (an address is always 64 bits). src: NOT an
		 * ordinary Adres at all here - six.h's own note, encleapc()'s
		 * (asm6.c) own signature: `in->src.ival` IS the label id
		 * directly, the same shape AJMP/ACALL's own `dst.ival`
		 * already is, just carried on `src` instead of `dst` for this
		 * one opcode. `lea reg64,rel32` (isa/tables/x86_64.tab) is
		 * exactly this shape: a plain label operand, resolved the
		 * same way any other jump/call target is. */
		{
			int i, outside = 0;

			/* position-independent: an outside function's address
			 * from the GOT (see six_encode()) */
			if(six_pic){
				i = labelfunc(in->src.ival);
				if(i >= 0)
					outside = !funcs[i].defined;
			}
			if(outside)
				fprintf(f, "\tmov %s,[%s@GOTPCREL]\n",
					poperand(&in->dst, b1, sizeof b1, 8, 0),
					plabelname(in->src.ival, b3, sizeof b3));
			else
				fprintf(f, "\tlea %s,%s\n",
					poperand(&in->dst, b1, sizeof b1, 8, 0),
					plabelname(in->src.ival, b3, sizeof b3));
		}
		break;
	case AJEQ: pjump(f, "je", in); break;
	case AJNE: pjump(f, "jne", in); break;
	case AJP: pjump(f, "jp", in); break;
	case AJLT: pjump(f, "jl", in); break;
	case AJLE: pjump(f, "jle", in); break;
	case AJGT: pjump(f, "jg", in); break;
	case AJGE: pjump(f, "jge", in); break;
	case AJLO: pjump(f, "jb", in); break;
	case AJLOS: pjump(f, "jbe", in); break;
	case AJHI: pjump(f, "ja", in); break;
	case AJHIS: pjump(f, "jae", in); break;
	case AMOVSD:
		/* six.h's own note: dst/src are ALWAYS Xmm0-7 (Dreg) EXCEPT
		 * AMOVSD's own Dmem/Dabs forms (a float local's stack slot,
		 * or a float global's own value) - so, unlike the other
		 * scalar-double opcodes below, EITHER side (never both) can
		 * be non-Dreg here; p2()'s single `isxmm` flag can't express
		 * "whichever operand is Dreg is the xmm one", spelled out by
		 * hand instead. */
		fprintf(f, "\t%s %s,%s\n", in->width == 4 ? "movss" : "movsd",
			poperand(&in->dst, b1, sizeof b1, 8, in->dst.type == Dreg),
			poperand(&in->src, b2, sizeof b2, 8, in->src.type == Dreg));
		break;
	case AADDSD: p2(f, in->width == 4 ? "addss" : "addsd", in, 1); break;
	case ASUBSD: p2(f, in->width == 4 ? "subss" : "subsd", in, 1); break;
	case AXORPD: p2(f, "xorpd", in, 1); break;
	case AMULSD: p2(f, in->width == 4 ? "mulss" : "mulsd", in, 1); break;
	case ADIVSD: p2(f, in->width == 4 ? "divss" : "divsd", in, 1); break;
	case AUCOMISD: p2(f, in->width == 4 ? "ucomiss" : "ucomisd", in, 1); break;
	case ACVTSI2SD:
		/* dst: always xmm. src: a GP register, width-dependent (six.h's
		 * own note: "int32 or, with rexw, int64") - mixed register
		 * files, p2()'s single `isxmm` can't express this either. */
		fprintf(f, "\tcvtsi2sd %s,%s\n",
			poperand(&in->dst, b1, sizeof b1, 8, 1),
			poperand(&in->src, b2, sizeof b2, in->width, 0));
		break;
	case ACVTSI2SS:
		fprintf(f, "\tcvtsi2ss %s,%s\n",
			poperand(&in->dst, b1, sizeof b1, 8, 1),
			poperand(&in->src, b2, sizeof b2, in->width, 0));
		break;
	case ACVTTSS2SI:
		fprintf(f, "\tcvttss2si %s,%s\n",
			poperand(&in->dst, b1, sizeof b1, in->width, 0),
			poperand(&in->src, b2, sizeof b2, 8, 1));
		break;
	case AFLD:
		px87(f, in->width == 4 ? "flds" : in->width == 8 ? "fldl" : "fldt", &in->src);
		break;
	case AFSTP:
		px87(f, in->width == 4 ? "fstps" : in->width == 8 ? "fstpl" : "fstpt", &in->dst);
		break;
	case AFILD:
		px87(f, in->width == 4 ? "fildl" : "fildll", &in->src);
		break;
	case AFISTTP:
		px87(f, in->width == 4 ? "fisttpl" : "fisttpll", &in->dst);
		break;
	case AFOP: p0(f, x87name(in->src.ival)); break;
	case ACVTSS2SD: p2(f, "cvtss2sd", in, 1); break;
	case ACVTSD2SS: p2(f, "cvtsd2ss", in, 1); break;
	case ACVTTSD2SI:
		/* Mirror of ACVTSI2SD: dst is the width-dependent GP register,
		 * src is always xmm. */
		fprintf(f, "\tcvttsd2si %s,%s\n",
			poperand(&in->dst, b1, sizeof b1, in->width, 0),
			poperand(&in->src, b2, sizeof b2, 8, 1));
		break;
	default:
		fatal("native backend (six_print): unexpected Inst opcode (%d) - "
			"native backend internal bug", in->op);
	}
}

/*
 * Prints data-bearing sections for -S: .rodata (string literals / safe
 * const), .data (mutable + reloc-bearing const), and .bss (.comm).
 * Each globals[] entry carries its section (Obj6Rodata/Data/Bss) and an
 * offset into the matching buffer — reading rodata symbols from data[]
 * was a real crash after Obj6Rodata landed (`alef-cc -6 -S` on any file
 * with a string literal).
 */
static void
pglobbytes(FILE *f, int gi, unsigned char *seg)
{
	int j;
	long off, end;

	off = globals[gi].offset;
	end = off + globals[gi].size;
	fprintf(f, "%s:\n", globals[gi].name);
	while(off < end){
		for(j = 0; j < ndatarelocs; j++)
			if(datarelocs[j].dataoff == off
			&& globals[gi].section == Obj6Data)
				break;
		if(j < ndatarelocs && globals[gi].section == Obj6Data){
			char *target = datarelocs[j].name;
			if(datarelocs[j].addend)
				fprintf(f, "\t.quad %s%+ld\n", target, datarelocs[j].addend);
			else
				fprintf(f, "\t.quad %s\n", target);
			off += 8;
			continue;
		}
		fprintf(f, "\t.byte %d\n", seg[off]);
		off++;
	}
}

static void
pdata(FILE *f)
{
	int i, nro, nda, nbs;

	if(nglobals == 0)
		return;

	nro = nda = nbs = 0;
	for(i = 0; i < nglobals; i++){
		if(globals[i].section == Obj6Rodata)
			nro++;
		else if(globals[i].section == Obj6Data)
			nda++;
		else if(globals[i].section == Obj6Bss)
			nbs++;
	}

	if(nro){
		fprintf(f, ".section .rodata\n");
		for(i = 0; i < nglobals; i++)
			if(globals[i].section == Obj6Rodata && globals[i].global)
				fprintf(f, ".globl %s\n", globals[i].name);
		for(i = 0; i < nglobals; i++)
			if(globals[i].section == Obj6Rodata)
				pglobbytes(f, i, rodata);
	}

	if(nda){
		fprintf(f, ".data\n");
		for(i = 0; i < nglobals; i++)
			if(globals[i].section == Obj6Data && globals[i].global)
				fprintf(f, ".globl %s\n", globals[i].name);
		for(i = 0; i < nglobals; i++)
			if(globals[i].section == Obj6Data)
				pglobbytes(f, i, data);
	}

	if(nbs){
		fprintf(f, ".bss\n");
		for(i = 0; i < nglobals; i++){
			if(globals[i].section != Obj6Bss)
				continue;
			if(globals[i].global)
				fprintf(f, ".globl %s\n", globals[i].name);
			fprintf(f, "%s:\n", globals[i].name);
			fprintf(f, "\t.zero %ld\n", globals[i].size);
		}
	}
}

void
amd64_print(const CompilationContext *c, const IrModule *unit, char *path)
{
	FILE *f;
	Inst *in;
	int i;

	setunit(c);
	curunit = unit;
	f = fopen(path, "w");
	if(f == nil)
		fatal("native backend (six_print): could not create '%s'", path);

	/* the same position-independent preparation six_object() gives
	 * the encoder: outside data through the GOT */
	six_pic = curopts->pic != 0;
	six_localsym = definedhere;
	six_picfail = nil;
	if(six_prepare(sixfirst) < 0)
		fatal("native backend (six_print): no position-independent form for a "
			"reference to '%s'", six_picfail != nil ? six_picfail : "?");

	pdata(f);

	fprintf(f, ".text\n");
	for(i = 0; i < nfuncs; i++)
		if(funcs[i].global)
			fprintf(f, ".globl %s\n", funcs[i].name);

	for(in = sixfirst; in != nil; in = in->next)
		pinst(f, in);

	fclose(f);
}
