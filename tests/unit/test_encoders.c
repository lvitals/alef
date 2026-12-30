/*
 * The two amd64 encoders give the same bytes.  Every form of six.h's
 * instructions is encoded twice: by asm6.c, as when an object is written
 * directly, and by listing.c's text through isa/tables/x86_64.tab, as with
 * -S and alef-as.  An opcode of six.h without a form here is an error, so
 * a new one cannot be left out.
 */
#define _GNU_SOURCE
/* listing.c's own copy, for its static pinst(); the library has the other */
#define amd64_print listing_print
#include "../../alef-cc/backend/amd64/listing.c"
#undef amd64_print
#include "../../alef-as/asmlib.h"
#include "../../isa/isa_target.h"

/* the compiler driver's, which the library leaves to its user */
void diag(void *n, char *fmt, ...);
void warn(void *n, char *fmt, ...);
void yyerror(char *fmt, ...);

static void
said(char *fmt, va_list ap)
{
	fprintf(stderr, "test_encoders: ");
	vfprintf(stderr, fmt, ap);
	fprintf(stderr, "\n");
	exit(2);
}

#define SAYS va_list ap; va_start(ap, fmt); said(fmt, ap); va_end(ap)
void fatal(char *fmt, ...) { SAYS; exit(2); }
void diag(void *n, char *fmt, ...) { USED(n); SAYS; }
void warn(void *n, char *fmt, ...) { USED(n); SAYS; }
void yyerror(char *fmt, ...) { SAYS; }

enum { Batch = 200, MaxBytes = 16 * Batch, Endlabel = 2 * Batch };

static Inst insts[2 * Batch + 2];	/* a label before each form, and the jumps' target */
static int nforms;		/* in the batch */
static long total;
static int failures;
static int seen[ALABEL + 1];
static const TabArchitecture *arch;

static char *
slurp(FILE *f)
{
	long n;
	char *s;

	n = ftell(f);
	rewind(f);
	s = malloc(n + 1);
	if(s == nil || fread(s, 1, n, f) != (size_t)n)
		exit(2);
	s[n] = 0;
	return s;
}

static char *
textof(Inst *in)
{
	FILE *f;
	char *s;

	f = tmpfile();
	if(f == nil)
		exit(2);
	pinst(f, in);
	s = slurp(f);
	fclose(f);
	return s;
}

static void
hex(const char *who, const unsigned char *p, long n)
{
	fprintf(stderr, "  %s", who);
	while(n-- > 0)
		fprintf(stderr, " %02x", *p++);
	fprintf(stderr, "\n");
}

/* RelPC32 counts from the end of the field, and the object writer gives
 * asm6.c's RelPCRel32 the addend that does the same */
static int
sametype(int direct, int table)
{
	return direct == table || (direct == RelPCRel32 && table == RelPC32);
}

/* The batch by both ways; the first form whose bytes differ is shown. */
static void
flush(void)
{
	static unsigned char direct[MaxBytes], table[MaxBytes];
	static long at[Maxlabels];
	static Reloc rel[Batch];
	static Obj6Reloc orel[Batch];
	static Obj6Sym syms[4 * Batch];
	FILE *f;
	Inst *in;
	char *text;
	long n, m, off, end;
	int k, nrel, norel, nsyms;

	if(nforms == 0)
		return;
	in = &insts[2 * nforms];
	memset(in, 0, sizeof *in);
	in->op = ALABEL;
	in->dst.type = Dlabel;
	in->dst.ival = Endlabel;
	for(k = 0; k < 2 * nforms; k++)
		insts[k].next = &insts[k + 1];
	nrel = norel = nsyms = 0;
	n = six_encode(insts, direct, sizeof direct, -1, nil, nil, nil, 0,
		rel, Batch, &nrel, at);
	if(n < 0) {
		fprintf(stderr, "FAIL: asm6.c refuses a form of opcode %d\n", insts[1].op);
		failures++;
		nforms = 0;
		return;
	}
	f = tmpfile();
	if(f == nil)
		exit(2);
	for(in = insts; in != nil; in = in->next)
		pinst(f, in);
	text = slurp(f);
	fclose(f);
	m = as_assemble_text(arch, "test_encoders", text, table, sizeof table,
		syms, 4 * Batch, &nsyms, orel, Batch, &norel);
	free(text);
	for(k = 0; k < nforms; k++) {
		off = at[2 * k];
		end = k + 1 < nforms ? at[2 * k + 2] : n;
		if(end <= m && memcmp(direct + off, table + off, end - off) == 0)
			continue;
		text = textof(&insts[2 * k + 1]);
		fprintf(stderr, "FAIL: the encoders differ:%s", text);
		hex("asm6.c:    ", direct + off, end - off);
		hex("x86_64.tab:", table + off, end - off);
		free(text);
		failures++;
		break;
	}
	if(k == nforms && n != m) {
		fprintf(stderr, "FAIL: opcode %d: %ld bytes against %ld\n", insts[1].op, n, m);
		failures++;
	} else if(k == nforms) {
		if(nrel != norel) {
			fprintf(stderr, "FAIL: opcode %d: %d relocations against %d\n",
				insts[1].op, nrel, norel);
			failures++;
		} else for(k = 0; k < nrel; k++)
			if(rel[k].offset != orel[k].offset || !sametype(rel[k].type, orel[k].type) ||
			   strcmp(rel[k].name, orel[k].name) != 0) {
				fprintf(stderr, "FAIL: opcode %d: relocation %d: %s type %d at %ld against %s type %d at %ld\n",
					insts[1].op, k, rel[k].name, rel[k].type, rel[k].offset,
					orel[k].name, orel[k].type, orel[k].offset);
				failures++;
				break;
			}
	}
	nforms = 0;
}

static void
form(int op, int width, Adres dst, Adres src)
{
	Inst *in;

	if(nforms == Batch)
		flush();
	in = &insts[2 * nforms];
	memset(in, 0, 2 * sizeof *in);
	in[0].op = ALABEL;
	in[0].dst.type = Dlabel;
	in[0].dst.ival = 2 * nforms;
	in[1].op = op;
	in[1].width = width;
	in[1].dst = dst;
	in[1].src = src;
	nforms++;
	total++;
	seen[op] = 1;
}

static Adres
adres(int type, int reg, long ival)
{
	Adres a;

	memset(&a, 0, sizeof a);
	a.type = type;
	a.reg = reg;
	a.ival = ival;
	return a;
}

#define none() adres(Dnone, 0, 0)
#define reg(r) adres(Dreg, r, 0)
#define con(v) adres(Dconst, 0, v)

static const long imm32s[] = { 0, 1, -1, 127, 128, -128, -129, 255, 65536, 2147483647L, -2147483647L - 1 };
static const long disps[] = { 0, 8, -8, 127, -129, 4096, -2147483647L - 1 };

/* op with each memory operand, r the other one (gp or xmm) of n, both
 * directions when `store` */
static void
memforms(int op, int width, int n, int load, int store)
{
	Adres m;
	int r, b, x, s;
	unsigned d;

	for(b = 0; b < Nreg6; b++)
		for(d = 0; d < nelem(disps); d++)
			for(r = 0; r < n; r++) {
				/* every register with one displacement, then a few */
				if(d != 2 && r != 0 && r != n - 1)
					continue;
				m = adres(Dmem, b, disps[d]);
				if(load)
					form(op, width, n > 1 ? reg(r) : none(), m);
				if(store)
					form(op, width, m, n > 1 ? reg(r) : none());
			}
	for(b = 0; b < Nreg6; b++)
		for(x = 0; x < Nreg6; x++)
			for(s = 1; s <= 8; s *= 2) {
				if(x == Rsp)
					continue;
				r = (b + x + s) % n;
				m = adres(Dmem, b, disps[(b + x) % nelem(disps)]);
				m.index = x;
				m.scale = s;
				if(load)
					form(op, width, n > 1 ? reg(r) : none(), m);
				if(store)
					form(op, width, m, n > 1 ? reg(r) : none());
			}
	if(six_pic && op != ALEA) {
		m = adres(Dabs, 0, 0);
		m.sym = "outside";
		for(r = 0; r < n; r++) {
			if(load)
				form(op, width, n > 1 ? reg(r) : none(), m);
			if(store)
				form(op, width, m, n > 1 ? reg(r) : none());
		}
	}
	flush();
}

/* op dst,src over two register files */
static void
regforms(int op, int width, int nd, int ns)
{
	int d, s;

	for(d = 0; d < nd; d++)
		for(s = 0; s < ns; s++)
			form(op, width, reg(d), reg(s));
	flush();
}

static void
oneforms(int op, int width)
{
	int d;

	for(d = 0; d < Nreg6; d++)
		form(op, width, reg(d), none());
	flush();
}

static void
immforms(int op, int width, const long *v, int nv)
{
	int d, k;

	for(d = 0; d < Nreg6; d++)
		for(k = 0; k < nv; k++)
			form(op, width, reg(d), con(v[k]));
	flush();
}

static void
allforms(void)
{
	static const int alu[] = { AADD, ASUB, AAND, AOR, AXOR, ACMP };
	static const int shift[] = { ASHL, ASHR, ASAR };
	static const int sse[] = { AADDSD, ASUBSD, AMULSD, ADIVSD, AUCOMISD };
	static const int jump[] = { AJMP, ACALL, AJEQ, AJNE, AJP, AJLT, AJLE,
		AJGT, AJGE, AJLO, AJLOS, AJHI, AJHIS };
	static const int fop[] = { 0xd9e0, 0xdec1, 0xdec9, 0xdee9, 0xdef9, 0xdfe9, 0xddd8 };
	static const long bytes[] = { 0, 1, 8, 127, -1, -128 };
	static const long words[] = { 0, 1, 255, 32767, -1, -32768 };
	static const long wide[] = { 2147483648L, 4294967295L, -2147483649L, 0x123456789abcdefL };
	static const long counts[] = { 1, 2, 7, 31 };
	static const long counts8[] = { 1, 2, 31, 32, 63 };
	Adres a;
	int w, d;
	unsigned k;

	for(w = 1; w <= 8; w *= 2) {
		regforms(AMOV, w, Nreg6, Nreg6);
		memforms(AMOV, w, Nreg6, 1, 1);
		for(k = 0; k < nelem(alu); k++)
			regforms(alu[k], w, Nreg6, Nreg6);
	}
	immforms(AMOV, 1, bytes, nelem(bytes));
	immforms(AMOV, 2, words, nelem(words));
	immforms(AMOV, 8, wide, nelem(wide));
	for(w = 4; w <= 8; w *= 2) {
		immforms(AMOV, w, imm32s, nelem(imm32s));
		for(k = 0; k < nelem(alu); k++)
			immforms(alu[k], w, imm32s, nelem(imm32s));
		immforms(AIMUL, w, imm32s, nelem(imm32s));
		immforms(ASUBI, w, imm32s, nelem(imm32s));
		memforms(ALEA, w, Nreg6, 1, 0);
		regforms(AMOVZXB, w, Nreg6, Nreg6);
		regforms(AMOVZXW, w, Nreg6, Nreg6);
		regforms(AMOVSXB, w, Nreg6, Nreg6);
		regforms(AMOVSXW, w, Nreg6, Nreg6);
		regforms(ACVTSI2SD, w, 8, Nreg6);
		regforms(ACVTSI2SS, w, 8, Nreg6);
		regforms(ACVTTSD2SI, w, Nreg6, 8);
		regforms(ACVTTSS2SI, w, Nreg6, 8);
		form(ACWD, w, none(), none());
		flush();
		for(k = 0; k < nelem(shift); k++)
			immforms(shift[k], w, w == 8 ? counts8 : counts,
				w == 8 ? nelem(counts8) : nelem(counts));
		for(k = 0; k < nelem(sse); k++)
			regforms(sse[k], w, 8, 8);
		regforms(AMOVSD, w, 8, 8);
		memforms(AMOVSD, w, 8, 1, 1);
		memforms(AFILD, w, 1, 1, 0);
		memforms(AFISTTP, w, 1, 0, 1);
	}
	for(w = 4; w <= 16; w *= 2) {
		memforms(AFLD, w, 1, 1, 0);
		memforms(AFSTP, w, 1, 0, 1);
	}
	for(w = 4; w <= 8; w *= 2) {
		regforms(AIMUL, w, Nreg6, Nreg6);
		oneforms(AIDIV, w);
		oneforms(ADIV, w);
		for(k = 0; k < nelem(shift); k++)
			oneforms(shift[k], w);
	}
	regforms(AMOVSXD, 8, Nreg6, Nreg6);
	regforms(AXORPD, 8, 8, 8);
	regforms(ACVTSS2SD, 8, 8, 8);
	regforms(ACVTSD2SS, 8, 8, 8);
	oneforms(APUSH, 8);
	oneforms(APOP, 8);
	oneforms(AJMPR, 8);
	oneforms(ACALLR, 8);
	form(ARET, 0, none(), none());
	flush();
	form(ASYSCALL, 0, none(), none());
	flush();
	for(k = 0; k < nelem(fop); k++) {
		a = none();
		a.ival = fop[k];
		form(AFOP, 0, none(), a);
	}
	flush();
	/* forwards and backwards; not to the next instruction, where a jump
	 * is no bytes at all */
	for(k = 0; k < nelem(jump); k++) {
		form(jump[k], 0, adres(Dlabel, 0, Endlabel), none());
		form(ARET, 0, none(), none());
		form(jump[k], 0, adres(Dlabel, 0, 0), none());
		flush();
	}
	for(d = 0; d < Nreg6; d++) {
		form(ALEAPC, 8, reg(d), adres(Dlabel, 0, Endlabel));
		form(ALEAPC, 8, reg(d), adres(Dlabel, 0, 0));
	}
	flush();
	if(six_pic) {
		/* a symbol's address, and from the GOT */
		for(d = 0; d < 2 * Nreg6; d++) {
			a = con(0);
			a.sym = "outside";
			a.got = d >= Nreg6;
			form(AMOV, 8, reg(d % Nreg6), a);
		}
		flush();
	}
}

#undef main
int
main(void)
{
	static const int elsewhere[] = {
		ARAW,		/* bytes alef-as made already */
		ALABEL		/* no bytes: part of every batch */
	};
	const IsaTarget *t;
	unsigned k;
	int op;

	t = target_load("x86_64");
	if(t == nil || t->arch == nil) {
		fprintf(stderr, "test_encoders: no x86_64 table in this build\n");
		return 2;
	}
	arch = t->arch;
	for(k = 0; k < nelem(elsewhere); k++)
		seen[elsewhere[k]] = 1;
	for(six_pic = 0; six_pic < 2; six_pic++)
		allforms();
	for(op = 0; op <= ALABEL; op++)
		if(!seen[op]) {
			fprintf(stderr, "FAIL: opcode %d of six.h has no form here\n", op);
			failures++;
		}
	printf("test_encoders: %ld forms, %d failed\n", total, failures);
	return failures != 0;
}
