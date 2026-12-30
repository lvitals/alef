#include <u.h>
#include <libc.h>
#include <bio.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "../backend.h"
#include "../../middle/ir.h"
#include "../../../isa/isa_target.h"
#include "zsel.h"

/*
 * The Z80 family's instruction selector, shared by the backend of every
 * processor of the family (8080, z80, z180, ez80, r800, z280). On its own
 * it emits Intel 8080 code - the family's root; a descendant's backend
 * passes, through ZCpu (zsel.h), the better sequences its processor has.
 */

/* Unit being compiled: set by every dispatcher entry point. */
static const Target *curtarget;
static const CodegenOptions *curopts;
static const TargetArch *curisaarch;
static const IsaTarget *curisa;
static const ZCpu *zc;		/* the processor's sequences */

/* Generated assembly text, grown on demand. */
static char *textbuf;
static long textlen, textcap;
static char *databuf;
static long datalen, datacap;
static long nextlabel;

/*
 * An SP-addressed frame (ZCpu.spframe): the frame is where a frame
 * pointer would be - (frame) the word the caller's frame pointer would
 * take, reserved but never written, the return address at (frame+2) - so
 * frame = SP + zdepth + zlocals - 2, zlocals the bytes the function
 * reserved (its locals and that word) and zdepth those pushed since.
 * Every PUSH and POP emitted moves zdepth (zsel_emit counts them); the
 * few LD SP,HL say what they did through zspmove().
 */
static int zspf;
static long zdepth, zlocals;

static void
zspmove(long n)
{
	if(zspf)
		zdepth += n;
}

/* the PUSHes and POPs in an emitted text */
static void
zcountpush(const char *text)
{
	const char *p;

	for(p = text; *p != 0; p++) {
		if(strncmp(p, "\tpush ", 6) == 0)
			zdepth += 2;
		else if(strncmp(p, "\tpop ", 5) == 0)
			zdepth -= 2;
		p = strchr(p, '\n');
		if(p == nil)
			break;
	}
}

static void emitdata(char *fmt, ...);
static void zdataflush(FILE*);
static char *zirname(const char*);
/* a float went to a variable argument list in this unit: print's %f
 * %e %g are wanted (CP/M: libcpm's rtcpm_flt, pulled by this name) */
static int zfltused;
/* a C unit passed a float to a variadic function: the C library's
 * printf floating point (fmt_fp.c) is wanted, pulled by __libc_fltused */
static int zcfltused;
/* ... and passed a pointer to a floating object to one: scanf's
 * floating point (scanf_fp.c), pulled by __libc_fltscan */
static int zcfltscan;
long zsel_newlabel(void) { return nextlabel++; }
#define newlabel zsel_newlabel
#define emit zsel_emit
static void label(long n) { emit("__z80_L%ld:\n", n); }
static void jump(char *op, long n) { emit("\t%s __z80_L%ld\n", op, n); }

/* Bare metal has no CP/M to return to: stop the CPU (interrupts can
 * still wake HALT, hence the loop). */
static void
emithalt(void)
{
	long l = newlabel();

	label(l);
	emit("\thalt\n");
	jump("jp", l);
}

/* Append formatted text to *buf, growing it. */
static void
vappend(char **buf, long *len, long *cap, char *fmt, va_list ap)
{
	char text[512];
	int n;

	n = vsnprintf(text, sizeof text, fmt, ap);
	if(n < 0 || n >= (int)sizeof text)
		fatal("Z80 backend: assembly line too long");
	if(*len + n + 1 > *cap) {
		*cap = *cap == 0 ? 64*1024 : *cap * 2;
		if(*cap < *len + n + 1)
			*cap = *len + n + 1;
		*buf = realloc(*buf, *cap);
		if(*buf == nil)
			fatal("Z80 backend: out of memory");
	}
	memcpy(*buf + *len, text, n);
	*len += n;
}

void
zsel_emit(char *fmt, ...)
{
	va_list ap;
	long at;

	at = textlen;
	va_start(ap, fmt);
	vappend(&textbuf, &textlen, &textcap, fmt, ap);
	va_end(ap);
	if(zspf) {
		textbuf[textlen] = 0;
		zcountpush(textbuf + at);
	}
}

/*
 * -g: the source line of the instructions emitted from here on, a
 * "\t.loc n" line before them. The passes over the text carry it with
 * the instruction after it (peep.c, outline.c): the code is the same
 * with and without it.
 */
static long zlocline;

static void
zloc(long line)
{
	if(!curopts->debuginfo)
		return;
	line = unitline(line, curopts->source);
	if(line > 0 && line != zlocline) {
		emit("\t.loc %ld\n", line);
		zlocline = line;
	}
}

/*
 * The unit's functions, for their sizes (zsel_print): a ".size" line after
 * each, written with the text - no pass over it sees them, the code is the
 * same as without. alef-as records the sizes; alef-ld tells the functions
 * from the labels within them by them.
 */
static char **zfuncs;
static int nzfuncs, capzfuncs;

static void
zfuncadd(const char *name)
{
	if(nzfuncs == capzfuncs) {
		capzfuncs = capzfuncs ? capzfuncs * 2 : 64;
		zfuncs = realloc(zfuncs, capzfuncs * sizeof *zfuncs);
		if(zfuncs == nil)
			fatal("Z80 backend: out of memory");
	}
	zfuncs[nzfuncs] = strdup((char*)name);
	if(zfuncs[nzfuncs] == nil)
		fatal("Z80 backend: out of memory");
	nzfuncs++;
}

/* the function a "name:" line (n bytes before the colon) defines, or nil */
static const char *
zfuncat(const char *line, long n)
{
	int k;

	for(k = 0; k < nzfuncs; k++)
		if((long)strlen(zfuncs[k]) == n && strncmp(zfuncs[k], line, n) == 0)
			return zfuncs[k];
	return nil;
}

/* the text's length but its .loc lines: what the outlining weighs, the
 * same with -g as without */
static long
zcodelen(void)
{
	long r, e, n;

	n = 0;
	for(r = 0; r < textlen; r = e + 1) {
		for(e = r; e < textlen && textbuf[e] != '\n'; e++)
			;
		if(e - r < 6 || strncmp(textbuf + r, "\t.loc ", 6) != 0)
			n += e - r + 1;
	}
	return n;
}

static void
emitdata(char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vappend(&databuf, &datalen, &datacap, fmt, ap);
	va_end(ap);
}

/* Every entry point first: the unit's target and options. */
static void
setunit(const ZCpu *cpu, const CompilationContext *c)
{
	zc = cpu;
	curtarget = c->target;
	curopts = &c->codegen;
}

/*
 * The unit's aliases (`__attribute__((alias))`, musl's weak_alias): another
 * name for a symbol this unit defines, global or weak. Its symbol
 * attributes (visibility, constructors) have no output form here.
 */
static void
zaliases(FILE *f, const IrModule *unit)
{
	const IrAlias *a;
	char *name;

	for(a = unit != nil ? unit->aliases : nil; a != nil; a = a->next) {
		name = zirname(a->name);
		fprintf(f, "%s %s\n", a->weak ? ".weak" : ".globl", name);
		fprintf(f, ".set %s, %s\n", name, zirname(a->target));
	}
}

void
zsel_print(const ZCpu *cpu, const CompilationContext *c, const IrModule *unit, char *path)
{
	FILE *f;

	setunit(cpu, c);
	f = fopen(path, "w");
	if(f == nil) fatal("Z80 backend: cannot create '%s'", path);
	if(curopts->debuginfo && curopts->source != nil)
		fprintf(f, ".file \"%s\"\n", curopts->source);
	if(curopts->nostartfiles)
		;	/* the program's own startup code calls main */
	else if(curtarget->caps.freestanding)	/* SP starts at the top of RAM: 0 wraps to 0xFFFF */
		fprintf(f, ".text\n\tld sp,%ld\n\t.relax off\n\tjp main\n\t.relax on\n",
			curopts->stackset ? curopts->stacktop : 0L);
	else	/* the entry: a JP wherever main lands */
		fputs(".text\n\t.relax off\n\tjp main\n\t.relax on\n", f);
	if(!curopts->speed)
	{
		/* again while it pays: the calls and the routines repeat in
		 * their turn */
		long was;

		do {
			was = zcodelen();
			textlen = zsel_outline(&textbuf, textlen, &textcap, cpu->spframe);
		} while(zcodelen() < was);
		textlen = zsel_outline_alias(&textbuf, textlen, &textcap);
	}
	{
		/* the call sequences' marks are not code; the size of a
		 * function or of an outlined routine (__z80_O<n>, a routine
		 * too) before the .text that ends it (another one's, file-
		 * scope asm's) or at the end */
		long r, e;
		const char *cur, *fn;
		char routine[32];
		int k;

		cur = nil;
		for(r = 0; r < textlen; r = e + 1) {
			for(e = r; e < textlen && textbuf[e] != '\n'; e++)
				;
			if(e - r >= 7 && strncmp(textbuf + r, "\t.zcall", 7) == 0)
				continue;
			if(e - r == 5 && strncmp(textbuf + r, ".text", 5) == 0 && cur != nil) {
				fprintf(f, ".size %s, .-%s\n", cur, cur);
				cur = nil;
			} else if(e > r && textbuf[e - 1] == ':' && (fn = zfuncat(textbuf + r, e - r - 1)) != nil)
				cur = fn;
			else if(e - r > 8 && e - r < (long)sizeof routine && textbuf[e - 1] == ':' &&
			   strncmp(textbuf + r, "__z80_O", 7) == 0) {
				/* the outlined routines follow one another */
				if(cur != nil)
					fprintf(f, ".size %s, .-%s\n", cur, cur);
				memcpy(routine, textbuf + r, (size_t)(e - r - 1));
				routine[e - r - 1] = 0;
				cur = routine;
			}
			fwrite(textbuf + r, 1, (size_t)(e - r + (e < textlen)), f);
		}
		if(cur != nil)
			fprintf(f, ".size %s, .-%s\n", cur, cur);
		for(k = 0; k < nzfuncs; k++)
			free(zfuncs[k]);
		nzfuncs = 0;
	}
	/* Wide scratch (__z80_acc/op/tmp) lives in runtime/bare/z80/rtsoft_data.l
	 * so a single definition is linked when soft arith is needed. */
	fwrite(databuf, 1, datalen, f);
	zdataflush(f);
	zaliases(f, unit);
	if(zfltused)
		fputs(".data\n\t.word __z80_fltused\n", f);
	if(zcfltused)
		fputs(".data\n\t.word __libc_fltused\n", f);
	if(zcfltscan)
		fputs(".data\n\t.word __libc_fltscan\n", f);
	zfltused = 0;
	zcfltused = 0;
	zcfltscan = 0;
	if(fclose(f) != 0) fatal("Z80 backend: error writing '%s'", path);
	target_asm_name_cache_clear(curisa);
	curisa = nil;
	curisaarch = nil;
}

/*
 * Alef IR instruction selection (book Chapter 4A).  funemit() asks
 * z80_irsupports() about every function that lowered; z80_irfunc() then
 * generates it completely; a declined function is a compile error.
 *
 * Same shape as the amd64 selector: every IR temporary has its own frame
 * cell below the frame pointer (IX on the Z80, __z80_fp on the 8080) (2 bytes for i8/i16/ptr, its size otherwise) and no
 * register survives an IR instruction.  Narrow values move through HL/DE;
 * an i8 may carry garbage in H, extended where the result depends on it
 * (DIV, MOD, SHR, CMP, BRANCH, SWITCH, widening CAST, an argument or a
 * result).  Wide values (i32/i64/f32/f64) go through the soft runtime's
 * __z80_acc/__z80_op cells (rtsoft_long.l, rtsoft_float.l), always
 * extended to 64 bits there: a float is widened to a double on the way
 * in (__z80_f2d) and rounded back on the way out (__z80_d2f), so the
 * double arithmetic serves both.
 *
 * Code size matters here (a CP/M program lives in under 64 KiB), so the
 * one-cell-per-temporary scheme gets three cheap refinements: a CONST or
 * ADDRESS defined once is recomputed at each use instead of stored (a
 * LOAD/STORE through a slot or global address becomes a direct (ix+d) or
 * absolute access); the value an instruction leaves in HL is reused when
 * the next one reads it first - dropping the store when that was its only
 * read; and a CMP feeding the BRANCH right after it becomes the jumps.
 *
 * Calls: arguments pushed right to left, each in 2 bytes or its size
 * rounded up to even (an aggregate by value is copied onto the stack the
 * same way), the caller pops; the result is in HL, or in __z80_acc when
 * wide (a float result as a double).  An aggregate result is written through a hidden pointer pushed
 * last ((frame+4) in the callee), which is also returned in HL.  The
 * frame pointer is the only thing a callee preserves.
 *
 * Code and data names come directly from the IR.  Textual assembler names
 * are escaped at the backend/ISA boundary, without consulting frontend
 * symbols.
 */
typedef struct ZSel ZSel;
struct ZSel {
	const IrFunction *f;
	long *toff;		/* temporary -> (frame+toff) */
	long *soff;		/* stack slot -> (frame+soff) */
	long *blabel;		/* block id -> label */
	long epilogue;
	long sret;		/* (frame+sret): the caller's aggregate result buffer */
	long vaoff;		/* (frame+vaoff): the first variadic argument */
	int ismain;
	int *uses;		/* reads of each temporary */
	const IrInst **remat;	/* its single CONST/ADDRESS definition, recomputed
				 * at each use, or nil */
	const IrInst **lazy;	/* its single definition, a LOAD from a recomputed
				 * address that nothing may change before its only
				 * reader: loaded there, into the register wanted */
	const IrInst **narrow;	/* its single definition, an i8 zero-extended to
				 * 16 bits that a CMP against a byte constant reads
				 * as the byte: not emitted (zcmp8), or nil */
	const IrInst **wcast;	/* its single definition, a byte or word widened
				 * to 32 bits for the next instruction, a sum,
				 * difference, product or bitwise operation:
				 * widened into the acc there (zacc) */
	const IrInst **kcount;	/* its single definition, a wide integer CONST
				 * read only as a wide shift's count: not
				 * emitted (zwideshift, zwidebinary) */
	char *wlow;		/* a 32-bit shift by a constant read only as its
				 * low 1 or 2 bytes (zwideshift): those only */
	char *spill;		/* kept on the stack: pushed by its definition,
				 * popped by its only reader, later in its block
				 * (1); or an argument of that reader, a call,
				 * already where the call wants it (2) */
	char *argext;		/* (2): extended by this sign first */
	char *low;		/* only its low byte is ever read: a result
				 * truncated to a byte (zbinlow) */
	const IrInst **wconst;	/* its single definition, a wide integer CONST
				 * only passed to calls: pushed by them, or nil */
	const IrInst **wext;	/* its single definition, a 16- or 8-bit integer
				 * widened, only passed to calls: pushed by them */
	int hl;			/* temporary HL holds as this instruction starts */
	int hlnext;		/* ... and as the next one starts */
	long istart;		/* text position where this instruction began */
	int pend;		/* temporary whose store ended the last instruction */
	long pendpos;		/* text position of that store */
	long pendend;		/* and its end */
	int *defs;		/* definitions of each temporary; later, whether it
				 * needs no cell */
	int *isparam;		/* 0, -1: a parameter, or 1 + the offset of the
				 * aggregate it points at */
	int nregp;		/* parameters that arrive in registers */
};

static int
zsize(IrType t)
{
	switch(t) {
	case IR_I8:
		return 1;
	case IR_I16:
	case IR_PTR:
		return 2;
	case IR_I32:
	case IR_F32:
		return 4;
	case IR_I64:
	case IR_F64:
		return 8;
	default:
		return 0;
	}
}

static int
zcell(IrType t)
{
	return zsize(t) <= 2 ? 2 : zsize(t);
}

static IrType
ztype(ZSel *S, int t)
{
	return S->f->temps[t];
}

static int
zwide(ZSel *S, int t)
{
	return zsize(ztype(S, t)) > 2;
}

/*
 * The frame: a temporary or slot lives at frame+off. On the Z80 the frame
 * is IX and (frame+off) .. (frame+off+n-1) are (ix+d) operands when the
 * displacements fit (znear); the 8080 has no such operand, only HL.
 */
static int
znear(long off, int n)
{
	return zc->near != nil && zc->near(off, n);
}

/* HL = frame + off; clobbers BC */
static void
zaddr(long off)
{
	if(zspf) {
		emit("\tld hl,%ld\n\tadd hl,sp\n", off + zdepth + zlocals - 2);
		return;
	}
	zc->addr(off);
}

/* return (or, with tail, jump there), HL kept: SP back to the return
 * address */
static void
zleave(const char *tail)
{
	long n, depth;

	if(!zspf) {
		zc->leave(tail);
		return;
	}
	depth = zdepth;
	n = zdepth + zlocals;
	if(n > 0 && n <= 8)
		for(; n > 0; n -= 2)
			emit("\tpop bc\n");
	else if(n > 0)
		emit("\tex de,hl\n\tld hl,%ld\n\tadd hl,sp\n\tld sp,hl\n\tex de,hl\n", n);
	if(tail != nil)
		emit("\tjp %s\n", tail);
	else
		emit("\tret\n");
	zdepth = depth;	/* the path ends here: what follows keeps its depth */
}

/* copy BC (> 0) bytes from (HL) to (DE): HL and DE end past them */
static void
zcopy(void)
{
	zc->copy();
}

static int zcellok(long off);
static void zcellcall(const char *fn, long off);

/* HL = the 16-bit word at (ix+off); keeps DE */
static void
zldhl(long off)
{
	if(zspf || (!znear(off, 2) && zcellok(off))) {
		zcellcall("__z80_ldw", off);
		return;
	}
	if(znear(off, 2)) {
		if(zc->ldword == nil || !zc->ldword("hl", off))
			emit("\tld l,(ix%+ld)\n\tld h,(ix%+ld)\n", off, off + 1);
		return;
	}
	zaddr(off);
	emit("\tld a,(hl)\n\tinc hl\n\tld h,(hl)\n\tld l,a\n");
}

/* the word at (ix+off) = HL; keeps DE */
static void
zsthl(long off)
{
	if(zspf || (!znear(off, 2) && zcellok(off))) {
		zcellcall("__z80_stw", off);
		return;
	}
	if(znear(off, 2)) {
		if(zc->stword == nil || !zc->stword(off))
			emit("\tld (ix%+ld),l\n\tld (ix%+ld),h\n", off, off + 1);
		return;
	}
	emit("\tpush hl\n");
	zaddr(off);
	emit("\tpop bc\n\tld (hl),c\n\tinc hl\n\tld (hl),b\n");
}

static char *zfuncname(const IrFunction*);
static char *zglobalname(const IrGlobal*);

/* The name an ADDRESS of a global or function denotes */
static char*
zaddrname(const IrInst *r)
{
	return r->callee != nil ? zfuncname(r->callee) : zglobalname(r->global);
}

/*
 * A rematerialized address: an ADDRESS, or an ADD of one and a CONST
 * (a member of a global or local structure) - its ADDRESS in *base and
 * the bytes added in *k
 */
static int
zrbase(ZSel *S, const IrInst *r, const IrInst **base, unsigned long *k)
{
	if(r == nil)
		return 0;
	if(r->op == IR_ADDRESS && r->slotowner == nil) {
		*base = r;
		*k = 0;
		return 1;
	}
	if(r->op == IR_ADD) {
		*base = S->remat[r->a];
		*k = (unsigned long)(S->remat[r->b]->imm & 0xffff);
		return 1;
	}
	return 0;
}

/* the name of a global address plus k */
static char*
zrname(const IrInst *base, unsigned long k)
{
	static char buf[600];

	if(k == 0)
		return zaddrname(base);
	snprintf(buf, sizeof buf, "%s+%lu", zaddrname(base), k);
	return buf;
}

/*
 * HL (or, with de, DE: a byte in E) = the value of a lazy LOAD, read from
 * its address now; keeps the other pair
 */
static void
zlazy(ZSel *S, const IrInst *i, int de)
{
	const IrInst *base;
	unsigned long k;
	long off;
	int n;

	n = zsize(i->type);
	if(!zrbase(S, S->remat[i->a], &base, &k))
		fatal("Z80 backend: lazy load without an address");
	if(de && zc->near == nil) {
		/* the 8080: through HL */
		emit("\tpush hl\n");
		zlazy(S, i, 0);
		emit("\tex de,hl\n\tpop hl\n");
		return;
	}
	if(base->slot == IR_NONE) {
		if(n == 1)
			emit(de ? "\tlda %s\n\tld e,a\n" : "\tlda %s\n\tld l,a\n", zrname(base, k));
		else
			emit(de ? "\tld de,(%s)\n" : "\tld hl,(%s)\n", zrname(base, k));
		return;
	}
	off = S->soff[base->slot] + (long)k;
	if(znear(off, n)) {
		emit(de ? "\tld e,(ix%+ld)\n" : "\tld l,(ix%+ld)\n", off);
		if(n == 2)
			emit(de ? "\tld d,(ix%+ld)\n" : "\tld h,(ix%+ld)\n", off + 1);
		return;
	}
	if(de)
		emit("\tpush hl\n");
	zaddr(off);
	if(n == 1)
		emit("\tld l,(hl)\n");
	else
		emit("\tld a,(hl)\n\tinc hl\n\tld h,(hl)\n\tld l,a\n");
	if(de)
		emit("\tex de,hl\n\tpop hl\n");
}

/* HL (or DE) = the value of a rematerialized CONST/ADDRESS; keeps the other */
static void
zremat(ZSel *S, const IrInst *r, int de)
{
	const IrInst *base;
	unsigned long k;
	char *rr;

	rr = de ? "de" : "hl";
	if(r->op == IR_CONST)
		emit("\tld %s,%lu\n", rr, (unsigned long)(r->imm & 0xffff));
	else if(!zrbase(S, r, &base, &k))
		fatal("Z80 backend: %s is not recomputed", ir_op_name(r->op));
	else if(base->slot == IR_NONE)
		emit("\tld %s,%s\n", rr, zrname(base, k));
	else if(de) {
		emit("\tpush hl\n");
		zaddr(S->soff[base->slot] + (long)k);
		emit("\tex de,hl\n\tpop hl\n");
	} else
		zaddr(S->soff[base->slot] + (long)k);
}

/*
 * HL holds t at the very start of this instruction: claim it, dropping
 * the store that just put it in its cell when this is its only read.
 */
static int
zhit(ZSel *S, int t)
{
	if(t != S->hl || textlen != S->istart)
		return 0;
	if(S->pend == t && S->uses[t] == 1) {
		/* cut out, keeping what follows it (a call's mark) */
		memmove(textbuf + S->pendpos, textbuf + S->pendend, textlen - S->pendend);
		textlen -= S->pendend - S->pendpos;
		S->istart = textlen;
	}
	S->pend = -1;
	return 1;
}

static void zext(IrType t, IrSign sign);
static void zdeext(IrType t, IrSign sign);

static void
zld(ZSel *S, int t)
{
	if(S->spill[t]) {
		emit("\tpop hl\n");
		return;
	}
	if(S->narrow[t] != nil) {
		/* the byte, extended */
		zld(S, S->narrow[t]->a);
		zext(IR_I8, S->narrow[t]->sign);
		return;
	}
	if(S->lazy[t] != nil)
		zlazy(S, S->lazy[t], 0);
	else if(S->remat[t] != nil)
		zremat(S, S->remat[t], 0);
	else if(zhit(S, t))
		;
	else if((ztype(S, t) == IR_I8 || S->low[t]) && znear(S->toff[t], 1) && !zspf)
		/* a byte: H may hold anything (its readers extend it) */
		emit("\tld l,(ix%+ld)\n", S->toff[t]);
	else
		zldhl(S->toff[t]);
}

/* E = the byte temporary x (D: anything); keeps HL */
static void
zbytede(ZSel *S, int x)
{
	long off;

	if(S->spill[x]) {
		emit("\tpop de\n");
		return;
	}
	off = S->toff[x];
	if(S->lazy[x] != nil)
		zlazy(S, S->lazy[x], 1);
	else if(S->remat[x] != nil)
		zremat(S, S->remat[x], 1);
	else if(zhit(S, x))
		emit("\tld e,l\n");
	else if(znear(off, 1))
		emit("\tld e,(ix%+ld)\n", off);
	else {
		emit("\tpush hl\n");
		zldhl(off);
		emit("\tex de,hl\n\tpop hl\n");
	}
}

/* DE = narrow temporary t; keeps HL */
static void
zldde(ZSel *S, int t)
{
	long off;

	if(S->narrow[t] != nil) {
		/* the byte into E, extended */
		zbytede(S, S->narrow[t]->a);
		zdeext(IR_I8, S->narrow[t]->sign);
		return;
	}
	if(S->spill[t]) {
		emit("\tpop de\n");
		return;
	}
	off = S->toff[t];
	if(S->lazy[t] != nil)
		zlazy(S, S->lazy[t], 1);
	else if(S->remat[t] != nil)
		zremat(S, S->remat[t], 1);
	else if(zhit(S, t))
		emit("\tld d,h\n\tld e,l\n");
	else if((ztype(S, t) == IR_I8 || S->low[t]) && znear(off, 1) && !zspf)
		emit("\tld e,(ix%+ld)\n", off);
	else if(znear(off, 2)) {
		if(zc->ldword == nil || !zc->ldword("de", off))
			emit("\tld e,(ix%+ld)\n\tld d,(ix%+ld)\n", off, off + 1);
	}
	else if(zcellok(off))
		zcellcall("__z80_ldwde", off);
	else {
		emit("\tpush hl\n");
		zldhl(off);
		emit("\tex de,hl\n\tpop hl\n");
	}
}

/* The narrow result of this instruction, in HL, into temporary t */
static void
zsetdst(ZSel *S, int t)
{
	if(S->spill[t]) {
		if(S->spill[t] == 2)
			zext(ztype(S, t), (IrSign)S->argext[t]);
		emit("\tpush hl\n");
		S->pend = -1;
		return;
	}
	S->pendpos = textlen;
	if((ztype(S, t) == IR_I8 || S->low[t]) && znear(S->toff[t], 1) && !zspf)
		emit("\tld (ix%+ld),l\n", S->toff[t]);	/* a byte: its low byte */
	else
		zsthl(S->toff[t]);
	S->pendend = textlen;
	if(znear(S->toff[t], 2)) {
		S->pend = t;
		S->hlnext = t;
	}
}

/* HL (16-bit) into temporary t; a wide t is extended by sign */
static void zhl2acc(IrSign sign);
static void zstacc(ZSel *S, int t);

static void
zst(ZSel *S, int t, IrSign sign)
{
	if(zwide(S, t)) {
		zhl2acc(sign);
		zstacc(S, t);
		return;
	}
	zsetdst(S, t);
}

/* HL holds a value of type t: extend an i8 to 16 bits */
static void
zext(IrType t, IrSign sign)
{
	if(t != IR_I8)
		return;
	if(sign == IR_SIGNED)
		emit("\tld a,l\n\tadd a\n\tsbc a\n\tld h,a\n");
	else
		emit("\tld h,0\n");
}

/* A = fill byte for extending a value whose top byte is in A */
static void
zfill(IrSign sign)
{
	if(sign == IR_SIGNED)
		emit("\tadd a\n\tsbc a\n");
	else
		emit("\txor a\n");
}

/* (HL) .. (HL+n-1) = A */
static void
zfillmem(int n)
{
	long l;

	if(n <= 0)
		return;
	l = newlabel();
	emit("\tld b,%d\n", n);
	label(l);
	emit("\tld (hl),a\n\tinc hl\n");
	zc->loop(l);
}

static void
zhl2acc(IrSign sign)
{
	emit("\tcall %s\n", sign == IR_SIGNED ? "__z80_hl2accs" : "__z80_hl2accu");
}

/*
 * A frame cell moved by a runtime helper (rtsoft_frame.s), named by the
 * bytes after its call: on the Z80 its displacement from IX (one byte, or
 * 0x80 and two), on the 8080 (an SP frame) its distance from SP here.
 * zcellok: the helper can reach (frame+off) - not where the frame pointer
 * is in memory (an 8080 function whose SP moves).
 */
static int
zcellok(long off)
{
	USED(off);
	return zspf || zc->near != nil;
}

static void
zcellcall(const char *fn, long off)
{
	long k;

	if(zspf) {
		k = off + zdepth + zlocals - 2;
		emit("\tcall %s\n\t.byte %ld\n\t.byte %ld\n", fn, k & 255, (k >> 8) & 255);
	} else if(off >= -127 && off <= 127)
		emit("\tcall %s\n\t.byte %ld\n", fn, off & 255);
	else
		emit("\tcall %s\n\t.byte 128\n\t.byte %ld\n\t.byte %ld\n", fn,
			off & 255, (off >> 8) & 255);
}

/* __z80_acc = temporary t extended to 64 bits */
static void
zacc(ZSel *S, int t, IrSign sign)
{
	IrType ty;
	int n;

	ty = ztype(S, t);
	n = zsize(ty);
	if(S->wcast[t] != nil) {
		/* its source, widened by the cast's sign: the low 32 bits are
		 * what its reader keeps */
		const IrInst *x = S->wcast[t];

		zld(S, x->a);
		zext(ztype(S, x->a), x->sign);
		zhl2acc(x->sign);
		return;
	}
	if(n <= 2) {
		zld(S, t);
		zext(ty, sign);
		zhl2acc(sign);
		return;
	}
	if((n == 8 || n == 4) && zcellok(S->toff[t])) {
		zcellcall(n == 8 ? "__z80_lda8" : sign == IR_SIGNED && !ir_type_is_float(ty) ?
			"__z80_lda4s" : "__z80_lda4u", S->toff[t]);
		if(ty == IR_F32)
			emit("\tcall __z80_f2d\n");
		return;
	}
	zaddr(S->toff[t]);
	emit("\tld de,__z80_acc\n\tld bc,%d\n", n);
	zcopy();
	if(ty == IR_F32)
		emit("\tcall __z80_f2d\n");	/* a float in the acc is a double */
	if(n < 8 && !ir_type_is_float(ty)) {
		emit("\tld hl,__z80_acc\n\tld de,%d\n\tadd hl,de\n\tld a,(hl)\n", n - 1);
		zfill(sign);
		emit("\tinc hl\n");
		zfillmem(8 - n);
	}
}

static void
zstacc(ZSel *S, int t)
{
	int n;

	n = zsize(ztype(S, t));
	if(ztype(S, t) == IR_F32)
		emit("\tcall __z80_d2f\n");	/* rounded back to a float */
	if(n <= 2) {
		emit("\tld hl,(__z80_acc)\n");
		zsetdst(S, t);
		return;
	}
	if((n == 8 || n == 4) && zcellok(S->toff[t])) {
		zcellcall(n == 8 ? "__z80_sta8" : "__z80_sta4", S->toff[t]);
		return;
	}
	zaddr(S->toff[t]);
	emit("\tex de,hl\n\tld hl,__z80_acc\n\tld bc,%d\n", n);
	zcopy();
}

static void
zacctoop(void)
{
	emit("\tcall __z80_acc2op\n");
}

/* __z80_op = b, __z80_acc = a (both extended by sign) */
static void
zaccpair(ZSel *S, int a, int b, IrSign sign)
{
	IrType ty;
	int n;

	ty = ztype(S, b);
	n = zsize(ty);
	if(S->remat[b] == nil && S->wcast[b] == nil && ty != IR_F32 && (n == 8 || n == 4) &&
	   zcellok(S->toff[b]))
		/* straight into op */
		zcellcall(n == 8 ? "__z80_ldo8" : sign == IR_SIGNED && !ir_type_is_float(ty) ?
			"__z80_ldo4s" : "__z80_ldo4u", S->toff[b]);
	else {
		zacc(S, b, sign);
		zacctoop();
	}
	zacc(S, a, sign);
}

/* DE holds a value of type t: extend an i8 to 16 bits */
static void
zdeext(IrType t, IrSign sign)
{
	if(t != IR_I8)
		return;
	if(sign == IR_SIGNED)
		emit("\tld a,e\n\tadd a\n\tsbc a\n\tld d,a\n");
	else
		emit("\tld d,0\n");
}

/* HL = a, DE = b; with ext, i8 operands extended by sign */
static void
zpair(ZSel *S, int a, int b, IrSign sign, int ext)
{
	int hit;

	hit = S->remat[a] == nil && zhit(S, a);
	zldde(S, b);
	if(ext)
		zdeext(ztype(S, b), sign);
	if(!hit)
		zld(S, a);
	if(ext)
		zext(ztype(S, a), sign);
}

/* The 16-bit constant t always holds, if it is one */
static int
zconstof(ZSel *S, int t, unsigned long *v)
{
	const IrInst *r;

	r = S->remat[t];
	if(r == nil || r->op != IR_CONST)
		return 0;
	*v = (unsigned long)(r->imm & 0xffff);
	return 1;
}

static void
zjump(ZSel *S, const IrBlock *from, const IrBlock *to)
{
	if(from->next != to)
		jump("jp", S->blabel[to->id]);
}

/* The unit's ISA table (assembler names) */
static void
zisa(void)
{
	if(curisa == nil || curisaarch != curtarget->arch) {
		curisa = target_load(curtarget->arch->name);
		curisaarch = curtarget->arch;
	}
}

static char*
zirname(const char *name)
{
	char *mapped;

	zisa();
	mapped = target_asm_name_cached(curisa, name);
	if(mapped == nil)
		fatal("Z80 backend: cannot map assembler symbol '%s'", name);
	return mapped;
}

static char*
zfuncname(const IrFunction *fn)
{
	return zirname(fn->name);
}

static char*
zglobalname(const IrGlobal *g)
{
	return zirname(g->name);
}

/*
 * C's tentative definitions: `static T x[];` or `int y;` may come before
 * (or after) the definition that gives the object its value or its size.
 * A zero-filled global waits here until the end of the unit; a definition
 * with a value replaces it, and one that comes after such a definition
 * is dropped.
 */
typedef struct ZData ZData;
struct ZData {
	char *name;
	unsigned long size;
	int global;
	int valued;		/* defined with a value: emitted already */
	ZData *next;
};
static ZData *zdata, **zdatatail = &zdata;

static ZData*
zdatafind(const char *name)
{
	ZData *d;

	for(d = zdata; d != nil; d = d->next)
		if(strcmp(d->name, name) == 0)
			return d;
	return nil;
}

static ZData*
zdatanew(const char *name)
{
	ZData *d;

	d = calloc(1, sizeof *d);
	if(d == nil || (d->name = malloc(strlen(name) + 1)) == nil)
		fatal("Z80 backend: out of memory");
	strcpy(d->name, name);
	*zdatatail = d;
	zdatatail = &d->next;
	return d;
}

/* the zero-filled globals no definition with a value replaced, in the
 * order of the unit, in .bss: no image bytes, cleared at startup */
static void
zdataflush(FILE *f)
{
	ZData *d, *next;

	for(d = zdata; d != nil; d = next) {
		next = d->next;
		if(!d->valued) {
			fprintf(f, ".bss\n");
			if(d->global)
				fprintf(f, ".globl %s\n", d->name);
			fprintf(f, "%s:\n", d->name);
			if(d->size > 0)
				fprintf(f, "\t.zero %lu\n", d->size);
		}
		free(d->name);
		free(d);
	}
	zdata = nil;
	zdatatail = &zdata;
}

/* all zeros: a tentative definition, or one whose value is zero */
static int
zzerofilled(const IrGlobal *g)
{
	unsigned long p;

	if(g->nrelocs != 0)
		return 0;
	if(g->init != nil)
		for(p = 0; p < g->size; p++)
			if(g->init[p] != 0)
				return 0;
	return 1;
}

void
zsel_irglobal(const ZCpu *cpu, const CompilationContext *c, const IrGlobal *g)
{
	IrGlobal ref;
	const IrReloc *r;
	ZData *d;
	char *name;
	unsigned long p;
	int k;

	setunit(cpu, c);
	if(g == nil || !g->defined)
		return;
	name = zglobalname(g);
	d = zdatafind(name);
	if(zzerofilled(g)) {
		if(d == nil)
			d = zdatanew(name);
		if(g->size > d->size)
			d->size = g->size;
		if(g->linkage != IR_LOCAL)
			d->global = 1;
		return;
	}
	if(d == nil)
		d = zdatanew(name);
	else if(d->valued)
		fatal("Z80 backend: %s defined twice", name);
	d->valued = 1;
	/* const data in .rodata: in a ROM it stays there, no copy in RAM */
	emitdata(g->readonly ? ".section .rodata\n" : ".data\n");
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
			emitdata("\t.word %s", zglobalname(&ref));
			if(r->addend != 0)
				emitdata("%+ld", r->addend);
			emitdata("\n");
			p += 2;
		} else {
			emitdata("\t.byte %u\n", g->init != nil ? g->init[p] : 0);
			p++;
		}
	}
}

static void
zconst(ZSel *S, const IrInst *i)
{
	unsigned char b[8];
	long off;
	int n, k;

	n = zsize(i->type);
	if(n <= 2) {
		emit("\tld hl,%lu\n", (unsigned long)(i->imm & 0xffff));
		zsetdst(S, i->dst);
		return;
	}
	if(i->type == IR_F64)
		memcpy(b, &i->fimm, 8);
	else if(i->type == IR_F32) {
		float f = (float)i->fimm;

		memcpy(b, &f, 4);
	} else
		for(k = 0; k < 8; k++)
			b[k] = (i->imm >> (8*k)) & 255;
	off = S->toff[i->dst];
	if(n == 8 && zcellok(off)) {
		/* the 8 bytes after a call into acc, then the cell */
		emit("\tcall __z80_ldk8\n");
		for(k = 0; k < n; k++)
			emit("\t.byte %u\n", b[k]);
		zcellcall("__z80_sta8", off);
		return;
	}
	if(znear(off, n)) {
		for(k = 0; k < n; k++)
			emit("\tld (ix%+ld),%u\n", off + k, b[k]);
		return;
	}
	zaddr(off);
	for(k = 0; k < n; k++)
		emit("\tld (hl),%u\n%s", b[k], k + 1 < n ? "\tinc hl\n" : "");
}

/*
 * Slot offsets of the last function selected without a frame owner: its
 * `par` arms, selected right after it, reach its slots from its frame.
 */
static const IrFunction *zowner;
static long *zownersoff;

static void
zaddress(ZSel *S, const IrInst *i)
{
	if(i->slotowner != nil) {
		/* a `par` arm's local: the owner's slot in its frame */
		if(i->slotowner != zowner || zownersoff == nil)
			fatal("Z80 backend: par arm selected away from its function");
		zld(S, i->a);
		emit("\tld bc,%ld\n\tadd hl,bc\n", zownersoff[i->slot]);
	} else if(i->slot != IR_NONE)
		zaddr(S->soff[i->slot]);
	else
		emit("\tld hl,%s\n", zaddrname(i));
	zsetdst(S, i->dst);
}

static void
zload(ZSel *S, const IrInst *i)
{
	const IrInst *r, *base;
	unsigned long k;
	long off;
	int n;

	n = zsize(i->type);
	r = S->remat[i->a];
	if(n <= 2 && zrbase(S, r, &base, &k)) {
		/* straight from the slot or the global */
		if(base->slot == IR_NONE) {
			if(n == 1)
				emit("\tlda %s\n\tld l,a\n", zrname(base, k));
			else
				emit("\tld hl,(%s)\n", zrname(base, k));
			zsetdst(S, i->dst);
			return;
		}
		off = S->soff[base->slot] + (long)k;
		if(znear(off, n)) {
			emit("\tld l,(ix%+ld)\n", off);
			if(n == 2)
				emit("\tld h,(ix%+ld)\n", off + 1);
			zsetdst(S, i->dst);
			return;
		}
	}
	zld(S, i->a);
	if(n == 1)
		emit("\tld l,(hl)\n");
	else if(n == 2)
		emit("\tld a,(hl)\n\tinc hl\n\tld h,(hl)\n\tld l,a\n");
	else {
		emit("\tpush hl\n");
		zaddr(S->toff[i->dst]);
		emit("\tex de,hl\n\tpop hl\n\tld bc,%d\n", n);
		zcopy();
		return;
	}
	zsetdst(S, i->dst);
}

static void
zstore(ZSel *S, const IrInst *i)
{
	const IrInst *r, *base;
	unsigned long k;
	long off;
	int n;

	n = zsize(i->type);
	if(n > 2) {
		zld(S, i->a);
		emit("\tpush hl\n");
		zaddr(S->toff[i->b]);
		emit("\tpop de\n\tld bc,%d\n", n);
		zcopy();
		return;
	}
	r = S->remat[i->a];
	if(zrbase(S, r, &base, &k)) {
		/* straight into the slot or the global */
		if(base->slot == IR_NONE) {
			zld(S, i->b);
			if(n == 1)
				emit("\tld a,l\n\tsta %s\n", zrname(base, k));
			else
				emit("\tld %s,hl\n", zrname(base, k));
			return;
		}
		off = S->soff[base->slot] + (long)k;
		if(znear(off, n)) {
			zld(S, i->b);
			emit("\tld (ix%+ld),l\n", off);
			if(n == 2)
				emit("\tld (ix%+ld),h\n", off + 1);
			return;
		}
	}
	zpair(S, i->a, i->b, IR_UNSIGNED, 0);
	emit("\tld (hl),e\n");
	if(n == 2)
		emit("\tinc hl\n\tld (hl),d\n");
}

/* __z80_acc op= __z80_op, bytewise */
static void
zaccbits(const char *op)
{
	long l;

	l = newlabel();
	emit("\tld hl,__z80_acc\n\tld de,__z80_op\n\tld b,8\n");
	label(l);
	emit("\tldade\n\t%s (hl)\n\tld (hl),a\n\tinc hl\n\tinc de\n", op);
	zc->loop(l);
}

/* shift __z80_acc by the count in C */
static void
zaccshift(IrOp op, IrSign sign)
{
	long loop, done, l;

	loop = newlabel();
	done = newlabel();
	label(loop);
	emit("\tld a,c\n\tor a\n");
	jump("jpz", done);
	l = newlabel();
	if(op == IR_SHL) {
		emit("\tld hl,__z80_acc\n\tand a\n\tld b,8\n");
		label(l);
		emit("\tld a,(hl)\n\trla\n\tld (hl),a\n\tinc hl\n");
		zc->loop(l);
	} else {
		emit("\tld hl,__z80_acc\n\tld de,7\n\tadd hl,de\n");
		if(sign == IR_SIGNED)
			emit("\tld a,(hl)\n\trla\n");	/* carry = the sign */
		else
			emit("\tand a\n");
		emit("\tld b,8\n");
		label(l);
		emit("\tld a,(hl)\n\trra\n\tld (hl),a\n\tdec hl\n");
		zc->loop(l);
	}
	emit("\tdec c\n");
	jump("jp", loop);
	label(done);
}

/*
 * A 32-bit value shifted by a constant, in DE:HL: its bytes moved by
 * whole bytes as they are loaded, then the bits left, and stored; with
 * wlow[], only the low bytes its readers keep
 */
static int
zwideshift(ZSel *S, const IrInst *i)
{
	static const char *const rn[4] = { "l", "h", "e", "d" };
	unsigned long v;
	long src, dst;
	int m, r, j, b, n, fill;

	if(S->kcount[i->b] != nil)
		v = (unsigned long)S->kcount[i->b]->imm;
	else if(!zconstof(S, i->b, &v))
		return 0;
	if(zspf || i->type != IR_I32 || ztype(S, i->a) != IR_I32 ||
	   v == 0 || v > 31 || S->remat[i->a] != nil || S->lazy[i->a] != nil)
		return 0;
	src = S->toff[i->a];
	dst = S->toff[i->dst];
	if(!znear(src, 4) || !znear(dst, 4))
		return 0;
	m = (int)v / 8;
	r = (int)v % 8;
	n = S->wlow[i->dst] ? S->wlow[i->dst] : 4;
	fill = 0;
	if(i->op == IR_SHR && i->sign == IR_SIGNED) {
		emit("\tld a,(ix%+ld)\n\tadd a\n\tsbc a\n", src + 3);
		fill = 1;
	}
	/* the bytes the result's n low bytes come from (and, shifting by r
	 * bits, the one past them) */
	for(j = 0; j < 4 && j < n + (r != 0); j++) {
		b = i->op == IR_SHR ? j + m : j - m;
		if(b >= 0 && b < 4)
			emit("\tld %s,(ix%+ld)\n", rn[j], src + b);
		else if(fill)
			emit("\tld %s,a\n", rn[j]);
		else
			emit("\tld %s,0\n", rn[j]);
	}
	if(r > 0) {
		long l = newlabel();
		int top = j - 1;

		if(r > 1) {
			emit("\tld b,%d\n", r);
			label(l);
		}
		for(int k = 0; k < r || (r > 1 && k < 1); k++) {
			if(i->op == IR_SHR) {
				emit(fill ? "\tsra %s\n" : "\tsrl %s\n", rn[top]);
				for(b = top - 1; b >= 0; b--)
					emit("\trr %s\n", rn[b]);
			} else {
				emit("\tadd hl,hl\n");
				if(top >= 2)
					emit("\trl e\n");
				if(top >= 3)
					emit("\trl d\n");
			}
			if(r > 1)
				break;
		}
		if(r > 1)
			zc->loop(l);
	}
	for(j = 0; j < n; j++)
		emit("\tld (ix%+ld),%s\n", dst + j, rn[j]);
	return 1;
}

static void
zwidebinary(ZSel *S, const IrInst *i)
{
	char *fn;
	int fl;

	fl = ir_type_is_float(i->type);
	if((i->op == IR_SHL || i->op == IR_SHR) && zwideshift(S, i))
		return;
	if(i->op == IR_SHL || i->op == IR_SHR) {
		zacc(S, i->a, i->sign);
		if(S->kcount[i->b] != nil)
			emit("\tld c,%lu\n", (unsigned long)S->kcount[i->b]->imm & 255);
		else {
			zld(S, i->b);
			emit("\tld c,l\n");
		}
		zaccshift(i->op, i->sign);
		zstacc(S, i->dst);
		return;
	}
	/* operands and result through the acc (rtsoft_frame.s moves them):
	 * in code, a call each, whatever the width */
	zaccpair(S, i->a, i->b, i->sign);
	fn = nil;
	switch(i->op) {
	case IR_ADD:	fn = fl ? "__z80_dadd" : "__z80_ladd"; break;
	case IR_SUB:	fn = fl ? "__z80_dsub" : "__z80_lsub"; break;
	case IR_MUL:	fn = fl ? "__z80_dmul" : "__z80_ulmul"; break;
	case IR_DIV:
		fn = fl ? "__z80_ddiv" : i->sign == IR_SIGNED ? "__z80_ldiv" : "__z80_uldiv";
		break;
	case IR_MOD:	fn = i->sign == IR_SIGNED ? "__z80_lmod" : "__z80_ulmod"; break;
	case IR_AND:	zaccbits("and"); break;
	case IR_OR:	zaccbits("or"); break;
	case IR_XOR:	zaccbits("xor"); break;
	default:
		fatal("Z80 backend: IR %s on %s", ir_op_name(i->op), ir_type_name(i->type));
	}
	if(fn != nil)
		emit("\tcall %s\n", fn);
	zstacc(S, i->dst);
}

/* the one bit set in c, or -1 */
static int
zonebit(unsigned c)
{
	int k;

	for(k = 0; k < 8; k++)
		if(c == 1U << k)
			return k;
	return -1;
}

/*
 * HL op= the constant v, byte by byte (n bytes: an i8 only its low one):
 * a byte the operation leaves alone emits nothing, one bit is SET/RES
 * where the processor has them, the rest goes through A.
 */
static void
zbitsconst(IrOp op, unsigned long v, int n)
{
	static const char *reg[] = {"l", "h"};
	unsigned c;
	int k, b;

	for(k = 0; k < n && k < 2; k++) {
		c = (v >> (8*k)) & 255;
		switch(op) {
		case IR_OR:
			if(c == 0)
				continue;
			if(c == 255)
				emit("\tld %s,255\n", reg[k]);
			else if(zc->cbbits && (b = zonebit(c)) >= 0)
				emit("\tset %d,%s\n", b, reg[k]);
			else
				emit("\tld a,%s\n\tor %u\n\tld %s,a\n", reg[k], c, reg[k]);
			break;
		case IR_AND:
			if(c == 255)
				continue;
			if(c == 0)
				emit("\tld %s,0\n", reg[k]);
			else if(zc->cbbits && (b = zonebit(~c & 255)) >= 0)
				emit("\tres %d,%s\n", b, reg[k]);
			else
				emit("\tld a,%s\n\tand %u\n\tld %s,a\n", reg[k], c, reg[k]);
			break;
		default:
			if(c == 0)
				continue;
			if(c == 255)
				emit("\tld a,%s\n\tcpl\n\tld %s,a\n", reg[k], reg[k]);
			else
				emit("\tld a,%s\n\txor %u\n\tld %s,a\n", reg[k], c, reg[k]);
			break;
		}
	}
}

/* a 16-bit instruction whose low byte needs only its operands' low
 * bytes */
static int
zlowop(ZSel *S, const IrInst *i)
{
	unsigned long v;

	if(i->dst < 0 || zsize(i->type) != 2 || ir_type_is_float(i->type))
		return 0;
	switch(i->op) {
	case IR_ADD: case IR_SUB: case IR_AND: case IR_OR: case IR_XOR:
		break;
	case IR_SHL:
		if(!zconstof(S, i->b, &v) || v > 7)
			return 0;
		break;
	default:
		return 0;
	}
	return zsize(ztype(S, i->a)) == 2 && zsize(ztype(S, i->b)) == 2;
}

/* L = the low byte of temporary t (H: anything) */
static void
zldlow(ZSel *S, int t)
{
	if(S->narrow[t] != nil)
		zld(S, S->narrow[t]->a);
	else
		zld(S, t);
}

/* a result only its low byte of which is read (low[]): in A */
static void
zbinlow(ZSel *S, const IrInst *i)
{
	static const char *const mn[] = {
		[IR_ADD] = "add a,", [IR_SUB] = "sub ", [IR_AND] = "and ", [IR_OR] = "or ", [IR_XOR] = "xor ",
	};
	unsigned long v;
	int hit, k;

	if(i->op == IR_SHL) {
		zconstof(S, i->b, &v);
		zldlow(S, i->a);
		emit("\tld a,l\n");
		for(k = 0; k < (int)v; k++)
			emit("\tadd a\n");
	} else if(zconstof(S, i->b, &v)) {
		zldlow(S, i->a);
		emit("\tld a,l\n\t%s%lu\n", mn[i->op], v & 255);
	} else {
		hit = S->remat[i->a] == nil && S->lazy[i->a] == nil && S->narrow[i->a] == nil &&
			zhit(S, i->a);
		if(S->narrow[i->b] != nil)
			zbytede(S, S->narrow[i->b]->a);
		else
			zldde(S, i->b);
		if(!hit)
			zldlow(S, i->a);
		emit("\tld a,l\n\t%se\n", mn[i->op]);
	}
	emit("\tld l,a\n");
	zsetdst(S, i->dst);
}

static void
zbinary(ZSel *S, const IrInst *i)
{
	long loop, skip;
	unsigned long v;
	char *op;
	int k;

	if(zsize(i->type) > 2) {
		zwidebinary(S, i);
		return;
	}
	if(S->low[i->dst]) {
		zbinlow(S, i);
		return;
	}
	if((i->op == IR_DIV || i->op == IR_MOD) && zc->div != nil) {
		/* in hardware: HL = HL / DE, or HL % DE */
		zpair(S, i->a, i->b, i->sign, 1);
		zc->div(i->sign, i->op == IR_MOD);
		zsetdst(S, i->dst);
		return;
	}
	if(i->op == IR_DIV || i->op == IR_MOD) {
		/* the runtime's 16-bit division: HL = HL / DE, DE = HL % DE */
		zpair(S, i->a, i->b, i->sign, 1);
		emit("\tcall %s\n", i->sign == IR_SIGNED ? "__z80_sdiv16" : "__z80_udiv16");
		if(i->op == IR_MOD)
			emit("\tex de,hl\n");
		zsetdst(S, i->dst);
		return;
	}
	/* a zero-extended byte shifted right by a constant: rotated in A,
	 * the bits that came round masked off */
	if(i->op == IR_SHR && zconstof(S, i->b, &v) && v >= 1 && v <= 7 && zsize(i->type) == 2 &&
	   S->narrow[i->a] != nil && S->narrow[i->a]->sign == IR_UNSIGNED) {
		zld(S, S->narrow[i->a]->a);
		emit("\tld a,l\n");
		for(k = 0; k < (v <= 4 ? (int)v : 8 - (int)v); k++)
			emit(v <= 4 ? "\trrca\n" : "\trlca\n");
		emit("\tand %lu\n\tld l,a\n\tld h,0\n", 0xffUL >> v);
		zsetdst(S, i->dst);
		return;
	}
	if(zconstof(S, i->b, &v)) {
		/* small constants: no DE, no loop */
		k = -1;
		if((i->op == IR_ADD || i->op == IR_SUB) && v >= 1 && v <= 3)
			k = (int)v;
		else if(i->op == IR_MUL && v != 0 && (v & (v - 1)) == 0)
			for(k = 0; (1UL << k) != v; k++)
				;
		else if((i->op == IR_SHL || i->op == IR_SHR) && v <= 3)
			k = (int)v;
		if(k >= 0) {
			zld(S, i->a);
			if(i->op == IR_SHR)
				zext(ztype(S, i->a), i->sign);
			while(k-- > 0)
				if(i->op == IR_SHR)
					zc->shr(i->sign);
				else
					emit(i->op == IR_ADD ? "\tinc hl\n" : i->op == IR_SUB ? "\tdec hl\n" :
					     "\tadd hl,hl\n");
			zsetdst(S, i->dst);
			return;
		}
	}
	/* a word shifted right by 4 to 7: counted in B */
	if(i->op == IR_SHR && zconstof(S, i->b, &v) && v >= 4 && v <= 7 && zsize(i->type) == 2) {
		zld(S, i->a);
		zext(ztype(S, i->a), i->sign);
		loop = newlabel();
		emit("\tld b,%lu\n", v);
		label(loop);
		zc->shr(i->sign);
		zc->loop(loop);
		zsetdst(S, i->dst);
		return;
	}
	/* a shift by a constant: a byte at once, then bit by bit */
	if(zconstof(S, i->b, &v) && v >= 4 &&
	   (i->op == IR_SHL || (i->op == IR_SHR && zsize(i->type) == 2 && v >= 8))) {
		zld(S, i->a);
		if(v >= 16) {
			if(i->op == IR_SHR && i->sign == IR_SIGNED)
				emit("\tld a,h\n\tadd a\n\tsbc a\n\tld h,a\n\tld l,a\n");
			else
				emit("\tld hl,0\n");
			zsetdst(S, i->dst);
			return;
		}
		if(i->op == IR_SHL) {
			if(v >= 8) {
				emit("\tld h,l\n\tld l,0\n");
				v -= 8;
			}
			for(; v > 0; v--)
				emit("\tadd hl,hl\n");
			zsetdst(S, i->dst);
			return;
		}
		if(v >= 8) {
			if(i->sign == IR_SIGNED)
				emit("\tld l,h\n\tld a,h\n\tadd a\n\tsbc a\n\tld h,a\n");
			else
				emit("\tld l,h\n\tld h,0\n");
			for(v -= 8; v > 0; v--)
				zc->shr(i->sign);
			zsetdst(S, i->dst);
			return;
		}
	}
	if((i->op == IR_AND || i->op == IR_OR || i->op == IR_XOR) && zconstof(S, i->b, &v)) {
		zld(S, i->a);
		zbitsconst(i->op, v, zsize(i->type));
		zsetdst(S, i->dst);
		return;
	}
	if((i->op == IR_AND || i->op == IR_OR || i->op == IR_XOR) && zsize(i->type) == 2) {
		/* with a zero-extended byte: the low bytes only (AND: no high
		 * byte left) */
		int x = -1, o = -1, hit;

		if(S->narrow[i->b] != nil && S->narrow[i->b]->sign == IR_UNSIGNED)
			x = i->b, o = i->a;
		else if(S->narrow[i->a] != nil && S->narrow[i->a]->sign == IR_UNSIGNED)
			x = i->a, o = i->b;
		if(x >= 0) {
			op = i->op == IR_AND ? "and" : i->op == IR_OR ? "or" : "xor";
			hit = S->remat[o] == nil && S->lazy[o] == nil && S->narrow[o] == nil && zhit(S, o);
			zbytede(S, S->narrow[x]->a);
			if(!hit)
				zld(S, o);
			emit("\tld a,l\n\t%s e\n\tld l,a\n", op);
			if(i->op == IR_AND)
				emit("\tld h,0\n");
			zsetdst(S, i->dst);
			return;
		}
	}
	zpair(S, i->a, i->b, i->op == IR_SHR ? i->sign : IR_UNSIGNED, i->op == IR_SHR);
	switch(i->op) {
	case IR_ADD:
		emit("\tadd hl,de\n");
		break;
	case IR_SUB:
		zc->sub();
		break;
	case IR_AND:
	case IR_OR:
	case IR_XOR:
		op = i->op == IR_AND ? "and" : i->op == IR_OR ? "or" : "xor";
		emit("\tld a,l\n\t%s e\n\tld l,a\n\tld a,h\n\t%s d\n\tld h,a\n", op, op);
		break;
	case IR_MUL:
		/* the low word (byte) of the product is the same signed or not */
		if(zsize(i->type) == 1 && zc->mul8 != nil)
			zc->mul8();
		else
			zc->mul();
		break;
	case IR_SHL:
	case IR_SHR:
		loop = newlabel();
		skip = newlabel();
		emit("\tld a,e\n\tor a\n");
		jump("jpz", skip);
		emit("\tld b,a\n");
		label(loop);
		if(i->op == IR_SHL)
			emit("\tadd hl,hl\n");
		else
			zc->shr(i->sign);
		zc->loop(loop);
		label(skip);
		break;
	default:
		fatal("Z80 backend: IR %s on %s", ir_op_name(i->op), ir_type_name(i->type));
	}
	zsetdst(S, i->dst);
}

static void
zneg(ZSel *S, const IrInst *i)
{
	if(zsize(i->type) > 2) {
		zacc(S, i->a, IR_SIGNED);
		emit("\tcall %s\n", ir_type_is_float(i->type) ? "__z80_dneg" : "__z80_lneg");
		zstacc(S, i->dst);
		return;
	}
	zld(S, i->a);
	emit("\txor a\n\tsub l\n\tld l,a\n\tld a,0\n\tsbc h\n\tld h,a\n");
	zsetdst(S, i->dst);
}

static int zfused(ZSel *S, const IrInst *i);

/*
 * `(x & m) == 0` / `!= 0` read only by the BRANCH after it: test the
 * bits and jump, without the AND's result or the comparison - one bit
 * through the processor's bit test, a wider mask only on the bytes it
 * touches. Returns 1 when it emitted the test.
 */
static int
zbittest(ZSel *S, const IrInst *i)
{
	const IrInst *c, *br;
	unsigned long m, z;
	unsigned lo, hi;
	int k;

	c = i->next;
	if(i->op != IR_AND || zsize(i->type) > 2 || !zconstof(S, i->b, &m) ||
	   c == nil || c->op != IR_CMP ||
	   (c->pred != IR_EQ && c->pred != IR_NE) || c->a != i->dst ||
	   !zconstof(S, c->b, &z) || z != 0 || S->uses[i->dst] != 1 || !zfused(S, c))
		return 0;
	if(zsize(i->type) == 1)
		m &= 255;	/* an i8's H is garbage */
	if(m == 0)
		return 0;
	zld(S, i->a);
	if((m & (m - 1)) == 0) {
		for(k = 0; (1UL << k) != m; k++)
			;
		zc->bit(k);
	} else {
		lo = m & 255;
		hi = (m >> 8) & 255;
		if(hi == 0)
			emit("\tld a,l\n\tand %u\n", lo);
		else if(lo == 0)
			emit("\tld a,h\n\tand %u\n", hi);
		else
			emit("\tld a,l\n\tand %u\n\tld c,a\n\tld a,h\n\tand %u\n\tor c\n", lo, hi);
	}
	br = c->next;
	jump(c->pred == IR_NE ? "jpnz" : "jpz", S->blabel[br->target[0]->id]);
	zjump(S, br->block, br->target[1]);
	return 1;
}

/*
 * The flags say whether the predicate holds: `jtrue` is the jump taken
 * when it does, `jfalse` when it does not.  A CMP whose only read is the
 * BRANCH right after it jumps straight to that branch's targets (the
 * caller then skips the BRANCH); otherwise HL = 1 or 0 is its value.
 */
static void
zbool(ZSel *S, const IrInst *i, char *jtrue, char *jfalse)
{
	const IrInst *br;
	long l;

	br = i->next;
	if(zfused(S, i)) {
		jump(jtrue, S->blabel[br->target[0]->id]);
		zjump(S, br->block, br->target[1]);
		return;
	}
	l = newlabel();
	emit("\tld hl,0\n");
	jump(jfalse, l);
	emit("\tinc hl\n");
	label(l);
	zst(S, i->dst, IR_UNSIGNED);
}

/* CMP i is read only by the BRANCH right after it */
static int
zfused(ZSel *S, const IrInst *i)
{
	return i->next != nil && i->next->op == IR_BRANCH && i->next->a == i->dst &&
		S->uses[i->dst] == 1;
}

/* a CMP of a zero-extended byte with a byte constant (narrow[]): the byte
 * in A, compared with CP - both non-negative, so the signed and the
 * unsigned order are the same */
static int
zcmp8(ZSel *S, const IrInst *i)
{
	const IrInst *x;
	unsigned long k;
	IrPred pred;
	char *jt, *jf;
	int sx, bias;

	pred = i->pred;
	/* bytes extended alike: zero-extended ones compare as they are;
	 * sign-extended ones, in signed order, with their sign bits flipped
	 * (bias) */
	sx = (S->narrow[i->a] != nil && S->narrow[i->a]->sign != IR_UNSIGNED) ||
		(S->narrow[i->b] != nil && S->narrow[i->b]->sign != IR_UNSIGNED);
	if(sx && ((S->narrow[i->a] != nil && S->narrow[i->a]->sign == IR_UNSIGNED) ||
	   (S->narrow[i->b] != nil && S->narrow[i->b]->sign == IR_UNSIGNED)))
		return 0;
	if(sx && pred != IR_EQ && pred != IR_NE && i->sign != IR_SIGNED)
		return 0;
	bias = sx && pred != IR_EQ && pred != IR_NE ? 0x80 : 0;
	if(S->narrow[i->a] != nil && S->narrow[i->b] != nil) {
		/* two bytes: a in A, b in E (a > b: b < a) */
		int ta = S->narrow[i->a]->a, tb, hit;

		tb = S->narrow[i->b]->a;
		hit = S->remat[ta] == nil && S->lazy[ta] == nil && zhit(S, ta);
		if(!bias && S->remat[tb] == nil && S->lazy[tb] == nil && !S->spill[tb] &&
		   !zspf && znear(S->toff[tb], 1)) {
			/* b's byte straight from its cell */
			if(!hit)
				zld(S, ta);
			if(pred == IR_GT || pred == IR_LE)
				emit("\tld a,(ix%+ld)\n\tcp l\n", S->toff[tb]);
			else
				emit("\tld a,l\n\tcp (ix%+ld)\n", S->toff[tb]);
			goto byteflags;
		}
		zbytede(S, tb);
		if(!hit)
			zld(S, ta);
		if(bias)
			emit("\tld a,e\n\txor 0x80\n\tld e,a\n\tld a,l\n\txor 0x80\n\tld l,a\n");
		emit(pred == IR_GT || pred == IR_LE ? "\tld a,e\n\tcp l\n" : "\tld a,l\n\tcp e\n");
	byteflags:
		switch(pred) {
		case IR_EQ:	zbool(S, i, "jpz", "jpnz"); break;
		case IR_NE:	zbool(S, i, "jpnz", "jpz"); break;
		case IR_LT:
		case IR_GT:	zbool(S, i, "jpc", "jpnc"); break;
		default:	zbool(S, i, "jpnc", "jpc"); break;
		}
		return 1;
	}
	if(S->narrow[i->a] != nil && zconstof(S, i->b, &k))
		x = S->narrow[i->a];
	else if(S->narrow[i->b] != nil && zconstof(S, i->a, &k)) {
		x = S->narrow[i->b];
		/* k pred x: x mirrored-pred k */
		pred = pred == IR_LT ? IR_GT : pred == IR_GT ? IR_LT :
			pred == IR_LE ? IR_GE : pred == IR_GE ? IR_LE : pred;
	} else
		return 0;
	if(sx) {
		/* an i8's value: the constant as a byte, biased */
		if(k > 0x7f && k < 0xff80)
			return 0;
		k = (k & 0xff) ^ (unsigned long)bias;
	}
	if(k > 255 || ((pred == IR_GT || pred == IR_LE) && k == 255))
		return 0;
	zld(S, x->a);
	emit(bias ? "\tld a,l\n\txor 0x80\n" : "\tld a,l\n");
	switch(pred) {
	case IR_EQ:
	case IR_NE:
		if(k == 0)
			emit("\tor a\n");
		else
			emit("\tcp %lu\n", k);
		jt = pred == IR_EQ ? "jpz" : "jpnz";
		jf = pred == IR_EQ ? "jpnz" : "jpz";
		break;
	case IR_LT:	/* x < k */
	case IR_GE:
		emit("\tcp %lu\n", k);
		jt = pred == IR_LT ? "jpc" : "jpnc";
		jf = pred == IR_LT ? "jpnc" : "jpc";
		break;
	default:	/* x > k: x >= k+1; x <= k: x < k+1 */
		emit("\tcp %lu\n", k + 1);
		jt = pred == IR_GT ? "jpnc" : "jpc";
		jf = pred == IR_GT ? "jpc" : "jpnc";
		break;
	}
	zbool(S, i, jt, jf);
	return 1;
}

static void
zcmp(ZSel *S, const IrInst *i)
{
	IrType t;
	unsigned long k;

	t = ztype(S, i->a);
	if(zcmp8(S, i))
		return;
	/* a word against 0, for (in)equality: its two bytes ORed */
	if(zsize(t) == 2 && (i->pred == IR_EQ || i->pred == IR_NE) &&
	   zconstof(S, i->b, &k) && k == 0) {
		zld(S, i->a);
		emit("\tld a,h\n\tor l\n");
		zbool(S, i, i->pred == IR_EQ ? "jpz" : "jpnz", i->pred == IR_EQ ? "jpnz" : "jpz");
		return;
	}
	if(zsize(t) == 2 && i->sign == IR_SIGNED && zconstof(S, i->b, &k) && k == 0 &&
	   (i->pred == IR_LT || i->pred == IR_GE)) {
		/* x < 0, x >= 0: its sign bit */
		zld(S, i->a);
		emit("\tld a,h\n\tadd a\n");
		zbool(S, i, i->pred == IR_LT ? "jpc" : "jpnc", i->pred == IR_LT ? "jpnc" : "jpc");
		return;
	}
	if(zsize(t) == 2 && i->sign == IR_SIGNED && i->pred != IR_EQ && i->pred != IR_NE &&
	   zconstof(S, i->b, &k)) {
		/* against a constant: its sign bit flipped here, x's in A */
		zld(S, i->a);
		emit("\tld a,h\n\txor 0x80\n\tld h,a\n\tld de,%lu\n", (k ^ 0x8000) & 0xffff);
		if(i->pred == IR_GT || i->pred == IR_LE)
			emit("\tex de,hl\n");
		zc->cmp(0);
		zbool(S, i, i->pred == IR_LT || i->pred == IR_GT ? "jpc" : "jpnc",
			i->pred == IR_LT || i->pred == IR_GT ? "jpnc" : "jpc");
		return;
	}
	if(zsize(t) <= 2 && i->sign == IR_SIGNED && i->pred != IR_EQ && i->pred != IR_NE &&
	   zc->near != nil) {
		/* Z80: the difference's sign, flipped on overflow, in carry */
		long l = newlabel();

		zpair(S, i->a, i->b, i->sign, 1);
		if(i->pred == IR_GT || i->pred == IR_LE)
			emit("\tex de,hl\n");
		zc->cmp(0);
		emit("\tld a,h\n\trla\n");
		jump("jppo", l);
		emit("\tccf\n");
		label(l);
		zbool(S, i, i->pred == IR_LT || i->pred == IR_GT ? "jpc" : "jpnc",
			i->pred == IR_LT || i->pred == IR_GT ? "jpnc" : "jpc");
		return;
	}
	if(zsize(t) <= 2) {
		zpair(S, i->a, i->b, i->sign, 1);
		if(i->sign == IR_SIGNED && i->pred != IR_EQ && i->pred != IR_NE)
			/* signed order is unsigned order with the sign bits flipped */
			emit("\tld a,h\n\txor 0x80\n\tld h,a\n\tld a,d\n\txor 0x80\n\tld d,a\n");
		if(i->pred == IR_GT || i->pred == IR_LE)
			emit("\tex de,hl\n");
		zc->cmp(i->pred == IR_EQ || i->pred == IR_NE);
		switch(i->pred) {
		case IR_EQ:	zbool(S, i, "jpz", "jpnz"); break;
		case IR_NE:	zbool(S, i, "jpnz", "jpz"); break;
		case IR_LT:
		case IR_GT:	zbool(S, i, "jpc", "jpnc"); break;
		default:	zbool(S, i, "jpnc", "jpc"); break;
		}
		return;
	}
	/* wide: HL = -1, 0 or 1 (-2: unordered) for a <=> b */
	zaccpair(S, i->a, i->b, i->sign);
	if(ir_type_is_float(t))
		emit("\tcall __z80_dcmp\n");
	else
		emit("\tcall %s\n", i->sign == IR_SIGNED ? "__z80_lscmp" : "__z80_lcmp");
	switch(i->pred) {
	case IR_EQ:	emit("\tld a,h\n\tor l\n"); zbool(S, i, "jpz", "jpnz"); break;
	case IR_NE:	emit("\tld a,h\n\tor l\n"); zbool(S, i, "jpnz", "jpz"); break;
	case IR_LT:	emit("\tld a,h\n\tand l\n\tinc a\n"); zbool(S, i, "jpz", "jpnz"); break;
	case IR_GT:	emit("\tld a,l\n\tdec a\n\tor h\n"); zbool(S, i, "jpz", "jpnz"); break;
	case IR_GE:	emit("\tld a,l\n\tand 0xfe\n\tor h\n"); zbool(S, i, "jpz", "jpnz"); break;
	case IR_LE:	emit("\tld a,h\n\txor l\n"); zbool(S, i, "jpz", "jpnz"); break;
	}
}

/* copy temporary src's cell (n bytes) to temporary dst's */
static void
zcopycell(ZSel *S, int dst, int src, int n)
{
	zaddr(S->toff[src]);
	emit("\tpush hl\n");
	zaddr(S->toff[dst]);
	emit("\tex de,hl\n\tpop hl\n\tld bc,%d\n", n);
	zcopy();
}

static void
zcast(ZSel *S, const IrInst *i)
{
	IrType from, to;
	int fn, tn;

	from = ztype(S, i->a);
	to = i->type;
	fn = zsize(from);
	tn = zsize(to);
	if(from == to && fn > 2 && S->toff[i->dst] == S->toff[i->a])
		return;	/* a wide copy in the same cell (zcells) */
	if(ir_type_is_float(from) && ir_type_is_float(to)) {
		if(fn == tn)
			zcopycell(S, i->dst, i->a, tn);
		else {
			zacc(S, i->a, IR_SIGNED);
			zstacc(S, i->dst);
		}
		return;
	}
	if(ir_type_is_float(to)) {
		zacc(S, i->a, i->sign);
		emit("\tcall %s\n", i->sign == IR_SIGNED ? "__z80_i2d" : "__z80_u2d");
		zstacc(S, i->dst);
		return;
	}
	if(ir_type_is_float(from)) {
		zacc(S, i->a, IR_SIGNED);
		emit("\tcall __z80_d2i\n");
		zstacc(S, i->dst);
		return;
	}
	if(tn <= fn && fn <= 2 && S->toff[i->dst] == S->toff[i->a] && S->remat[i->a] == nil &&
	   S->lazy[i->a] == nil && S->narrow[i->a] == nil) {
		/* the same cell (zcells): already there; the store just made
		 * is now the destination's */
		if(S->hl == i->a) {
			S->hlnext = i->dst;
			if(S->pend == i->a && S->uses[i->a] == 1)
				S->pend = i->dst;
		}
		return;
	}
	if(tn <= 2) {
		/* a narrowing reads the low bytes */
		zld(S, i->a);
		if(tn > fn)
			zext(from, i->sign);
		zsetdst(S, i->dst);
		return;
	}
	zacc(S, i->a, i->sign);
	zstacc(S, i->dst);
}

static void
zbranch(ZSel *S, const IrInst *i)
{
	IrType t;
	long off;
	int n, k;

	t = ztype(S, i->a);
	n = zsize(t);
	if(n <= 2) {
		zld(S, i->a);
		emit(n == 1 ? "\tld a,l\n\tor a\n" : "\tld a,h\n\tor l\n");
	} else {
		/* any bit set; a float ignores its sign */
		off = S->toff[i->a];
		if(znear(off, n)) {
			emit("\tld a,(ix%+ld)\n", off + n - 1);
			if(ir_type_is_float(t))
				emit("\tand 0x7f\n");
			for(k = 0; k < n - 1; k++)
				emit("\tor (ix%+ld)\n", off + k);
		} else {
			zaddr(off + n - 1);
			emit("\tld a,(hl)\n");
			if(ir_type_is_float(t))
				emit("\tand 0x7f\n");
			for(k = 0; k < n - 1; k++)
				emit("\tdec hl\n\tor (hl)\n");
		}
	}
	jump("jpnz", S->blabel[i->target[0]->id]);
	zjump(S, i->block, i->target[1]);
}

static void
zswitch(ZSel *S, const IrInst *i)
{
	IrType t;
	long next;
	int n, k, j;

	t = ztype(S, i->a);
	n = zsize(t);
	if(n == 2 && S->narrow[i->a] != nil && S->narrow[i->a]->sign == IR_UNSIGNED) {
		/* a zero-extended byte: no case past 255 is ever taken */
		zld(S, S->narrow[i->a]->a);
		emit("\tld a,l\n");
		for(k = 0; k < i->ncases; k++)
			if((unsigned long)(i->cases[k] & 0xffff) <= 255) {
				emit("\tcp %lu\n", (unsigned long)(i->cases[k] & 255));
				jump("jpz", S->blabel[i->casetargets[k]->id]);
			}
		zjump(S, i->block, i->target[0]);
		return;
	}
	if(n == 2 && i->ncases >= 2) {
		/* the cases' high bytes all the same: that byte once, then the
		 * low byte against each */
		unsigned long hb = (unsigned long)(i->cases[0] >> 8) & 255;

		for(k = 1; k < i->ncases && ((unsigned long)(i->cases[k] >> 8) & 255) == hb; k++)
			;
		if(k == i->ncases) {
			zld(S, i->a);
			emit(hb == 0 ? "\tld a,h\n\tor a\n" : "\tld a,h\n\tcp %lu\n", hb);
			jump("jpnz", S->blabel[i->target[0]->id]);
			n = 1;
		}
	}
	if(zsize(t) == 1)
		zld(S, i->a);
	if(n == 1)
		emit("\tld a,l\n");
	else if(n == 2)
		zld(S, i->a);
	for(k = 0; k < i->ncases; k++) {
		if(n == 1)
			emit("\tcp %lu\n", (unsigned long)(i->cases[k] & 255));
		else if(n == 2)
		{
			emit("\tld de,%lu\n", (unsigned long)(i->cases[k] & 0xffff));
			zc->eq();
		}
		else {
			next = newlabel();
			zaddr(S->toff[i->a]);
			for(j = 0; j < n; j++) {
				emit("\tld a,(hl)\n\tcp %lu\n", (unsigned long)((i->cases[k] >> (8*j)) & 255));
				jump("jpnz", next);
				if(j + 1 < n)
					emit("\tinc hl\n");
			}
			jump("jp", S->blabel[i->casetargets[k]->id]);
			label(next);
			continue;
		}
		jump("jpz", S->blabel[i->casetargets[k]->id]);
	}
	zjump(S, i->block, i->target[0]);
}

static int zregparams(const IrFunction *f);
static int zregargs(ZSel *S, const IrInst *i);

/*
 * A call in tail position (become) can reuse the frame when it is
 * direct, passes no aggregate in or out, and its arguments fit where
 * this function's own were: the caller pushed those and pops them
 * after we return, whatever lies there by then.
 */
static int
ztail(ZSel *S, const IrInst *i, int pushed)
{
	int k;

	if(!i->tail || i->callee == nil || i->agg != nil || S->ismain ||
	   S->f->retaggr != nil || S->f->frameof != nil)
		return 0;
	if(zregargs(S, i) > 0 || zregparams(S->f) > 0)
		return 0;	/* the arguments are not all in the frame to reuse */
	if(i->argaggr != nil)
		for(k = 0; k < i->nargs; k++)
			if(i->argaggr[k] != nil)
				return 0;
	return pushed <= S->vaoff - 4;
}

/*
 * __attribute__((regparm(N))): the first N arguments, each of at most 16
 * bits and no floating value, go in BC, DE and HL - the pair the callee
 * keeps a value in best (nothing else works in it, and it is saved around
 * calls), the one it can keep it in while it computes nothing wide, then
 * the one it computes in - and the others on the stack as always.  On the processors with an IX frame; not for a
 * function that returns an aggregate, takes variable arguments or shares
 * its frame.  The callee pushes them first thing: they are its first
 * locals, (ix-2), (ix-4) and (ix-6).
 */
static const char *const zargreg[3] = { "bc", "de", "hl" };

/* the parameters function f takes in registers */
static int
zregparams(const IrFunction *f)
{
	int k, n;

	if(f->regparm <= 0 || zc->near == nil || zc->spframe || f->retaggr != nil ||
	   f->frameof != nil || f->naked)
		return 0;
	if(f->variadic)
		fatal("Z80 backend: %s: regparm on a function with variable arguments", f->name);
	for(n = 0, k = 0; k < f->nparams && k < f->regparm && k < 3; k++, n++)
		if((f->paramaggr != nil && f->paramaggr[k] != nil) ||
		   zsize(f->temps[f->params[k]]) < 1 || zsize(f->temps[f->params[k]]) > 2 ||
		   ir_type_is_float(f->temps[f->params[k]]))
			break;
	return n;
}

/* the arguments call i passes in registers */
static int
zregargs(ZSel *S, const IrInst *i)
{
	int k, n;

	if(i->callee == nil || i->callee->regparm <= 0 || zc->near == nil || zc->spframe ||
	   i->callee->retaggr != nil || i->agg != nil)
		return 0;
	for(n = 0, k = 0; k < i->nargs && k < i->callee->regparm && k < 3; k++, n++)
		if((i->argaggr != nil && i->argaggr[k] != nil) ||
		   zsize(ztype(S, i->args[k])) < 1 || zsize(ztype(S, i->args[k])) > 2 ||
		   ir_type_is_float(ztype(S, i->args[k])))
			break;
	return n;
}

/* reserve n bytes of stack and point DE at them */
static void
zpushspace(int n)
{
	emit("\tld hl,%d\n\tadd hl,sp\n\tld sp,hl\n\tex de,hl\n", -n);
	zspmove(n);
}

/* CP/M's printf-like entry points are the only variadic calls whose
 * floating arguments require rtcpm_flt.o.  Ordinary user varargs use the
 * same ABI but must not pull the console formatter into the program. */
static int
zfmtcall(const IrFunction *f)
{
	return f != nil && (!strcmp(f->name, "print") ||
	       !strcmp(f->name, "fprint") || !strcmp(f->name, "sprint") ||
	       !strcmp(f->name, "snprint") || !strcmp(f->name, "seprint"));
}

static void
zcall(ZSel *S, const IrInst *i)
{
	IrAggregate *agg;
	long ret;
	int k, n, pushed;
	IrSign sign;

	if(i->callee != nil && i->nargs == 1 && (strcmp(i->callee->name, "_Exit") == 0 ||
	   (!curopts->csource && !curtarget->caps.freestanding &&
	    strcmp(i->callee->name, "exit") == 0))) {
		/* the program ends here: C's _Exit, and Alef's exit (C's exit
		 * is the library's - atexit, stdio - which ends in _Exit).
		 * CP/M: the exit code goes to 0x0080; bare: HALT, the code
		 * in HL */
		zld(S, i->args[0]);
		if(curtarget->caps.freestanding)
			emithalt();
		else
			emit("\tsthl 0x0080\n\trst0\n");
		return;
	}
	pushed = 0;
	/* the call's sequence, for the peephole pass; "-": its arguments
	 * pushed before (spill 2), none of its own may go below them */
	for(k = 0; k < i->nargs && S->spill[i->args[k]] != 2; k++)
		;
	n = (int)textlen;
	emit(k < i->nargs ? "\t.zcall -\n" : "\t.zcall\n");
	if(S->istart == n)
		S->istart = textlen;
	if(i->callee != nil && i->callee->variadic && zfmtcall(i->callee) &&
	   !curtarget->caps.freestanding)
		for(k = i->callee->nparams; k < i->nargs; k++)
			if(ztype(S, i->args[k]) == IR_F64 || ztype(S, i->args[k]) == IR_F32)
				zfltused = 1;
	if(curopts->csource && i->fltptrarg)
		zcfltscan = 1;
	if(curopts->csource && i->callee != nil && i->callee->varargfrom >= 0)
		for(k = i->callee->varargfrom; k < i->nargs; k++)
			if(ztype(S, i->args[k]) == IR_F64 || ztype(S, i->args[k]) == IR_F32)
				zcfltused = 1;
	for(k = i->nargs - 1; k >= 0; k--) {
		if(S->spill[i->args[k]] == 2) {
			pushed += 2;	/* already there */
			continue;
		}
		agg = i->argaggr != nil ? i->argaggr[k] : nil;
		if(agg != nil) {
			n = (int)((agg->size + 1) & ~1UL);
			zpushspace(n);
			zld(S, i->args[k]);
			if(agg->size > 0) {
				emit("\tld bc,%lu\n", agg->size);
				zcopy();
			}
			pushed += n;
		} else if(S->wext[i->args[k]] != nil) {
			/* the value, its fill words above it */
			const IrInst *x = S->wext[i->args[k]];
			int w;

			n = zsize(ztype(S, i->args[k]));
			zld(S, x->a);
			zext(ztype(S, x->a), x->sign);
			if(x->sign == IR_SIGNED)
				emit("\tld a,h\n\tadd a\n\tsbc a\n\tld e,a\n\tld d,a\n");
			else
				emit("\tld de,0\n");
			for(w = n / 2 - 1; w > 0; w--)
				emit("\tpush de\n");
			emit("\tpush hl\n");
			pushed += n;
		} else if(S->wconst[i->args[k]] != nil) {
			/* its words, the highest first */
			n = zsize(ztype(S, i->args[k]));
			for(int w = n / 2 - 1; w >= 0; w--)
				emit("\tld hl,%lu\n\tpush hl\n",
					(unsigned long)(S->wconst[i->args[k]]->imm >> (16*w)) & 0xffff);
			pushed += n;
		} else if(zwide(S, i->args[k])) {
			n = zsize(ztype(S, i->args[k]));
			zpushspace(n);
			emit("\tpush de\n");
			zaddr(S->toff[i->args[k]]);
			emit("\tpop de\n\tld bc,%d\n", n);
			zcopy();
			pushed += n;
		} else if(S->remat[i->args[k]] != nil && S->remat[i->args[k]]->op == IR_ADDRESS &&
			  S->remat[i->args[k]]->slot != IR_NONE && zc->pushaddr != nil &&
			  znear(S->soff[S->remat[i->args[k]]->slot], 1) &&
			  zc->pushaddr(S->soff[S->remat[i->args[k]]->slot])) {
			/* the address of a local, pushed in one instruction */
			pushed += 2;
		} else {
			sign = k < 64 && (i->argsigned >> k & 1) ? IR_SIGNED : IR_UNSIGNED;
			zld(S, i->args[k]);
			zext(ztype(S, i->args[k]), sign);
			emit("\tpush hl\n");
			pushed += 2;
		}
	}
	if(i->agg != nil) {
		zld(S, i->b);
		emit("\tpush hl\n");
		pushed += 2;
	}
	if(ztail(S, i, pushed)) {
		/* become: the arguments over this function's own, its frame
		 * dropped, and a jump - the callee returns to our caller */
		if(pushed > 0) {
			zaddr(4);
			emit("\tex de,hl\n\tld hl,0\n\tadd hl,sp\n\tld bc,%d\n", pushed);
			zcopy();
		}
		zleave(zfuncname(i->callee));
		zspmove(-pushed);	/* this path ends here; the next starts level */
		emit("\t.zcallend\n");
		return;
	}
	/* the arguments for registers: the first is the last pushed */
	n = zregargs(S, i);
	if(n > 0) {
		for(k = 0; k < n; k++) {
			emit("\tpop %s\n", zargreg[k]);
			pushed -= 2;
		}
		/* (for the peephole pass: the call reads them) */
		emit("\t.zcallreg %s%s%s\n", zargreg[0], n > 1 ? zargreg[1] : "", n > 2 ? zargreg[2] : "");
	}
	if(i->callee != nil)
		emit("\tcall %s\n", zfuncname(i->callee));
	else {
		/* no CALL through a register: push the return address, jump */
		ret = newlabel();
		zld(S, i->a);
		emit("\tld de,__z80_L%ld\n\tpush de\n\tjphl\n", ret);
		label(ret);
		zspmove(-2);	/* the callee's RET took it */
	}
	if(pushed > 0 && pushed <= 8)
		for(k = 0; k < pushed; k += 2)
			emit("\tpop de\n");
	else if(pushed > 0) {
		emit("\tex de,hl\n\tld hl,%d\n\tadd hl,sp\n\tld sp,hl\n\tex de,hl\n", pushed);
		zspmove(-pushed);
	}
	emit("\t.zcallend\n");
	if(i->dst != IR_NONE) {
		if(zwide(S, i->dst))
			zstacc(S, i->dst);
		else
			zsetdst(S, i->dst);
	}
}

static void
zreturn(ZSel *S, const IrInst *i)
{
	const IrFunction *f;

	f = S->f;
	if(f->retaggr != nil) {
		zldhl(S->sret);
		emit("\tex de,hl\n");
		zld(S, i->a);
		if(f->retaggr->size > 0) {
			emit("\tld bc,%lu\n", f->retaggr->size);
			zcopy();
		}
		zldhl(S->sret);
	} else if(i->a != IR_NONE) {
		if(zwide(S, i->a))
			zacc(S, i->a, f->retsign);
		else {
			zld(S, i->a);
			zext(ztype(S, i->a), f->retsign);
		}
	} else if(S->ismain)
		emit("\tld hl,0\n");
	if(i->block->next != nil)
		jump("jp", S->epilogue);
}

static void
zalloca(ZSel *S, const IrInst *i)
{
	zld(S, i->a);
	/* round up to even; SP -= it */
	emit("\tinc hl\n\tld a,l\n\tand 0xfe\n\tld l,a\n\tex de,hl\n\tld hl,0\n\tadd hl,sp\n");
	zc->sub();
	emit("\tld sp,hl\n");
	zsetdst(S, i->dst);
}

static void
zvaarg(ZSel *S, const IrInst *i)
{
	int n, size;

	/* HL = &list; push it; HL = the argument pointer */
	zld(S, i->a);
	emit("\tpush hl\n\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n\tex de,hl\n");
	if(i->agg == nil && !zwide(S, i->dst)) {
		emit("\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n\tinc hl\n"
		     "\tex de,hl\n\texsphl\n\tld (hl),e\n\tinc hl\n\tld (hl),d\n\tpop hl\n");
		zsetdst(S, i->dst);
		return;
	}
	size = i->agg != nil ? (int)i->agg->size : zsize(ztype(S, i->dst));
	n = (size + 1) & ~1;
	emit("\tpush hl\n");
	if(i->agg != nil)
		zld(S, i->b);
	else
		zaddr(S->toff[i->dst]);
	emit("\tex de,hl\n\tpop hl\n");
	if(size > 0) {
		emit("\tld bc,%d\n", size);
		zcopy();
	}
	if(n != size)
		emit("\tinc hl\n");
	emit("\tex de,hl\n\tpop hl\n\tld (hl),e\n\tinc hl\n\tld (hl),d\n");
}

/*
 * GNU extended asm.  The constraint letters name the family's registers
 * by the operand's width: a b c d e h l an 8-bit register, b d h the
 * pair BC DE HL of a 16-bit one, x y IX IY (the Z80 and its
 * descendants); r any register of that width; m an operand in memory,
 * its address in HL (or IY, or IX when IX is not the frame pointer) and
 * written "(hl)"; i n a constant; g any of these; 0-9 the register of
 * that operand; '=', '+' and '&' as for any GNU target.  In the
 * template %L<n> and %H<n> name the low and high register of a pair and
 * %= a number unique to the asm.  Basic asm (`__asm__("...")`, no
 * colon) is emitted as written.
 *
 * No value stays in a register between IR instructions, so the inputs
 * are staged on the stack, a word per pair, and popped into their pairs;
 * the outputs are pushed from theirs and stored through their addresses.
 * IX, when it is the frame pointer, is saved around an asm that clobbers
 * it and cannot be an operand.
 */
enum {
	ZRA = 1<<0, ZRF = 1<<1, ZRB = 1<<2, ZRC = 1<<3, ZRD = 1<<4, ZRE = 1<<5,
	ZRH = 1<<6, ZRL = 1<<7, ZRIX = 1<<8, ZRIY = 1<<9
};

typedef struct ZReg ZReg;
struct ZReg {
	char *name;
	int mask;
	int pair;	/* the pair holding it: an index of zregs[] below ZPAIRS */
	int half;	/* 1 its pair's high byte, 0 the low one, -1 the whole pair */
	char *lo, *hi;	/* %L, %H of a pair */
};

enum { ZPAIRS = 6, ZRegA = 6, ZMaxAsmOps = 30 };

static const ZReg zregs[] = {
	{"af", ZRA|ZRF,	0, -1, nil, "a"},
	{"bc", ZRB|ZRC,	1, -1, "c", "b"},
	{"de", ZRD|ZRE,	2, -1, "e", "d"},
	{"hl", ZRH|ZRL,	3, -1, "l", "h"},
	{"ix", ZRIX,	4, -1, nil, nil},
	{"iy", ZRIY,	5, -1, nil, nil},
	{"a", ZRA,	0, 1, nil, nil},
	{"b", ZRB,	1, 1, nil, nil},
	{"c", ZRC,	1, 0, nil, nil},
	{"d", ZRD,	2, 1, nil, nil},
	{"e", ZRE,	2, 0, nil, nil},
	{"h", ZRH,	3, 1, nil, nil},
	{"l", ZRL,	3, 0, nil, nil},
	{nil, 0, 0, 0, nil, nil}
};

/* registers an 'r' operand takes, in this order */
static const int zpool8[] = { 12, 10, 8, 11, 9, 7, 6, -1 };
static const int zpool16[] = { 3, 2, 1, -1 };

typedef struct ZAop ZAop;
struct ZAop {
	int kind;	/* ZKreg, ZKmem, ZKimm */
	int reg;	/* zregs[]: the register, or the pair holding the address */
	int width;
	int isout, rw, tie, early, preload;
};

enum { ZKreg = 1, ZKmem, ZKimm };

static long zasmcount;

/* a and b equal but for case */
static int
zsamename(const char *a, const char *b)
{
	for(; *a != 0 && *b != 0; a++, b++)
		if((*a | 040) != (*b | 040))
			return 0;
	return *a == *b;
}

static int
zregnamed(const char *s)
{
	int k;

	for(k = 0; zregs[k].name != nil; k++)
		if(zsamename(zregs[k].name, s))
			return k;
	return -1;
}

/* the register a constraint letter names for an n-byte operand; -1 none
 * of that width, -2 not a register letter */
static int
zasmletter(int c, int n)
{
	switch(c) {
	case 'a':	return n == 1 ? ZRegA : -1;
	case 'b':	return n == 1 ? 7 : 1;
	case 'c':	return n == 1 ? 8 : -1;
	case 'd':	return n == 1 ? 9 : 2;
	case 'e':	return n == 1 ? 10 : -1;
	case 'h':	return n == 1 ? 11 : 3;
	case 'l':	return n == 1 ? 12 : -1;
	case 'x':	return n == 2 && zc->indexregs ? 4 : -1;
	case 'y':	return n == 2 && zc->indexregs ? 5 : -1;
	}
	return -2;
}

/* IX is the frame pointer of every function */
static int
zixframe(void)
{
	return zc->indexregs && !zc->spframe;
}

static int
zasmfail(const char **why, const char *s)
{
	if(why != nil)
		*why = s;
	return 0;
}

/* a free register of width n from the pool, or -1 */
static int
zasmfree(int n, int used, int mem)
{
	static const int mempool[] = { 3, 5, 4, -1 };
	const int *pool;
	int k;

	pool = mem ? mempool : n == 1 ? zpool8 : zpool16;
	for(k = 0; pool[k] >= 0; k++) {
		if((pool[k] == 4 || pool[k] == 5) && !zc->indexregs)
			continue;
		if(pool[k] == 4 && zixframe())
			continue;
		if((zregs[pool[k]].mask & used) == 0)
			return pool[k];
	}
	return -1;
}

/* Assign every operand and read the clobbers; 0 (and why) when this asm
 * cannot be selected. */
static int
zasmplan(const IrAsm *x, ZAop *op, int *clobbered, const char **why)
{
	const IrAsmOperand *o;
	int i, j, k, nop, used, outs, anyreg, mem, imm, fixed;
	char *c;

	nop = x->nout + x->nin;
	if(nop > ZMaxAsmOps)
		return zasmfail(why, "too many operands");
	*clobbered = 0;
	for(i = 0; i < x->nclobbers; i++) {
		c = x->clobbers[i];
		if(strcmp(c, "memory") == 0 || strcmp(c, "cc") == 0 || zsamename(c, "f"))
			continue;
		k = zregnamed(c);
		if(k < 0)
			return zasmfail(why, "unknown register in the clobbers");
		if((k == 4 || k == 5) && !zc->indexregs)
			return zasmfail(why, "no IX/IY on this processor");
		*clobbered |= zregs[k].mask;
	}
	used = *clobbered & ~(zixframe() ? ZRIX : 0);
	memset(op, 0, (nop + 1) * sizeof op[0]);
	for(i = 0; i < nop; i++) {
		o = &x->ops[i];
		op[i].isout = i < x->nout;
		op[i].tie = -1;
		op[i].reg = -1;
		op[i].width = zsize(o->type);
		if(op[i].width < 1 || op[i].width > 2 || ir_type_is_float(o->type))
			return zasmfail(why, "operand that is not 8 or 16 bits");
		fixed = -1;
		anyreg = mem = imm = 0;
		for(c = o->constraint; *c; c++) {
			if(*c == '=' || *c == '%')
				;
			else if(*c == '&')
				op[i].early = 1;
			else if(*c == '+')
				op[i].rw = 1;
			else if(*c >= '0' && *c <= '9')
				op[i].tie = *c - '0';
			else if(*c == 'r' || *c == 'q')
				anyreg = 1;
			else if(*c == 'g' || *c == 'X')
				anyreg = mem = imm = 1;
			else if(strchr("moV", *c))
				mem = 1;
			else if(strchr("inEFs", *c))
				imm = 1;
			else {
				k = zasmletter(*c, op[i].width);
				if(k == -2)
					return zasmfail(why, "unknown constraint");
				if(k == -1)
					return zasmfail(why, "constraint register of another width");
				if(fixed < 0)
					fixed = k;
			}
		}
		if(op[i].tie >= 0)
			op[i].kind = ZKreg;
		else if(fixed >= 0) {
			op[i].kind = ZKreg;
			op[i].reg = fixed;
		} else if(anyreg && !op[i].isout && o->pinreg != nil &&
			  (k = zregnamed(o->pinreg)) > 0 &&
			  (zregs[k].half < 0) == (op[i].width == 2)) {
			op[i].kind = ZKreg;	/* a register-pinned local */
			op[i].reg = k;
		} else if(imm && !op[i].isout && o->isconst)
			op[i].kind = ZKimm;
		else if(anyreg)
			op[i].kind = ZKreg;
		else if(mem && o->addr != IR_NONE)
			op[i].kind = ZKmem;
		else
			return zasmfail(why, "operand no constraint can take");
		if(op[i].isout && op[i].kind == ZKreg && o->addr == IR_NONE)
			return zasmfail(why, "output that is not an lvalue");
		if(op[i].reg >= 0) {
			if(op[i].reg == 4 && zixframe())
				return zasmfail(why, "IX is the frame pointer");
			if((op[i].reg == 4 || op[i].reg == 5) && !zc->indexregs)
				return zasmfail(why, "no IX/IY on this processor");
			if(zregs[op[i].reg].mask & used)
				return zasmfail(why, "register taken twice");
			used |= zregs[op[i].reg].mask;
		}
	}
	/* inputs, read-write outputs and addresses first */
	for(i = 0; i < nop; i++) {
		if(op[i].reg >= 0 || op[i].tie >= 0 || op[i].kind == ZKimm)
			continue;
		if(op[i].isout && !op[i].rw && op[i].kind == ZKreg)
			continue;
		op[i].reg = zasmfree(op[i].width, used, op[i].kind == ZKmem);
		if(op[i].reg < 0)
			return zasmfail(why, "out of registers");
		used |= zregs[op[i].reg].mask;
	}
	/* then the plain outputs: a free register, or (no '&') one an input
	 * is done with once the asm starts */
	outs = 0;
	for(i = 0; i < nop; i++)
		if(op[i].isout && op[i].reg >= 0)
			outs |= zregs[op[i].reg].mask;
	for(i = 0; i < x->nout; i++) {
		if(op[i].reg >= 0 || op[i].tie >= 0 || op[i].kind != ZKreg)
			continue;
		op[i].reg = zasmfree(op[i].width, used, 0);
		for(j = x->nout; op[i].reg < 0 && !op[i].early && j < nop; j++)
			if(op[j].kind == ZKreg && op[j].reg >= 0 && op[j].width == op[i].width &&
			   (zregs[op[j].reg].mask & outs) == 0 && op[j].reg != 4)
				op[i].reg = op[j].reg;
		if(op[i].reg < 0)
			return zasmfail(why, "out of registers");
		used |= zregs[op[i].reg].mask;
		outs |= zregs[op[i].reg].mask;
	}
	for(i = 0; i < nop; i++) {
		if(op[i].tie < 0)
			continue;
		j = op[i].tie;
		if(j >= nop || j == i || op[j].kind != ZKreg || op[j].reg < 0 ||
		   op[j].width != op[i].width)
			return zasmfail(why, "bad matching constraint");
		op[i].reg = op[j].reg;
	}
	for(i = 0; i < nop; i++) {
		o = &x->ops[i];
		op[i].preload = op[i].kind == ZKmem ||
			(op[i].kind == ZKreg && (!op[i].isout || op[i].rw));
		if(op[i].preload && op[i].kind == ZKmem && o->addr == IR_NONE)
			return zasmfail(why, "memory operand without an address");
		if(op[i].preload && op[i].kind == ZKreg && o->value == IR_NONE)
			return zasmfail(why, "input without a value");
	}
	return 1;
}

/* The template with its operands written in; emitted a line at a time. */
static void
zasmtext(const IrAsm *x, const ZAop *op, long unique)
{
	char line[480], tmp[64];
	const char *t, *s;
	int n, idx, j, nop, mod;
	const ZReg *r;

	nop = x->nout + x->nin;
	n = 0;
	for(t = x->tmpl; ; t++) {
		if(*t == 0 || *t == '\n') {
			line[n] = 0;
			if(n > 0)
				emit("%s\n", line);
			n = 0;
			if(*t == 0)
				break;
			continue;
		}
		s = tmp;
		if(*t != '%' || x->basic) {
			tmp[0] = *t;
			tmp[1] = 0;
		} else if(t[1] == '%') {
			t++;
			strcpy(tmp, "%");
		} else if(t[1] == '=') {
			t++;
			snprint(tmp, sizeof tmp, "%ld", unique);
		} else {
			t++;
			mod = 0;
			if(*t == 'L' || *t == 'H' || *t == 'c')
				mod = *t++;
			if(*t == '[') {
				char nm[64];

				j = 0;
				for(t++; *t && *t != ']' && j < 63; t++)
					nm[j++] = *t;
				nm[j] = 0;
				idx = -1;
				for(j = 0; j < nop; j++)
					if(x->ops[j].name != nil && strcmp(x->ops[j].name, nm) == 0)
						idx = j;
				if(idx < 0)
					fatal("Z80 backend: unknown symbolic operand [%s] in inline asm", nm);
			} else if(*t >= '0' && *t <= '9') {
				idx = 0;
				while(*t >= '0' && *t <= '9')
					idx = idx*10 + (*t++ - '0');
				t--;
				if(idx >= nop)
					fatal("Z80 backend: %%%d out of range for %d inline asm operands", idx, nop);
			} else
				fatal("Z80 backend: unknown '%%%c' in inline asm template", *t);
			r = op[idx].reg >= 0 ? &zregs[op[idx].reg] : nil;
			if(op[idx].kind == ZKimm)
				snprint(tmp, sizeof tmp, "%lld", (vlong)x->ops[idx].constval);
			else if(op[idx].kind == ZKmem)
				snprint(tmp, sizeof tmp, op[idx].reg == 3 ? "(%s)" : "(%s+0)", r->name);
			else if(mod == 'L' || mod == 'H') {
				s = mod == 'L' ? r->lo : r->hi;
				if(s == nil)
					fatal("Z80 backend: no %%%c of %s in inline asm", mod, r->name);
			} else
				s = r->name;
		}
		if(n + strlen(s) >= sizeof line)
			fatal("Z80 backend: inline asm line too long");
		strcpy(line + n, s);
		n += strlen(s);
	}
}

static void
zasm(ZSel *S, const IrInst *ins)
{
	const IrAsm *x;
	const IrAsmOperand *o;
	ZAop op[ZMaxAsmOps + 1];
	int whole[ZPAIRS], hi[ZPAIRS], lo[ZPAIRS], pushed[ZPAIRS];
	int i, p, t, np, nregout, clobbered, ixsave;
	long depth;
	const char *why;

	x = ins->asmx;
	if(!zasmplan(x, op, &clobbered, &why))
		fatal("Z80 backend: inline asm selected without a plan: %s", why);
	ixsave = zixframe() && (clobbered & ZRIX) != 0;
	if(ixsave)
		emit("\tpush ix\n");

	/* inputs: a word per pair on the stack, then popped into the pairs */
	for(p = 0; p < ZPAIRS; p++)
		whole[p] = hi[p] = lo[p] = -1;
	for(i = 0; i < x->nout + x->nin; i++) {
		if(!op[i].preload)
			continue;
		o = &x->ops[i];
		t = op[i].kind == ZKmem ? o->addr : o->value;
		p = zregs[op[i].reg].pair;
		if(zregs[op[i].reg].half < 0)
			whole[p] = t;
		else if(zregs[op[i].reg].half)
			hi[p] = t;
		else
			lo[p] = t;
	}
	np = 0;
	for(p = 0; p < ZPAIRS; p++) {
		if(whole[p] >= 0)
			zld(S, whole[p]);
		else if(hi[p] >= 0) {
			zld(S, hi[p]);
			emit("\tld h,l\n");
			if(lo[p] >= 0) {
				emit("\tpush hl\n");
				zld(S, lo[p]);
				emit("\tpop de\n\tld h,d\n");
			}
		} else if(lo[p] >= 0)
			zld(S, lo[p]);
		else
			continue;
		emit("\tpush hl\n");
		pushed[np++] = p;
	}
	while(np > 0)
		emit("\tpop %s\n", zregs[pushed[--np]].name);

	/* the asm's own pushes and pops are its business, and its jumps
	 * stay as written (no .RELAX) */
	depth = zdepth;
	emit("\t.relax off\n");
	zasmtext(x, op, zasmcount++);
	emit("\t.relax on\n");
	zdepth = depth;

	/* outputs: pushed from their pairs, IX back, then popped and stored */
	nregout = 0;
	for(i = 0; i < x->nout; i++)
		if(op[i].kind == ZKreg) {
			emit("\tpush %s\n", zregs[zregs[op[i].reg].pair].name);
			nregout++;
		}
	if(ixsave && nregout == 0)
		emit("\tpop ix\n");
	else if(ixsave)
		emit("\tld hl,%d\n\tadd hl,sp\n\tld a,(hl)\n\tinc hl\n\tld h,(hl)\n"
			"\tld l,a\n\tpush hl\n\tpop ix\n", 2 * nregout);
	for(i = x->nout - 1; i >= 0; i--) {
		if(op[i].kind != ZKreg)
			continue;
		emit("\tpop hl\n");
		if(zregs[op[i].reg].half == 1)
			emit("\tld l,h\n");
		zldde(S, x->ops[i].addr);
		emit("\tex de,hl\n\tld (hl),e\n");
		if(op[i].width == 2)
			emit("\tinc hl\n\tld (hl),d\n");
	}
	if(ixsave && nregout > 0)
		emit("\tpop de\n");
}

/*
 * Frame cells for the temporaries: one whose value is no longer needed
 * gives its cell to one defined later. Liveness by block (iterated until
 * nothing changes, which carries a value around a loop), each
 * temporary's interval over the instructions in block order, then a
 * linear scan: a cell of the same size whose last temporary's interval
 * ended before this one starts is reused. A small frame keeps the cells
 * within reach of (ix+d), which is most of what an access costs.
 */
typedef struct ZCell ZCell;
struct ZCell {
	long off;
	int size;
	long freeat;	/* the last instruction its temporary is live at */
};

static int
zsucc(const IrBlock *b, const IrBlock **succ, int max)
{
	const IrInst *l;
	int n, k;

	l = b->last;
	n = 0;
	if(l == nil) {
		if(b->next != nil)
			succ[n++] = b->next;
		return n;
	}
	switch(l->op) {
	case IR_BRANCH:
		succ[n++] = l->target[0];
		succ[n++] = l->target[1];
		break;
	case IR_JUMP:
		succ[n++] = l->target[0];
		break;
	case IR_SWITCH:
		for(k = 0; k < l->ncases && n < max - 1; k++)
			succ[n++] = l->casetargets[k];
		succ[n++] = l->target[0];
		break;
	case IR_RETURN:
		break;
	default:
		if(b->next != nil)
			succ[n++] = b->next;
		break;
	}
	return n;
}

/* the temporaries instruction i reads */
static int
zreads(const IrInst *i, int *t, int max)
{
	int n, k;

	n = 0;
	if(i->a >= 0 && n < max)
		t[n++] = i->a;
	if(i->b >= 0 && n < max)
		t[n++] = i->b;
	for(k = 0; k < i->nargs && n < max; k++)
		t[n++] = i->args[k];
	if(i->op == IR_ASM && i->asmx != nil)
		for(k = 0; k < i->asmx->nout + i->asmx->nin && n < max - 1; k++) {
			if(i->asmx->ops[k].addr >= 0)
				t[n++] = i->asmx->ops[k].addr;
			if(i->asmx->ops[k].value >= 0)
				t[n++] = i->asmx->ops[k].value;
		}
	return n;
}

#define ZBIT(set, t)	((set)[(t) >> 5] >> ((t) & 31) & 1)
#define ZSET(set, t)	((set)[(t) >> 5] |= 1U << ((t) & 31))

/* toff[] for every temporary needing a cell (skip[t] == 0); off: the
 * frame so far, returned grown */
static long
zcells(ZSel *S, const IrFunction *f, const int *skip, long off)
{
	const IrBlock *b, **succ;
	const IrInst *i;
	unsigned *use, *def, *in, *out;
	long *start, *end, *bstart, *bend, idx;
	int *order, *rd, nw, nb, nt, k, j, n, nr, changed, maxsucc, *copyof, *cellof;
	ZCell *cells;
	int ncells;

	nt = f->ntemps;
	nb = 0;
	for(b = f->blocks; b != nil; b = b->next)
		if(b->id + 1 > nb)
			nb = b->id + 1;
	nw = (nt + 31) / 32 + 1;
	use = calloc((size_t)nb * nw, sizeof *use);
	def = calloc((size_t)nb * nw, sizeof *def);
	in = calloc((size_t)nb * nw, sizeof *in);
	out = calloc((size_t)nb * nw, sizeof *out);
	start = malloc((nt + 1) * sizeof *start);
	end = malloc((nt + 1) * sizeof *end);
	bstart = calloc(nb + 1, sizeof *bstart);
	bend = calloc(nb + 1, sizeof *bend);
	order = malloc((nt + 1) * sizeof *order);
	cells = malloc((nt + 1) * sizeof *cells);
	maxsucc = 2;
	for(b = f->blocks; b != nil; b = b->next)
		if(b->last != nil && b->last->op == IR_SWITCH && b->last->ncases + 2 > maxsucc)
			maxsucc = b->last->ncases + 2;
	succ = malloc(maxsucc * sizeof *succ);
	nr = 64;
	rd = malloc(nr * sizeof *rd);
	if(!use || !def || !in || !out || !start || !end || !bstart || !bend ||
	   !order || !cells || !succ || !rd)
		fatal("Z80 backend: out of memory");
	for(k = 0; k < nt; k++) {
		start[k] = -1;
		end[k] = -1;
	}

	/* what each block reads before writing, and writes; the intervals'
	 * own instructions */
	idx = 0;
	for(b = f->blocks; b != nil; b = b->next) {
		unsigned *u = use + (size_t)b->id * nw, *d = def + (size_t)b->id * nw;

		bstart[b->id] = idx;
		for(i = b->first; i != nil; i = i->next, idx++) {
			if(i->nargs + 2 + (i->asmx ? 2 * (i->asmx->nout + i->asmx->nin) : 0) > nr) {
				nr = i->nargs + 2 + (i->asmx ? 2 * (i->asmx->nout + i->asmx->nin) : 0);
				rd = realloc(rd, nr * sizeof *rd);
			}
			n = zreads(i, rd, nr);
			for(k = 0; k < n; k++) {
				if(!ZBIT(d, rd[k]))
					ZSET(u, rd[k]);
				if(start[rd[k]] < 0 || idx < start[rd[k]])
					start[rd[k]] = idx;
				if(idx > end[rd[k]])
					end[rd[k]] = idx;
			}
			if(i->dst >= 0) {
				ZSET(d, i->dst);
				if(start[i->dst] < 0 || idx < start[i->dst])
					start[i->dst] = idx;
				if(idx > end[i->dst])
					end[i->dst] = idx;
			}
		}
		bend[b->id] = idx - 1;
	}

	/* live in and out of each block, until nothing changes */
	do {
		changed = 0;
		for(b = f->blocks; b != nil; b = b->next) {
			unsigned *o = out + (size_t)b->id * nw, *ii = in + (size_t)b->id * nw;
			unsigned *u = use + (size_t)b->id * nw, *d = def + (size_t)b->id * nw;
			unsigned w;

			n = zsucc(b, succ, maxsucc);
			for(j = 0; j < n; j++)
				for(k = 0; k < nw; k++) {
					w = o[k] | in[(size_t)succ[j]->id * nw + k];
					if(w != o[k]) {
						o[k] = w;
						changed = 1;
					}
				}
			for(k = 0; k < nw; k++) {
				w = u[k] | (o[k] & ~d[k]);
				if(w != ii[k]) {
					ii[k] = w;
					changed = 1;
				}
			}
		}
	} while(changed);

	/* a value live into or out of a block spans that block's edge */
	for(b = f->blocks; b != nil; b = b->next) {
		unsigned *ii = in + (size_t)b->id * nw, *o = out + (size_t)b->id * nw;

		for(k = 0; k < nt; k++) {
			if(ZBIT(ii, k)) {
				if(start[k] < 0 || bstart[b->id] < start[k])
					start[k] = bstart[b->id];
				if(bstart[b->id] > end[k])
					end[k] = bstart[b->id];
			}
			if(ZBIT(o, k)) {
				if(start[k] < 0 || bend[b->id] < start[k])
					start[k] = bend[b->id];
				if(bend[b->id] > end[k])
					end[k] = bend[b->id];
			}
		}
	}

	/* a widening pushed by its calls (wext): its source lives as long */
	for(k = 0; k < nt; k++)
		if(S->wext[k] != nil && start[k] >= 0) {
			int a = S->wext[k]->a;

			if(start[a] < 0 || start[k] < start[a])
				start[a] = start[k];
			if(end[k] > end[a])
				end[a] = end[k];
		}

	/* by start, then the linear scan */
	n = 0;
	for(k = 0; k < nt; k++)
		if(!skip[k] && start[k] >= 0)
			order[n++] = k;
	for(j = 1; j < n; j++) {
		int t = order[j];

		for(k = j; k > 0 && start[order[k - 1]] > start[t]; k--)
			order[k] = order[k - 1];
		order[k] = t;
	}
	/* a copy whose source dies there: its destination takes the same
	 * cell, and the copy is nothing (zcast) */
	copyof = malloc((nt + 1) * sizeof *copyof);
	cellof = malloc((nt + 1) * sizeof *cellof);
	if(copyof == nil || cellof == nil)
		fatal("Z80 backend: out of memory");
	for(k = 0; k < nt; k++)
		copyof[k] = cellof[k] = -1;
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->op == IR_CAST && i->dst >= 0 && !skip[i->dst] && !skip[i->a] &&
			   start[i->dst] == end[i->a] &&
			   ((zsize(i->type) <= zsize(f->temps[i->a]) && zsize(f->temps[i->a]) <= 2 &&
			     zsize(i->type) >= 1 && !ir_type_is_float(i->type) &&
			     !ir_type_is_float(f->temps[i->a])) ||
			    (i->type == f->temps[i->a] && zsize(i->type) > 2)))
				copyof[i->dst] = i->a;
	ncells = 0;
	for(j = 0; j < n; j++) {
		int t = order[j], c = zcell(f->temps[t]);

		k = copyof[t] >= 0 ? cellof[copyof[t]] : -1;
		if(k >= 0 && cells[k].size == c && cells[k].freeat == start[t])
			;
		else
		for(k = 0; k < ncells; k++)
			if(cells[k].size == c && cells[k].freeat < start[t])
				break;
		if(k == ncells) {
			off -= c;
			cells[ncells].off = off;
			cells[ncells].size = c;
			ncells++;
		}
		cells[k].freeat = end[t];
		cellof[t] = k;
		S->toff[t] = cells[k].off;
	}
	free(copyof);
	free(cellof);
	/* a temporary nothing reads or writes needs no cell */
	for(k = 0; k < nt; k++)
		if(!skip[k] && start[k] < 0)
			S->toff[k] = 0;
	free(use); free(def); free(in); free(out);
	free(start); free(end); free(bstart); free(bend);
	free(order); free(cells); free(succ); free(rd);
	return off;
}

int
zsel_irsupports(const ZCpu *cpu, const CompilationContext *c, const IrFunction *f)
{
	const IrBlock *b;
	const IrInst *i;
	int k;

	setunit(cpu, c);
	if(f->blocks == nil)
		return 0;
	for(k = 0; k < f->ntemps; k++)
		if(f->temps[k] != IR_VOID && zsize(f->temps[k]) == 0)
			return 0;	/* no long double wider than double */
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			switch(i->op) {
			case IR_ASM: {
				ZAop op[ZMaxAsmOps + 1];
				const char *why;
				int clobbered;

				if(f->naked && i->asmx != nil && i->asmx->nout + i->asmx->nin > 0) {
					fprint(2, "%s: inline asm: a naked function takes basic asm only\n", f->name);
					return 0;
				}
				if(i->asmx == nil || !zasmplan(i->asmx, op, &clobbered, &why)) {
					fprint(2, "%s: inline asm: %s\n", f->name,
						i->asmx == nil ? "no description" : why);
					return 0;
				}
				break;
			}
			case IR_ADDRESS:
				if(i->global != nil && i->global->tls)
					return 0;
				break;
			case IR_MOD:
				if(ir_type_is_float(i->type))
					return 0;
				break;
			default:
				break;
			}
	return 1;
}

static void
zselalloc(ZSel *S, const IrFunction *f)
{
	memset(S, 0, sizeof *S);
	S->f = f;
	S->toff = malloc(sizeof(long) * (f->ntemps + 1));
	S->soff = malloc(sizeof(long) * (f->nslots + 1));
	S->blabel = malloc(sizeof(long) * (f->nblocks + 1));
	S->uses = calloc(f->ntemps + 1, sizeof(int));
	S->remat = calloc(f->ntemps + 1, sizeof(IrInst*));
	S->narrow = calloc(f->ntemps + 1, sizeof(IrInst*));
	S->lazy = calloc(f->ntemps + 1, sizeof(IrInst*));
	S->wconst = calloc(f->ntemps + 1, sizeof(IrInst*));
	S->wext = calloc(f->ntemps + 1, sizeof(IrInst*));
	S->low = calloc(f->ntemps + 1, 1);
	S->spill = calloc(f->ntemps + 1, 1);
	S->wlow = calloc(f->ntemps + 1, 1);
	S->kcount = calloc(f->ntemps + 1, sizeof(IrInst*));
	S->wcast = calloc(f->ntemps + 1, sizeof(IrInst*));
	S->argext = calloc(f->ntemps + 1, 1);
	S->isparam = calloc(f->ntemps + 1, sizeof(int));
	S->defs = calloc(f->ntemps + 1, sizeof(int));
	if(S->toff == nil || S->soff == nil || S->blabel == nil || S->uses == nil ||
	   S->remat == nil || S->narrow == nil || S->lazy == nil || S->isparam == nil || S->defs == nil)
		fatal("Z80 backend: out of memory");
}

/* Reads and definitions of each temporary. */
static void
zcountuses(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;
	int k;

	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next) {
			if(i->a >= 0)
				S->uses[i->a]++;
			if(i->b >= 0)
				S->uses[i->b]++;
			for(k = 0; k < i->nargs; k++)
				S->uses[i->args[k]]++;
			if(i->op == IR_ASM && i->asmx != nil)
				for(k = 0; k < i->asmx->nout + i->asmx->nin; k++) {
					if(i->asmx->ops[k].addr >= 0)
						S->uses[i->asmx->ops[k].addr]++;
					if(i->asmx->ops[k].value >= 0)
						S->uses[i->asmx->ops[k].value]++;
				}
			if(i->dst >= 0)
				S->defs[i->dst]++;
		}
	/* a parameter arrives defined: one assigned in the body is not a
	 * value defined once */
	for(k = 0; k < f->nparams; k++)
		S->defs[f->params[k]]++;
}

/* A CONST/ADDRESS defined once is recomputed. */
static void
zfindremat(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;

	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->dst >= 0 && S->defs[i->dst] == 1 &&
			   ((i->op == IR_CONST && zsize(i->type) <= 2) ||
			    (i->op == IR_ADDRESS && i->slotowner == nil)))
				S->remat[i->dst] = i;
}

/* a wide integer constant only passed to calls: pushed there */
static void
zfindpushed(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;
	int k;
	int *argrd = calloc(f->ntemps + 1, sizeof(int));

	if(argrd == nil)
		fatal("Z80 backend: out of memory");
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->op == IR_CALL)
				for(k = 0; k < i->nargs; k++)
					if(i->argaggr == nil || i->argaggr[k] == nil)
						argrd[i->args[k]]++;
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->op == IR_CONST && i->dst >= 0 && S->defs[i->dst] == 1 &&
			   (i->type == IR_I32 || i->type == IR_I64) &&
			   argrd[i->dst] == S->uses[i->dst] && S->uses[i->dst] > 0)
				S->wconst[i->dst] = i;
			else if(i->op == IR_CAST && i->dst >= 0 && S->defs[i->dst] == 1 &&
			   (i->type == IR_I32 || i->type == IR_I64) &&
			   zsize(f->temps[i->a]) <= 2 && zsize(f->temps[i->a]) >= 1 &&
			   !ir_type_is_float(f->temps[i->a]) &&
			   argrd[i->dst] == S->uses[i->dst] && S->uses[i->dst] > 0)
				S->wext[i->dst] = i;	/* (unless lazy or narrow, below) */
	free(argrd);
}

/* an address plus a constant, defined once: a member of a global or
 * local structure, recomputed too (and read or written straight) */
static void
zfindmembers(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;

	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->op == IR_ADD && i->dst >= 0 && S->defs[i->dst] == 1 && i->type == IR_PTR &&
			   S->remat[i->a] != nil && S->remat[i->a]->op == IR_ADDRESS &&
			   S->remat[i->a]->slotowner == nil &&
			   S->remat[i->b] != nil && S->remat[i->b]->op == IR_CONST &&
			   (S->remat[i->b]->imm & 0xffff) < 0x8000)
				S->remat[i->dst] = i;
}

/* a LOAD from a recomputed address read once, later in its block,
 * with nothing between that writes memory: loaded by its reader */
static void
zfindlazy(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;

	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next) {
			const IrInst *j, *base;
			unsigned long kk;
			int reads, m;

			if(i->op != IR_LOAD || i->dst < 0 || S->defs[i->dst] != 1 || S->uses[i->dst] != 1 ||
			   zsize(i->type) > 2 || ir_type_is_float(i->type) ||
			   !zrbase(S, S->remat[i->a], &base, &kk))
				continue;
			for(j = i->next; j != nil; j = j->next) {
				reads = j->a == i->dst || j->b == i->dst;
				for(m = 0; m < j->nargs; m++)
					reads |= j->args[m] == i->dst;
				if(reads) {
					if(j->op != IR_ASM && j->op != IR_COPY && j->op != IR_VAARG &&
					   j->op != IR_VACOPY && j->op != IR_VASTART)
						S->lazy[i->dst] = i;
					break;
				}
				if(j->op == IR_STORE || j->op == IR_CALL || j->op == IR_COPY ||
				   j->op == IR_ASM || j->op == IR_VASTART || j->op == IR_VAARG ||
				   j->op == IR_VACOPY || j->op == IR_ALLOCA)
					break;
			}
		}
}

/* a byte extended to 16 bits for the next instruction (only
 * recomputed CONSTs, lazy LOADs and other such bytes between: none
 * has a cell), its only reader: not stored, its reader loads the
 * byte itself (zld, zldde; zcmp8 compares it) */
static void
zfindnarrow(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;
	int k, changed;

	do {
		changed = 0;
		for(b = f->blocks; b != nil; b = b->next)
			for(i = b->first; i != nil; i = i->next) {
				const IrInst *j;

				if(i->op != IR_CAST || i->dst < 0 || S->defs[i->dst] != 1 || S->uses[i->dst] != 1 ||
				   S->narrow[i->dst] != nil ||
				   zsize(f->temps[i->a]) != 1 || ir_type_is_float(f->temps[i->a]) ||
				   zsize(i->type) != 2 || ir_type_is_float(i->type))
					continue;
				for(j = i->next; j != nil && j->dst >= 0 && (S->remat[j->dst] == j ||
				    S->lazy[j->dst] == j || S->narrow[j->dst] == j); j = j->next)
					;
				if(j == nil || j->op == IR_ASM || (j->op == IR_CAST && zsize(j->type) > 2))
					continue;
				if(j->a == i->dst || j->b == i->dst)
					S->narrow[i->dst] = i;
				else
					for(k = 0; k < j->nargs; k++)
						if(j->args[k] == i->dst)
							S->narrow[i->dst] = i;
				changed |= S->narrow[i->dst] != nil;
			}
	} while(changed);
}

/* a wide constant only counting wide shifts: not emitted */
static void
zfindcounts(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;

	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->op == IR_CONST && i->dst >= 0 && S->defs[i->dst] == 1 &&
			   (i->type == IR_I32 || i->type == IR_I64) && S->uses[i->dst] > 0 &&
			   S->wconst[i->dst] == nil)
				S->kcount[i->dst] = i;
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next) {
			int rd[256], nrd, m;

			if(i->nargs + 2 > 256) {
				memset(S->kcount, 0, (f->ntemps + 1) * sizeof(IrInst*));
				break;
			}
			nrd = zreads(i, rd, 256);
			for(m = 0; m < nrd; m++)
				if(S->kcount[rd[m]] != nil &&
				   !((i->op == IR_SHL || i->op == IR_SHR) && zsize(i->type) > 2 &&
				     !ir_type_is_float(i->type) && i->b == rd[m] && i->a != rd[m]))
					S->kcount[rd[m]] = nil;
		}
}

/* a byte or word widened to 32 bits for the next instruction, a
 * 32-bit sum, difference, product or bitwise operation: widened there */
static void
zfindwidened(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;
	int k;

	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next) {
			const IrInst *j;

			if(i->op != IR_CAST || i->dst < 0 || i->type != IR_I32 || S->defs[i->dst] != 1 ||
			   S->uses[i->dst] != 1 || zsize(f->temps[i->a]) > 2 || zsize(f->temps[i->a]) < 1 ||
			   ir_type_is_float(f->temps[i->a]) || S->wext[i->dst] != nil)
				continue;
			for(j = i->next; j != nil && j->dst >= 0 && (S->remat[j->dst] == j ||
			    S->narrow[j->dst] == j || S->lazy[j->dst] == j); j = j->next)
				;
			if(j == nil || j->type != IR_I32 || (j->a != i->dst && j->b != i->dst))
				continue;
			switch(j->op) {
			case IR_ADD: case IR_SUB: case IR_MUL: case IR_AND: case IR_OR: case IR_XOR:
				S->wcast[i->dst] = i;
				break;
			default:
				break;
			}
		}
	/* a widening pushed by its calls reads its source there: not a
	 * load or a byte done by its reader */
	for(k = 0; k < f->ntemps; k++)
		if(S->wext[k] != nil && (S->lazy[S->wext[k]->a] != nil || S->narrow[S->wext[k]->a] != nil))
			S->wext[k] = nil;
}

/* 16-bit sums, differences, bitwise results and left shifts whose
 * readers keep only the low byte: a truncation to a byte, or another
 * such instruction - worked out in A (zbinlow) */
static void
zfindlow(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;
	int k, changed;
	char *bad = calloc(f->ntemps + 1, 1);

	if(bad == nil)
		fatal("Z80 backend: out of memory");
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->dst >= 0 && S->defs[i->dst] == 1 && zlowop(S, i))
				S->low[i->dst] = 1;
	do {
		changed = 0;
		memset(bad, 0, f->ntemps + 1);
		for(b = f->blocks; b != nil; b = b->next)
			for(i = b->first; i != nil; i = i->next) {
				int rd[256], nrd, m;

				if(i->op == IR_CAST && zsize(i->type) == 1 && !ir_type_is_float(i->type))
					continue;	/* reads the low byte */
				if(i->dst >= 0 && S->low[i->dst]) {
					if(i->op == IR_SHL)
						bad[i->b] = 1;	/* a count, not a byte shifted */
					continue;	/* reads its operands' low bytes */
				}
				if(i->nargs + 2 + (i->asmx != nil ? 2 * (i->asmx->nout + i->asmx->nin) : 0) > 256) {
					memset(bad, 1, f->ntemps + 1);
					continue;
				}
				nrd = zreads(i, rd, 256);
				for(m = 0; m < nrd; m++)
					bad[rd[m]] = 1;
			}
		for(k = 0; k < f->ntemps; k++)
			if(S->low[k] && bad[k]) {
				S->low[k] = 0;
				changed = 1;
			}
	} while(changed);
	free(bad);
}

/* a 32-bit shift by a constant whose readers keep 1 or 2 bytes of it */
static void
zfindlowshifts(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;

	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next) {
			const IrBlock *b2;
			const IrInst *j;
			int need = 0, rd[256], nrd, m;

			if((i->op != IR_SHL && i->op != IR_SHR) || i->type != IR_I32 || i->dst < 0 ||
			   S->defs[i->dst] != 1)
				continue;
			for(b2 = f->blocks; b2 != nil && need >= 0; b2 = b2->next)
				for(j = b2->first; j != nil && need >= 0; j = j->next) {
					if(j->nargs + 2 > 256) {
						need = -1;
						break;
					}
					nrd = zreads(j, rd, 256);
					for(m = 0; m < nrd && rd[m] != i->dst; m++)
						;
					if(m == nrd)
						continue;
					if(j->op == IR_CAST && zsize(j->type) <= 2 && !ir_type_is_float(j->type) &&
					   j->a == i->dst && j->b != i->dst)
						need = zsize(j->type) > need ? zsize(j->type) : need;
					else
						need = -1;
				}
			if(need > 0)
				S->wlow[i->dst] = (char)need;
		}
}

/* May the result of i wait on the stack for its reader? */
static int
zpushable(ZSel *S, const IrInst *i)
{
	const IrFunction *f = S->f;
	int t = i->dst;

	if(t < 0 || S->defs[t] != 1 || S->uses[t] != 1 || zsize(f->temps[t]) < 1 ||
	   zsize(f->temps[t]) > 2 || S->remat[t] != nil || S->narrow[t] != nil ||
	   S->lazy[t] != nil || S->isparam[t] != 0)
		return 0;
	switch(i->op) {
	case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV: case IR_MOD:
	case IR_AND: case IR_OR: case IR_XOR: case IR_SHL: case IR_SHR:
	case IR_NEG: case IR_LOAD: case IR_CALL: case IR_CAST:
		break;
	case IR_CMP:
		if(zfused(S, i))
			return 0;
		break;
	default:
		return 0;
	}
	if(i->op == IR_CAST && (ir_type_is_float(i->type) || zsize(f->temps[i->a]) > 2))
		return 0;
	return 1;
}

/* The reader of i, at pos in its block, if it can pop it; its place in *jp. */
static const IrInst*
zpopper(ZSel *S, const IrInst *i, int pos, int *jp)
{
	int k;
	const IrInst *j;
	int t = i->dst, emitted, ok, m, rd[256], nrd;

	ok = 1;
	emitted = 0;
	*jp = pos + 1;
	for(j = i->next; j != nil; j = j->next, ++*jp) {
		if(j->nargs + 2 > 256)
			break;
		nrd = zreads(j, rd, 256);
		for(m = 0; m < nrd && rd[m] != t; m++)
			;
		if(m < nrd)
			break;
		if(j->op == IR_ASM || j->op == IR_ALLOCA || j->op == IR_VASTART ||
		   j->op == IR_VAARG || j->op == IR_VACOPY || j->op == IR_FRAME)
			ok = 0;
		if(!(j->dst >= 0 && (S->remat[j->dst] == j || S->narrow[j->dst] == j ||
		     S->lazy[j->dst] == j)))
			emitted = 1;
	}
	if(j == nil || !ok || !emitted)
		return nil;
	switch(j->op) {
	case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV: case IR_MOD:
	case IR_AND: case IR_OR: case IR_XOR: case IR_SHL: case IR_SHR:
	case IR_NEG: case IR_CMP: case IR_LOAD: case IR_STORE:
	case IR_BRANCH: case IR_SWITCH: case IR_RETURN:
		break;
	case IR_CAST:
		if(j->dst >= 0 && (S->narrow[j->dst] == j || S->lazy[j->dst] == j))
			ok = 0;
		break;
	case IR_CALL:
		/* its argument k, pushed for it when the ones
		 * after it already are */
		for(k = 0; k < j->nargs && j->args[k] != t; k++)
			;
		if(k == j->nargs || (j->argaggr != nil && j->argaggr[k] != nil))
			ok = 0;
		for(m = k + 1; ok && m < j->nargs; m++)
			if(S->spill[j->args[m]] != 2)
				ok = 0;
		break;
	default:
		ok = 0;
	}
	if(!ok || (j->op != IR_CALL && j->nargs > 0))
		return nil;
	return j;
}

/* a value read once, later in its block: pushed by its definition and
 * popped by its reader, the stack's pairs nested; its reader pops it
 * before pushing anything (a call: its first argument pushed) */
static void
zfindspills(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;
	int k;
	int *dpos, *upos, *acc, nacc;

	if(zc->spframe || zc->near == nil || f->frameof != nil)
		return;
	dpos = malloc((f->ntemps + 1) * sizeof(int));
	upos = malloc((f->ntemps + 1) * sizeof(int));
	acc = malloc((f->ntemps + 1) * sizeof(int));
	if(dpos == nil || upos == nil || acc == nil)
		fatal("Z80 backend: out of memory");
	for(b = f->blocks; b != nil; b = b->next) {
		int pos = 0;

		nacc = 0;
		for(i = b->first; i != nil; i = i->next, pos++) {
			const IrInst *j;
			int t = i->dst, jp, m;

			if(!zpushable(S, i) || (j = zpopper(S, i, pos, &jp)) == nil)
				continue;
			/* nested with the others: one popped per reader,
			 * or a call's arguments in its order */
			for(m = 0; m < nacc; m++) {
				int d2 = dpos[acc[m]], u2 = upos[acc[m]];

				if((u2 == jp && !(j->op == IR_CALL && S->spill[acc[m]] == 2)) ||
				   (d2 < pos && pos < u2 && u2 < jp) ||
				   (pos < d2 && d2 < jp && jp < u2))
					break;
			}
			if(m < nacc)
				continue;
			dpos[t] = pos;
			upos[t] = jp;
			acc[nacc++] = t;
			S->spill[t] = j->op == IR_CALL ? 2 : 1;
			if(j->op == IR_CALL)
				for(k = 0; k < j->nargs; k++)
					if(j->args[k] == t)
						S->argext[t] = k < 64 && (j->argsigned >> k & 1) ? IR_SIGNED : IR_UNSIGNED;
		}
	}
	free(dpos);
	free(upos);
	free(acc);
}

/* The parameters' places; the locals start below the offset returned. */
static long
zplaceparams(ZSel *S)
{
	const IrFunction *f = S->f;
	int k;
	long off, poff;

	/* incoming arguments: (frame+4) upward, the aggregate result pointer first */
	poff = 4;
	if(f->retaggr != nil) {
		S->sret = poff;
		poff += 2;
	}
	off = 0;
	/* the parameters that arrive in registers: the first locals */
	for(k = 0; k < S->nregp; k++) {
		off -= 2;
		S->toff[f->params[k]] = off;
		S->isparam[f->params[k]] = -1;
	}
	for(k = S->nregp; k < f->nparams; k++) {
		if(f->paramaggr != nil && f->paramaggr[k] != nil) {
			/* the copy sits in the arguments; the temporary points at it */
			off -= 2;
			S->toff[f->params[k]] = off;
			S->isparam[f->params[k]] = (int)poff + 1;
			poff += (f->paramaggr[k]->size + 1) & ~1UL;
			continue;
		}
		S->toff[f->params[k]] = poff;
		S->isparam[f->params[k]] = -1;
		poff += zcell(f->temps[f->params[k]]);
	}
	S->vaoff = poff;
	return off;
}

static long
zplaceslots(ZSel *S, long off)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;
	int k;
	int *sused;
	long n;

	/* the slots something takes the address of (the others became
	 * temporaries, ir_promote_slots) */
	sused = calloc(f->nslots + 1, sizeof *sused);
	if(sused == nil)
		fatal("Z80 backend: out of memory");
	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->op == IR_ADDRESS && i->slot >= 0 && i->slotowner == nil)
				sused[i->slot] = 1;
	if(f->frameof != nil || f->nslots > 0)
		for(const IrFunction *g = f->module != nil ? f->module->funcs : nil; g != nil; g = g->next)
			if(g->frameof == f)
				for(k = 0; k < f->nslots; k++)
					sused[k] = 1;	/* a `par` arm reaches them through the frame */
	for(n = 1; ; ) {
		long next = -1;

		for(k = 0; k < f->nslots; k++) {
			long sz = (long)((f->slots[k].size + 1) & ~1UL);

			if(!sused[k]) {
				S->soff[k] = 0;
				continue;
			}
			if(sz == 0)
				sz = 2;
			if(sz == n) {
				off -= sz;
				S->soff[k] = off;
			} else if(sz > n && (next < 0 || sz < next))
				next = sz;
		}
		if(next < 0)
			break;
		n = next;
	}
	free(sused);
	return off;
}

/* Where everything is in the frame; its lowest offset. */
static long
zlayout(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	int k;
	long off;

	off = zplaceparams(S);
	/* temporaries nearest IX, sharing cells; then the slots, the small
	 * ones first */
	for(k = 0; k < f->ntemps; k++)
		S->defs[k] = S->isparam[k] != 0 || S->remat[k] != nil || S->narrow[k] != nil ||
			S->lazy[k] != nil || S->wconst[k] != nil || S->wext[k] != nil || S->spill[k] ||
			S->kcount[k] != nil || S->wcast[k] != nil ||
			f->temps[k] == IR_VOID;
	off = zcells(S, f, S->defs, off);
	off = zplaceslots(S, off);
	if(-off > 0x7f00)
		fatal("Z80 backend: frame of %s is too large (%ld bytes)", f->name, -off);
	for(b = f->blocks; b != nil; b = b->next)
		S->blabel[b->id] = newlabel();
	S->epilogue = newlabel();

	return off;
}

/* no frame, no prologue, no epilogue: the asm statements alone,
 * which find the arguments and return themselves */
static void
znaked(ZSel *S)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;

	for(b = f->blocks; b != nil; b = b->next)
		for(i = b->first; i != nil; i = i->next)
			if(i->op == IR_ASM) {
				emit("\t.relax off\n");
				zasmtext(i->asmx, nil, zasmcount++);
				emit("\t.relax on\n");
			}
}

static void
zprologue(ZSel *S, long off)
{
	const IrFunction *f = S->f;
	const IrBlock *b;
	const IrInst *i;
	int k;
	long n;

	zspf = 0;
	if(zc->spframe) {
		zspf = 1;
		for(b = f->blocks; b != nil; b = b->next)
			for(i = b->first; i != nil; i = i->next)
				if(i->op == IR_ALLOCA)
					zspf = 0;
	}
	zdepth = 0;
	zlocals = 0;
	if(!zspf) {
		zc->enter();
		for(k = 0; k < S->nregp; k++)
			emit("\tpush %s\n", zargreg[k]);
		if(off + 2 * S->nregp != 0)
			emit("\tld hl,%ld\n\tadd hl,sp\n\tld sp,hl\n", off + 2 * S->nregp);
	} else {
		/* the locals and the word a frame pointer would occupy at
		 * (frame): a PUSH reserves two bytes in one */
		zlocals = -off + 2;
		if(zlocals <= 8)
			for(n = 0; n < zlocals; n += 2)
				emit("\tpush hl\n");
		else
			emit("\tld hl,%ld\n\tadd hl,sp\n\tld sp,hl\n", -zlocals);
		zdepth = 0;
	}
	for(k = 0; k < f->nparams; k++)
		if(S->isparam[f->params[k]] > 0) {
			zaddr(S->isparam[f->params[k]] - 1);
			zsthl(S->toff[f->params[k]]);
		}
}

/* Selects i; the last instruction it covered (a CMP and its BRANCH...). */
static const IrInst*
zinst(ZSel *S, const IrBlock *b, const IrInst *i)
{
	switch(i->op) {
	case IR_CONST:	zconst(S, i); break;
	case IR_ADDRESS: zaddress(S, i); break;
	case IR_FRAME:			/* `par`: the frame its arms share */
		zaddr(0);
		zsetdst(S, i->dst);
		break;
	case IR_LOAD:	zload(S, i); break;
	case IR_STORE:	zstore(S, i); break;
	case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV: case IR_MOD:
	case IR_AND: case IR_OR: case IR_XOR: case IR_SHL: case IR_SHR:
		if(zbittest(S, i)) {
			i = i->next->next;	/* the CMP and the BRANCH */
			break;
		}
		zbinary(S, i);
		break;
	case IR_NEG:	zneg(S, i); break;
	case IR_CMP:
		zcmp(S, i);
		if(zfused(S, i))
			i = i->next;
		break;
	case IR_CAST:	zcast(S, i); break;
	case IR_BRANCH:	zbranch(S, i); break;
	case IR_JUMP:	zjump(S, b, i->target[0]); break;
	case IR_SWITCH:	zswitch(S, i); break;
	case IR_CALL:	zcall(S, i); break;
	case IR_RETURN:	zreturn(S, i); break;
	case IR_COPY:
		if(i->agg->size > 0) {
			zld(S, i->a);
			emit("\tex de,hl\n");
			zld(S, i->b);
			emit("\tld bc,%lu\n", i->agg->size);
			zcopy();
		}
		break;
	case IR_VASTART:
		zaddr(S->vaoff);
		emit("\tpush hl\n");
		zld(S, i->a);
		emit("\tpop de\n\tld (hl),e\n\tinc hl\n\tld (hl),d\n");
		break;
	case IR_VAARG:	zvaarg(S, i); break;
	case IR_VACOPY:
		zld(S, i->b);
		emit("\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n");
		zld(S, i->a);
		emit("\tld (hl),e\n\tinc hl\n\tld (hl),d\n");
		break;
	case IR_VAEND:
		break;
	case IR_ASM:	zasm(S, i); break;
	case IR_ALLOCA:	zalloca(S, i); break;
	default:
		fatal("Z80 backend: IR %s is not selected", ir_op_name(i->op));
	}	return i;
}

static void
zepilogue(ZSel *S)
{
	const IrFunction *f = S->f;

	label(S->epilogue);
	if(S->ismain && curopts->nostartfiles)
		zleave(nil);	/* an ordinary function */
	else if(S->ismain && curopts->csource) {
		/* C: returning from main is exit(its value) */
		emit("\tpush hl\n\tcall exit\n");
		zspmove(-2);
	} else if(S->ismain) {
		if(curtarget->caps.freestanding)
			emithalt();
		else
			emit("\tsthl 0x0080\n\trst0\n");
	} else
		zleave(nil);
	if(zspf && zdepth != 0)
		fatal("Z80 backend: %s leaves %ld bytes pushed", f->name, zdepth);
}

/* The peephole passes over the function's text. */
static void
zoptimize(ZSel *S, long fstart)
{
	const IrFunction *f = S->f;
	int k;

	memset(zsel_cellsafe, 0, sizeof zsel_cellsafe);
	memset(zsel_cellentry, 0, sizeof zsel_cellentry);
	for(k = 0; k < S->nregp; k++) {
		zsel_cellentry[256 - 2 * (k + 1)] = zargreg[k][1];	/* the low byte */
		zsel_cellentry[256 - 2 * (k + 1) + 1] = zargreg[k][0];
	}
	for(k = 0; k < f->ntemps; k++)
		if(zsize(f->temps[k]) >= 1 && zsize(f->temps[k]) <= 2 && S->toff[k] != 0 &&
		   S->remat[k] == nil && S->narrow[k] == nil && S->lazy[k] == nil &&
		   S->toff[k] >= -256 && S->toff[k] < 254)
			zsel_cellsafe[256 + S->toff[k]] = zsel_cellsafe[257 + S->toff[k]] = 1;
	textlen = fstart + zsel_peephole(textbuf + fstart, textlen - fstart);
	if(!zspf && zc->near != nil) {
		/* (room for the text zsel_trimframe may write in the place of
		 * a frame) */
		if(textlen + 512 > textcap) {
			textbuf = realloc(textbuf, textcap = textlen + 512);
			if(textbuf == nil)
				fatal("Z80 backend: out of memory");
		}
		textlen = fstart + zsel_trimframe(textbuf + fstart, textlen - fstart);
		textlen = fstart + zsel_framecalls(textbuf + fstart, textlen - fstart);
	}
}

static void
zselfree(ZSel *S)
{
	const IrFunction *f = S->f;

	free(S->toff);
	if(f->frameof == nil) {
		/* kept for this function's par arms */
		free(zownersoff);
		zowner = f;
		zownersoff = S->soff;
	} else
		free(S->soff);
	free(S->blabel);
	free(S->uses);
	free(S->remat);
	free(S->narrow);
	free(S->lazy);
	free(S->wconst);
	free(S->wext);
	free(S->low);
	free(S->spill);
	free(S->wlow);
	free(S->kcount);
	free(S->wcast);
	free(S->argext);
	free(S->isparam);
	free(S->defs);
}

/* Is i left to its reader, which recomputes it or does it itself? */
static int
zsilent(ZSel *S, const IrInst *i)
{
	int t = i->dst;

	return t >= 0 && (S->remat[t] == i || S->narrow[t] == i || S->lazy[t] == i ||
		S->wconst[t] == i || S->wext[t] == i || S->kcount[t] == i || S->wcast[t] == i);
}

void
zsel_irfunc(const ZCpu *cpu, const CompilationContext *c, const IrFunction *f)
{
	ZSel S;
	const IrBlock *b;
	const IrInst *i;
	char *name;
	long off, fstart;

	setunit(cpu, c);
	/* slots to temporaries: on an IX frame (on the 8080's SP frame a
	 * proc of 17_locks.l still fails with it) */
	if(zc->near != nil && !zc->spframe) {
		ir_promote_slots((IrFunction*)f);
		ir_propagate_copies((IrFunction*)f);
		ir_coalesce_copies((IrFunction*)f);
		ir_postincrement((IrFunction*)f);
		ir_sink_extensions((IrFunction*)f);
	}
	ir_order_call_args((IrFunction*)f);
	zselalloc(&S, f);
	S.ismain = strcmp(f->name, "main") == 0;
	S.nregp = zregparams(f);

	zcountuses(&S);
	zfindremat(&S);
	zfindpushed(&S);
	zfindmembers(&S);
	zfindlazy(&S);
	zfindnarrow(&S);
	zfindcounts(&S);
	zfindwidened(&S);
	zfindlow(&S);
	zfindlowshifts(&S);
	zfindspills(&S);
	off = zlayout(&S);

	name = zfuncname(f);
	fstart = textlen;
	emit(".text\n");
	if(f->linkage != IR_LOCAL)
		emit(".globl %s\n", name);
	emit("%s:\n", name);
	zlocline = 0;
	zloc(f->declline);
	if(f->naked)
		znaked(&S);
	else {
		zprologue(&S, off);
		for(b = f->blocks; b != nil; b = b->next) {
			label(S.blabel[b->id]);
			S.hlnext = -1;
			for(i = b->first; i != nil; i = i->next) {
				if(zsilent(&S, i))
					continue;	/* emits nothing; HL stays as it is */
				zloc(i->line);
				S.istart = textlen;
				S.hl = S.hlnext;
				S.hlnext = -1;
				if(S.hl < 0)
					S.pend = -1;
				i = zinst(&S, b, i);
			}
		}
		zepilogue(&S);
		zoptimize(&S, fstart);
	}
	zfuncadd(name);
	zspf = 0;
	zselfree(&S);
}

/* Basic asm at file scope: its text, as written, where it stands among
 * the unit's functions; its jumps stay as written. */
void
zsel_toplevelasm(const ZCpu *cpu, const CompilationContext *c, const char *text)
{
	IrAsm x;

	setunit(cpu, c);
	memset(&x, 0, sizeof x);
	x.tmpl = (char*)text;
	x.basic = 1;
	emit(".text\n\t.relax off\n");
	zasmtext(&x, nil, zasmcount++);
	emit("\t.relax on\n");
}
