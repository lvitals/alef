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
#include "roles.h"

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
	MAXKEYWORD   = 32,
	MAXROLE      = 64,
	MAXFAR       = 16,
};

enum { STYLE_BYTES, STYLE_FIELDS };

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
	char nextfrom[MAXNAME], nextto[MAXNAME];	/* next=<from>:<to>, "": none */
} Reloc;

typedef struct {
	char name[MAXNAME];
	unsigned bit;
} Class;

typedef struct {
	char name[MAXNAME];
	TabFieldDef def;	/* its width and bits; .name unused */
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
	int field;	/* index in the format */
	int is_operand;
	unsigned literal;
	int operand;
} FieldVal;

typedef struct {
	char mnemonic[MAXNAME];
	char args[MAXARGSSTR];
	char argv[MAXARGS][MAXNAME];
	char argname[MAXARGS][MAXNAME];	/* `d` of `d:reg64`; "": not named */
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
	const char *file;	/* where the record is, for check_instr() */
	int lineno;
} Instr;

/* ---- global table state (one .tab file per tab2c invocation) ---- */

static const char *g_infile;
static int g_lineno;
/* every file read so far (realpath): each one is read once, however
 * of its tables include it */
enum { MAXFILES = 32 };
static char g_files[MAXFILES][MAXLINE];
static int g_nfiles;
static unsigned g_class;	/* the open .CLASS block of the file being read, 0: none */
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
static char keywords[MAXKEYWORD][MAXNAME];
static int nkeywords;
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

/* a decimal number, the whole of `s`: "xyz" and "3x" are errors, not 0 and 3 */
static int number(const char *s, const char *what)
{
	char *end;
	long v;

	errno = 0;
	v = strtol(s, &end, 10);
	if (end == s || *end != '\0' || isspace((unsigned char)*s) || errno || v < INT_MIN || v > INT_MAX)
		fatal("%s '%s' is not a number", what, s);
	return (int)v;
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

/* ---- operand roles (.ROLE) ---- */

static TabRole roles[MAXROLE];
static int nroles;
static const char *rolefile[MAXROLE];	/* where each is, for check_roles() */
static int roleline[MAXROLE];

static int role_of(const char *name, IsaRole *r)
{
	return isa_role(roles, nroles, name, r);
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

/* the bit of a declared class; `base`, every record's default, needs no
 * .CLASS */
static unsigned find_class(const char *name)
{
	int i;

	for (i = 0; i < nclasses; i++)
		if (!strcmp(classes[i].name, name))
			return classes[i].bit;
	if (strcmp(name, "base") != 0)
		fatal("class '%s' is not declared with .CLASS", name);
	if (nclasses > 0)
		fatal("the table declares its classes with .CLASS, but not 'base', "
		      "the class of a record without CLASS=");
	copyname(classes[nclasses].name, sizeof classes[nclasses].name, name, "class");
	classes[nclasses].bit = 1;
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
	arch_wordsize = number(tok[1], ".WORDSIZE");
	if (arch_wordsize <= 0)
		fatal(".WORDSIZE must be positive");
	have_wordsize = 1;
}

static void h_insnalign(char **tok, int ntok)
{
	reject_header_after_body(".INSNALIGN");
	if (ntok != 2)
		fatal(".INSNALIGN takes exactly one argument");
	arch_insnalign = number(tok[1], ".INSNALIGN");
	if (arch_insnalign <= 0)
		fatal(".INSNALIGN must be positive");
	have_insnalign = 1;
}

static void h_stackalign(char **tok, int ntok)
{
	reject_header_after_body(".STACKALIGN");
	if (ntok != 2)
		fatal(".STACKALIGN takes exactly one argument");
	arch_stackalign = number(tok[1], ".STACKALIGN");
	if (arch_stackalign <= 0)
		fatal(".STACKALIGN must be positive");
	have_stackalign = 1;
}

static void h_redzone(char **tok, int ntok)
{
	reject_header_after_body(".REDZONE");
	if (ntok != 2)
		fatal(".REDZONE takes exactly one argument");
	arch_redzone = number(tok[1], ".REDZONE");
	if (arch_redzone < 0)
		fatal(".REDZONE must not be negative");
	have_redzone = 1;
}

static void h_elfmachine(char **tok, int ntok)
{
	reject_header_after_body(".ELFMACHINE");
	if (ntok != 2)
		fatal(".ELFMACHINE takes exactly one argument");
	arch_elfmachine = number(tok[1], ".ELFMACHINE");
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
	r->enc = number(tok[3], "register encoding");
	r->size = number(tok[4], "register size");
	if (r->enc < 0 || r->size <= 0)
		fatal("register '%s': the encoding must not be negative, the size must be positive", tok[1]);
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
	if (ntok != 4 && ntok != 5)
		fatal(".RELOC needs a name, size=<bytes>, pcrel=<0|1> and maybe next=<from>:<to>");
	if (find_reloc(tok[1]) >= 0)
		fatal("relocation '%s' declared twice", tok[1]);
	if (nrelocs >= MAXRELOC)
		fatal("too many relocation types (max %d)", MAXRELOC);
	rl = &relocs[nrelocs];
	copyname(rl->name, sizeof rl->name, tok[1], "relocation name");
	for (i = 2; i < ntok; i++) {
		if (kvfield(tok[i], "size", &val)) {
			rl->size = number(val, "size=");
			have_size = 1;
		} else if (kvfield(tok[i], "pcrel", &val)) {
			rl->pcrel = number(val, "pcrel=");
			if (rl->pcrel != 0 && rl->pcrel != 1)
				fatal(".RELOC '%s': pcrel must be 0 or 1", tok[1]);
			have_pcrel = 1;
		} else if (kvfield(tok[i], "next", &val)) {
			char *colon = strchr(val, ':');

			if (!colon || colon == val || !colon[1])
				fatal(".RELOC '%s': next= needs '<from>:<to>'", tok[1]);
			*colon = '\0';
			if (find_reloc(val) < 0 || find_reloc(colon + 1) < 0)
				fatal(".RELOC '%s': '%s' is not declared", tok[1],
				      find_reloc(val) < 0 ? val : colon + 1);
			copyname(rl->nextfrom, MAXNAME, val, "relocation name");
			copyname(rl->nextto, MAXNAME, colon + 1, "relocation name");
		} else {
			fatal(".RELOC: unexpected field '%s'", tok[i]);
		}
	}
	if (!have_size || !have_pcrel)
		fatal(".RELOC '%s' needs both size= and pcrel=", tok[1]);
	nrelocs++;
}

/*
 * .CLASS <name>=<bit> declares a class; .CLASS <name> opens a block: the
 * records after it are of that class, up to the next one or the end of
 * the file.
 */
static void d_class(char **tok, int ntok)
{
	char *eq = NULL, *end;
	char name[MAXNAME];
	unsigned bit;
	int i;

	require_header_done(".CLASS");
	if (ntok != 2)
		fatal(".CLASS needs a single argument: 'name=bit' declares a class, "
		      "'name' gives it to the instructions below");
	if (!(eq = strchr(tok[1], '='))) {
		g_class = find_class(tok[1]);
		return;
	}
	if ((size_t)(eq - tok[1]) >= sizeof name)
		fatal(".CLASS name too long");
	memcpy(name, tok[1], (size_t)(eq - tok[1]));
	name[eq - tok[1]] = '\0';
	bit = (unsigned)strtoul(eq + 1, &end, 0);
	if (end == eq + 1 || *end || bit == 0 || (bit & (bit - 1)) != 0)
		fatal(".CLASS '%s' bit value must be a single nonzero bit", name);
	for (i = 0; i < nclasses; i++)
		if (!strcmp(classes[i].name, name))
			fatal("class '%s' declared twice", name);
		else if (classes[i].bit == bit)
			fatal("class '%s' has the bit of class '%s'", name, classes[i].name);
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

static int is_keyword(const char *name)
{
	int i;

	for (i = 0; i < nkeywords; i++)
		if (!strcmp(keywords[i], name))
			return 1;
	return 0;
}

/*
 * .KEYWORD <word>... - the operands that are neither a role, a register
 * nor a number, only a word the assembly syntax puts there: the
 * condition of `jp nz,nn`, the `i` of `ld a,i`. Declared so that a
 * mistyped role is an error and not one more of them.
 */
static void d_keyword(char **tok, int ntok)
{
	IsaRole role;
	int i;

	require_header_done(".KEYWORD");
	if (ntok < 2)
		fatal(".KEYWORD needs at least one word");
	for (i = 1; i < ntok; i++) {
		if (is_keyword(tok[i]))
			fatal("keyword '%s' declared twice", tok[i]);
		if (role_of(tok[i], &role) != ROLE_FIXED)
			fatal("keyword '%s' is an operand role", tok[i]);
		if (nkeywords >= MAXKEYWORD)
			fatal("too many keywords (max %d)", MAXKEYWORD);
		copyname(keywords[nkeywords++], MAXNAME, tok[i], "keyword");
	}
}

/* ---- .ROLE ---- */

/* what each kind of role may say of itself */
enum { OPT_CLASS = 1, OPT_BITS = 2, OPT_BASE = 4, OPT_INDEX = 8, OPT_LABEL = 16, OPT_UNSIGNED = 32,
	OPT_SIGNED = 64 };

static const struct {
	const char *name;
	int kind;
	int may, must;
} rolekinds[] = {
	{ "reg",    ROLE_REG,    OPT_CLASS | OPT_BITS, 0 },
	{ "mem",    ROLE_MEM,    OPT_BASE | OPT_INDEX | OPT_BITS, OPT_BASE },
	{ "regoff", ROLE_REGOFF, OPT_BASE | OPT_BITS, OPT_BASE | OPT_BITS },
	{ "abs",    ROLE_ABS,    0, 0 },
	{ "port",   ROLE_PORT,   0, 0 },
	{ "imm",    ROLE_IMM,    OPT_BITS | OPT_LABEL | OPT_UNSIGNED | OPT_SIGNED, OPT_BITS },
	{ "count",  ROLE_COUNT,  OPT_BITS, OPT_BITS },
	{ "rel",    ROLE_REL,    OPT_BITS, OPT_BITS },
	{ "sized",  ROLE_SIZED,  OPT_BITS, 0 },
};

static char *savestr(const char *s)
{
	char *p = malloc(strlen(s) + 1);

	if (!p)
		die("out of memory");
	return strcpy(p, s);
}

/* class=R8 or class=R8:0,1,7 - every register of the class, or those of
 * these encodings */
static void role_class(IsaRole *r, const char *name, const char *val)
{
	char *cls, *list, *piece;
	int n = r->cls[0] == NULL ? 0 : 1, enc;

	if (r->cls[1] != NULL)
		fatal(".ROLE '%s': more than two class=", name);
	cls = savestr(val);
	r->mask[n] = ~0u;
	if ((list = strchr(cls, ':')) != NULL) {
		*list++ = '\0';
		r->mask[n] = 0;
		while ((piece = strsep(&list, ",")) != NULL) {
			enc = number(piece, "register encoding");
			if (enc < 0 || enc > 31)
				fatal(".ROLE '%s': register encoding %d (0 to 31)", name, enc);
			r->mask[n] |= 1u << enc;
		}
	}
	r->cls[n] = cls;
}

/*
 * .ROLE <name> <kind> [class=<regclass>[:<enc>,...]] [bits=<n>]
 *       [base=<reg>] [index=<reg>] [label] [unsigned|signed]
 */
static void d_role(char **tok, int ntok)
{
	IsaRole *r, other;
	const char *val;
	int i, opt, seen = 0;
	size_t k;

	require_header_done(".ROLE");
	if (ntok < 3)
		fatal(".ROLE needs a name and a kind");
	if (role_of(tok[1], &other) != ROLE_FIXED)
		fatal("role '%s' declared twice", tok[1]);
	if (is_keyword(tok[1]))
		fatal("role '%s' is a keyword", tok[1]);
	if (nroles >= MAXROLE)
		fatal("too many roles (max %d)", MAXROLE);
	for (k = 0; k < sizeof rolekinds / sizeof rolekinds[0]; k++)
		if (!strcmp(rolekinds[k].name, tok[2]))
			break;
	if (k == sizeof rolekinds / sizeof rolekinds[0])
		fatal(".ROLE '%s': unknown kind '%s'", tok[1], tok[2]);
	r = &roles[nroles].role;
	r->kind = rolekinds[k].kind;
	for (i = 3; i < ntok; i++) {
		if (kvfield(tok[i], "class", &val)) {
			opt = OPT_CLASS;
			role_class(r, tok[1], val);
		} else if (kvfield(tok[i], "bits", &val)) {
			opt = OPT_BITS;
			r->bits = number(val, "bits=");
			if (r->bits < 1 || r->bits > 64)
				fatal(".ROLE '%s': bits=%d (1 to 64)", tok[1], r->bits);
		} else if (kvfield(tok[i], "base", &val)) {
			opt = OPT_BASE;
			r->base = savestr(val);
		} else if (kvfield(tok[i], "index", &val)) {
			opt = OPT_INDEX;
			r->index = savestr(val);
		} else if (!strcmp(tok[i], "label")) {
			opt = OPT_LABEL;
			r->label = 1;
		} else if (!strcmp(tok[i], "unsigned")) {
			opt = OPT_UNSIGNED;
			r->nosign = 1;
		} else if (!strcmp(tok[i], "signed")) {
			opt = OPT_SIGNED;
			r->sign = 1;
		} else {
			fatal(".ROLE '%s': unexpected '%s'", tok[1], tok[i]);
		}
		if (!(rolekinds[k].may & opt))
			fatal(".ROLE '%s': '%s' says nothing of a '%s'", tok[1], tok[i], tok[2]);
		if ((seen & opt) && opt != OPT_CLASS)
			fatal(".ROLE '%s': '%s' a second time", tok[1], tok[i]);
		seen |= opt;
	}
	if ((seen & rolekinds[k].must) != rolekinds[k].must)
		fatal(".ROLE '%s': a '%s' needs %s", tok[1], tok[2],
		      rolekinds[k].must & ~seen & OPT_BASE ? "base=<register>" : "bits=<n>");
	if (r->kind == ROLE_REG && r->bits != 0 && r->cls[0] == NULL)
		fatal(".ROLE '%s': bits= needs class=", tok[1]);
	if (r->nosign && r->sign)
		fatal(".ROLE '%s': both signed and unsigned", tok[1]);
	if (r->kind == ROLE_PORT)
		r->bits = 8;
	roles[nroles].name = savestr(tok[1]);
	rolefile[nroles] = g_infile;
	roleline[nroles] = g_lineno;
	nroles++;
}

/* ---- .FAR ---- */

static struct { char name[4][MAXNAME]; const char *file; int lineno; } fars[MAXFAR];
static int nfars;

/* .FAR <branch> <opposite> <jump> [<register>] */
static void d_far(char **tok, int ntok)
{
	int i;

	require_header_done(".FAR");
	if (ntok != 4 && ntok != 5)
		fatal(".FAR needs a branch, its opposite, a jump and maybe the jump's register");
	if (nfars >= MAXFAR)
		fatal("too many .FAR (max %d)", MAXFAR);
	for (i = 0; i < nfars; i++)
		if (!strcmp(fars[i].name[0], tok[1]))
			fatal(".FAR of '%s' declared twice", tok[1]);
	if (ntok == 5 && find_reg(tok[4]) < 0)
		fatal(".FAR: '%s' is no register", tok[4]);
	for (i = 1; i < ntok; i++)
		copyname(fars[nfars].name[i - 1], MAXNAME, tok[i], i == 4 ? "register" : "mnemonic");
	fars[nfars].file = g_infile;
	fars[nfars].lineno = g_lineno;
	nfars++;
}

/* ---- .FORMAT ---- */

/* one field: `rd:5`, or `imm[12|10:5]`, which bits of the value of that
 * name it holds, from its top down */
static void format_field(const Format *f, FField *ff, const char *spec)
{
	TabFieldDef *d = &ff->def;
	const char *p = spec + strcspn(spec, ":[");
	char name[MAXNAME];
	int hi, lo, n;

	if (!*p)
		fatal(".FORMAT '%s': field spec '%s' missing ':<width>' or '[<bits>]'", f->name, spec);
	if (p == spec || (size_t)(p - spec) >= sizeof name)
		fatal(".FORMAT '%s': field '%s' has no name, or too long a one", f->name, spec);
	memcpy(name, spec, (size_t)(p - spec));
	name[p - spec] = '\0';
	copyname(ff->name, sizeof ff->name, name, "field name");
	d->nparts = 0;
	d->width = 0;
	if (*p == ':') {
		d->width = number(p + 1, "field width");
		if (d->width <= 0 || d->width > 32)
			fatal(".FORMAT '%s': field '%s' is %d bits wide", f->name, name, d->width);
		d->part[0].hi = (unsigned char)(d->width - 1);
		d->part[0].lo = 0;
		d->nparts = 1;
		return;
	}
	do {
		p++;
		if (sscanf(p, "%d%n", &hi, &n) != 1)
			fatal(".FORMAT '%s': malformed field '%s'", f->name, spec);
		p += n;
		lo = hi;
		if (*p == ':') {
			if (sscanf(p + 1, "%d%n", &lo, &n) != 1)
				fatal(".FORMAT '%s': malformed field '%s'", f->name, spec);
			p += n + 1;
		}
		if (lo < 0 || hi < lo || hi > 31)
			fatal(".FORMAT '%s': bits %d:%d in field '%s'", f->name, hi, lo, spec);
		if (d->nparts >= TAB_MAXPARTS)
			fatal(".FORMAT '%s': field '%s' has too many pieces (max %d)", f->name, spec, TAB_MAXPARTS);
		d->part[d->nparts].hi = (unsigned char)hi;
		d->part[d->nparts].lo = (unsigned char)lo;
		d->nparts++;
		d->width += hi - lo + 1;
	} while (*p == '|');
	if (strcmp(p, "]") != 0)
		fatal(".FORMAT '%s': malformed field '%s'", f->name, spec);
}

/* the bits of the value called name that the fields of f hold; a bit in
 * two places is an error */
static unsigned long field_mask(const Format *f, const char *name)
{
	unsigned long mask = 0, m;
	int i, k;

	for (i = 0; i < f->nfields; i++) {
		if (strcmp(f->fields[i].name, name) != 0)
			continue;
		for (k = 0; k < f->fields[i].def.nparts; k++) {
			m = (2ul << f->fields[i].def.part[k].hi) - (1ul << f->fields[i].def.part[k].lo);
			if (mask & m)
				fatal(".FORMAT '%s': a bit of '%s' is in two places", f->name, name);
			mask |= m;
		}
	}
	return mask;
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
	f->bits = number(val, "bits=");
	if (!kvfield(tok[3], "layout", &val))
		fatal(".FORMAT '%s': expected layout=<field>... as third argument", tok[1]);
	f->nfields = 0;

	/* tok[3] is "layout=<first field spec>"; tok[4..] are the rest, bare */
	for (i = 3; i < ntok; i++) {
		const char *spec = (i == 3) ? val : tok[i];

		if (f->nfields >= MAXFFIELDS)
			fatal(".FORMAT '%s' has too many fields (max %d)", tok[1], MAXFFIELDS);
		format_field(f, &f->fields[f->nfields++], spec);
	}
	sum = 0;
	for (i = 0; i < f->nfields; i++)
		sum += f->fields[i].def.width;
	if (sum != f->bits)
		fatal(".FORMAT '%s': field widths sum to %d bits, declared bits=%d",
		      tok[1], sum, f->bits);
	if (f->bits != 32)
		fatal(".FORMAT '%s': only 32-bit instructions are supported", tok[1]);
	for (i = 0; i < f->nfields; i++)
		(void)field_mask(f, f->fields[i].name);
	nformats++;
}

/* ---- .INSTR: pieces of an encoding ---- */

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

/* ---- .INSTR: "fields" style encoding tokens ---- */

static void set_reloc(Instr *in, const char *name, int operand);
static int named(const Instr *in, const char *name, size_t len);

/* give field i of the format an operand (from 1), or the bits it holds of a
 * constant (operand 0) */
static void bind_field(Instr *in, const Format *fmt, int i, int operand, unsigned long v)
{
	FieldVal *fv;
	int k;

	for (k = 0; k < in->nfvals; k++)
		if (in->fvals[k].field == i)
			fatal("instruction '%s %s': field '%s' is given twice",
			      in->mnemonic, in->args, fmt->fields[i].name);
	fv = &in->fvals[in->nfvals++];
	fv->field = i;
	fv->is_operand = operand != 0;
	fv->operand = operand;
	fv->literal = operand ? 0 : isa_field_bits(&fmt->fields[i].def, (long)v);
}

/* `funct3=000`, a constant, or `imm@R_RISCV_HI20`, the relocation of an
 * operand that is an outside symbol */
static void parse_field_token(Instr *in, const char *t)
{
	Format *fmt = find_format(in->format);
	char field[MAXNAME], *end;
	const char *at, *valstr;
	unsigned long v, mask;
	size_t len;
	int i, width;

	if (strchr(t, '=') == NULL && (at = strchr(t, '@')) != NULL) {
		if ((i = named(in, t, (size_t)(at - t))) == 0)
			fatal("'%s': no operand is called '%.*s'", t, (int)(at - t), t);
		set_reloc(in, at + 1, i);
		return;
	}
	if ((valstr = strchr(t, '=')) == NULL)
		fatal("malformed field token '%s' (expected field=value)", t);
	len = (size_t)(valstr - t);
	if (len >= sizeof field)
		fatal("field name too long in token '%s'", t);
	memcpy(field, t, len);
	field[len] = '\0';
	valstr++;
	if ((mask = field_mask(fmt, field)) == 0)
		fatal("field '%s' is not part of format '%s'", field, fmt->name);
	for (width = 0; mask >> width; width++)
		;
	len = strlen(valstr);
	if (len > 0 && strspn(valstr, "01") == len) {
		if ((int)len != width)
			fatal("field '%s' binary literal '%s' is %d bits, field is %d bits",
			      field, valstr, (int)len, width);
		v = strtoul(valstr, NULL, 2);
	} else if (valstr[0] == '0' && (valstr[1] == 'x' || valstr[1] == 'X')) {
		v = strtoul(valstr, &end, 16);
		if (end == valstr + 2 || *end)
			fatal("field '%s' value '%s' is not a number", field, valstr);
	} else {
		v = (unsigned long)number(valstr, "field value");
	}
	if (v & ~mask)
		fatal("field '%s' value 0x%lx does not fit in %d bits", field, v, width);
	for (i = 0; i < fmt->nfields; i++)
		if (!strcmp(fmt->fields[i].name, field))
			bind_field(in, fmt, i, 0, v);
}

static void check_fields_complete(Instr *in)
{
	Format *fmt = find_format(in->format);
	int i, j;

	for (i = 0; i < fmt->nfields; i++) {
		int bound = 0;
		for (j = 0; j < in->nfvals; j++)
			if (in->fvals[j].field == i)
				bound = 1;
		if (!bound)
			fatal("instruction '%s': field '%s' of format '%s' is never bound",
			      in->mnemonic, fmt->fields[i].name, fmt->name);
	}
}

/* ---- .INSTR: `mnemonic operands = encoding` ---- */

/* `d:reg64`, `(hl)`, `nz`: a name for the encoding to use, if any, and
 * the operand itself */
static void add_operand(Instr *in, char *arg)
{
	char *role = arg, *colon = strchr(arg, ':'), *p;
	int i;

	if (in->nargs >= MAXARGS)
		fatal("instruction '%s' has too many operands (max %d)", in->mnemonic, MAXARGS);
	in->argname[in->nargs][0] = '\0';
	if (colon) {
		*colon = '\0';
		role = colon + 1;
		for (p = arg; *p; p++)
			if (!islower((unsigned char)*p))
				break;
		if (p == arg || *p)
			fatal("operand name '%s' must be lower-case letters", arg);
		for (i = 0; i < in->nargs; i++)
			if (!strcmp(in->argname[i], arg))
				fatal("two operands are called '%s'", arg);
		copyname(in->argname[in->nargs], MAXNAME, arg, "operand name");
	} else if (style == STYLE_FIELDS) {
		/* `rd` fills the field rd */
		copyname(in->argname[in->nargs], MAXNAME, arg, "operand name");
	}
	if (!*role)
		fatal("instruction '%s': an operand is empty", in->mnemonic);
	copyname(in->argv[in->nargs], MAXNAME, role, "operand");
	if (strlen(in->args) + strlen(role) + 2 > sizeof in->args)
		fatal("instruction '%s': operands too long", in->mnemonic);
	if (in->nargs > 0)
		strcat(in->args, ",");
	strcat(in->args, role);
	in->nargs++;
}

/* the 1-based operand called name[0..len-1], 0: none. One the record
 * spells out (`ah`) is called what it is. */
static int named(const Instr *in, const char *name, size_t len)
{
	int i;

	if (len == 0)
		return 0;
	for (i = 0; i < in->nargs; i++)
		if (strlen(in->argname[i]) == len && !strncmp(in->argname[i], name, len))
			return i + 1;
	for (i = 0; i < in->nargs; i++)
		if (!in->argname[i][0] && strlen(in->argv[i]) == len && !strncmp(in->argv[i], name, len))
			return i + 1;
	return 0;
}

static EncTok *new_tok(Instr *in, int kind)
{
	EncTok *e;

	if (in->ntoks >= MAXENCTOK)
		fatal("instruction '%s' has too many encoding tokens (max %d)", in->mnemonic, MAXENCTOK);
	e = &in->toks[in->ntoks++];
	memset(e, 0, sizeof *e);
	e->kind = kind;
	return e;
}

/* `@R_X86_64_PC32` after an operand: the relocation of an outside symbol */
static void set_reloc(Instr *in, const char *name, int operand)
{
	if (in->reloc[0])
		fatal("instruction '%s' has two relocations", in->mnemonic);
	if (find_reloc(name) < 0)
		fatal("instruction '%s' references undeclared relocation '%s'", in->mnemonic, name);
	copyname(in->reloc, sizeof in->reloc, name, "relocation name");
	in->reloc_operand = operand;
}

/* `01dddsss`: a byte bit by bit; a letter is the operand of that name,
 * its low bits filling the run of that letter */
static int ispattern(const char *t)
{
	size_t i;

	if (strlen(t) != 8)
		return 0;
	for (i = 0; i < 8; i++)
		if (t[i] != '0' && t[i] != '1' && !islower((unsigned char)t[i]))
			return 0;
	return 1;
}

static void parse_pattern(Instr *in, const char *t)
{
	EncTok *e = new_tok(in, TOK_BYTE);
	int i, j, operand;

	for (i = 0; i < 8; i++)
		if (t[i] == '1')
			e->byte |= (unsigned char)(0x80 >> i);
	for (i = 0; i < 8; i = j) {
		for (j = i + 1; j < 8 && t[j] == t[i]; j++)
			;
		if (!islower((unsigned char)t[i]))
			continue;
		if (strchr(t + j, t[i]))
			fatal("byte '%s': the bits of '%c' are not together", t, t[i]);
		if (!(operand = named(in, t + i, 1)))
			fatal("byte '%s': no operand is called '%c'", t, t[i]);
		e = new_tok(in, TOK_BITFIELD);
		e->op1 = operand;
		e->op2 = j - i;
		e->shift = 8 - j;
	}
}

/* `modrm(d,m)`: the ModRM byte - and SIB, displacement - with the first
 * operand, or a digit 0-7 (Intel's /0-/7), in reg and the second in rm. A
 * second operand that is an address or a target (ripmem, rel32) is
 * RIP-relative: its 4-byte displacement follows. */
static void parse_modrm(Instr *in, char *t)
{
	char *reg = t + strlen("modrm("), *comma = strchr(reg, ','), *close = strchr(reg, ')');
	char *reloc = NULL;
	int digit = -1, r = 0, m;
	IsaRole role;
	EncTok *e;

	if (!comma || !close || close < comma || (close[1] && close[1] != '@'))
		fatal("malformed '%s' (expected modrm(<operand or 0-7>,<operand>))", t);
	if (close[1])
		reloc = close + 2;
	if (comma == reg + 1 && *reg >= '0' && *reg <= '7')
		digit = *reg - '0';
	else if (!(r = named(in, reg, (size_t)(comma - reg))))
		fatal("'%s': no operand is called '%.*s'", t, (int)(comma - reg), reg);
	if (!(m = named(in, comma + 1, (size_t)(close - comma - 1))))
		fatal("'%s': no operand is called '%.*s'", t, (int)(close - comma - 1), comma + 1);
	role_of(in->argv[m - 1], &role);
	if (role.kind == ROLE_ABS || role.kind == ROLE_REL) {
		e = new_tok(in, TOK_MODRM_RIP);
		e->op1 = r;	/* 0: the digit */
		e->op2 = digit >= 0 ? digit : 0;
		e = new_tok(in, TOK_REL);
		e->op1 = m;
		e->size = 4;
		if (reloc)
			set_reloc(in, reloc, m);
		return;
	}
	if (reloc)
		fatal("'%s': only a RIP-relative operand has a relocation", t);
	e = new_tok(in, digit >= 0 ? TOK_MODRM_DIGIT : TOK_MODRM_REG);
	e->op1 = digit >= 0 ? digit : r;
	e->op2 = m;
}

/* `n`: the operand's own bytes, as many as its role says - imm8 one, a
 * displacement one or a word, an address a word - or, `n.w`, as written:
 * b 1, w 2, d 4, q 8 */
static void parse_value(Instr *in, char *t)
{
	char *at = strchr(t, '@'), *dot;
	int operand, size = 0;
	IsaRole role;
	EncTok *e;

	if (at)
		*at++ = '\0';
	if ((dot = strchr(t, '.')) != NULL) {
		*dot++ = '\0';
		if (strlen(dot) != 1 || !(size = sizeletter(*dot)))
			fatal("'%s.%s': the size must be b, w, d or q", t, dot);
	}
	if (!(operand = named(in, t, strlen(t))))
		fatal("'%s' is no byte (two upper-case digits, or eight bits), modrm(), "
		      "prefix or operand of '%s %s'", t, in->mnemonic, in->args);
	switch (role_of(in->argv[operand - 1], &role)) {
	case ROLE_REG:
	case ROLE_SIZED:
	case ROLE_FIXED:
		fatal("instruction '%s %s': '%s' is not a number: it goes in the bits of "
		      "a byte or in modrm()", in->mnemonic, in->args, t);
	}
	if (role.bits % 8 != 0)
		fatal("instruction '%s %s': '%s' is not a whole number of bytes",
		      in->mnemonic, in->args, in->argv[operand - 1]);
	if (role.kind == ROLE_REL) {
		if (size != 0 || (role.bits != 8 && role.bits != 32))
			fatal("instruction '%s %s': a target is rel8 or rel32",
			      in->mnemonic, in->args);
	}
	if (size == 0)
		size = role.bits != 0 ? role.bits / 8 : arch_wordsize;
	e = new_tok(in, role.kind == ROLE_REL ? TOK_REL : TOK_IMM);
	e->op1 = operand;
	e->size = size;
	if (at)
		set_reloc(in, at, operand);
}

static void parse_encoding(Instr *in, char *t)
{
	EncTok *e;
	int operand;

	if (ishex2(t) && !islower((unsigned char)t[0]) && !islower((unsigned char)t[1])) {
		new_tok(in, TOK_BYTE)->byte = (unsigned char)strtoul(t, NULL, 16);
	} else if (strlen(t) > 3 && t[2] == '+' && isxdigit((unsigned char)t[0]) && isxdigit((unsigned char)t[1])) {
		/* `50+r`: the register's low 3 bits added to the opcode, its
		 * fourth in REX.B */
		IsaRole role;
		int i;

		if (!(operand = named(in, t + 3, strlen(t + 3))))
			fatal("'%s': no operand is called '%s'", t, t + 3);
		if (role_of(in->argv[operand - 1], &role) != ROLE_REG)
			fatal("'%s': '%s' is not a register", t, t + 3);
		new_tok(in, TOK_BYTE)->byte = (unsigned char)strtoul(t, NULL, 16);
		e = new_tok(in, TOK_PLUSR);
		e->op1 = operand;
		for (i = 0; i < nregs && e->size == 0; i++) {
			TabReg r = { regs[i].name, regs[i].class_, regs[i].enc, regs[i].size, 0 };

			if (isa_role_reg(&role, &r, 0))
				e->size = regs[i].size;
		}
	} else if (ispattern(t)) {
		parse_pattern(in, t);
	} else if (!strcmp(t, "REX.W")) {
		new_tok(in, TOK_REXW);
	} else if (!strcmp(t, "REX?")) {
		new_tok(in, TOK_REXOPT);
	} else if (!strcmp(t, "REX8")) {
		new_tok(in, TOK_REX8);
	} else if (!strncmp(t, "modrm(", 6)) {
		parse_modrm(in, t);
	} else {
		parse_value(in, t);
	}
}

/* fields style: each operand fills the fields of its name - `imm`, both
 * imm[11:5] and imm[4:0] - and they hold every bit its role has: all of a
 * register's number, all of a number, a target's but for the low ones that
 * are always 0 */
static void bind_operands(Instr *in)
{
	Format *fmt = find_format(in->format);
	const char *name;
	unsigned long mask, all;
	IsaRole role;
	int i, j, low;

	for (i = 0; i < in->nargs; i++) {
		name = in->argname[i];
		if ((mask = field_mask(fmt, name)) == 0)
			fatal("instruction '%s %s': format '%s' has no field '%s'",
			      in->mnemonic, in->args, in->format, name);
		for (j = 0; j < fmt->nfields; j++)
			if (!strcmp(fmt->fields[j].name, name))
				bind_field(in, fmt, j, i + 1, 0);
		switch (role_of(in->argv[i], &role)) {
		case ROLE_IMM:
		case ROLE_COUNT:
		case ROLE_REL:
			for (low = 0; role.kind == ROLE_REL && low < 31 && !(mask >> low & 1); low++)
				;
			all = role.bits < 1 || role.bits > 32 ? 0 : (2ul << (role.bits - 1)) - (1ul << low);
			if (mask != all)
				fatal("instruction '%s %s': the fields '%s' of format '%s' do not "
				      "hold the %d bits of '%s'", in->mnemonic, in->args, name,
				      in->format, role.bits, in->argv[i]);
			break;
		case ROLE_REG:
			break;		/* check_instr(): the registers may come later */
		default:
			fatal("instruction '%s %s': '%s' does not go in a field",
			      in->mnemonic, in->args, in->argv[i]);
		}
	}
}

/*
 * .INSTR <mnemonic> [<operand>, ...] = <encoding> [CLASS=<name>]
 *
 *	.INSTR ld  d:r8, n:imm8     = 00ddd110 n
 *	.INSTR mov d:reg64, m:mem   = REX.W 8B modrm(d,m)
 *	.INSTR add rd, rs1, rs2     = R opcode=0110011 funct3=000 funct7=0000000
 */
static void d_instr(char **tok, int ntok)
{
	Instr *in;
	const char *val;
	char list[MAXARGSSTR] = "", *p, *piece;
	int i, eq, class_seen = 0;

	require_header_done(".INSTR");
	for (eq = 1; eq < ntok && strcmp(tok[eq], "=") != 0; eq++)
		;
	if (eq == ntok)
		fatal(".INSTR without ' = ' between the operands and the encoding");
	if (eq < 2)
		fatal(".INSTR needs a mnemonic before '='");
	if (ninstrs >= MAXINSTR)
		fatal("too many instruction records (max %d)", MAXINSTR);
	in = &instrs[ninstrs];
	memset(in, 0, sizeof *in);
	copyname(in->mnemonic, sizeof in->mnemonic, tok[1], "mnemonic");
	in->style = style;
	for (i = 2; i < eq; i++) {
		if (strlen(list) + strlen(tok[i]) >= sizeof list)
			fatal("instruction '%s': operands too long", in->mnemonic);
		if (i > 2 && list[strlen(list) - 1] != ',' && tok[i][0] != ',')
			fatal("instruction '%s': a comma is missing before '%s'", in->mnemonic, tok[i]);
		strcat(list, tok[i]);
	}
	if (list[0])
		for (p = list; (piece = strsep(&p, ",")) != NULL; )
			add_operand(in, piece);

	for (i = eq + 1; i < ntok; i++) {
		if (kvfield(tok[i], "CLASS", &val)) {
			if (class_seen)
				fatal("duplicate CLASS= on instruction '%s'", in->mnemonic);
			in->class_bit = find_class(val);
			class_seen = 1;
		} else if (style == STYLE_BYTES) {
			parse_encoding(in, tok[i]);
		} else if (!in->format[0]) {
			if (!find_format(tok[i]))
				fatal("instruction '%s': '%s' is no .FORMAT", in->mnemonic, tok[i]);
			copyname(in->format, sizeof in->format, tok[i], "format name");
		} else {
			parse_field_token(in, tok[i]);
		}
	}
	if (style == STYLE_FIELDS && in->reloc[0]) {
		IsaRole role;

		role_of(in->argv[in->reloc_operand - 1], &role);
		if (role.kind != ROLE_REL && !(role.kind == ROLE_IMM && role.label))
			fatal("instruction '%s %s': '%s' is never a symbol: it has no relocation",
			      in->mnemonic, in->args, in->argv[in->reloc_operand - 1]);
	}
	if (!class_seen)
		in->class_bit = g_class ? g_class : find_class("base");
	if (style == STYLE_BYTES ? in->ntoks == 0 : !in->format[0])
		fatal("instruction '%s' has no encoding after '='", in->mnemonic);
	if (style == STYLE_FIELDS) {
		bind_operands(in);
		check_fields_complete(in);
	}
	in->order = ninstrs;
	in->file = g_infile;
	in->lineno = g_lineno;
	ninstrs++;
}

/*
 * What a record means, checked once every table is read (a register may
 * be declared after the record whose role takes it).
 */

static TabReg tabregs[MAXREGS];	/* regs[], as isa/roles.c reads them */

/* an operand must be a role, or what alef-as matches literally: a
 * register, `(register)`, a number, a .KEYWORD */
static void check_role(const Instr *in, const char *arg, IsaRole *role)
{
	char inner[MAXNAME], *end;
	size_t len = strlen(arg);
	int i;

	if (role_of(arg, role) == ROLE_FIXED) {
		if (find_reg(arg) >= 0 || is_keyword(arg))
			return;
		if (isdigit((unsigned char)arg[0])) {
			(void)strtol(arg, &end, 0);
			if (*end == '\0')
				return;
		}
		if (len > 2 && arg[0] == '(' && arg[len - 1] == ')') {
			memcpy(inner, arg + 1, len - 2);
			inner[len - 2] = '\0';
			if (find_reg(inner) >= 0)
				return;
		}
		fatal("instruction '%s %s': '%s' is no operand role, register, "
		      "number or .KEYWORD", in->mnemonic, in->args, arg);
	}
	if (role->kind == ROLE_REG) {
		for (i = 0; i < nregs; i++)
			if (isa_role_reg(role, tabregs, i))
				return;
		fatal("instruction '%s %s': no register of the table is a '%s'",
		      in->mnemonic, in->args, arg);
	}
	if (role->kind == ROLE_SIZED && role->bits % 8 != 0)
		fatal("instruction '%s %s': '%s' is not a whole number of bytes",
		      in->mnemonic, in->args, arg);
}

/* the bits of a byte hold every encoding of the registers its operand takes, or
 * a number of its own width (`bit imm3,r8`): alef-as keeps the low bits */
static void check_bitfield(const Instr *in, const EncTok *e, const IsaRole *role)
{
	const char *arg = in->argv[e->op1 - 1];
	int i;

	if ((role->kind == ROLE_IMM || role->kind == ROLE_COUNT) && role->bits != e->op2)
		fatal("instruction '%s %s': a %d-bit field for '%s'",
		      in->mnemonic, in->args, e->op2, arg);
	for (i = 0; i < nregs; i++)
		if ((role->kind == ROLE_REG ? isa_role_reg(role, tabregs, i) : !strcmp(regs[i].name, arg)) &&
		    regs[i].enc >= 1 << e->op2)
			fatal("instruction '%s %s': a %d-bit field cannot hold '%s' "
			      "(%s is %d)", in->mnemonic, in->args, e->op2, arg,
			      regs[i].name, regs[i].enc);
}

static void check_instr(const Instr *in)
{
	IsaRole role[MAXARGS];
	int used[MAXARGS] = { 0 };
	unsigned taken = 0, field;	/* the bits of the last literal byte in use */
	int i, havebyte = 0;

	for (i = 0; i < in->nargs; i++)
		check_role(in, in->argv[i], &role[i]);

	for (i = 0; i < in->ntoks; i++) {
		const EncTok *e = &in->toks[i];

		switch (e->kind) {
		case TOK_BYTE:
			taken = e->byte;
			havebyte = 1;
			break;
		case TOK_PLUSR:
		case TOK_BITFIELD:
			used[e->op1 - 1] = 1;
			field = e->kind == TOK_PLUSR ? 7u : ((1u << e->op2) - 1) << e->shift;
			if (!havebyte)
				fatal("instruction '%s %s': no opcode byte before the "
				      "field of operand %d", in->mnemonic, in->args, e->op1);
			if (taken & field)
				fatal("instruction '%s %s': the field of operand %d covers "
				      "bits already set (0x%02X)", in->mnemonic, in->args,
				      e->op1, taken & field);
			taken |= field;
			if (e->kind == TOK_BITFIELD)
				check_bitfield(in, e, &role[e->op1 - 1]);
			break;
		case TOK_MODRM_REG:
			used[e->op1 - 1] = used[e->op2 - 1] = 1;
			break;
		case TOK_MODRM_DIGIT:
			used[e->op2 - 1] = 1;
			break;
		case TOK_MODRM_RIP:
			if (e->op1 != 0)
				used[e->op1 - 1] = 1;
			break;
		case TOK_REL:
		case TOK_IMM:
			used[e->op1 - 1] = 1;
			break;
		}
	}
	for (i = 0; i < in->nfvals; i++) {
		const FieldVal *fv = &in->fvals[i];
		int k, width;

		if (!fv->is_operand)
			continue;
		used[fv->operand - 1] = 1;
		if (role[fv->operand - 1].kind != ROLE_REG)
			continue;
		width = find_format(in->format)->fields[fv->field].def.width;
		for (k = 0; k < nregs; k++)
			if (isa_role_reg(&role[fv->operand - 1], tabregs, k) && regs[k].enc >> width)
				fatal("instruction '%s %s': a %d-bit field cannot hold '%s' (%s is %d)",
				      in->mnemonic, in->args, width, in->argv[fv->operand - 1],
				      regs[k].name, regs[k].enc);
	}

	/* an operand the programmer writes reaches the encoding; one the
	 * record spells out (`a`, `nz`) or (base+index) says it all */
	for (i = 0; i < in->nargs; i++)
		if (!used[i] && role[i].kind != ROLE_FIXED && !role[i].index)
			fatal("instruction '%s %s': operand %d ('%s') is never encoded",
			      in->mnemonic, in->args, i + 1, in->argv[i]);
}

/* the registers a role names, which may be declared after it */
static void check_roles(void)
{
	int i, j, k;

	for (i = 0; i < nroles; i++) {
		const IsaRole *r = &roles[i].role;

		g_infile = rolefile[i];
		g_lineno = roleline[i];
		if (find_reg(roles[i].name) >= 0)
			fatal("role '%s' is a register", roles[i].name);
		for (k = 0; k < 2 && r->cls[k]; k++) {
			for (j = 0; j < nregs; j++)
				if (!strcmp(regs[j].class_, r->cls[k]))
					break;
			if (j == nregs)
				fatal(".ROLE '%s': no register is of class '%s'", roles[i].name, r->cls[k]);
		}
		if ((r->base && find_reg(r->base) < 0) || (r->index && find_reg(r->index) < 0))
			fatal(".ROLE '%s': '%s' is no register", roles[i].name,
			      r->base && find_reg(r->base) < 0 ? r->base : r->index);
	}
}

static int has_mnemonic(const char *m);

static void check_fars(void)
{
	int i, k;

	for (i = 0; i < nfars; i++)
		for (k = 0; k < 3; k++)
			if (!has_mnemonic(fars[i].name[k])) {
				g_infile = fars[i].file;
				g_lineno = fars[i].lineno;
				fatal(".FAR: '%s' is no instruction of the table", fars[i].name[k]);
			}
}

static void check_instrs(void)
{
	int i;

	check_roles();

	for (i = 0; i < nregs; i++) {
		tabregs[i].name = regs[i].name;
		tabregs[i].regclass = regs[i].class_;
		tabregs[i].enc = regs[i].enc;
		tabregs[i].size = regs[i].size;
	}
	for (i = 0; i < ninstrs; i++) {
		g_infile = instrs[i].file;
		g_lineno = instrs[i].lineno;
		check_instr(&instrs[i]);
	}
}

/* the first match wins: a second record of the same form is never used */
static void check_duplicates(void)
{
	int i, j;

	for (i = 1; i < ninstrs; i++)
		for (j = 0; j < i; j++)
			if (!strcmp(instrs[i].mnemonic, instrs[j].mnemonic) &&
			    !strcmp(instrs[i].args, instrs[j].args)) {
				g_infile = instrs[i].file;
				g_lineno = instrs[i].lineno;
				fatal("instruction '%s %s' is already at %s:%d, which "
				      "always wins", instrs[i].mnemonic, instrs[i].args,
				      instrs[j].file, instrs[j].lineno);
			}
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
	else if (!strcmp(tok[0], ".KEYWORD")) d_keyword(tok, ntok);
	else if (!strcmp(tok[0], ".ROLE")) d_role(tok, ntok);
	else if (!strcmp(tok[0], ".FAR")) d_far(tok, ntok);
	else if (!strcmp(tok[0], ".FORMAT")) d_format(tok, ntok);
	else if (!strcmp(tok[0], ".INSTR")) d_instr(tok, ntok);
	else fatal("unknown directive '%s'", tok[0]);
}

/*
 * .EACH <var>[,<var>...] <value>[,<value>...] ... / .END - a family
 * written once: each line of the block is read once per group of values,
 * in order, with {var} replaced by its value.
 *
 *	.EACH cc,n  nz,000  z,001  nc,010  c,011
 *	.INSTR ret {cc} = 11{n}000
 *	.END
 */
enum { MAXVARS = 4 };
static char eachtext[MAXLINE];	/* the .EACH line, split in place */
static char *eachvar[MAXVARS];
static char *eachval[MAXTOK][MAXVARS];
static int neachvars, neach;	/* neachvars 0: no block open */
static int eachline;

static int split_commas(char *s, char **out)
{
	char *piece;
	int n = 0;

	while ((piece = strsep(&s, ",")) != NULL) {
		if (n >= MAXVARS)
			fatal(".EACH: more than %d values in a group", MAXVARS);
		if (!*piece)
			fatal(".EACH: an empty name or value");
		out[n++] = piece;
	}
	return n;
}

static void each_open(const char *line)
{
	char *tok[MAXTOK], *c;
	int i, ntok;

	if (neachvars)
		fatal(".EACH inside the .EACH of line %d", eachline);
	strcpy(eachtext, line);
	if ((c = strpbrk(eachtext, ";#")) != NULL)
		*c = '\0';
	ntok = split_ws(eachtext, tok, MAXTOK);
	if (ntok < 3)
		fatal(".EACH needs its variables and at least one group of values");
	neachvars = split_commas(tok[1], eachvar);
	neach = 0;
	for (i = 2; i < ntok; i++)
		if (split_commas(tok[i], eachval[neach++]) != neachvars)
			fatal(".EACH: group %d does not have %d value%s", i - 1,
			      neachvars, neachvars == 1 ? "" : "s");
	eachline = g_lineno;
}

/* line with every {var} replaced by its value in group g */
static void each_expand(const char *line, int g, char *out)
{
	const char *p = line, *end;
	size_t n = 0, len;
	int v;

	while (*p && *p != ';' && *p != '#') {
		if (*p != '{') {
			if (n + 1 >= MAXLINE)
				fatal("line too long once expanded");
			out[n++] = *p++;
			continue;
		}
		if ((end = strchr(p, '}')) == NULL)
			fatal("'{' without its '}'");
		len = (size_t)(end - p - 1);
		for (v = 0; v < neachvars; v++)
			if (strlen(eachvar[v]) == len && !strncmp(eachvar[v], p + 1, len))
				break;
		if (v == neachvars)
			fatal("'%.*s' is no variable of the .EACH", (int)len + 2, p);
		len = strlen(eachval[g][v]);
		if (n + len >= MAXLINE)
			fatal("line too long once expanded");
		memcpy(out + n, eachval[g][v], len);
		n += len;
		p = end + 1;
	}
	out[n] = '\0';
}

static int is_directive(const char *line, const char *name)
{
	size_t n = strlen(name);

	while (isspace((unsigned char)*line))
		line++;
	return !strncmp(line, name, n) && (line[n] == '\0' || isspace((unsigned char)line[n]));
}

static void read_line(char *line)
{
	char expanded[MAXLINE];
	int g;

	if (is_directive(line, ".EACH")) {
		each_open(line);
	} else if (is_directive(line, ".END")) {
		if (!neachvars)
			fatal(".END without .EACH");
		neachvars = 0;
	} else if (!neachvars) {
		parse_line(line);
	} else {
		if (is_directive(line, ".INCLUDE"))
			fatal(".INCLUDE inside an .EACH");
		for (g = 0; g < neach; g++) {
			each_expand(line, g, expanded);
			parse_line(expanded);
		}
	}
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
		read_line(line);
	}
	if (neachvars)
		fatal("the .EACH of line %d has no .END", eachline);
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
	char path[MAXLINE], *kept;
	const char *outer = g_infile;
	int outerline = g_lineno;
	unsigned outerclass = g_class;

	if (ntok != 2)
		fatal(".INCLUDE needs exactly one file name");
	include_path(outer, tok[1], path, sizeof path);
	/* the records keep their file's name */
	kept = malloc(strlen(path) + 1);
	if (!kept)
		die("out of memory");
	strcpy(kept, path);
	g_depth++;
	g_class = 0;
	read_file(kept);
	g_depth--;
	g_infile = outer;
	g_lineno = outerline;
	g_class = outerclass;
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
	check_instrs();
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
	check_duplicates();
	check_fars();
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
			fprintf(out, "\t{ TOK_MODRM_RIP, { .modrmrip = { %d, %d } } },\n", e->op1, e->op2);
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

		fprintf(out, "\t{ %d, %d, 0x%xu, %d },\n",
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

static const char *quoted(const char *s, char *buf, size_t size)
{
	if (s == NULL)
		return "NULL";
	snprintf(buf, size, "\"%s\"", s);
	return buf;
}

static void emit_roles(FILE *out)
{
	static const char *const kind[] = {
		"ROLE_FIXED", "ROLE_REG", "ROLE_MEM", "ROLE_REGOFF", "ROLE_ABS", "ROLE_PORT",
		"ROLE_IMM", "ROLE_COUNT", "ROLE_REL", "ROLE_SIZED",
	};
	char q[4][MAXLINE];
	int i;

	fprintf(out, "static const TabRole %s_roles[] = {\n", g_prefix);
	for (i = 0; i < nroles; i++) {
		const IsaRole *r = &roles[i].role;

		fprintf(out, "\t{ \"%s\", { %s, { %s, %s }, { 0x%xu, 0x%xu }, %d, %d, %d, %d, %s, %s } },\n",
			roles[i].name, kind[r->kind], quoted(r->cls[0], q[0], sizeof q[0]),
			quoted(r->cls[1], q[1], sizeof q[1]), r->mask[0], r->mask[1], r->bits,
			r->label, r->nosign, r->sign, quoted(r->base, q[2], sizeof q[2]),
			quoted(r->index, q[3], sizeof q[3]));
	}
	if (nroles == 0)
		fprintf(out, "\t{ NULL, { ROLE_FIXED, { NULL, NULL }, { 0, 0 }, 0, 0, 0, 0, NULL, NULL } },\n");
	fprintf(out, "};\nenum { %s_NROLES = %d };\n\n", g_prefix_up, nroles);
}

static void emit_fars(FILE *out)
{
	char q[MAXLINE];
	int i;

	fprintf(out, "static const TabFar %s_far[] = {\n", g_prefix);
	for (i = 0; i < nfars; i++)
		fprintf(out, "\t{ \"%s\", \"%s\", \"%s\", %s },\n", fars[i].name[0], fars[i].name[1],
			fars[i].name[2], quoted(fars[i].name[3][0] ? fars[i].name[3] : NULL, q, sizeof q));
	if (nfars == 0)
		fprintf(out, "\t{ NULL, NULL, NULL, NULL },\n");
	fprintf(out, "};\nenum { %s_NFAR = %d };\n\n", g_prefix_up, nfars);
}

static void emit_field(FILE *out, const FField *f)
{
	int i;

	fprintf(out, "\t{ \"%s\", %d, %d, {", f->name, f->def.width, f->def.nparts);
	for (i = 0; i < f->def.nparts; i++)
		fprintf(out, "%s { %d, %d }", i ? "," : "", f->def.part[i].hi, f->def.part[i].lo);
	fprintf(out, " } },\n");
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
		if (relocs[i].nextfrom[0])
			fprintf(out, "\t{ \"%s\", %d, %d, \"%s\", \"%s\" },\n", relocs[i].name,
				relocs[i].size, relocs[i].pcrel, relocs[i].nextfrom, relocs[i].nextto);
		else
			fprintf(out, "\t{ \"%s\", %d, %d, NULL, NULL },\n", relocs[i].name,
				relocs[i].size, relocs[i].pcrel);
	if (nrelocs == 0)
		fprintf(out, "\t{ NULL, 0, 0, NULL, NULL },\n");
	fprintf(out, "};\n");
	fprintf(out, "enum { %s_NRELOCS = %d };\n\n", g_prefix_up, nrelocs);

	emit_roles(out);
	emit_fars(out);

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
			emit_field(out, &formats[i].fields[j]);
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
