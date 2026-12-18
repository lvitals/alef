/*
 * tab2c - compiles a .tab instruction-set description (the table-format contract)
 * into a static const C table (isa/tab_runtime.h's types) that alef-as
 * links directly into its binary - no table parsing at assembler
 * runtime, and every malformed record (bad operand index, wrong field
 * width, undeclared register/reloc/format name, ...) is a build-time
 * error with a file:line, not a surprise the first time some .s file
 * happens to exercise it.
 *
 * Single forward pass over the input, everything held in fixed-size
 * arrays (this is a small build tool over small, hand-written table
 * files - a real dynamic-array/arena allocator would be solving a
 * problem this input never has). No output is written until the whole
 * file has parsed and validated cleanly; the final .h is written to a
 * "<output>.tmp" path and renamed into place, so a crash or disk-full
 * partway through emission never leaves a corrupt generated header
 * sitting where the real build expects one.
 *
 * C99, POSIX (rename(2), strsep(3)) only - no external dependencies,
 * matching every other native tool in this project.
 */
#define _DEFAULT_SOURCE	/* strsep(3) - a BSD/glibc extension, not in strict C99/POSIX.1 */
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
	MAXLINE      = 1024,
	MAXTOK       = 64,
	MAXNAME      = 64,
	MAXARGSSTR   = 256,
	MAXREGS      = 128,
	MAXABI       = 32,
	MAXABIREGS   = 16,
	MAXRELOC     = 32,
	MAXCLASS     = 32,
	MAXCPU       = 16,
	MAXFORMAT    = 8,
	MAXFFIELDS   = 16,
	MAXINSTR     = 2048,
	MAXARGS      = 6,
	MAXENCTOK    = 24,
};

enum { STYLE_BYTES, STYLE_FIELDS };

enum {
	TOK_BYTE, TOK_REXW, TOK_REXOPT, TOK_PLUSR,
	TOK_MODRM_REG, TOK_MODRM_DIGIT, TOK_IMM, TOK_REL, TOK_MODRM_RIP,
	TOK_REX8, TOK_BITFIELD,
};

typedef struct {
	char name[MAXNAME];
	char class_[MAXNAME];
	int enc;
	int size;
	unsigned flags;
} Reg;

typedef struct {
	char name[MAXNAME];
	int regs[MAXABIREGS];
	int nregs;
} Abi;

typedef struct {
	char name[MAXNAME];
	int size;
	int pcrel;
} Reloc;

typedef struct {
	char name[MAXNAME];
	unsigned bit;
} Class;

typedef struct {
	char name[MAXNAME];
	int width;
} FField;

typedef struct {
	char name[MAXNAME];
	FField fields[MAXFFIELDS];
	int nfields;
	int bits;
} Format;

typedef struct {
	int kind;
	unsigned char byte;
	int op1, op2;	/* meaning depends on kind - see emit_instr_toks() */
	int size;	/* PLUSR/IMM/REL only: 1/2/4/8 */
	int shift;	/* BITFIELD only: op1=operand, op2=width, shift=bit offset from the byte's own LSB */
} EncTok;

typedef struct {
	char field[MAXNAME];
	int is_operand;
	unsigned literal;
	int operand;
} FieldVal;

typedef struct {
	char mnemonic[MAXNAME];
	char args[MAXARGSSTR];
	char argv[MAXARGS][MAXNAME];
	int nargs;

	int style;
	EncTok toks[MAXENCTOK];
	int ntoks;
	char format[MAXNAME];
	FieldVal fvals[MAXFFIELDS];
	int nfvals;

	unsigned class_bit;
	char reloc[MAXNAME];
	int reloc_operand;

	int order;	/* original file position - stable-sort tiebreak */
} Instr;

/* ---- global table state (one .tab file per tab2c invocation) ---- */

static const char *g_infile;
static int g_lineno;
/* every file read so far (realpath): each one is read once, however
 * of its tables include it */
enum { MAXFILES = 32 };
static char g_files[MAXFILES][MAXLINE];
static int g_nfiles;
static int g_depth;	/* 0: the file tab2c was given; n: its n-th ancestor */

static char arch_name[MAXNAME], arch_endian[MAXNAME];
static int arch_wordsize, arch_insnalign, arch_stackalign, arch_redzone, arch_elfmachine;
static int style = -1;
static unsigned have_arch, have_endian, have_wordsize, have_insnalign,
	have_stackalign, have_redzone, have_elfmachine, have_encstyle;
static int body_started;

static Reg regs[MAXREGS];
static int nregs;
static Abi abis[MAXABI];
static int nabis;
static Reloc relocs[MAXRELOC];
static int nrelocs;
static Class classes[MAXCLASS];
static int nclasses;
static struct {
	char name[MAXNAME];
	unsigned classes;
	int isdefault;
} cpus[MAXCPU];
static int ncpus;
static struct {
	char longform[MAXNAME], shortform[MAXNAME];
} relaxes[MAXCPU];
static int nrelaxes;
static Format formats[MAXFORMAT];
static int nformats;
static Instr instrs[MAXINSTR];
static int ninstrs;

/* ---- diagnostics ---- */

static void die(const char *fmt, ...)
{
	va_list ap;
	fprintf(stderr, "tab2c: error: ");
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
	exit(1);
}

static void fatal(const char *fmt, ...)
{
	va_list ap;
	fprintf(stderr, "%s:%d: error: ", g_infile, g_lineno);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
	exit(1);
}

/* ---- tiny helpers ---- */

static int split_ws(char *line, char *tok[], int maxtok)
{
	int n = 0;
	char *p = line;

	while (*p) {
		while (*p && isspace((unsigned char)*p))
			p++;
		if (!*p)
			break;
		if (n >= maxtok)
			fatal("too many tokens on one line (max %d)", maxtok);
		tok[n++] = p;
		while (*p && !isspace((unsigned char)*p))
			p++;
		if (*p) {
			*p = '\0';
			p++;
		}
	}
	return n;
}

static void copyname(char *dst, size_t dstsz, const char *src, const char *what)
{
	if (strlen(src) >= dstsz)
		fatal("%s '%s' too long (max %d chars)", what, src, (int)dstsz - 1);
	strcpy(dst, src);
}

static void ident_upper(const char *s, char *out, size_t outsz)
{
	size_t i = 0;

	for (; s[i] && i + 1 < outsz; i++) {
		unsigned char c = (unsigned char)s[i];
		out[i] = (char)(isalnum(c) ? toupper(c) : '_');
	}
	out[i] = '\0';
}

static int require_header_done(const char *directive)
{
	if (!(have_arch && have_endian && have_wordsize && have_insnalign &&
	      have_stackalign && have_redzone && have_elfmachine && have_encstyle))
		fatal("'%s' before header block is complete "
		      "(need .ARCH/.ENDIAN/.WORDSIZE/.INSNALIGN/.STACKALIGN/"
		      ".REDZONE/.ELFMACHINE/.ENCSTYLE first)", directive);
	body_started = 1;
	return 1;
}

static void reject_header_after_body(const char *directive)
{
	if (body_started)
		fatal("header directive '%s' after the table body has already started",
		      directive);
}

/* ---- name -> index lookups ---- */

static int find_reg(const char *name)
{
	int i;

	for (i = 0; i < nregs; i++)
		if (!strcmp(regs[i].name, name))
			return i;
	return -1;
}

static int find_reloc(const char *name)
{
	int i;

	for (i = 0; i < nrelocs; i++)
		if (!strcmp(relocs[i].name, name))
			return i;
	return -1;
}

static Format *find_format(const char *name)
{
	int i;

	for (i = 0; i < nformats; i++)
		if (!strcmp(formats[i].name, name))
			return &formats[i];
	return NULL;
}

static unsigned find_or_add_class(const char *name)
{
	int i;

	for (i = 0; i < nclasses; i++)
		if (!strcmp(classes[i].name, name))
			return classes[i].bit;
	if (nclasses >= MAXCLASS)
		fatal("too many distinct instruction classes (max %d)", MAXCLASS);
	if (nclasses >= 32)
		fatal("class '%s' would need bit %d - only 32 class bits available", name, nclasses);
	copyname(classes[nclasses].name, sizeof classes[nclasses].name, name, "class");
	classes[nclasses].bit = 1u << nclasses;
	return classes[nclasses++].bit;
}

/* ---- header directives ---- */

/*
 * .ARCH names the processor a table describes. A table that inherits
 * (.INCLUDE) names itself first and its ancestors' .ARCH lines are then
 * ignored: `ez80.tab` is the ez80 even though it includes `z80.tab`.
 */
static void h_arch(char **tok, int ntok)
{
	if (ntok != 2)
		fatal(".ARCH takes exactly one argument");
	if (have_arch && g_depth > 0)
		return;		/* an ancestor's own name */
	if (have_arch)
		fatal(".ARCH declared twice");
	if (g_depth > 0)
		fatal("'%s' does not name its own architecture: .ARCH must come "
		      "before its first .INCLUDE", g_files[0]);
	reject_header_after_body(".ARCH");
	copyname(arch_name, sizeof arch_name, tok[1], "arch name");
	have_arch = 1;
}

static void h_endian(char **tok, int ntok)
{
	reject_header_after_body(".ENDIAN");
	if (ntok != 2 || (strcmp(tok[1], "little") && strcmp(tok[1], "big")))
		fatal(".ENDIAN must be 'little' or 'big'");
	copyname(arch_endian, sizeof arch_endian, tok[1], "endian");
	have_endian = 1;
}

static void h_wordsize(char **tok, int ntok)
{
	reject_header_after_body(".WORDSIZE");
	if (ntok != 2)
		fatal(".WORDSIZE takes exactly one argument");
	arch_wordsize = atoi(tok[1]);
	if (arch_wordsize <= 0)
		fatal(".WORDSIZE must be positive");
	have_wordsize = 1;
}

static void h_insnalign(char **tok, int ntok)
{
	reject_header_after_body(".INSNALIGN");
	if (ntok != 2)
		fatal(".INSNALIGN takes exactly one argument");
	arch_insnalign = atoi(tok[1]);
	if (arch_insnalign <= 0)
		fatal(".INSNALIGN must be positive");
	have_insnalign = 1;
}

static void h_stackalign(char **tok, int ntok)
{
	reject_header_after_body(".STACKALIGN");
	if (ntok != 2)
		fatal(".STACKALIGN takes exactly one argument");
	arch_stackalign = atoi(tok[1]);
	if (arch_stackalign <= 0)
		fatal(".STACKALIGN must be positive");
	have_stackalign = 1;
}

static void h_redzone(char **tok, int ntok)
{
	reject_header_after_body(".REDZONE");
	if (ntok != 2)
		fatal(".REDZONE takes exactly one argument");
	arch_redzone = atoi(tok[1]);
	if (arch_redzone < 0)
		fatal(".REDZONE must not be negative");
	have_redzone = 1;
}

static void h_elfmachine(char **tok, int ntok)
{
	reject_header_after_body(".ELFMACHINE");
	if (ntok != 2)
		fatal(".ELFMACHINE takes exactly one argument");
	arch_elfmachine = atoi(tok[1]);
	if (arch_elfmachine < 0)
		fatal(".ELFMACHINE must not be negative");
	have_elfmachine = 1;
}

static void h_encstyle(char **tok, int ntok)
{
	reject_header_after_body(".ENCSTYLE");
	if (ntok != 2)
		fatal(".ENCSTYLE takes exactly one argument");
	if (!strcmp(tok[1], "bytes"))
		style = STYLE_BYTES;
	else if (!strcmp(tok[1], "fields"))
		style = STYLE_FIELDS;
	else
		fatal(".ENCSTYLE must be 'bytes' or 'fields'");
	have_encstyle = 1;
}

/* ---- body directives: .REG .ABI .RELOC .CLASS .FORMAT ---- */

static void d_reg(char **tok, int ntok)
{
	Reg *r;
	int i;

	require_header_done(".REG");
	if (ntok < 5)
		fatal(".REG needs at least name, class, enc, size");
	if (find_reg(tok[1]) >= 0)
		fatal("register '%s' declared twice", tok[1]);
	if (nregs >= MAXREGS)
		fatal("too many registers (max %d)", MAXREGS);
	r = &regs[nregs];
	copyname(r->name, sizeof r->name, tok[1], "register name");
	copyname(r->class_, sizeof r->class_, tok[2], "register class");
	r->enc = atoi(tok[3]);
	r->size = atoi(tok[4]);
	r->flags = 0;
	for (i = 5; i < ntok; i++) {
		if (!strcmp(tok[i], "caller"))
			r->flags |= 1u << 0;
		else if (!strcmp(tok[i], "callee"))
			r->flags |= 1u << 1;
		else if (!strcmp(tok[i], "sp"))
			r->flags |= 1u << 2;
		else if (!strcmp(tok[i], "fp"))
			r->flags |= 1u << 3;
		else if (!strcmp(tok[i], "ext"))
			r->flags |= 1u << 4;
		else
			fatal("unknown .REG flag '%s'", tok[i]);
	}
	nregs++;
}

static void d_abi(char **tok, int ntok)
{
	Abi *a;
	int i;

	require_header_done(".ABI");
	if (ntok < 3)
		fatal(".ABI needs a list name and at least one register");
	if (nabis >= MAXABI)
		fatal("too many .ABI lists (max %d)", MAXABI);
	if (ntok - 2 > MAXABIREGS)
		fatal(".ABI list '%s' has too many registers (max %d)", tok[1], MAXABIREGS);
	a = &abis[nabis];
	copyname(a->name, sizeof a->name, tok[1], "ABI list name");
	a->nregs = ntok - 2;
	for (i = 0; i < a->nregs; i++) {
		int ri = find_reg(tok[2 + i]);
		if (ri < 0)
			fatal(".ABI list '%s' references undeclared register '%s'", tok[1], tok[2 + i]);
		a->regs[i] = ri;
	}
	nabis++;
}

static int kvfield(const char *tok, const char *key, const char **val)
{
	size_t n = strlen(key);

	if (strncmp(tok, key, n) || tok[n] != '=')
		return 0;
	*val = tok + n + 1;
	return 1;
}

static void d_reloc(char **tok, int ntok)
{
	Reloc *rl;
	int i;
	int have_size = 0, have_pcrel = 0;
	const char *val;

	require_header_done(".RELOC");
	if (ntok != 4)
		fatal(".RELOC needs a name, size=<bytes> and pcrel=<0|1>");
	if (find_reloc(tok[1]) >= 0)
		fatal("relocation '%s' declared twice", tok[1]);
	if (nrelocs >= MAXRELOC)
		fatal("too many relocation types (max %d)", MAXRELOC);
	rl = &relocs[nrelocs];
	copyname(rl->name, sizeof rl->name, tok[1], "relocation name");
	for (i = 2; i < ntok; i++) {
		if (kvfield(tok[i], "size", &val)) {
			rl->size = atoi(val);
			have_size = 1;
		} else if (kvfield(tok[i], "pcrel", &val)) {
			rl->pcrel = atoi(val);
			have_pcrel = 1;
		} else {
			fatal(".RELOC: unexpected field '%s'", tok[i]);
		}
	}
	if (!have_size || !have_pcrel)
		fatal(".RELOC '%s' needs both size= and pcrel=", tok[1]);
	nrelocs++;
}

static void d_class(char **tok, int ntok)
{
	char *eq = NULL;
	char name[MAXNAME];
	unsigned bit;
	int i;

	require_header_done(".CLASS");
	if (ntok != 2 || !(eq = strchr(tok[1], '=')))
		fatal(".CLASS needs a single 'name=bit' argument");
	if ((size_t)(eq - tok[1]) >= sizeof name)
		fatal(".CLASS name too long");
	memcpy(name, tok[1], (size_t)(eq - tok[1]));
	name[eq - tok[1]] = '\0';
	bit = (unsigned)strtoul(eq + 1, NULL, 0);
	if (bit == 0 || (bit & (bit - 1)) != 0)
		fatal(".CLASS '%s' bit value must be a single nonzero bit", name);
	for (i = 0; i < nclasses; i++)
		if (!strcmp(classes[i].name, name))
			fatal("class '%s' declared twice", name);
	if (nclasses >= MAXCLASS)
		fatal("too many instruction classes (max %d)", MAXCLASS);
	copyname(classes[nclasses].name, sizeof classes[nclasses].name, name, "class");
	classes[nclasses].bit = bit;
	nclasses++;
}

/*
 * .CPU <name> classes=<class>[,<class>...] [default]
 * One member of the ISA's processor family, by the instruction classes it
 * executes.  The classes must already be declared with .CLASS.
 */
static void d_cpu(char **tok, int ntok)
{
	char list[MAXARGSSTR], *p, *comma;
	const char *val;
	unsigned bit;
	int i, j;

	require_header_done(".CPU");
	if (ntok != 3 || !kvfield(tok[2], "classes", &val))
		fatal(".CPU needs 'name classes=<c1,c2,...>'");
	for (i = 0; i < ncpus; i++)
		if (!strcmp(cpus[i].name, tok[1]))
			fatal("cpu '%s' declared twice", tok[1]);
	if (ncpus >= MAXCPU)
		fatal("too many cpus (max %d)", MAXCPU);
	copyname(cpus[ncpus].name, sizeof cpus[ncpus].name, tok[1], "cpu");
	copyname(list, sizeof list, val, "cpu class list");
	cpus[ncpus].classes = 0;
	for (p = list; p; p = comma) {
		comma = strchr(p, ',');
		if (comma)
			*comma++ = '\0';
		bit = 0;
		for (j = 0; j < nclasses; j++)
			if (!strcmp(classes[j].name, p))
				bit = classes[j].bit;
		if (bit == 0)
			fatal("cpu '%s': class '%s' is not declared with .CLASS", tok[1], p);
		cpus[ncpus].classes |= bit;
	}
	cpus[ncpus].isdefault = 0;
	ncpus++;
}

/*
 * .RELAX <long> <short>: a jump written `long label` is assembled as
 * `short label` when the target is in the short form's reach (alef-as
 * measures, then shortens). Kept only when the table has both forms.
 */
static void d_relax(char **tok, int ntok)
{
	require_header_done(".RELAX");
	if (ntok != 3)
		fatal(".RELAX needs a long and a short mnemonic");
	if (nrelaxes >= MAXCPU)
		fatal("too many .RELAX pairs (max %d)", MAXCPU);
	copyname(relaxes[nrelaxes].longform, MAXNAME, tok[1], "mnemonic");
	copyname(relaxes[nrelaxes].shortform, MAXNAME, tok[2], "mnemonic");
	nrelaxes++;
}

static void d_format(char **tok, int ntok)
{
	Format *f;
	const char *val;
	int i;
	int sum;

	require_header_done(".FORMAT");
	if (ntok < 4)
		fatal(".FORMAT needs a name, bits=<n> and layout=<field:width>...");
	if (find_format(tok[1]))
		fatal("format '%s' declared twice", tok[1]);
	if (nformats >= MAXFORMAT)
		fatal("too many .FORMAT declarations (max %d)", MAXFORMAT);
	f = &formats[nformats];
	copyname(f->name, sizeof f->name, tok[1], "format name");
	if (!kvfield(tok[2], "bits", &val))
		fatal(".FORMAT '%s': expected bits=<n> as second argument", tok[1]);
	f->bits = atoi(val);
	if (!kvfield(tok[3], "layout", &val))
		fatal(".FORMAT '%s': expected layout=<field>:<width> as third argument", tok[1]);
	f->nfields = 0;

	/* tok[3] is "layout=<first field spec>"; tok[4..] are the rest, bare */
	for (i = 3; i < ntok; i++) {
		const char *spec = (i == 3) ? val : tok[i];
		char *colon = strchr(spec, ':');
		FField *ff;

		if (!colon)
			fatal(".FORMAT '%s': field spec '%s' missing ':<width>'", tok[1], spec);
		if (f->nfields >= MAXFFIELDS)
			fatal(".FORMAT '%s' has too many fields (max %d)", tok[1], MAXFFIELDS);
		ff = &f->fields[f->nfields++];
		if ((size_t)(colon - spec) >= sizeof ff->name)
			fatal(".FORMAT '%s': field name too long", tok[1]);
		memcpy(ff->name, spec, (size_t)(colon - spec));
		ff->name[colon - spec] = '\0';
		ff->width = atoi(colon + 1);
		if (ff->width <= 0)
			fatal(".FORMAT '%s': field '%s' has non-positive width", tok[1], ff->name);
	}
	sum = 0;
	for (i = 0; i < f->nfields; i++)
		sum += f->fields[i].width;
	if (sum != f->bits)
		fatal(".FORMAT '%s': field widths sum to %d bits, declared bits=%d",
		      tok[1], sum, f->bits);
	nformats++;
}

/* ---- .INSTR: ARGS parsing ---- */

static void parse_args(Instr *in, const char *argstr)
{
	char buf[MAXARGSSTR];
	char *p, *piece;

	if (!strcmp(argstr, "\"\"")) {
		in->args[0] = '\0';
		in->nargs = 0;
		return;
	}
	copyname(in->args, sizeof in->args, argstr, "ARGS");
	copyname(buf, sizeof buf, argstr, "ARGS");
	in->nargs = 0;
	p = buf;
	while ((piece = strsep(&p, ",")) != NULL) {
		if (!*piece)
			fatal("empty operand token in ARGS '%s'", argstr);
		if (in->nargs >= MAXARGS)
			fatal("ARGS '%s' has too many operands (max %d)", argstr, MAXARGS);
		copyname(in->argv[in->nargs], sizeof in->argv[in->nargs], piece, "ARGS operand");
		in->nargs++;
	}
}

static void check_operand(Instr *in, int n, const char *tok)
{
	if (n < 1 || n > in->nargs)
		fatal("encoding token '%s': operand %d out of range (ARGS has %d operand%s)",
		      tok, n, in->nargs, in->nargs == 1 ? "" : "s");
}

/* ---- .INSTR: "bytes" style encoding tokens ---- */

static int ishex2(const char *t)
{
	return strlen(t) == 2 && isxdigit((unsigned char)t[0]) && isxdigit((unsigned char)t[1]);
}

static int sizeletter(char c)
{
	switch (c) {
	case 'b': return 1;
	case 'w': return 2;
	case 'd': return 4;
	case 'q': return 8;
	}
	return 0;
}

static void parse_byte_token(Instr *in, const char *t)
{
	EncTok *e;

	if (in->ntoks >= MAXENCTOK)
		fatal("instruction '%s' has too many encoding tokens (max %d)", in->mnemonic, MAXENCTOK);
	e = &in->toks[in->ntoks];
	memset(e, 0, sizeof *e);

	/*
	 * "cb"/"cd" (the TOK_REL keyword - checked below) are ALSO valid
	 * 2-hex-digit byte literals ('c','b','d' are all hex digits) -
	 * checked here, before ishex2(), so the keyword always wins this
	 * one genuine ambiguity in the grammar (the table-format contract's own
	 * token table). A record that genuinely needs the literal byte
	 * 0xCB/0xCD as an opcode (not as a cb/cd relative-displacement
	 * token) has no way to spell it as a bare token today - none of
	 * this table's own records need to; flagged here rather than
	 * guessed silently right if that ever changes.
	 */
	if (t[0] == 'c' && (t[1] == 'b' || t[1] == 'd') && (t[2] == '=' || t[2] == '\0')) {
		int operand = t[2] == '=' ? atoi(t + 3) : in->nargs;
		check_operand(in, operand, t);
		e->kind = TOK_REL;
		e->op1 = operand;
		e->size = t[1] == 'b' ? 1 : 4;
	} else if (ishex2(t)) {
		e->kind = TOK_BYTE;
		e->byte = (unsigned char)strtoul(t, NULL, 16);
	} else if (!strcmp(t, "REX.W")) {
		e->kind = TOK_REXW;
	} else if (!strcmp(t, "REX?")) {
		e->kind = TOK_REXOPT;
	} else if (!strcmp(t, "REX8")) {
		/*
		 * A REX prefix ALWAYS present (W=0, same as REX?), but
		 * UNCONDITIONALLY - not just when an ext register is used,
		 * unlike REX?. Real x86-64 quirk this project's own asm6.c
		 * (encregreg()) already lives with: encoding 4-7 in an 8-bit
		 * ModRM operand means AH/CH/DH/BH with NO REX byte present at
		 * all, but SPL/BPL/SIL/DIL once ANY REX byte is present
		 * (even an all-zero one) - so a real 8-bit mov/arith touching
		 * SPL/BPL/SIL/DIL needs REX forced on regardless of whether
		 * an ext (8-15) register is also involved. Found needed
		 * running the implementation (the table-driven toolchain) against a
		 * real .l file using `dil` - REX? alone silently produced
		 * AH/CH/DH/BH-addressing bytes instead, a real, confirmed gap
		 * this token closes.
		 */
		e->kind = TOK_REX8;
	} else if (t[0] == '+' && t[1] == 'r' && sizeletter(t[2]) && (t[3] == '=' || t[3] == '\0')) {
		int operand = t[3] == '=' ? atoi(t + 4) : 1;
		check_operand(in, operand, t);
		e->kind = TOK_PLUSR;
		e->op1 = operand;
		e->size = sizeletter(t[2]);
	} else if (t[0] == '/' && t[1] == 'r' && t[2] == '=') {
		int reg_op, rm_op;
		if (sscanf(t, "/r=%d,%d", &reg_op, &rm_op) != 2)
			fatal("malformed /r token '%s' (expected /r=N,M)", t);
		check_operand(in, reg_op, t);
		check_operand(in, rm_op, t);
		e->kind = TOK_MODRM_REG;
		e->op1 = reg_op;
		e->op2 = rm_op;
	} else if (!strncmp(t, "/rip=", 5)) {
		/*
		 * ModRM byte with a FIXED rm field (mod=00, rm=101 - x86-64's
		 * own RIP-relative addressing form, real Intel encoding, not
		 * this table's invention) and reg field = operand N's encoding
		 * - distinct from /r=N,M (whose rm field is a real register/
		 * memory OPERAND to look up) because there is no second
		 * operand here to look up: the displacement that follows a
		 * RIP-relative ModRM byte is mechanically identical to a
		 * jump/call's own rel32 (six.h's own ALEAPC note, alef-cc/
		 * amd64/asm6.c's encleapc()), so a record using this token
		 * pairs it with an ordinary `cd` token for that part instead
		 * of teaching this token about displacements too.
		 */
		int reg_op = atoi(t + 5);
		check_operand(in, reg_op, t);
		e->kind = TOK_MODRM_RIP;
		e->op1 = reg_op;
	} else if (!strncmp(t, "/f=", 3)) {
		/*
		 * /f=N:W@S - fold operand N's low W bits into the PREVIOUS
		 * literal opcode byte, at bit offset S. See tab_runtime.h's
		 * own TOK_BITFIELD note for why this exists (Z80's own
		 * register/bit-number fields, no ModRM equivalent to reuse).
		 * Unlike +r (fixed at the low 3 bits, one shape only), this
		 * is fully general - Z80's `LD r,r'` needs TWO of these in
		 * one record, at DIFFERENT shifts, folding two DIFFERENT
		 * operands into the same byte.
		 */
		int operand, width, shift;
		if (sscanf(t, "/f=%d:%d@%d", &operand, &width, &shift) != 3)
			fatal("malformed /f token '%s' (expected /f=N:W@S)", t);
		check_operand(in, operand, t);
		if (width < 1 || width > 8)
			fatal("/f token '%s': width must be 1-8 bits", t);
		if (shift < 0 || shift + width > 8)
			fatal("/f token '%s': shift+width must fit in one byte (0-8)", t);
		e->kind = TOK_BITFIELD;
		e->op1 = operand;
		e->op2 = width;
		e->shift = shift;
	} else if (t[0] == '/' && t[1] >= '0' && t[1] <= '7' &&
		   (t[2] == '\0' || t[2] == ':')) {
		int rm_op = t[2] == ':' ? atoi(t + 3) : 1;
		check_operand(in, rm_op, t);
		e->kind = TOK_MODRM_DIGIT;
		e->op1 = t[1] - '0';
		e->op2 = rm_op;
	} else if (t[0] == 'i' && sizeletter(t[1]) && (t[2] == '=' || t[2] == '\0')) {
		int operand = t[2] == '=' ? atoi(t + 3) : in->nargs;
		check_operand(in, operand, t);
		e->kind = TOK_IMM;
		e->op1 = operand;
		e->size = sizeletter(t[1]);
	} else {
		fatal("unknown encoding token '%s'", t);
	}
	in->ntoks++;
}

/* ---- .INSTR: "fields" style encoding tokens ---- */

static void parse_field_token(Instr *in, const char *t)
{
	Format *fmt;
	char field[MAXNAME];
	const char *valstr;
	char *eq;
	FField *ff = NULL;
	FieldVal *fv;
	int i;

	fmt = find_format(in->format);
	if (!fmt)
		fatal("internal error: format '%s' not found", in->format);

	eq = strchr(t, '=');
	if (!eq)
		fatal("malformed field token '%s' (expected field=value)", t);
	if ((size_t)(eq - t) >= sizeof field)
		fatal("field name too long in token '%s'", t);
	memcpy(field, t, (size_t)(eq - t));
	field[eq - t] = '\0';
	valstr = eq + 1;

	for (i = 0; i < fmt->nfields; i++)
		if (!strcmp(fmt->fields[i].name, field))
			ff = &fmt->fields[i];
	if (!ff)
		fatal("field '%s' is not part of format '%s'", field, fmt->name);

	if (in->nfvals >= MAXFFIELDS)
		fatal("instruction '%s' has too many field values (max %d)", in->mnemonic, MAXFFIELDS);
	fv = &in->fvals[in->nfvals];
	copyname(fv->field, sizeof fv->field, field, "field name");

	if (valstr[0] == '%') {
		int operand = atoi(valstr + 1);
		check_operand(in, operand, t);
		fv->is_operand = 1;
		fv->operand = operand;
		fv->literal = 0;
	} else {
		unsigned long v;
		size_t len = strlen(valstr);
		size_t k;
		int is_binary = len > 0;

		for (k = 0; k < len; k++)
			if (valstr[k] != '0' && valstr[k] != '1') {
				is_binary = 0;
				break;
			}
		if (valstr[0] == '0' && (valstr[1] == 'x' || valstr[1] == 'X')) {
			v = strtoul(valstr, NULL, 16);
			if (ff->width < 32 && v >= (1ul << ff->width))
				fatal("field '%s' value 0x%lx does not fit in %d bits", field, v, ff->width);
		} else if (is_binary) {
			if ((int)len != ff->width)
				fatal("field '%s' binary literal '%s' is %d bits, field is %d bits",
				      field, valstr, (int)len, ff->width);
			v = strtoul(valstr, NULL, 2);
		} else {
			v = strtoul(valstr, NULL, 10);
			if (ff->width < 32 && v >= (1ul << ff->width))
				fatal("field '%s' value %lu does not fit in %d bits", field, v, ff->width);
		}
		fv->is_operand = 0;
		fv->literal = (unsigned)v;
		fv->operand = 0;
	}
	in->nfvals++;
}

static void check_fields_complete(Instr *in)
{
	Format *fmt = find_format(in->format);
	int i, j;

	for (i = 0; i < fmt->nfields; i++) {
		int bound = 0;
		for (j = 0; j < in->nfvals; j++)
			if (!strcmp(in->fvals[j].field, fmt->fields[i].name))
				bound = 1;
		if (!bound)
			fatal("instruction '%s': field '%s' of format '%s' is never bound",
			      in->mnemonic, fmt->fields[i].name, fmt->name);
	}
}

/* ---- .INSTR record ---- */

static void d_instr(char **tok, int ntok)
{
	Instr *in;
	int i;
	int format_seen = 0;
	int class_seen = 0, reloc_seen = 0;

	require_header_done(".INSTR");
	if (ntok < 3)
		fatal(".INSTR needs at least a mnemonic and an ARGS field");
	if (ninstrs >= MAXINSTR)
		fatal("too many instruction records (max %d)", MAXINSTR);

	in = &instrs[ninstrs];
	memset(in, 0, sizeof *in);
	copyname(in->mnemonic, sizeof in->mnemonic, tok[1], "mnemonic");
	parse_args(in, tok[2]);
	in->style = style;

	for (i = 3; i < ntok; i++) {
		const char *val;

		if (kvfield(tok[i], "CLASS", &val)) {
			if (class_seen)
				fatal("duplicate CLASS= on instruction '%s'", in->mnemonic);
			in->class_bit = find_or_add_class(val);
			class_seen = 1;
		} else if (kvfield(tok[i], "RELOC", &val)) {
			char name[MAXNAME];
			char *at = strchr(val, '@');

			if (reloc_seen)
				fatal("duplicate RELOC= on instruction '%s'", in->mnemonic);
			if (!at)
				fatal("RELOC= needs '<name>@<operand>' (instruction '%s')", in->mnemonic);
			if ((size_t)(at - val) >= sizeof name)
				fatal("relocation name too long on instruction '%s'", in->mnemonic);
			memcpy(name, val, (size_t)(at - val));
			name[at - val] = '\0';
			if (find_reloc(name) < 0)
				fatal("instruction '%s' references undeclared relocation '%s'",
				      in->mnemonic, name);
			copyname(in->reloc, sizeof in->reloc, name, "relocation name");
			in->reloc_operand = atoi(at + 1);
			check_operand(in, in->reloc_operand, tok[i]);
			reloc_seen = 1;
		} else if (style == STYLE_FIELDS && !format_seen) {
			if (!kvfield(tok[i], "FORMAT", &val))
				fatal("instruction '%s': first ENCODING token in a 'fields'-style "
				      "table must be FORMAT=<name>, got '%s'", in->mnemonic, tok[i]);
			if (!find_format(val))
				fatal("instruction '%s' references undeclared format '%s'",
				      in->mnemonic, val);
			copyname(in->format, sizeof in->format, val, "format name");
			format_seen = 1;
		} else if (style == STYLE_FIELDS) {
			parse_field_token(in, tok[i]);
		} else {
			parse_byte_token(in, tok[i]);
		}
	}

	if (!class_seen)
		in->class_bit = find_or_add_class("base");

	if (style == STYLE_BYTES) {
		if (in->ntoks == 0)
			fatal("instruction '%s' has no ENCODING tokens", in->mnemonic);
	} else {
		if (!format_seen)
			fatal("instruction '%s': missing FORMAT=<name>", in->mnemonic);
		check_fields_complete(in);
	}

	in->order = ninstrs;
	ninstrs++;
}

/* ---- main directive dispatch ---- */

static void d_include(char **tok, int ntok);

static void parse_line(char *line)
{
	char *tok[MAXTOK];
	int ntok;
	char *c;

	for (c = line; *c; c++) {
		if (*c == ';' || *c == '#') {
			*c = '\0';
			break;
		}
	}
	ntok = split_ws(line, tok, MAXTOK);
	if (ntok == 0)
		return;
	if (!strcmp(tok[0], ".INCLUDE")) d_include(tok, ntok);
	else if (!strcmp(tok[0], ".ARCH")) h_arch(tok, ntok);
	else if (!strcmp(tok[0], ".ENDIAN")) h_endian(tok, ntok);
	else if (!strcmp(tok[0], ".WORDSIZE")) h_wordsize(tok, ntok);
	else if (!strcmp(tok[0], ".INSNALIGN")) h_insnalign(tok, ntok);
	else if (!strcmp(tok[0], ".STACKALIGN")) h_stackalign(tok, ntok);
	else if (!strcmp(tok[0], ".REDZONE")) h_redzone(tok, ntok);
	else if (!strcmp(tok[0], ".ELFMACHINE")) h_elfmachine(tok, ntok);
	else if (!strcmp(tok[0], ".ENCSTYLE")) h_encstyle(tok, ntok);
	else if (!strcmp(tok[0], ".REG")) d_reg(tok, ntok);
	else if (!strcmp(tok[0], ".ABI")) d_abi(tok, ntok);
	else if (!strcmp(tok[0], ".RELOC")) d_reloc(tok, ntok);
	else if (!strcmp(tok[0], ".CLASS")) d_class(tok, ntok);
	else if (!strcmp(tok[0], ".CPU")) d_cpu(tok, ntok);
	else if (!strcmp(tok[0], ".RELAX")) d_relax(tok, ntok);
	else if (!strcmp(tok[0], ".FORMAT")) d_format(tok, ntok);
	else if (!strcmp(tok[0], ".INSTR")) d_instr(tok, ntok);
	else fatal("unknown directive '%s'", tok[0]);
}

/* `name` as written in a .INCLUDE of `outer`: relative to outer's directory */
static void include_path(const char *outer, const char *name, char *out, size_t cap)
{
	const char *slash = strrchr(outer, '/');
	size_t dirlen = (name[0] != '/' && slash) ? (size_t)(slash - outer + 1) : 0;

	if (dirlen + strlen(name) + 1 > cap)
		die("%s: .INCLUDE path too long", outer);
	memcpy(out, outer, dirlen);
	strcpy(out + dirlen, name);
}

/* 1 the first time `path` is asked about, 0 once it has been read */
static int first_read(const char *path)
{
	char real[PATH_MAX];
	int i;

	if (!realpath(path, real))
		die("cannot open '%s': %s", path, strerror(errno));
	for (i = 0; i < g_nfiles; i++)
		if (!strcmp(g_files[i], real))
			return 0;
	if (g_nfiles == MAXFILES || strlen(real) >= MAXLINE)
		die("too many .tab files (max %d)", MAXFILES);
	strcpy(g_files[g_nfiles++], real);
	return 1;
}

static void read_file(const char *path)
{
	FILE *f;
	char line[MAXLINE];

	if (!first_read(path))
		return;
	f = fopen(path, "r");
	if (!f)
		die("cannot open '%s': %s", path, strerror(errno));
	g_infile = path;
	g_lineno = 0;
	while (fgets(line, sizeof line, f)) {
		size_t len = strlen(line);

		g_lineno++;
		if (len == sizeof line - 1 && line[len - 1] != '\n')
			fatal("line too long (max %d chars)", MAXLINE - 1);
		while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
			line[--len] = '\0';
		parse_line(line);
	}
	fclose(f);
}

/*
 * .INCLUDE <file> - inheritance between processors of one family, one
 * .tab per processor the way TASM keeps one table per processor
 * (tasm85.tab, tasm80.tab): a processor's table starts by including the
 * one it descends from and stays compatible with (z80.tab includes
 * 8080.tab, z180.tab includes z80.tab, ...), then adds its own
 * registers, classes, .CPU and instructions. The path is relative to the
 * including file. A file is read once however often it is included, and
 * its records keep their place, so the parent's records come first in
 * the "first match wins" order.
 */
static void d_include(char **tok, int ntok)
{
	char path[MAXLINE];
	const char *outer = g_infile;
	int outerline = g_lineno;

	if (ntok != 2)
		fatal(".INCLUDE needs exactly one file name");
	include_path(outer, tok[1], path, sizeof path);
	g_depth++;
	read_file(path);
	g_depth--;
	g_infile = outer;
	g_lineno = outerline;
}

static void parse_file(const char *path)
{
	read_file(path);
	if (!have_arch || !have_endian || !have_wordsize || !have_insnalign ||
	    !have_stackalign || !have_redzone || !have_elfmachine || !have_encstyle)
		die("%s: incomplete header block (missing one of "
		    ".ARCH/.ENDIAN/.WORDSIZE/.INSNALIGN/.STACKALIGN/.REDZONE/.ELFMACHINE/.ENCSTYLE)", path);
	if (ninstrs == 0)
		die("%s: no .INSTR records", path);
	if (ncpus > 0) {
		unsigned all = 0, own = 0;
		int i, j, found = 0;

		for (i = 0; i < ncpus; i++)
			all |= cpus[i].classes;
		/* an instruction no cpu executes could never be assembled */
		for (i = 0; i < ninstrs; i++)
			if (!(instrs[i].class_bit & all))
				die("%s: instruction '%s %s' is in a class no .CPU executes",
				    path, instrs[i].mnemonic, instrs[i].args);
		/*
		 * The table is this processor alone: the .CPU named after
		 * .ARCH says which classes it executes, and the inherited
		 * records of any other class (an ancestor's undocumented
		 * forms the descendant does not run) are left out.
		 */
		for (i = 0; i < ncpus; i++)
			if (!strcmp(cpus[i].name, arch_name)) {
				own = cpus[i].classes;
				cpus[0] = cpus[i];
				found = 1;
			}
		if (!found)
			die("%s: no .CPU %s (the processor .ARCH names)", path, arch_name);
		ncpus = 1;
		cpus[0].isdefault = 1;
		for (i = j = 0; i < ninstrs; i++)
			if (instrs[i].class_bit & own) {
				instrs[j] = instrs[i];
				instrs[j].order = j;
				j++;
			}
		ninstrs = j;
	}
}

/* ---- emission ---- */

static const char *g_prefix;
static char g_prefix_up[MAXNAME];
static const char *g_runtime_inc;

static int instr_cmp(const void *a, const void *b)
{
	const Instr *ia = &instrs[*(const int *)a];
	const Instr *ib = &instrs[*(const int *)b];
	int c = strcmp(ia->mnemonic, ib->mnemonic);

	if (c)
		return c;
	return ia->order - ib->order;
}

static void emit_toks(FILE *out, const Instr *in, int idx)
{
	int i;

	if (in->ntoks == 0)
		return;
	fprintf(out, "static const TabEncTok %s_instr%d_toks[] = {\n", g_prefix, idx);
	for (i = 0; i < in->ntoks; i++) {
		const EncTok *e = &in->toks[i];

		switch (e->kind) {
		case TOK_BYTE:
			fprintf(out, "\t{ TOK_BYTE, { .literal = 0x%02x } },\n", e->byte);
			break;
		case TOK_REXW:
			fprintf(out, "\t{ TOK_REXW, {0} },\n");
			break;
		case TOK_REXOPT:
			fprintf(out, "\t{ TOK_REXOPT, {0} },\n");
			break;
		case TOK_REX8:
			fprintf(out, "\t{ TOK_REX8, {0} },\n");
			break;
		case TOK_PLUSR:
			fprintf(out, "\t{ TOK_PLUSR, { .plusr = { %d, %d } } },\n", e->op1, e->size);
			break;
		case TOK_MODRM_REG:
			fprintf(out, "\t{ TOK_MODRM_REG, { .modrm = { %d, %d } } },\n", e->op1, e->op2);
			break;
		case TOK_MODRM_RIP:
			fprintf(out, "\t{ TOK_MODRM_RIP, { .modrmrip = { %d } } },\n", e->op1);
			break;
		case TOK_MODRM_DIGIT:
			fprintf(out, "\t{ TOK_MODRM_DIGIT, { .modrmdigit = { %d, %d } } },\n", e->op1, e->op2);
			break;
		case TOK_IMM:
			fprintf(out, "\t{ TOK_IMM, { .imm = { %d, %d } } },\n", e->op1, e->size);
			break;
		case TOK_REL:
			fprintf(out, "\t{ TOK_REL, { .rel = { %d, %d } } },\n", e->op1, e->size);
			break;
		case TOK_BITFIELD:
			fprintf(out, "\t{ TOK_BITFIELD, { .bitfield = { %d, %d, %d } } },\n", e->op1, e->op2, e->shift);
			break;
		}
	}
	fprintf(out, "};\n");
}

static void emit_fvals(FILE *out, const Instr *in, int idx)
{
	int i;

	if (in->nfvals == 0)
		return;
	fprintf(out, "static const TabFieldVal %s_instr%d_fvals[] = {\n", g_prefix, idx);
	for (i = 0; i < in->nfvals; i++) {
		const FieldVal *fv = &in->fvals[i];

		fprintf(out, "\t{ \"%s\", %d, 0x%xu, %d },\n",
			fv->field, fv->is_operand, fv->literal, fv->operand);
	}
	fprintf(out, "};\n");
}

static void emit_argv(FILE *out, const Instr *in, int idx)
{
	int i;

	if (in->nargs == 0)
		return;
	fprintf(out, "static const char *const %s_instr%d_argv[] = {", g_prefix, idx);
	for (i = 0; i < in->nargs; i++)
		fprintf(out, " \"%s\",", in->argv[i]);
	fprintf(out, " };\n");
}

/* A table without .CPU still needs one (inert) array element. */
static int has_mnemonic(const char *m)
{
	int i;

	for (i = 0; i < ninstrs; i++)
		if (!strcmp(instrs[i].mnemonic, m))
			return 1;
	return 0;
}

static void emit_relax(FILE *out)
{
	int i, n = 0;

	fprintf(out, "static const TabRelax %s_relax[] = {\n", g_prefix);
	for (i = 0; i < nrelaxes; i++)
		if (has_mnemonic(relaxes[i].longform) && has_mnemonic(relaxes[i].shortform)) {
			fprintf(out, "\t{ \"%s\", \"%s\" },\n", relaxes[i].longform, relaxes[i].shortform);
			n++;
		}
	if (n == 0)
		fprintf(out, "\t{ 0, 0 },\n");
	fprintf(out, "};\n");
	fprintf(out, "enum { %s_NRELAX = %d };\n\n", g_prefix_up, n);
}

static void emit_cpus(FILE *out)
{
	int i;

	fprintf(out, "static const TabCpu %s_cpus[] = {\n", g_prefix);
	for (i = 0; i < ncpus; i++)
		fprintf(out, "\t{ \"%s\", 0x%xu, %d },\n", cpus[i].name, cpus[i].classes,
			cpus[i].isdefault);
	if (ncpus == 0)
		fprintf(out, "\t{ 0, 0, 0 },\n");
	fprintf(out, "};\n");
	fprintf(out, "enum { %s_NCPUS = %d };\n\n", g_prefix_up, ncpus);
}

/*
 * --cpus: only the processor list, for a program that needs to know the
 * family's cpus without the instruction table (the driver).
 */
static void emit_cpus_output(const char *outpath)
{
	FILE *out = fopen(outpath, "w");

	if (!out)
		die("cannot write '%s'", outpath);
	ident_upper(g_prefix, g_prefix_up, sizeof g_prefix_up);
	fprintf(out, "/* Generated by tab2c --cpus - do not edit by hand. */\n");
	fprintf(out, "#ifndef %s_CPUS_H\n#define %s_CPUS_H\n\n", g_prefix_up, g_prefix_up);
	fprintf(out, "#include \"%s\"\n\n", g_runtime_inc);
	emit_cpus(out);
	fprintf(out, "#endif\n");
	if (fclose(out) != 0)
		die("cannot write '%s'", outpath);
}

static void emit_output(const char *outpath)
{
	char tmppath[4096];
	FILE *out;
	int i;
	int *order;

	if (snprintf(tmppath, sizeof tmppath, "%s.tmp", outpath) >= (int)sizeof tmppath)
		die("output path too long");
	out = fopen(tmppath, "w");
	if (!out)
		die("cannot create '%s': %s", tmppath, strerror(errno));

	ident_upper(g_prefix, g_prefix_up, sizeof g_prefix_up);

	fprintf(out, "/* Generated by tab2c from %s - do not edit by hand. */\n", g_infile);
	fprintf(out, "#ifndef ALEF_ISA_%s_TAB_H\n#define ALEF_ISA_%s_TAB_H\n\n", g_prefix_up, g_prefix_up);
	fprintf(out, "#include \"%s\"\n\n", g_runtime_inc);

	fprintf(out, "static const TabArchInfo %s_archinfo = {\n", g_prefix);
	fprintf(out, "\t\"%s\", \"%s\", %d, %d, %d, %d, %d,\n",
		arch_name, arch_endian, arch_wordsize, arch_insnalign, arch_stackalign,
		arch_redzone, arch_elfmachine);
	fprintf(out, "};\n\n");

	fprintf(out, "enum {\n");
	for (i = 0; i < nregs; i++) {
		char up[MAXNAME];
		ident_upper(regs[i].name, up, sizeof up);
		fprintf(out, "\t%s_R_%s = %d,\n", g_prefix_up, up, i);
	}
	fprintf(out, "\t%s_NREGS = %d\n};\n\n", g_prefix_up, nregs);

	fprintf(out, "static const TabReg %s_regs[] = {\n", g_prefix);
	for (i = 0; i < nregs; i++)
		fprintf(out, "\t{ \"%s\", \"%s\", %d, %d, 0x%xu },\n",
			regs[i].name, regs[i].class_, regs[i].enc, regs[i].size, regs[i].flags);
	fprintf(out, "};\n\n");

	fprintf(out, "enum {\n");
	for (i = 0; i < nclasses; i++) {
		char up[MAXNAME];
		ident_upper(classes[i].name, up, sizeof up);
		fprintf(out, "\t%s_CLASS_%s = 0x%xu,\n", g_prefix_up, up, classes[i].bit);
	}
	fprintf(out, "\t%s_NCLASSES = %d\n};\n\n", g_prefix_up, nclasses);

	fprintf(out, "static const TabClass %s_classes[] = {\n", g_prefix);
	for (i = 0; i < nclasses; i++)
		fprintf(out, "\t{ \"%s\", 0x%xu },\n", classes[i].name, classes[i].bit);
	fprintf(out, "};\n\n");

	emit_cpus(out);
	emit_relax(out);

	fprintf(out, "static const TabReloc %s_relocs[] = {\n", g_prefix);
	for (i = 0; i < nrelocs; i++)
		fprintf(out, "\t{ \"%s\", %d, %d },\n", relocs[i].name, relocs[i].size, relocs[i].pcrel);
	fprintf(out, "};\n");
	fprintf(out, "enum { %s_NRELOCS = %d };\n\n", g_prefix_up, nrelocs);

	/*
	 * Always emitted, even when nabis==0 (z80.tab: a pure cross-
	 * assembler table with no calling-convention concept needed at
	 * all - not wired into native.c/target.c, so no `.ABI` list has
	 * a real consumer yet) - same reason/fix as `%s_formats[]` above:
	 * gen_architectures.sh's own TabArchitecture literal references
	 * %s_abilists/%s_NABI unconditionally for every architecture, and
	 * a real empty ISO C array initializer ("= {};") is a GNU/C23
	 * extension this project's own -pedantic build rejects.
	 */
	for (i = 0; i < nabis; i++) {
		int j;
		fprintf(out, "static const int %s_abi_%d_regs[] = {", g_prefix, i);
		for (j = 0; j < abis[i].nregs; j++)
			fprintf(out, " %d,", abis[i].regs[j]);
		fprintf(out, " };\n");
	}
	fprintf(out, "static const TabAbiList %s_abilists[] = {\n", g_prefix);
	if (nabis > 0) {
		for (i = 0; i < nabis; i++)
			fprintf(out, "\t{ \"%s\", %s_abi_%d_regs, %d },\n",
				abis[i].name, g_prefix, i, abis[i].nregs);
	} else {
		fprintf(out, "\t{ NULL, NULL, 0 },\n");
	}
	fprintf(out, "};\n");
	fprintf(out, "enum { %s_NABI = %d };\n\n", g_prefix_up, nabis);

	/*
	 * Always emitted, even when nformats==0 (every bytes-style table,
	 * x86_64.tab included) - gen_architectures.sh's own TabArchitecture
	 * literal (isa/tab_runtime.h) references %s_formats/%s_NFORMATS
	 * unconditionally for every architecture, so the symbol has to
	 * exist regardless of style; a real empty ISO C90/C99 array
	 * initializer ("= {};") is a GNU/C23 extension this project's own
	 * -pedantic build flag (Makefile's ALEFASCFLAGS) would reject, so
	 * an unformatted table gets one inert placeholder entry instead -
	 * %s_NFORMATS stays the true count (0), so alef-as's own fields-
	 * style walk (the table-driven toolchain's implementation) never
	 * iterates into it.
	 */
	for (i = 0; i < nformats; i++) {
		int j;
		fprintf(out, "static const TabFieldDef %s_fmt_%s_fields[] = {\n",
			g_prefix, formats[i].name);
		for (j = 0; j < formats[i].nfields; j++)
			fprintf(out, "\t{ \"%s\", %d },\n",
				formats[i].fields[j].name, formats[i].fields[j].width);
		fprintf(out, "};\n");
	}
	fprintf(out, "static const TabFormat %s_formats[] = {\n", g_prefix);
	if (nformats > 0) {
		for (i = 0; i < nformats; i++)
			fprintf(out, "\t{ \"%s\", %s_fmt_%s_fields, %d, %d },\n",
				formats[i].name, g_prefix, formats[i].name,
				formats[i].nfields, formats[i].bits);
	} else {
		fprintf(out, "\t{ NULL, NULL, 0, 0 },\n");
	}
	fprintf(out, "};\n");
	fprintf(out, "enum { %s_NFORMATS = %d };\n\n", g_prefix_up, nformats);

	for (i = 0; i < ninstrs; i++) {
		emit_argv(out, &instrs[i], i);
		if (instrs[i].style == STYLE_BYTES)
			emit_toks(out, &instrs[i], i);
		else
			emit_fvals(out, &instrs[i], i);
	}

	fprintf(out, "static const TabInstr %s_instrs[] = {\n", g_prefix);
	for (i = 0; i < ninstrs; i++) {
		const Instr *in = &instrs[i];
		char argv_ref[MAXNAME + 16];
		char body_ref[MAXNAME + 16];
		char reloc_lit[MAXNAME + 4];

		snprintf(argv_ref, sizeof argv_ref, in->nargs ? "%s_instr%d_argv" : "NULL", g_prefix, i);
		if (in->style == STYLE_BYTES)
			snprintf(body_ref, sizeof body_ref, in->ntoks ? "%s_instr%d_toks" : "NULL", g_prefix, i);
		else
			snprintf(body_ref, sizeof body_ref, in->nfvals ? "%s_instr%d_fvals" : "NULL", g_prefix, i);
		snprintf(reloc_lit, sizeof reloc_lit, in->reloc[0] ? "\"%s\"" : "NULL", in->reloc);

		fprintf(out, "\t{ \"%s\", \"%s\", %s, %d, %s,\n",
			in->mnemonic, in->args, argv_ref, in->nargs,
			in->style == STYLE_BYTES ? "TAB_ENC_BYTES" : "TAB_ENC_FIELDS");
		if (in->style == STYLE_BYTES)
			fprintf(out, "\t  { .bytes = { %s, %d } },\n", body_ref, in->ntoks);
		else
			fprintf(out, "\t  { .fields = { \"%s\", %s, %d } },\n", in->format, body_ref, in->nfvals);
		fprintf(out, "\t  0x%xu, %s, %d },\n",
			in->class_bit, reloc_lit, in->reloc_operand);
	}
	fprintf(out, "};\n");
	fprintf(out, "enum { %s_NINSTR = %d };\n\n", g_prefix_up, ninstrs);

	order = malloc(sizeof(int) * (size_t)ninstrs);
	if (!order)
		die("out of memory");
	for (i = 0; i < ninstrs; i++)
		order[i] = i;
	qsort(order, (size_t)ninstrs, sizeof(int), instr_cmp);
	fprintf(out, "/* indices into %s_instrs[], sorted by mnemonic (ties broken by file\n", g_prefix);
	fprintf(out, " * order - the \"first match wins\" rule the table-format contract documents) -\n");
	fprintf(out, " * binary-search this for the mnemonic, then linear-scan same-mnemonic\n");
	fprintf(out, " * runs trying each ARGS pattern in order. */\n");
	fprintf(out, "static const int %s_instr_order[] = {", g_prefix);
	for (i = 0; i < ninstrs; i++)
		fprintf(out, " %d,", order[i]);
	fprintf(out, " };\n\n");
	free(order);

	fprintf(out, "#endif /* ALEF_ISA_%s_TAB_H */\n", g_prefix_up);

	if (fclose(out) != 0)
		die("error writing '%s': %s", tmppath, strerror(errno));
	if (rename(tmppath, outpath) != 0)
		die("cannot rename '%s' to '%s': %s", tmppath, outpath, strerror(errno));
}

int main(int argc, char **argv)
{
	const char *input = NULL, *output = NULL, *prefix = NULL;
	int i, cpusonly = 0;

	g_runtime_inc = "tab_runtime.h";
	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-o") && i + 1 < argc)
			output = argv[++i];
		else if (!strcmp(argv[i], "-p") && i + 1 < argc)
			prefix = argv[++i];
		else if (!strcmp(argv[i], "-r") && i + 1 < argc)
			g_runtime_inc = argv[++i];
		else if (!strcmp(argv[i], "--cpus"))
			cpusonly = 1;
		else if (argv[i][0] == '-')
			die("unknown option '%s'", argv[i]);
		else if (!input)
			input = argv[i];
		else
			die("unexpected extra argument '%s'", argv[i]);
	}
	if (!input || !output || !prefix) {
		fprintf(stderr,
			"usage: tab2c <input.tab> -o <output.h> -p <prefix> [-r <runtime-header-path>] [--cpus]\n");
		return 2;
	}
	/* a C identifier: `-p 8080` (8080.tab) prefixes i8080_*, as
	 * gen_architectures expects */
	if (isdigit((unsigned char)prefix[0])) {
		static char ident[MAXNAME];

		snprintf(ident, sizeof ident, "i%s", prefix);
		prefix = ident;
	}
	g_prefix = prefix;

	parse_file(input);
	if (cpusonly)
		emit_cpus_output(output);
	else
		emit_output(output);
	return 0;
}
