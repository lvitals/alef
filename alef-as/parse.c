#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "parse.h"

static const char *g_path;
static int g_lineno;

static void
die(const char *fmt, ...)
{
	va_list ap;

	fprintf(stderr, "%s:%d: error: ", g_path, g_lineno);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
	exit(1);
}

static const TabReg *g_regs;
static int g_nregs;
static const char *g_archname;

void
as_setparsearch(const char *name)
{
	g_archname = name;
}

static int fb_rewrite_ref(char *name, size_t namesz);
static int fb_rewrite_def(char *name, size_t namesz);
static void fb_reset(void);

/* a and b equal but for case */
static int
samename(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	return *a == *b;
}

/* Register names are matched without regard to case (`LD A,B`): the
 * compiler already renames a symbol that would collide (isa/isa_target.c). */
static int
findreg(const char *name)
{
	int i;

	for (i = 0; i < g_nregs; i++)
		if (samename(g_regs[i].name, name))
			return i;
	return -1;
}

static char *
skipws(char *p)
{
	while (*p && isspace((unsigned char)*p))
		p++;
	return p;
}

/* Reads one identifier/number token starting at *pp, advances *pp past it. */
static char *
readtoken(char **pp, char *buf, size_t bufsz)
{
	char *p = skipws(*pp);
	size_t n = 0;

	/*
	 * `(`/`)` added alongside the existing `[`/`]` - Z80's own memory-
	 * operand delimiter (parseoperand()'s new `(` branch, added this
	 * session for `(ix+d)`/`(iy+d)`). Safe now that that branch
	 * intercepts a LEADING `(` before readtoken() ever sees it (the
	 * existing `(hl)`-as-fake-register trick builds its own lookup
	 * string via `"(%s)"` from the INNER identifier instead of
	 * relying on readtoken() to include the parens itself) - a real,
	 * confirmed bug found verifying `(ix+d)` for the first time:
	 * without this, reading a displacement like "2)" swallowed the
	 * closing paren INTO the number token, leaving `*p` pointing past
	 * it by the time the caller checked for `)`, always failing with
	 * "missing ')' in memory operand" even on well-formed input.
	 */
	while (*p && !isspace((unsigned char)*p) && *p != ',' && *p != ':' &&
	       *p != '[' && *p != ']' && *p != '(' && *p != ')' &&
	       *p != '+' && *p != '-') {
		if (n + 1 >= bufsz)
			die("identifier too long");
		buf[n++] = *p++;
	}
	buf[n] = '\0';
	*pp = p;
	return buf;
}

static int isidchar(int c);

/* ".size name, .-name" (p after the directive): out[n] its STMT_SIZE,
 * 1; another form, 0 */
static int
sizeform(char *p, int section, Stmt *out, int n, int maxstmts)
{
	char name[MaxIdent], again[MaxIdent], *q;

	readtoken(&p, name, sizeof name);
	p = skipws(p);
	if (!name[0] || *p != ',')
		return 0;
	p = skipws(p + 1);
	if (*p != '.' || isidchar((unsigned char)p[1]))
		return 0;
	p = skipws(p + 1);
	if (*p != '-')
		return 0;
	q = p + 1;
	readtoken(&q, again, sizeof again);
	if (strcmp(name, again) != 0)
		return 0;
	if (n >= maxstmts)
		die("too many statements (max %d)", maxstmts);
	memset(&out[n], 0, sizeof out[n]);
	out[n].kind = STMT_SIZE;
	out[n].lineno = g_lineno;
	out[n].section = section;
	strncpy(out[n].quadtarget, name, sizeof out[n].quadtarget - 1);
	return 1;
}

/*
 * Takes the sign SEPARATELY (every call site already split '-'/'+' off
 * before calling this, to satisfy readtoken()'s own delimiter rules -
 * see readint()'s comment above) and negates on the UNSIGNED value,
 * not the parsed magnitude cast to `long` first - a real, confirmed
 * bug found running the implementation's external_parity measurement against real
 * Lua 5.5 (`math.mininteger` = LLONG_MIN, whose MAGNITUDE is
 * 9223372036854775808, one past LONG_MAX = 9223372036854775807):
 * `strtol("9223372036854775808", NULL, 0)` overflows a signed `long`
 * and clamps to LONG_MAX (real, documented strtol() behavior on
 * overflow) *before* the caller ever got a chance to apply the minus
 * sign, so "-9223372036854775808" silently became -9223372036854775807
 * instead - off by one, and specifically the ONE integer value where
 * "parse positive, negate after" cannot work at all: its magnitude
 * has no positive `long` representation to parse in the first place.
 * strtoul()'s range (0..2^64-1) covers it, and negating an unsigned
 * value is well-defined modular arithmetic in C (no UB, unlike
 * negating LONG_MIN as a signed long) - the result cast back to
 * `long` reproduces the exact two's-complement bit pattern every
 * other case already relied on.
 */
static long
parsenum(const char *tok, int neg)
{
	unsigned long v = strtoul(tok, NULL, 0);
	return (long)(neg ? -v : v);
}

/* Parse a GAS constant expression containing only integer terms joined by
 * `+`/`-`. This covers offsets emitted by musl such as `72+8(%rdi)` and
 * `$0x3fff+13` without turning the assembler into a general expression
 * evaluator. */
static int
constsum(char **pp, long *value)
{
	char *p, *end;
	long total, term;
	int sign;

	p = skipws(*pp);
	total = 0;
	sign = 1;
	if (*p == '+' || *p == '-') {
		sign = *p++ == '-' ? -1 : 1;
	}
	if (!isdigit((unsigned char)*p))
		return 0;
	for (;;) {
		term = (long)strtoul(p, &end, 0);
		if (end == p)
			return 0;
		total += sign * term;
		p = skipws(end);
		if (*p != '+' && *p != '-')
			break;
		sign = *p++ == '-' ? -1 : 1;
		p = skipws(p);
		if (!isdigit((unsigned char)*p))
			return 0;
	}
	*value = total;
	*pp = p;
	return 1;
}


/*
 * AT&T syntax (`%rax`, `$5`, `-8(%rbp,%rcx,4)`, `%fs:0`, `sym(%rip)`,
 * `*%rax`): what GNU inline asm and musl's .s files are written in. Each
 * operand is parsed into the SAME Operand shapes the Intel-style parser
 * above builds, so the tab-driven encoder never learns the difference;
 * the caller (parse_source) reverses the operand order afterwards.
 */
static int
attregname(char **pp, char *buf, size_t sz)
{
	char *p = *pp;
	size_t n = 0;

	if (*p != '%')
		return 0;
	p++;
	while (isalnum((unsigned char)*p) && n + 1 < sz)
		buf[n++] = *p++;
	/* GAS spells the x87 stack as %st or %st(N). Internally use the
	 * ordinary table register names st0..st7. */
	if (n == 2 && buf[0] == 's' && buf[1] == 't') {
		int st = 0;
		if (*p == '(' && p[1] >= '0' && p[1] <= '7' && p[2] == ')') {
			st = p[1] - '0';
			p += 3;
		}
		if (sz >= 4)
			buf[n++] = (char)('0' + st);
	}
	buf[n] = 0;
	*pp = p;
	return 1;
}

static int
isattoperand(char *p)
{
	char *q;

	p = skipws(p);
	if (*p == '%' || *p == '$' || *p == '*')
		return 1;
	for (q = p; *q && *q != ',' && *q != '('; q++)
		;
	return *q == '(' && q[1] == '%';
}

static void
parseoperand_att(char **pp, Operand *op)
{
	char *p = skipws(*pp);
	char buf[MaxIdent];
	int idx, seg = 0, neg = 0, haveset = 0;
	long disp = 0;
	char sym[MaxIdent];

	if (*p == '*')	/* indirect call/jmp target: the operand itself is all the table needs */
		p = skipws(p + 1);
	sym[0] = 0;
	op->gotpcrel = 0;

	if (*p == '$') {
		p++;
		if (constsum(&p, &op->u.imm)) {
			op->kind = OP_IMM;
			*pp = p;
			return;
		}
		if (*p == '-' || *p == '+') {
			neg = *p == '-';
			p++;
		}
		readtoken(&p, buf, sizeof buf);
		if (!buf[0])
			die("expected a value after '$'");
		if (isdigit((unsigned char)buf[0])) {
			op->kind = OP_IMM;
			op->u.imm = parsenum(buf, neg);
		} else {
			op->kind = OP_LABEL;
			if (strlen(buf) >= sizeof op->u.label)
				die("symbol '%s' too long", buf);
			strcpy(op->u.label, buf);
		}
		*pp = p;
		return;
	}

	if (*p == '%') {
		char *save = p;

		attregname(&p, buf, sizeof buf);
		if (*p == ':') {	/* segment override: %fs:disp(...) */
			if (!strcmp(buf, "fs"))
				seg = 1;
			else if (!strcmp(buf, "gs"))
				seg = 2;
			else
				die("unsupported segment '%%%s'", buf);
			p = skipws(p + 1);
		} else {
			idx = findreg(buf);
			if (idx < 0)
				die("unknown register '%%%s'", buf);
			(void)save;
			op->kind = OP_REG;
			op->u.reg = idx;
			*pp = p;
			return;
		}
	}

	/* [seg:] [disp | symbol[+/-N]] [ (base[,index[,scale]]) ] */
	/* Parenthesized constant displacement: `(-1-2-4)(%rdi,%rdx)`. */
	if (*p == '(' && (p[1] == '+' || p[1] == '-' || isdigit((unsigned char)p[1]))) {
		char *q = p + 1;
		if (constsum(&q, &disp) && *skipws(q) == ')') {
			q = skipws(q) + 1;
			if (*skipws(q) == '(')
				p = q;
		}
	}
	if (*p != '(') {
		if (*p == '-' || *p == '+') {
			neg = *p == '-';
			p++;
		}
		readtoken(&p, buf, sizeof buf);
		if (!buf[0])
			die("expected an operand");
		/*
		 * `jc 1f` / `jnz 2b` - looks numeric but is a GAS local label.
		 */
		if (!neg && fb_rewrite_ref(buf, sizeof buf)) {
			op->kind = OP_LABEL;
			if (strlen(buf) >= sizeof op->u.label)
				die("symbol '%s' too long", buf);
			strcpy(op->u.label, buf);
			*pp = p;
			return;
		}
		if (isdigit((unsigned char)buf[0])) {
			disp = parsenum(buf, neg);
			/* Continue a numeric displacement expression after the first term. */
			while (*p == '+' || *p == '-') {
				int sub = *p++ == '-';
				long term;
				char *q = p;
				if (!constsum(&q, &term))
					break;
				disp += sub ? -term : term;
				p = q;
			}
		}
		else {
			char *at;

			if (strlen(buf) >= sizeof sym)
				die("symbol '%s' too long", buf);
			strcpy(sym, buf);
			haveset = 1;
			/* `call f@PLT` goes through the PLT (so another
			 * module's f can interpose); `g@GOTPCREL(%rip)` loads
			 * g's address from its GOT entry. */
			if ((at = strchr(sym, '@')) != NULL) {
				if (!strcmp(at, "@GOTPCREL"))
					op->gotpcrel = 1;
				else if (!strcmp(at, "@PLT"))
					op->plt = 1;
				else
					die("unsupported symbol modifier '%s'", at);
				*at = 0;
			}
			p = skipws(p);
			if (*p == '+' || *p == '-') {
				int n2 = *p == '-';

				p++;
				readtoken(&p, buf, sizeof buf);
				disp = parsenum(buf, n2);
			}
		}
	}
	p = skipws(p);
	if (*p != '(') {
		if (seg) {	/* %fs:0 -> absolute, segment-relative */
			op->kind = OP_MEM;
			op->u.mem.nobase = 1;
			op->u.mem.disp = disp;
			op->u.mem.seg = seg;
		} else if (haveset) {	/* bare symbol: a jump/call target or address-of */
			if (op->gotpcrel)
				die("'%s@GOTPCREL' needs a (%%rip) base", sym);
			op->kind = OP_LABEL;
			strcpy(op->u.label, sym);
		} else {
			op->kind = OP_IMM;	/* bare number: a direct address/immediate */
			op->u.imm = disp;
		}
		*pp = p;
		return;
	}
	p = skipws(p + 1);
	op->kind = OP_MEM;
	op->u.mem.seg = seg;
	op->u.mem.disp = disp;
	if (*p == '%') {
		attregname(&p, buf, sizeof buf);
		if (!strcmp(buf, "rip")) {
			if (!haveset)
				die("%%rip-relative operand needs a symbol");
			op->kind = OP_RIPMEM;
			strcpy(op->u.label, sym);
			p = skipws(p);
			if (*p != ')')
				die("missing ')' after %%rip");
			*pp = p + 1;
			return;
		}
		idx = findreg(buf);
		if (idx < 0)
			die("unknown register '%%%s'", buf);
		if (op->gotpcrel)
			die("'%s@GOTPCREL' needs a (%%rip) base", sym);
		op->u.mem.basereg = idx;
	} else
		op->u.mem.nobase = 1;
	p = skipws(p);
	if (*p == ',') {
		p = skipws(p + 1);
		if (!attregname(&p, buf, sizeof buf))
			die("expected an index register");
		idx = findreg(buf);
		if (idx < 0)
			die("unknown register '%%%s'", buf);
		op->u.mem.hasindex = 1;
		op->u.mem.indexreg = idx;
		op->u.mem.scale = 1;
		p = skipws(p);
		if (*p == ',') {
			p = skipws(p + 1);
			readtoken(&p, buf, sizeof buf);
			op->u.mem.scale = (int)parsenum(buf, 0);
			p = skipws(p);
		}
	}
	if (*p != ')')
		die("missing ')' in memory operand");
	if (haveset)
		die("symbol displacement with a base register is not supported: '%s'", sym);
	*pp = p + 1;
}
/*
 * Operand expressions: integers (decimal, 0x hex, the Zilog NNh hex, a
 * 'c' character), symbols, unary - + ~, and * / % + - << >> & ^ | with
 * C's precedence, grouped by parentheses. The value is a constant plus
 * at most one symbol (`table+2`, `buf-1`); a symbol subtracted from
 * itself cancels (`p-p+1`). An expression ends at a ',', an unmatched
 * ')' or the end of the line.
 */
typedef struct {
	long v;
	char sym[MaxIdent];	/* "" for a constant */
	char nsym[MaxIdent];	/* a label subtracted (`a-b`), or "" */
	int complex;		/* more than that: the expression waits for the
				 * layout (zx_expr; v, sym and nsym mean nothing) */
	int part;		/* `sym & 0xFF` (1), `sym >> 8` (2): that byte of
				 * the address of sym+v */
} Zexpr;

/* the expressions that wait for the layout (parse.h); text NULL: named
 * by the first look at the file, its definition not reached yet */
typedef struct {
	char name[MaxIdent];
	char *text;
	int lineno;
} Deferred;
static Deferred *g_deferred;
static int g_ndeferred, g_deferredcap, g_anon;

/*
 * .phase N ... .dephase: code that will run at address N, wherever it
 * lies in the image (a boot sector, a routine copied to RAM).  A label
 * defined there is the number N + its distance from the .phase - a value
 * that waits for the layout - and the place itself keeps a label of its
 * own, PHASED name, which the relative jumps of that code aim at.
 */
#define PHASED	"..ph."
static int g_phase;		/* inside .phase */
static char g_phasebase[256];	/* N, as written */
static char g_phasestart[MaxIdent];

static Deferred *
finddeferred(const char *name)
{
	int i;

	for (i = 0; i < g_ndeferred; i++)
		if (!strcmp(g_deferred[i].name, name))
			return &g_deferred[i];
	return NULL;
}

/* name (NULL: one made up) stands for the expression text[0..len) */
static const char *
setdeferred(const char *name, const char *text, size_t len)
{
	Deferred *d = name != NULL ? finddeferred(name) : NULL;

	if (d == NULL) {
		if (g_ndeferred == g_deferredcap) {
			g_deferredcap = g_deferredcap ? g_deferredcap * 2 : 64;
			g_deferred = realloc(g_deferred, sizeof *g_deferred * (size_t)g_deferredcap);
			if (g_deferred == NULL)
				die("out of memory");
		}
		d = &g_deferred[g_ndeferred++];
		if (name != NULL) {
			if (strlen(name) >= sizeof d->name)
				die("name '%s' too long", name);
			strcpy(d->name, name);
		} else
			snprintf(d->name, sizeof d->name, "..expr%d", g_anon++);
		d->text = NULL;
	}
	if (text != NULL) {
		free(d->text);
		d->text = malloc(len + 1);
		if (d->text == NULL)
			die("out of memory");
		memcpy(d->text, text, len);
		d->text[len] = '\0';
	}
	d->lineno = g_lineno;
	return d->name;
}

const char *
as_deferred(const char *name, int *lineno)
{
	Deferred *d = finddeferred(name);

	if (d == NULL)
		return NULL;
	if (lineno != NULL)
		*lineno = d->lineno;
	return d->text != NULL ? d->text : "";
}

static int isidstart(int c);
static int isidchar(int c);
static void zx_or(char **pp, Zexpr *x);

/* `NAME = expr`, `.equ NAME, expr`, `.set NAME, expr` with a constant
 * value: assembly-time constants of this file, defined before their use */
enum { MaxConsts = 1024 };
static struct {
	char name[MaxIdent];
	long v;
} g_consts[MaxConsts];
static int g_nconsts;

static int
findconst(const char *name, long *v)
{
	int i;

	for (i = 0; i < g_nconsts; i++)
		if (!strcmp(g_consts[i].name, name)) {
			*v = g_consts[i].v;
			return 1;
		}
	return 0;
}

static void
setconst(const char *name, long v)
{
	int i;

	if (strlen(name) >= sizeof g_consts[0].name)
		die("constant name '%s' too long", name);
	for (i = 0; i < g_nconsts; i++)
		if (!strcmp(g_consts[i].name, name))
			break;
	if (i == g_nconsts) {
		if (g_nconsts == MaxConsts)
			die("too many constants (max %d)", MaxConsts);
		strcpy(g_consts[g_nconsts++].name, name);
	}
	g_consts[i].v = v;
}

int
as_constant(const char *name, long *v)
{
	return findconst(name, v);
}

static int zx_number(const char *tok, long *v);

int
as_number(const char *tok, long *v)
{
	return zx_number(tok, v);
}

static int
zx_number(const char *tok, long *v)
{
	char hex[64], *end;
	size_t n = strlen(tok);
	unsigned long u;

	if (n == 0 || !isdigit((unsigned char)tok[0]))
		return 0;
	if (n > 2 && tok[0] == '0' && (tok[1] == 'b' || tok[1] == 'B')) {
		u = strtoul(tok + 2, &end, 2);	/* 0b1010 */
		if (*end)
			return 0;
		*v = (long)u;
		return 1;
	}
	if (n > 1 && (tok[n - 1] == 'h' || tok[n - 1] == 'H')) {
		if (n >= sizeof hex)
			return 0;
		memcpy(hex, tok, n - 1);
		hex[n - 1] = '\0';
		u = strtoul(hex, &end, 16);
	} else
		u = strtoul(tok, &end, 0);
	if (*end)
		return 0;
	*v = (long)u;
	return 1;
}

static void
zx_primary(char **pp, Zexpr *x)
{
	char *p = skipws(*pp);
	char tok[MaxIdent];
	size_t n = 0;

	x->v = 0;
	x->sym[0] = '\0';
	x->nsym[0] = '\0';
	x->complex = 0;
	x->part = 0;
	if (*p == '(') {
		p++;
		zx_or(&p, x);
		p = skipws(p);
		if (*p != ')')
			die("missing ')' in expression");
		*pp = p + 1;
		return;
	}
	if (*p == '\'' && p[1] && p[2] == '\'') {
		x->v = (unsigned char)p[1];
		*pp = p + 3;
		return;
	}
	if (isdigit((unsigned char)*p)) {
		while (isalnum((unsigned char)*p)) {
			if (n + 1 >= sizeof tok)
				die("number too long");
			tok[n++] = *p++;
		}
		tok[n] = '\0';
		/* `jc 1f` / `jnz 2b`: a GAS local label, not a number */
		if (fb_rewrite_ref(tok, sizeof tok)) {
			strcpy(x->sym, tok);
			*pp = p;
			return;
		}
		if (!zx_number(tok, &x->v))
			die("bad number '%s'", tok);
		*pp = p;
		return;
	}
	if (isidstart((unsigned char)*p)) {
		while (isidchar((unsigned char)*p)) {
			if (n + 1 >= sizeof tok)
				die("identifier too long");
			tok[n++] = *p++;
		}
		tok[n] = '\0';
		if (findreg(tok) >= 0)
			die("register '%s' in an expression", tok);
		if (findconst(tok, &x->v)) {
			*pp = p;
			return;
		}
		strcpy(x->sym, tok);
		/* a value that waits for the layout: a number all the same */
		if (finddeferred(tok) != NULL)
			strcpy(x->nsym, AS_ABSZERO);
		*pp = p;
		return;
	}
	die("expected an operand");
}

static void
zx_unary(char **pp, Zexpr *x)
{
	char *p = skipws(*pp);
	int op;

	if (*p != '-' && *p != '+' && *p != '~') {
		zx_primary(pp, x);
		return;
	}
	op = *p++;
	zx_unary(&p, x);
	if (op != '+') {
		if (x->sym[0])
			x->complex = 1;	/* -(a-b), ~size: once laid out */
		x->v = op == '-' ? -x->v : ~x->v;
	}
	*pp = p;
}

/* both constants, for an operator that has no meaning on an address; with
 * a symbol in one of them the result waits for the layout, where the
 * distance of two labels is a number like any other */
static void
zx_const(Zexpr *a, const Zexpr *b, const char *op)
{
	(void)op;
	if (a->sym[0] || b->sym[0] || b->complex || a->part || b->part)
		a->complex = 1;
}

static void
zx_mul(char **pp, Zexpr *x)
{
	Zexpr y;
	char *p;
	int op;

	zx_unary(pp, x);
	for (;;) {
		p = skipws(*pp);
		if (*p != '*' && *p != '/' && *p != '%')
			return;
		op = *p++;
		zx_unary(&p, &y);
		zx_const(x, &y, op == '*' ? "*" : op == '/' ? "/" : "%");
		if (op != '*' && y.v == 0)
			die("division by zero in an expression");
		x->v = op == '*' ? x->v * y.v : op == '/' ? x->v / y.v : x->v % y.v;
		*pp = p;
	}
}

static void
zx_add(char **pp, Zexpr *x)
{
	Zexpr y;
	char *p;
	int op;

	zx_mul(pp, x);
	for (;;) {
		p = skipws(*pp);
		if (*p != '+' && *p != '-')
			return;
		op = *p++;
		zx_mul(&p, &y);
		if (y.complex || x->part || y.part)
			x->complex = 1;
		if (op == '+') {
			/* two symbols added, a difference added: once laid out */
			if ((x->sym[0] && y.sym[0]) || y.nsym[0])
				x->complex = 1;
			else if (y.sym[0])
				strcpy(x->sym, y.sym);
			x->v += y.v;
		} else {
			if (y.sym[0] || y.nsym[0]) {
				if (y.nsym[0] || x->nsym[0] || !x->sym[0])
					x->complex = 1;	/* more than one label minus another */
				else if (strcmp(x->sym, y.sym) == 0)
					x->sym[0] = '\0';	/* p-p */
				else
					strcpy(x->nsym, y.sym);	/* a-b: resolved once laid out */
			}
			x->v -= y.v;
		}
		*pp = p;
	}
}

static void
zx_shift(char **pp, Zexpr *x)
{
	Zexpr y;
	char *p;
	int left;

	zx_add(pp, x);
	for (;;) {
		p = skipws(*pp);
		if (!((p[0] == '<' && p[1] == '<') || (p[0] == '>' && p[1] == '>')))
			return;
		left = *p == '<';
		p += 2;
		zx_add(&p, &y);
		if (!left && x->sym[0] && !x->nsym[0] && !x->part && !x->complex &&
		    !y.sym[0] && !y.complex && y.v == 8) {
			x->part = 2;	/* the high byte of an address */
			*pp = p;
			continue;
		}
		zx_const(x, &y, left ? "<<" : ">>");
		x->v = left ? x->v << y.v : x->v >> y.v;
		*pp = p;
	}
}

/* & ^ | , tighter to looser */
static void
zx_bits(char **pp, Zexpr *x, int level)
{
	static const char ops[] = "&^|";
	Zexpr y;
	char *p, name[2];

	if (level == 0)
		zx_shift(pp, x);
	else
		zx_bits(pp, x, level - 1);
	name[0] = ops[level];
	name[1] = '\0';
	for (;;) {
		p = skipws(*pp);
		if (*p != ops[level])
			return;
		p++;
		if (level == 0)
			zx_shift(&p, &y);
		else
			zx_bits(&p, &y, level - 1);
		if (level == 0 && x->sym[0] && !x->nsym[0] && !x->complex &&
		    !y.sym[0] && !y.complex && y.v == 0xFF) {
			if (!x->part)
				x->part = 1;	/* the low byte of an address; of its high
						 * byte: that byte */
			*pp = p;
			continue;
		}
		zx_const(x, &y, name);
		x->v = level == 0 ? (x->v & y.v) : level == 1 ? (x->v ^ y.v) : (x->v | y.v);
		*pp = p;
	}
}

static void
zx_or(char **pp, Zexpr *x)
{
	zx_bits(pp, x, 2);
}

/* the place itself (`.`) as a whole word of text[0..len) */
static int
hasdot(const char *text, size_t len)
{
	size_t i;

	for (i = 0; i < len; i++)
		if (text[i] == '.' && (i == 0 || !isidchar((unsigned char)text[i - 1])) &&
		    (i + 1 == len || !isidchar((unsigned char)text[i + 1])))
			return 1;
	return 0;
}

/*
 * An expression of an operand or of a data directive: what zx_or gives,
 * or - more than a constant plus a symbol - a made-up name for its text,
 * as `name - AS_ABSZERO` (parse.h).
 */
static void
zx_expr2(char **pp, Zexpr *x, int partok)
{
	char *start = skipws(*pp);

	zx_or(pp, x);
	if (x->part && !x->complex && !partok)
		die("a byte of the address of '%s': only as a byte of an instruction", x->sym);
	if (!x->complex)
		return;
	if (hasdot(start, (size_t)(*pp - start)))
		die("'.' in an expression that waits for the layout: give the place a label");
	strcpy(x->sym, setdeferred(NULL, start, (size_t)(*pp - start)));
	strcpy(x->nsym, AS_ABSZERO);
	x->v = 0;
	x->complex = 0;
	x->part = 0;
}

static void
zx_expr(char **pp, Zexpr *x)
{
	zx_expr2(pp, x, 0);
}

/* `(ix+a-b+N)`: a displacement may be the distance of two labels,
 * resolved once laid out (encode.c); a lone symbol is not a constant */
static void
dispsym(const Zexpr *x, Operand *op)
{
	if (x->sym[0] && !x->nsym[0])
		die("'%s' in a displacement: it must be a constant", x->sym);
	if (x->sym[0]) {
		strcpy(op->displabel, x->sym);
		strcpy(op->sublabel, x->nsym);
	}
}

/* Parses one operand starting at *pp (already skipped leading ws). */
static void
parseoperand(char **pp, Operand *op)
{
	char *p = skipws(*pp);
	char buf[MaxIdent];

	op->sublabel[0] = '\0';
	op->displabel[0] = '\0';
	op->part = 0;
	if (*p == '[') {
		p++;
		p = skipws(p);
		readtoken(&p, buf, sizeof buf);
		if (!buf[0])
			die("expected a register or symbol inside [...]");
		if (findreg(buf) >= 0) {
			op->kind = OP_MEM;
			op->u.mem.basereg = findreg(buf);
			op->u.mem.disp = 0;
			p = skipws(p);
			if (*p == '+' || *p == '-') {
				int neg = *p == '-';
				p++;
				p = skipws(p);
				readtoken(&p, buf, sizeof buf);
				op->u.mem.disp = parsenum(buf, neg);
				p = skipws(p);
			}
		} else {
			/* [symbol] - RIP-relative dereference of a global, not a
			 * register base. No +N/-N here yet (no real trigger for
			 * "[symbol+N]" so far - refused clearly below rather than
			 * silently truncated or guessed at). */
			char *at = strchr(buf, '@');

			op->kind = OP_RIPMEM;
			/* `[sym@GOTPCREL]`: sym's address, from its GOT entry */
			if (at != NULL) {
				if (strcmp(at, "@GOTPCREL") != 0)
					die("unsupported symbol modifier '%s'", at);
				*at = 0;
				op->gotpcrel = 1;
			}
			if (strlen(buf) >= sizeof op->u.label)
				die("symbol '%s' too long", buf);
			strcpy(op->u.label, buf);
			p = skipws(p);
		}
		if (*p != ']')
			die("missing ']' in memory operand (or unsupported [symbol+N] form)");
		p++;
		*pp = p;
		return;
	}

	if (*p == '(') {
		/*
		 * Z80's own memory-operand delimiter (`(ix+5)`, `(iy-3)`,
		 * `(hl)`, `(table+2)`, `(0x98)`) - parentheses, not x86's
		 * `[...]`. An operand that only starts with a parenthesis
		 * (`(1+2)*3`) is an expression, not memory.
		 *
		 * With a register first: no displacement and the literal
		 * "(name)" a declared register (`(hl)`, `(bc)`, `(de)` -
		 * isa/tables/8080.tab's note: they share the 3-bit field
		 * space of the 8-bit registers) -> OP_REG; otherwise
		 * OP_MEM{basereg, disp} - `(ix+d)`, or, with a second
		 * register, the Z280's base-index `(hl+ix)`. With no
		 * register: `(expression)` - an absolute address, a symbol
		 * or a symbol plus a constant - OP_RIPMEM, the same
		 * dereference x86's `[symbol]` spells with brackets.
		 */
		char basebuf[MaxIdent], parenbuf[MaxIdent + 2], *q, *close;
		long disp = 0;
		int hasdisp = 0, indexreg = -1, depth = 0;
		Zexpr x;

		for (close = p; *close; close++) {
			if (*close == '(')
				depth++;
			else if (*close == ')' && --depth == 0)
				break;
		}
		if (*close != ')')
			die("missing ')' in memory operand");
		q = skipws(close + 1);
		if (*q && *q != ',')
			goto expression;
		p = skipws(p + 1);
		q = p;
		readtoken(&q, basebuf, sizeof basebuf);
		if (!basebuf[0] || findreg(basebuf) < 0) {
			zx_expr(&p, &x);
			p = skipws(p);
			if (*p != ')')
				die("missing ')' in memory operand");
			op->kind = OP_RIPMEM;
			strcpy(op->u.label, x.sym);
			op->addend = x.v;
			/* `(a-b+N)` is a constant address: the distance of two
			 * labels, filled in once laid out. A value that waited
			 * for the layout (a label of .phase code) is one too. */
			strcpy(op->sublabel, x.nsym);
			*pp = p + 1;
			return;
		}
		p = skipws(q);
		if (*p == '+' || *p == '-') {
			hasdisp = 1;
			q = skipws(p + 1);
			readtoken(&q, buf, sizeof buf);
			indexreg = findreg(buf);
			if (indexreg >= 0) {
				if (*p == '-')
					die("a register index cannot be subtracted in (...) addressing");
				p = skipws(q);
			} else {
				zx_expr(&p, &x);
				dispsym(&x, op);
				disp = x.v;
				p = skipws(p);
			}
		}
		if (*p != ')')
			die("missing ')' in memory operand");
		p++;

		if (!hasdisp) {
			snprintf(parenbuf, sizeof parenbuf, "(%s)", basebuf);
			if (findreg(parenbuf) >= 0) {
				op->kind = OP_REG;
				op->u.reg = findreg(parenbuf);
				*pp = p;
				return;
			}
		}
		op->kind = OP_MEM;
		op->u.mem.basereg = findreg(basebuf);
		op->u.mem.disp = disp;
		if (indexreg >= 0) {
			op->u.mem.hasindex = 1;
			op->u.mem.indexreg = indexreg;
			op->u.mem.scale = 1;
		}
		*pp = p;
		return;
	}

	{
		char *q = p;

		readtoken(&q, buf, sizeof buf);
		if (buf[0] && findreg(buf) >= 0) {
			int r = findreg(buf);

			q = skipws(q);
			if (*q == '+' || *q == '-') {
				/* `ix+5`: OP_REGOFF (parse.h) */
				Zexpr x;

				zx_expr(&q, &x);
				dispsym(&x, op);
				op->kind = OP_REGOFF;
				op->u.mem.basereg = r;
				op->u.mem.disp = x.v;
			} else {
				op->kind = OP_REG;
				op->u.reg = r;
			}
			*pp = q;
			return;
		}
		if (buf[0] && buf[0] != '\'' && (strchr(buf, '@') != NULL || strchr(buf, '\'') != NULL)) {
			/* `call f@PLT` (see parseoperand_att()), or a name a
			 * table spells with a quote (`af'`) */
			char *at = strchr(buf, '@');

			if (at != NULL) {
				if (strcmp(at, "@PLT") != 0)
					die("unsupported symbol modifier '%s'", at);
				*at = 0;
				op->plt = 1;
			}
			op->kind = OP_LABEL;
			if (strlen(buf) >= sizeof op->u.label)
				die("label '%s' too long", buf);
			strcpy(op->u.label, buf);
			*pp = q;
			return;
		}
	}

expression:
	{
		/* a constant (OP_IMM) or a symbol plus a constant (OP_LABEL:
		 * a jump target, or the symbol's address as a value) */
		Zexpr x;

		zx_expr2(&p, &x, 1);
		if (x.sym[0]) {
			op->kind = OP_LABEL;
			strcpy(op->u.label, x.sym);
			op->addend = x.v;
			strcpy(op->sublabel, x.nsym);
			op->part = x.part;
		} else {
			op->kind = OP_IMM;
			op->u.imm = x.v;
		}
	}
	*pp = p;
}

static int
isidstart(int c)
{
	return isalpha(c) || c == '_' || c == '.';
}

static int
isidchar(int c)
{
	return isalnum(c) || c == '_' || c == '.';
}

/*
 * GAS local numeric labels (`1:` / `1f` / `1b`) - musl's x86_64 string
 * and thread .s files. Each `N:` gets a unique `.LfbN_k` name; `Nf` /
 * `Nb` resolve to the next / previous definition of that digit.
 */
static int fb_count[10];

static void
fb_reset(void)
{
	memset(fb_count, 0, sizeof fb_count);
}

static void
fb_symname(char *buf, size_t n, int digit, int idx)
{
	if (snprintf(buf, n, ".Lfb%d_%d", digit, idx) >= (int)n)
		die("local label name overflow");
}

/* Rewrite `Nf`/`Nb` in place into `.LfbN_k`. Returns 1 if rewritten. */
static int
fb_rewrite_ref(char *name, size_t namesz)
{
	int digit, fwd, idx;

	if(!(name[0] >= '0' && name[0] <= '9' &&
	     (name[1] == 'f' || name[1] == 'b') && name[2] == '\0'))
		return 0;
	digit = name[0] - '0';
	fwd = name[1] == 'f';
	if(fwd)
		idx = fb_count[digit];
	else {
		if(fb_count[digit] < 1)
			die("local label '%db' with no prior '%d:'", digit, digit);
		idx = fb_count[digit] - 1;
	}
	fb_symname(name, namesz, digit, idx);
	return 1;
}

/* If `name` is a bare digit `N`, allocate the next `.LfbN_k` and bump. */
static int
fb_rewrite_def(char *name, size_t namesz)
{
	int digit;

	if(!(name[0] >= '0' && name[0] <= '9' && name[1] == '\0'))
		return 0;
	digit = name[0] - '0';
	fb_symname(name, namesz, digit, fb_count[digit]);
	fb_count[digit]++;
	return 1;
}

/* Reads a "..." string literal starting at *pp (already at the opening
 * quote), unescaping \n \t \\ \" \0 - the common set, not the full C
 * grammar (this is .ascii data, not a language). Writes the decoded
 * bytes to buf (bufsz capacity) and returns how many. */
static int
readstring(char **pp, unsigned char *buf, int bufsz)
{
	char *p = *pp;
	int n = 0;

	if (*p != '"')
		die("expected opening '\"'");
	p++;
	while (*p && *p != '"') {
		int c = (unsigned char)*p++;
		if (c == '\\' && *p) {
			switch (*p++) {
			case 'n': c = '\n'; break;
			case 't': c = '\t'; break;
			case 'r': c = '\r'; break;
			case '0': c = '\0'; break;
			case '\\': c = '\\'; break;
			case '"': c = '"'; break;
			default: die("unknown escape '\\%c' in string literal", p[-1]);
			}
		}
		if (n >= bufsz)
			die("string literal too long (max %d bytes)", bufsz);
		buf[n++] = (unsigned char)c;
	}
	if (*p != '"')
		die("unterminated string literal");
	p++;
	*pp = p;
	return n;
}

/* Reads one decimal/hex integer token, signed, comma-separated list
 * terminator aware (stops at ',' or end of line - caller loops). */
static long
readint(char **pp)
{
	char *p = skipws(*pp);
	char buf[MaxIdent];
	int neg = 0;

	/*
	 * A leading '+' too, not just '-' - a real, confirmed bug found
	 * running the implementation (the table-driven toolchain) against `.quad
	 * label+N`: readtoken() itself stops at '+' (one of its own
	 * delimiter characters, same as '-'), so without skipping it here
	 * first, readtoken() on "+16" reads an EMPTY token immediately,
	 * always dying "expected an integer" - '-' happened to already
	 * work only because it was ALSO consumed here, never because
	 * readtoken() itself tolerates a leading sign of either kind.
	 */
	if (*p == '-') {
		neg = 1;
		p++;
	} else if (*p == '+') {
		p++;
	}
	readtoken(&p, buf, sizeof buf);
	if (!buf[0])
		die("expected an integer");
	*pp = p;
	return parsenum(buf, neg);
}

/*
 * One line of input, from either a FILE (`f`) or an in-memory buffer
 * (`*text`, advanced past the line) - so the same parser serves alef-as
 * reading a .s file and alef-cc assembling a GNU inline-asm template.
 */
/*
 * `.rept N` ... `.endr`: the lines between, N times, handed back by
 * nextline() before any more input. A `.rept` among them is collected
 * in its turn, its repetitions going in front of what is left.
 */
static char *g_replay;
static size_t g_replaypos, g_replaylen;

/* the -I directories of .include and .incbin */
enum { MaxIncludeDirs = 64 };
static const char *g_incdirs[MaxIncludeDirs];
static int g_nincdirs;

/* The file named by .include/.incbin: the current directory, then beside
 * the source, then each -I directory. path receives the name that opened. */
static FILE *
openinclude(const char *name, char *path, size_t pathsz)
{
	FILE *inc;
	int k;

	inc = fopen(name, "rb");
	if (inc != NULL) {
		snprintf(path, pathsz, "%s", name);
		return inc;
	}
	if (name[0] != '/' && g_path != NULL && strrchr(g_path, '/') != NULL) {
		snprintf(path, pathsz, "%.*s/%s",
			(int)(strrchr(g_path, '/') - g_path), g_path, name);
		inc = fopen(path, "rb");
	}
	for (k = 0; inc == NULL && name[0] != '/' && k < g_nincdirs; k++) {
		snprintf(path, pathsz, "%s/%s", g_incdirs[k], name);
		inc = fopen(path, "rb");
	}
	return inc;
}

void
as_include_dir(const char *dir)
{
	if (g_nincdirs >= MaxIncludeDirs)
		die("too many -I directories (max %d)", MaxIncludeDirs);
	g_incdirs[g_nincdirs++] = dir;
}

/* `text` (len bytes, whole lines) read before what is left to replay */
static void
replaybefore(const char *text, size_t len)
{
	size_t rest = g_replay ? g_replaylen - g_replaypos : 0;
	char *rep = malloc(len + rest + 1);

	if (rep == NULL)
		die("out of memory");
	memcpy(rep, text, len);
	if (g_replay) {
		memcpy(rep + len, g_replay + g_replaypos, rest);
		free(g_replay);
	}
	g_replay = rep;
	g_replaypos = 0;
	g_replaylen = len + rest;
}

/*
 * `.macro name [param[, param...]]` ... `.endm`: the body's lines, read
 * again at each use (`name arg, arg`), `\param` replaced by its argument
 * and `\@` by the number of the expansion (for its own labels)
 */
enum { MaxMacros = 512, MaxMacroParams = 16 };

typedef struct {
	char name[MaxIdent];
	char param[MaxMacroParams][MaxIdent];
	int nparam;
	char *body;
	size_t len;
} Macro;

static Macro g_macros[MaxMacros];
static int g_nmacros;
static unsigned long g_nexpansions;

static Macro *
findmacro(const char *name)
{
	int i;

	for (i = 0; i < g_nmacros; i++)
		if (!strcmp(g_macros[i].name, name))
			return &g_macros[i];
	return NULL;
}

static void
expandmacro(const Macro *m, char *p)
{
	char arg[MaxMacroParams][256];
	int narg = 0, i, k;
	size_t cap = m->len * 2 + 64, n = 0;
	char *out = malloc(cap), *q;
	char num[24];

	if (out == NULL)
		die("out of memory");
	/* the arguments: comma separated, trimmed */
	for (p = skipws(p); *p && narg < MaxMacroParams; narg++) {
		for (k = 0; *p && *p != ',' && k + 1 < (int)sizeof arg[0]; p++)
			arg[narg][k++] = *p;
		while (k > 0 && isspace((unsigned char)arg[narg][k - 1]))
			k--;
		arg[narg][k] = '\0';
		if (*p == ',')
			p = skipws(p + 1);
	}
	if (narg > m->nparam)
		die("macro '%s' takes %d arguments, not %d", m->name, m->nparam, narg);
	for (; narg < m->nparam; narg++)
		arg[narg][0] = '\0';
	snprintf(num, sizeof num, "%lu", g_nexpansions++);
	for (q = m->body; q < m->body + m->len; ) {
		const char *put = NULL;
		size_t plen = 1;

		if (*q == '\\' && q[1] == '@') {
			put = num;
			plen = strlen(num);
			q += 2;
		} else if (*q == '\\' && (isalpha((unsigned char)q[1]) || q[1] == '_')) {
			for (i = 0; i < m->nparam; i++) {
				size_t l = strlen(m->param[i]);

				if (!strncmp(q + 1, m->param[i], l) && !isidchar((unsigned char)q[1 + l]))
					break;
			}
			if (i < m->nparam) {
				q += 1 + strlen(m->param[i]);
				put = arg[i];
				plen = strlen(arg[i]);
			}
		}
		if (put == NULL) {
			put = q++;
			plen = 1;
		}
		if (n + plen + 2 >= cap && (out = realloc(out, cap = (n + plen) * 2 + 64)) == NULL)
			die("out of memory");
		memcpy(out + n, put, plen);
		n += plen;
	}
	replaybefore(out, n);
	free(out);
}

static char *
nextline(FILE *f, const char **text, char *buf, size_t size)
{
	size_t n;

	if (g_replay != NULL) {
		if (g_replaypos < g_replaylen) {
			for (n = 0; g_replaypos < g_replaylen && g_replay[g_replaypos] != '\n' && n + 2 < size; n++)
				buf[n] = g_replay[g_replaypos++];
			if (g_replaypos < g_replaylen && g_replay[g_replaypos] == '\n')
				g_replaypos++;
			buf[n++] = '\n';
			buf[n] = '\0';
			return buf;
		}
		free(g_replay);
		g_replay = NULL;
		g_replaypos = g_replaylen = 0;
	}
	if (f)
		return fgets(buf, (int)size, f);
	if (!**text)
		return NULL;
	for (n = 0; **text && **text != '\n' && n + 2 < size; n++, (*text)++)
		buf[n] = **text;
	if (**text == '\n') {
		buf[n++] = '\n';
		(*text)++;
	}
	buf[n] = '\0';
	return buf;
}

static int parse_source(const char *path, FILE *f, const char *text,
	const TabReg *regs, int nregs, Stmt *out, int maxstmts,
	char *fileout, size_t fileoutcap);

int
as_parse_file(const char *path, const TabReg *regs, int nregs, Stmt *out, int maxstmts,
	char *fileout, size_t fileoutcap)
{
	FILE *f;
	int n;

	f = fopen(path, "r");
	if (!f) {
		fprintf(stderr, "alef-as: cannot open '%s'\n", path);
		exit(1);
	}
	n = parse_source(path, f, NULL, regs, nregs, out, maxstmts, fileout, fileoutcap);
	fclose(f);
	return n;
}

int
as_parse_text(const char *name, const char *text, const TabReg *regs, int nregs,
	Stmt *out, int maxstmts, char *fileout, size_t fileoutcap)
{
	return parse_source(name, NULL, text, regs, nregs, out, maxstmts, fileout, fileoutcap);
}

/* How far an expression runs: up to a comma outside parentheses, strings
 * and character constants, or the end of the text. */
static size_t
exprspan(const char *p)
{
	size_t i;
	int depth = 0, quote = 0;

	for (i = 0; p[i]; i++) {
		if (quote) {
			if (p[i] == quote)
				quote = 0;
			continue;
		}
		if (p[i] == '"' || p[i] == '\'')
			quote = p[i];
		else if (p[i] == '(')
			depth++;
		else if (p[i] == ')')
			depth--;
		else if (p[i] == ',' && depth == 0)
			return i;
	}
	return i;
}

/* Copy src into dst, a bare `.` (the location, not a name or a character)
 * replaced by `here`. Returns 1 when one was replaced. */
static int
rewritedots(char *dst, size_t cap, const char *src, size_t len, const char *here)
{
	size_t i, k = 0, hlen = strlen(here);
	int quote = 0, replaced = 0;

	for (i = 0; i < len; i++) {
		if (quote) {
			if (k + 1 >= cap)
				die("expression too long");
			dst[k++] = src[i];
			if (src[i] == quote)
				quote = 0;
			continue;
		}
		if (src[i] == '"' || src[i] == '\'') {
			quote = src[i];
		} else if (src[i] == '.' && (i == 0 || !isidchar((unsigned char)src[i - 1])) &&
			   (i + 1 == len || !isidchar((unsigned char)src[i + 1]))) {
			if (k + hlen >= cap)
				die("expression too long");
			memcpy(dst + k, here, hlen);
			k += hlen;
			replaced = 1;
			continue;
		}
		if (k + 1 >= cap)
			die("expression too long");
		dst[k++] = src[i];
	}
	dst[k] = '\0';
	return replaced;
}

/* A new data statement of `kind` in `section`, carrying the line's
 * label when there is one (NULL: none). */
static Stmt *
newdata(Stmt *out, int *n, int maxstmts, int kind, int section, const char *label)
{
	Stmt *st;

	if (*n >= maxstmts)
		die("too many statements (max %d)", maxstmts);
	st = &out[(*n)++];
	st->kind = kind;
	st->lineno = g_lineno;
	st->section = section;
	st->label[0] = '\0';
	if (label != NULL)
		strcpy(st->label, label);
	st->nbytes = 0;
	st->quadaddend = 0;
	st->quadtarget[0] = '\0';
	return st;
}

/*
 * The constants of the file (`NAME = expr`, `.equ`/`.set NAME, expr`)
 * known before the first line, so one used above its definition (a
 * player's table of RAM addresses at the end of its source) is a
 * constant there too. Only a name defined once, outside .macro/.rept
 * bodies, with a value made of constants; a chain resolves in as many
 * rounds as it is long.
 */
enum { MaxPreConsts = 4096 };

static void
prescanconsts(FILE *f, const char *text)
{
	struct Pre {
		char name[MaxIdent];
		char expr[256];
		int lineno;
		int count;
		int done;
	} *pre;
	char line[1024], name[MaxIdent], *p, *c;
	int npre = 0, i, j, lineno = 0, body = 0, changed, phase = 0;
	long start = f ? ftell(f) : 0;

	pre = malloc(sizeof *pre * MaxPreConsts);
	if (pre == NULL)
		die("out of memory");
	while (nextline(f, &text, line, sizeof line)) {
		lineno++;
		for (c = line; *c; c++)
			if (*c == ';' || *c == '#' || (c[0] == '/' && (c[1] == '/' || c[1] == '*')) ||
			    *c == '\n' || *c == '\r') {
				*c = '\0';
				break;
			}
		p = skipws(line);
		if (!strncmp(p, ".phase", 6) && !isidchar((unsigned char)p[6])) {
			phase = 1;
			continue;
		}
		if (!strncmp(p, ".dephase", 8)) {
			phase = 0;
			continue;
		}
		if (phase && isidstart((unsigned char)*p)) {
			/* a label of .phase code: a number, wherever it is used */
			for (i = 0; isidchar((unsigned char)p[i]) && i < MaxIdent - 1; i++)
				name[i] = p[i];
			name[i] = '\0';
			if (*skipws(p + i) == ':' && skipws(p + i)[1] != ':')
				setdeferred(name, NULL, 0);
		}
		if (!strncmp(p, ".macro", 6) || !strncmp(p, ".rept", 5) || !strncmp(p, ".irp", 4)) {
			body++;
			continue;
		}
		if (!strncmp(p, ".endm", 5) || !strncmp(p, ".endr", 5)) {
			if (body > 0)
				body--;
			continue;
		}
		if (body || strchr(p, '\\') != NULL)
			continue;
		if (!strncmp(p, ".equ", 4) || !strncmp(p, ".set", 4)) {
			p = skipws(p + 4);
			if (!isidstart((unsigned char)*p))
				continue;
			for (i = 0; isidchar((unsigned char)p[i]) && i < MaxIdent - 1; i++)
				name[i] = p[i];
			name[i] = '\0';
			p = skipws(p + i);
			if (*p != ',')
				continue;
			p = skipws(p + 1);
		} else {
			if (!isidstart((unsigned char)*p))
				continue;
			for (i = 0; isidchar((unsigned char)p[i]) && i < MaxIdent - 1; i++)
				name[i] = p[i];
			name[i] = '\0';
			p = skipws(p + i);
			if (p[0] != '=' || p[1] == '=')
				continue;
			p = skipws(p + 1);
		}
		if (*p == '.' && !isidchar((unsigned char)p[1])) {
			/* `NAME = .`, `.+N`: a location; `. - label` and the
			 * like: a value that waits for the layout */
			char *q = skipws(p + 1);
			Zexpr x;

			if (!*q)
				continue;
			x.sym[0] = '\0';
			x.complex = 1;
			if (*q == '+' || *q == '-') {
				char *r = q;

				g_lineno = lineno;
				zx_or(&r, &x);
				if (*skipws(r))
					x.complex = 1;
			}
			if (!x.complex && !x.sym[0])
				continue;
		}
		for (j = 0; j < npre; j++)
			if (!strcmp(pre[j].name, name))
				break;
		if (j < npre) {
			pre[j].count++;
			continue;
		}
		if (npre == MaxPreConsts || strlen(p) >= sizeof pre[0].expr)
			continue;
		strcpy(pre[npre].name, name);
		strcpy(pre[npre].expr, p);
		pre[npre].lineno = lineno;
		pre[npre].count = 1;
		pre[npre].done = 0;
		npre++;
	}
	if (f)
		fseek(f, start, SEEK_SET);
	do {
		changed = 0;
		for (j = 0; j < npre; j++) {
			Zexpr x;
			long v;

			if (pre[j].count != 1 || pre[j].done || findconst(pre[j].name, &v))
				continue;
			p = pre[j].expr;
			g_lineno = pre[j].lineno;
			zx_or(&p, &x);
			if (x.complex || x.sym[0] || x.nsym[0] || *skipws(p))
				continue;
			setconst(pre[j].name, x.v);
			pre[j].done = 1;
			changed = 1;
		}
	} while (changed);
	/* the names of the values that wait for the layout, so that one
	 * used above its definition is taken for a number too: what is
	 * neither a constant nor another name for a place (symbol,
	 * symbol+N).  Naming one can turn another, defined from it, into
	 * one as well. */
	do {
		changed = 0;
		for (j = 0; j < npre; j++) {
			Zexpr x;
			long v;

			if (pre[j].count != 1 || pre[j].done || findconst(pre[j].name, &v) ||
			    finddeferred(pre[j].name) != NULL)
				continue;
			p = pre[j].expr;
			g_lineno = pre[j].lineno;
			if (*p == '.' && !isidchar((unsigned char)p[1]))
				x.complex = 1;	/* (kept above: it is not a location) */
			else {
				zx_or(&p, &x);
				if (*skipws(p))
					continue;	/* not an expression: the parse says so */
			}
			if (!x.complex && !(x.sym[0] && x.nsym[0]))
				continue;
			setdeferred(pre[j].name, NULL, 0);
			changed = 1;
		}
	} while (changed);
	free(pre);
}

static int
parse_source(const char *path, FILE *f, const char *text,
	const TabReg *regs, int nregs, Stmt *out, int maxstmts,
	char *fileout, size_t fileoutcap)
{
	char line[1024];
	int n = 0;
	int cursection = Obj6Code;	/* .data/.text switches this - default matches every .s file written before they existed */
	int norelax = 0;		/* `.relax off` in force */

	g_path = path;
	g_regs = regs;
	g_nregs = nregs;
	g_nmacros = 0;	/* the macros of this file only */
	g_ndeferred = 0;
	g_anon = 0;
	g_phase = 0;
	fb_reset();
	if (fileout != NULL && fileoutcap > 0)
		fileout[0] = '\0';

	prescanconsts(f, text);
	g_lineno = 0;
	while (nextline(f, &text, line, sizeof line)) {
		char *p = line;
		char *c;
		char label[MaxIdent];
		int haslabel = 0;

		g_lineno++;
		/* Strip line comments (; # //) and C block comments - not inside
		 * a "string" or a 'c' character constant. */
		for (c = line; *c; c++) {
			if (*c == '"') {
				for (c++; *c && *c != '"'; c++)
					if (*c == '\\' && c[1])
						c++;
				if (!*c)
					break;
				continue;
			}
			if (*c == '\'' && c[1] && c[1] != '\\' && c[2] == '\'') {
				c += 2;
				continue;
			}
			if (*c == '\'' && c[1] == '\\' && c[2] && c[3] == '\'') {
				c += 3;
				continue;
			}
			if (*c == ';' || *c == '#') {
				*c = '\0';
				break;
			}
			if (c[0] == '/' && c[1] == '/') {
				*c = '\0';
				break;
			}
			if (c[0] == '/' && c[1] == '*') {
				char *end = strstr(c + 2, "*/");
				if (end) {
					memmove(c, end + 2, strlen(end + 2) + 1);
					c--;
					continue;
				}
				*c = '\0';
				break;
			}
		}
		while (*p && (p[strlen(p) - 1] == '\n' || p[strlen(p) - 1] == '\r'))
			p[strlen(p) - 1] = '\0';

		p = skipws(p);
		if (!*p)
			continue;

		/*
		 * GAS local numeric labels: `1:` / `2:	insn` (musl memcpy.s).
		 * Digits are not isidstart, so handle them before the usual
		 * identifier-label path.
		 */
		if (isdigit((unsigned char)*p)) {
			char *save = p;
			size_t idn = 0;

			while (isdigit((unsigned char)*p)) {
				if (idn + 1 >= sizeof label)
					die("identifier too long");
				label[idn++] = *p++;
			}
			label[idn] = '\0';
			p = skipws(p);
			if (*p == ':') {
				fb_rewrite_def(label, sizeof label);
				haslabel = 1;
				p = skipws(p + 1);
				if (!*p) {
					if (n >= maxstmts)
						die("too many statements (max %d)", maxstmts);
					out[n].kind = STMT_LABEL;
					out[n].labeladd = 0;
					out[n].lineno = g_lineno;
					out[n].section = cursection;
					strcpy(out[n].label, label);
					n++;
					continue;
				}
			} else
				p = save;
		}

		/*
		 * `.`-prefixed identifiers are real, legitimate label names
		 * too (native.c's own synthetic globals - ".float0", ".s3",
		 * ...) - a real, confirmed bug found running the implementation against
		 * real compiler output: excluding a leading '.' here on the
		 * assumption "a directive line always starts with '.', so
		 * skip straight to directive dispatch" broke every such label
		 * (".float0:" read as the unknown directive ".float0" instead
		 * of a label definition). Read the identifier - isidchar()
		 * already allows '.' - and check for a trailing ':' FIRST;
		 * only a non-label ('.'-leading, no colon) falls through to
		 * the directive dispatch below, via the same `p = save` reset
		 * the "not actually a label" case already used.
		 */
		if (isidstart((unsigned char)*p) && !haslabel) {
			char *save = p;
			char *idp = p;
			size_t idn = 0;

			while (isidchar((unsigned char)*idp)) {
				if (idn + 1 >= sizeof label)
					die("identifier too long");
				label[idn++] = *idp++;
			}
			label[idn] = '\0';
			idp = skipws(idp);
			if (*idp == ':') {
				haslabel = 1;
				if (g_phase) {
					char text[1024], phys[MaxIdent];

					if (strlen(label) + sizeof PHASED >= sizeof phys)
						die("label '%s' too long", label);
					strcpy(phys, PHASED);
					strcat(phys, label);
					snprintf(text, sizeof text, "(%s)+(%s-%s)", g_phasebase, phys, g_phasestart);
					setdeferred(label, text, strlen(text));
					strcpy(label, phys);
				}
				p = skipws(idp + 1);
				if (!*p) {
					if (n >= maxstmts)
						die("too many statements (max %d)", maxstmts);
					out[n].kind = STMT_LABEL;
					out[n].labeladd = 0;
					out[n].lineno = g_lineno;
					out[n].section = cursection;
					strcpy(out[n].label, label);
					n++;
					continue;
				}
			} else if (*idp == '=' && idp[1] != '=') {
				/* NAME = expr: a constant; NAME = .+N: a label N
				 * bytes from the location */
				Zexpr x;

				p = skipws(idp + 1);
				if (*p == '.' && !isidchar((unsigned char)p[1])) {
					/* NAME = . / .+N / .-N: a label there */
					char *q = skipws(p + 1);
					int islabel = *q == '\0';

					x.v = 0;
					if (*q == '+' || *q == '-') {
						char *r = q;

						zx_or(&r, &x);
						islabel = !x.complex && !x.sym[0] && !*skipws(r);
					}
					if (islabel) {
						if (n >= maxstmts)
							die("too many statements (max %d)", maxstmts);
						out[n].kind = STMT_LABEL;
						out[n].labeladd = x.v;
						out[n].lineno = g_lineno;
						out[n].section = cursection;
						strcpy(out[n].label, label);
						n++;
						continue;
					}
				}
				{
					/* any other expression.  The place (`.`) in it
					 * becomes a label of its own, left here */
					char buf[1024], here[MaxIdent], *q;
					size_t len = strlen(p), i, k = 0;

					while (len > 0 && isspace((unsigned char)p[len - 1]))
						len--;
					here[0] = '\0';
					for (i = 0; i < len; i++) {
						if (p[i] == '.' && (i == 0 || !isidchar((unsigned char)p[i - 1])) &&
						    (i + 1 == len || !isidchar((unsigned char)p[i + 1]))) {
							if (!here[0]) {
								snprintf(here, sizeof here, "..here%d", g_anon++);
								if (n >= maxstmts)
									die("too many statements (max %d)", maxstmts);
								out[n].kind = STMT_LABEL;
								out[n].labeladd = 0;
								out[n].lineno = g_lineno;
								out[n].section = cursection;
								strcpy(out[n].label, here);
								n++;
							}
							if (k + strlen(here) + 1 >= sizeof buf)
								die("expression too long");
							strcpy(buf + k, here);
							k += strlen(here);
							continue;
						}
						if (k + 2 >= sizeof buf)
							die("expression too long");
						buf[k++] = p[i];
					}
					buf[k] = '\0';
					q = buf;
					zx_or(&q, &x);
					q = skipws(q);
					if (*q)
						die("unexpected '%c' after '%s = ...'", *q, label);
					if (x.complex || (x.sym[0] && x.nsym[0])) {
						/* worked out once the code is laid out */
						setdeferred(label, buf, k);
						continue;
					}
					if (x.sym[0]) {
						/* NAME = symbol or symbol+N: another name
						 * for that place (.set) */
						if (n >= maxstmts)
							die("too many statements (max %d)", maxstmts);
						out[n].kind = STMT_SET;
						out[n].lineno = g_lineno;
						out[n].quadaddend = x.v;
						strcpy(out[n].label, label);
						strcpy(out[n].quadtarget, x.sym);
						n++;
						continue;
					}
					setconst(label, x.v);
					/* (used above as a value still to come) */
					if (finddeferred(label) != NULL)
						setdeferred(label, buf, k);
				}
				continue;
			} else {
				p = save;
			}
		}

		if (*p == '.') {
			char dir[32];

			readtoken(&p, dir, sizeof dir);
			p = skipws(p);

			if (!strcmp(dir, ".phase")) {
				size_t len = strlen(p);

				if (g_phase)
					die(".phase inside .phase");
				while (len > 0 && isspace((unsigned char)p[len - 1]))
					len--;
				if (len == 0 || len >= sizeof g_phasebase)
					die(".phase needs the address the code will run at");
				memcpy(g_phasebase, p, len);
				g_phasebase[len] = '\0';
				if (hasdot(g_phasebase, len))
					die(".phase: '.' in the address");
				snprintf(g_phasestart, sizeof g_phasestart, "..phase%d", g_anon++);
				if (n >= maxstmts)
					die("too many statements (max %d)", maxstmts);
				out[n].kind = STMT_LABEL;
				out[n].labeladd = 0;
				out[n].lineno = g_lineno;
				out[n].section = cursection;
				strcpy(out[n].label, g_phasestart);
				n++;
				g_phase = 1;
				p += strlen(p);
			} else if (!strcmp(dir, ".dephase")) {
				if (!g_phase)
					die(".dephase without .phase");
				g_phase = 0;
			} else if (!strcmp(dir, ".data")) {
				cursection = Obj6Data;
			} else if (!strcmp(dir, ".text")) {
				cursection = Obj6Code;
			} else if (!strcmp(dir, ".bss")) {
				cursection = Obj6Bss;
			} else if (!strcmp(dir, ".init_array")) {
				cursection = Obj6Init;
			} else if (!strcmp(dir, ".fini_array")) {
				cursection = Obj6Fini;
			} else if (!strcmp(dir, ".section")) {
				char section[32];

				readtoken(&p, section, sizeof section);
				if (!strcmp(section, ".text")) cursection = Obj6Code;
				else if (!strcmp(section, ".data")) cursection = Obj6Data;
				else if (!strncmp(section, ".rodata", 7)) cursection = Obj6Rodata;
				else if (!strcmp(section, ".bss")) cursection = Obj6Bss;
				else if (!strncmp(section, ".init_array", 11)) cursection = Obj6Init;
				else if (!strncmp(section, ".fini_array", 11)) cursection = Obj6Fini;
				else {
					/* Metadata/debug sections have no runtime payload in Obj6. */
					p = "";
					continue;
				}
				p = "";
			} else if (!strcmp(dir, ".globl") || !strcmp(dir, ".global") ||
				   !strcmp(dir, ".weak")) {
				char name[MaxIdent];

				/* one name or a comma-separated list */
				for (;;) {
					readtoken(&p, name, sizeof name);
					if (!name[0])
						die("'%s' needs a symbol name", dir);
					if (n >= maxstmts)
						die("too many statements (max %d)", maxstmts);
					out[n].kind = !strcmp(dir, ".weak") ? STMT_WEAK : STMT_GLOBL;
					out[n].lineno = g_lineno;
					if (strlen(name) >= sizeof out[n].label)
						die("symbol name '%s' too long", name);
					strcpy(out[n].label, name);
					n++;
					p = skipws(p);
					if (*p != ',')
						break;
					p = skipws(p + 1);
				}
				if (*p && *p != ';' && *p != '#')
					die("unexpected '%c' after %s", *p, dir);
			} else if (!strcmp(dir, ".size") && sizeform(p, cursection, out, n, maxstmts)) {
				n++;
				p = "";
			} else if (!strcmp(dir, ".hidden") || !strcmp(dir, ".type") ||
				   !strcmp(dir, ".size") || !strcmp(dir, ".local") ||
				   !strcmp(dir, ".rodata") ||
				   !strcmp(dir, ".ident") ||
				   !strcmp(dir, ".cfi_startproc") || !strcmp(dir, ".cfi_endproc") ||
				   !strcmp(dir, ".cfi_def_cfa") || !strcmp(dir, ".cfi_offset") ||
				   !strcmp(dir, ".cfi_undefined") || !strcmp(dir, ".cfi_remember_state") ||
				   !strcmp(dir, ".cfi_restore_state") || !strcmp(dir, ".cfi_adjust_cfa_offset")) {
				/*
				 * musl's x86_64 .s uses .hidden/.type/@function/.size
				 * for ELF metadata. Static alef-ld does not need them
				 * yet - accept and skip the rest of the line.
				 */
				p = "";
			} else if (!strcmp(dir, ".set") || !strcmp(dir, ".equ")) {
				char name[MaxIdent], target[MaxIdent];
				Zexpr x;

				readtoken(&p, name, sizeof name);
				p = skipws(p);
				if (!name[0] || *p != ',')
					die("'%s' needs a name, a comma and a value or symbol", dir);
				p++;
				{
					char *start = skipws(p);

					zx_or(&p, &x);
					if (x.complex || (x.sym[0] && x.nsym[0])) {
						/* worked out once the code is laid out */
						if (hasdot(start, (size_t)(p - start)))
							die("'%s %s': '.' in an expression that waits for the layout", dir, name);
						setdeferred(name, start, (size_t)(p - start));
						p = skipws(p);
						if (*p)
							die("unexpected '%c' after '%s %s'", *p, dir, name);
						continue;
					}
					p = skipws(p);
					if (*p)
						die("unexpected '%c' after '%s %s'", *p, dir, name);
					if (!x.sym[0]) {
						/* a constant */
						setconst(name, x.v);
						if (finddeferred(name) != NULL)
							setdeferred(name, start, strlen(start));
						continue;
					}
				}
				strcpy(target, x.sym);
				if (n >= maxstmts)
					die("too many statements (max %d)", maxstmts);
				out[n].kind = STMT_SET;
				out[n].lineno = g_lineno;
				out[n].quadaddend = x.v;
				strcpy(out[n].label, name);
				strcpy(out[n].quadtarget, target);
				n++;
			} else if (!strcmp(dir, ".zero") || !strcmp(dir, ".space") || !strcmp(dir, ".skip")) {
				Stmt *st;
				long amount = readint(&p);
				if (amount < 0)
					die("%s size must not be negative", dir);
				if (n >= maxstmts)
					die("too many statements (max %d)", maxstmts);
				st = &out[n++];
				st->kind = STMT_SPACE;
				st->lineno = g_lineno;
				st->section = cursection;
				st->amount = amount;
				st->label[0] = '\0';
				st->quadtarget[0] = '\0';
				st->bytes[0] = 0;
				if (haslabel)
					strcpy(st->label, label);
				p = skipws(p);
				if (*p)
					die("unexpected '%c' after %s size", *p, dir);
			} else if (!strcmp(dir, ".align") || !strcmp(dir, ".p2align") ||
				   !strcmp(dir, ".balign")) {
				/* .align/.balign N[, fill]: pad to a multiple of N.
				 * .p2align's N is the exponent. The fill defaults to 0. */
				Stmt *st;
				Zexpr fill;
				long amount = readint(&p);
				if (!strcmp(dir, ".p2align")) {
					if (amount < 0 || amount >= 31)
						die(".p2align exponent must be between 0 and 30");
					amount = 1L << amount;
				}
				if (amount <= 0 || (amount & (amount - 1)) != 0)
					die("%s requires a positive power-of-two alignment", dir);
				if (amount > 4096)
					die("%s alignment exceeds 4096 bytes", dir);
				if (n >= maxstmts)
					die("too many statements (max %d)", maxstmts);
				st = &out[n++];
				st->kind = STMT_ALIGN;
				st->lineno = g_lineno;
				st->section = cursection;
				st->amount = amount;
				st->bytes[0] = 0;
				st->label[0] = '\0';
				if (haslabel)
					strcpy(st->label, label);
				p = skipws(p);
				if (*p == ',') {
					p = skipws(p + 1);
					zx_expr(&p, &fill);
					if (fill.sym[0] || fill.v < 0 || fill.v > 255)
						die("%s fill must be a byte value", dir);
					st->bytes[0] = (unsigned char)fill.v;
					p = skipws(p);
				}
				if (*p)
					die("unexpected '%c' after %s", *p, dir);
			} else if (!strcmp(dir, ".file")) {
				/*
				 * DWARF's compile-unit filename (STMT_LOC's own note
				 * in parse.h has the full story) - alef-cc's riscv64
				 * backend only ever emits the bare `.file "path"`
				 * form (no leading file-number, unlike real GNU as -
				 * this project's whole DWARF model is one file per
				 * compile unit, objfmt/dwarf.c's own "v1 - simplicity
				 * over size" note). Anything else (no quoted string
				 * at all, or a real GNU-numbered `.file N "name"`)
				 * degrades to the exact same "accept and skip the
				 * rest of the line" behavior `.file` already had
				 * before this captured anything - never a parse
				 * error, so no existing input (hand-written or
				 * GCC-emitted) can regress.
				 */
				if (*p == '"') {
					unsigned char buf[1024];
					int len = readstring(&p, buf, (int)sizeof buf - 1);

					if (fileout != NULL && fileoutcap > 0 && (size_t)len < fileoutcap) {
						memcpy(fileout, buf, (size_t)len);
						fileout[len] = '\0';
					}
				}
				p = "";
			} else if (!strcmp(dir, ".loc")) {
				/*
				 * The ORIGINAL .l source line the following
				 * instruction(s) came from (STMT_LOC's own note in
				 * parse.h) - alef-cc's riscv64 backend only ever
				 * emits `.loc N` (a bare integer): unlike `.file`,
				 * this directive never existed here before (any real
				 * input using it already died with "unknown
				 * directive" pre-existing this change), so there is
				 * no backward-compatibility need to also tolerate
				 * real GNU as's numbered `.loc fileno line ...` form.
				 */
				if (n >= maxstmts)
					die("too many statements (max %d)", maxstmts);
				out[n].kind = STMT_LOC;
				out[n].lineno = g_lineno;
				out[n].section = cursection;
				out[n].srcline = readint(&p);
				n++;
				p = skipws(p);
				if (*p)
					die("unexpected '%c' after .loc line number", *p);
			} else if (!strcmp(dir, ".byte")) {
				Stmt *st;

				if (n >= maxstmts)
					die("too many statements (max %d)", maxstmts);
				st = &out[n++];
				st->kind = STMT_BYTES;
				st->lineno = g_lineno;
				st->section = cursection;
				st->label[0] = '\0';
				if (haslabel)
					strcpy(st->label, label);
				st->nbytes = 0;
				for (;;) {
					long v = readint(&p);
					if (st->nbytes >= MaxDirectiveBytes)
						die(".byte: too many bytes on one line (max %d)", MaxDirectiveBytes);
					st->bytes[st->nbytes++] = (unsigned char)v;
					p = skipws(p);
					if (*p != ',')
						break;
					p = skipws(p + 1);
				}
				if (*p)
					die("unexpected '%c' after .byte list", *p);
			} else if (!strcmp(dir, ".word") || !strcmp(dir, ".quad")) {
				Stmt *st;
				char name[MaxIdent];

				if (n >= maxstmts)
					die("too many statements (max %d)", maxstmts);
				st = &out[n++];
				st->kind = !strcmp(dir, ".word") ? STMT_WORD : STMT_QUAD;
				st->lineno = g_lineno;
				st->section = cursection;
				st->label[0] = '\0';
				if (haslabel)
					strcpy(st->label, label);
				readtoken(&p, name, sizeof name);
				if (!name[0])
					die("%s needs a symbol name", dir);
				st->quadaddend = 0;
				p = skipws(p);
				if (*p == '+' || *p == '-')
					st->quadaddend = readint(&p); /* readint() reads its own sign */
				if (strlen(name) >= sizeof st->quadtarget)
					die("symbol name '%s' too long", name);
				strcpy(st->quadtarget, name);
				p = skipws(p);
				if (*p)
					die("unexpected '%c' after .quad operand", *p);
			} else if (!strcmp(dir, ".ascii") || !strcmp(dir, ".asciz") || !strcmp(dir, ".string")) {
				/* `.ascii "a", "b"`; .asciz/.string end each string with a NUL */
				Stmt *st;
				int z = strcmp(dir, ".ascii") != 0;

				if (n >= maxstmts)
					die("too many statements (max %d)", maxstmts);
				st = &out[n++];
				st->kind = STMT_BYTES;
				st->lineno = g_lineno;
				st->section = cursection;
				st->label[0] = '\0';
				if (haslabel)
					strcpy(st->label, label);
				st->nbytes = 0;
				for (;;) {
					st->nbytes += readstring(&p, st->bytes + st->nbytes, MaxDirectiveBytes - st->nbytes);
					if (z) {
						if (st->nbytes >= MaxDirectiveBytes)
							die("%s string too long", dir);
						st->bytes[st->nbytes++] = 0;
					}
					p = skipws(p);
					if (*p != ',')
						break;
					p = skipws(p + 1);
				}
				if (*p)
					die("unexpected '%c' after %s string", *p, dir);
			} else if (!strcmp(dir, ".rept")) {
				/* `.rept N` ... `.endr` (see g_replay) */
				Zexpr x;
				char body[1 << 14], *q;
				size_t blen = 0, k, total;
				int depth = 1, startline = g_lineno;
				char *rep;

				zx_expr(&p, &x);
				if (x.sym[0] || x.v < 0)
					die(".rept needs a non-negative constant count");
				while (nextline(f, &text, line, sizeof line)) {
					g_lineno++;
					q = skipws(line);
					if (!strncmp(q, ".rept", 5) && (q[5] == 0 || isspace((unsigned char)q[5])))
						depth++;
					else if (!strncmp(q, ".endr", 5) && (q[5] == 0 || isspace((unsigned char)q[5])) &&
						 --depth == 0)
						break;
					k = strlen(line);
					if (k > 0 && line[k - 1] != '\n')
						line[k++] = '\n';
					if (blen + k >= sizeof body)
						die(".rept body too long");
					memcpy(body + blen, line, k);
					blen += k;
				}
				if (depth != 0) {
					g_lineno = startline;
					die(".rept without .endr");
				}
				total = blen * (size_t)x.v + (g_replay ? g_replaylen - g_replaypos : 0);
				rep = malloc(total + 1);
				if (rep == NULL)
					die("out of memory");
				for (k = 0; k < (size_t)x.v; k++)
					memcpy(rep + k * blen, body, blen);
				if (g_replay) {
					memcpy(rep + blen * (size_t)x.v, g_replay + g_replaypos, g_replaylen - g_replaypos);
					free(g_replay);
				}
				g_replay = rep;
				g_replaypos = 0;
				g_replaylen = total;
				p = "";
			} else if (!strcmp(dir, ".endr")) {
				die("'.endr' without .rept");
			} else if (!strcmp(dir, ".macro")) {
				/* `.macro name [param[, param...]]` ... `.endm` (see Macro) */
				Macro *m;
				char *q, *body = NULL;
				size_t blen = 0, bcap = 0, k;
				int depth = 1, startline = g_lineno;

				if (g_nmacros >= MaxMacros)
					die("too many macros (max %d)", MaxMacros);
				m = &g_macros[g_nmacros];
				readtoken(&p, m->name, sizeof m->name);
				if (!m->name[0])
					die(".macro needs a name");
				if (findmacro(m->name))
					die("macro '%s' redefined", m->name);
				m->nparam = 0;
				for (p = skipws(p); *p; p = skipws(p)) {
					if (*p == ',') {
						p++;
						continue;
					}
					if (m->nparam >= MaxMacroParams)
						die("macro '%s': too many parameters", m->name);
					readtoken(&p, m->param[m->nparam], sizeof m->param[0]);
					if (!m->param[m->nparam][0])
						die("macro '%s': bad parameter at '%s'", m->name, p);
					m->nparam++;
				}
				while (nextline(f, &text, line, sizeof line)) {
					g_lineno++;
					q = skipws(line);
					if (!strncmp(q, ".macro", 6) && (q[6] == 0 || isspace((unsigned char)q[6])))
						depth++;
					else if (!strncmp(q, ".endm", 5) && (q[5] == 0 || isspace((unsigned char)q[5])) &&
						 --depth == 0)
						break;
					k = strlen(line);
					if (blen + k + 2 >= bcap && (body = realloc(body, bcap = (blen + k) * 2 + 256)) == NULL)
						die("out of memory");
					memcpy(body + blen, line, k);
					blen += k;
					if (k > 0 && line[k - 1] != '\n')
						body[blen++] = '\n';
				}
				if (depth != 0) {
					g_lineno = startline;
					die(".macro without .endm");
				}
				m->body = body ? body : calloc(1, 1);
				m->len = blen;
				g_nmacros++;
				p = "";
			} else if (!strcmp(dir, ".endm")) {
				die("'.endm' without .macro");
			} else if (!strcmp(dir, ".include")) {
				/* `.include "file"`: its lines here, the file found from
				 * the current directory, next to this source, or in a -I
				 * directory */
				unsigned char name[512];
				char path[1024];
				FILE *inc;
				char *buf = NULL;
				long len;
				int k;

				k = readstring(&p, name, (int)sizeof name - 1);
				name[k] = '\0';
				p = skipws(p);
				if (*p)
					die("unexpected '%c' after .include", *p);
				inc = openinclude((char *)name, path, sizeof path);
				if (inc == NULL)
					die("cannot open '%s' for .include", (char *)name);
				fseek(inc, 0, SEEK_END);
				len = ftell(inc);
				fseek(inc, 0, SEEK_SET);
				if (len < 0 || (buf = malloc((size_t)len + 2)) == NULL)
					die("cannot read '%s'", (char *)name);
				len = (long)fread(buf, 1, (size_t)len, inc);
				fclose(inc);
				if (len > 0 && buf[len - 1] != '\n')
					buf[len++] = '\n';
				replaybefore(buf, (size_t)len);
				free(buf);
				p = "";
			} else if (!strcmp(dir, ".incbin")) {
				/* `.incbin "file"[, skip[, count]]`: the bytes of the
				 * file, from skip (0 if omitted) for count bytes (the
				 * rest of the file if count is omitted or 0). Found
				 * like .include. */
				unsigned char name[512];
				char path[1024];
				FILE *inc;
				unsigned char *buf;
				Zexpr num;
				long filelen, skip = 0, count = 0, i;
				int k;
				Stmt *st = NULL;

				k = readstring(&p, name, (int)sizeof name - 1);
				name[k] = '\0';
				p = skipws(p);
				if (*p == ',') {
					p = skipws(p + 1);
					zx_expr(&p, &num);
					if (num.sym[0])
						die(".incbin skip must be a constant");
					skip = num.v;
					p = skipws(p);
					if (*p == ',') {
						p = skipws(p + 1);
						zx_expr(&p, &num);
						if (num.sym[0])
							die(".incbin count must be a constant");
						count = num.v;
						p = skipws(p);
					}
				}
				if (*p)
					die("unexpected '%c' after .incbin", *p);
				inc = openinclude((char *)name, path, sizeof path);
				if (inc == NULL)
					die("cannot open '%s' for .incbin", (char *)name);
				if (fseek(inc, 0, SEEK_END) != 0 || (filelen = ftell(inc)) < 0)
					die("cannot read '%s'", (char *)name);
				if (skip < 0 || count < 0 || skip > filelen ||
				    (count != 0 && skip + count > filelen))
					die(".incbin skip %ld or count %ld invalid for '%s' (%ld bytes)",
						skip, count, (char *)name, filelen);
				if (count == 0)
					count = filelen - skip;
				if (count == 0) {
					fclose(inc);
					if (haslabel)
						newdata(out, &n, maxstmts, STMT_LABEL, cursection, label);
					p = "";
				} else if (fseek(inc, skip, SEEK_SET) != 0 ||
					   (buf = malloc((size_t)count)) == NULL) {
					die("cannot read '%s'", (char *)name);
				} else {
					if ((long)fread(buf, 1, (size_t)count, inc) != count)
						die("cannot read '%s'", (char *)name);
					fclose(inc);
					for (i = 0; i < count; i++) {
						if (st == NULL || st->nbytes >= MaxDirectiveBytes)
							st = newdata(out, &n, maxstmts, STMT_BYTES,
								cursection, haslabel ? label : NULL);
						haslabel = 0;
						st->bytes[st->nbytes++] = buf[i];
					}
					free(buf);
					p = "";
				}
			} else if (!strcmp(dir, ".relax")) {
				/*
				 * `.relax off`: the jumps that follow stay as written,
				 * until `.relax on` - hand-written code whose layout
				 * counts (a table of JPs), inside code whose jumps the
				 * assembler may shorten (the compiler's, .RELAX).
				 */
				char onoff[8];

				readtoken(&p, onoff, sizeof onoff);
				if (!strcmp(onoff, "off"))
					norelax = 1;
				else if (!strcmp(onoff, "on"))
					norelax = 0;
				else
					die(".relax needs 'on' or 'off'");
				p = skipws(p);
				if (*p)
					die("unexpected '%c' after .relax", *p);
			} else if (!strcmp(dir, ".db") || !strcmp(dir, ".defb") ||
				   !strcmp(dir, ".dw") || !strcmp(dir, ".defw")) {
				/*
				 * The Zilog data directives: .db bytes and strings,
				 * .dw little-endian words - a constant, or a symbol
				 * plus a constant (a .word slot of its own).
				 */
				int words = dir[2] == 'w' || dir[4] == 'w';
				Stmt *st = NULL;
				Zexpr x;

				for (;;) {
					p = skipws(p);
					if (!words && *p == '"') {
						unsigned char s[MaxDirectiveBytes];
						int k, len = readstring(&p, s, MaxDirectiveBytes);

						for (k = 0; k < len; k++) {
							if (st == NULL || st->kind != STMT_BYTES ||
							    st->nbytes >= MaxDirectiveBytes)
								st = newdata(out, &n, maxstmts, STMT_BYTES,
									cursection, haslabel ? label : NULL);
							haslabel = 0;
							st->bytes[st->nbytes++] = s[k];
						}
					} else {
						/* `.` is this item's address: a label left
						 * here, as `.ds` does for its size */
						char raw[1024], rew[1024], here[MaxIdent], *ep;
						size_t span = exprspan(p);

						if (span >= sizeof raw)
							die("expression too long");
						memcpy(raw, p, span);
						raw[span] = '\0';
						snprintf(here, sizeof here, "..here%d", g_anon);
						if (rewritedots(rew, sizeof rew, raw, span, here)) {
							Stmt *dot;

							g_anon++;
							dot = newdata(out, &n, maxstmts, STMT_LABEL,
								cursection, here);
							dot->labeladd = 0;
							ep = rew;
						} else
							ep = raw;
						zx_expr(&ep, &x);
						if (*skipws(ep))
							die("unexpected '%c' in expression", *skipws(ep));
						p += span;
						if (x.nsym[0]) {
							st = newdata(out, &n, maxstmts, STMT_DIFF,
								cursection, haslabel ? label : NULL);
							strcpy(st->quadtarget, x.sym);
							strcpy(st->quadsub, x.nsym);
							st->quadaddend = x.v;
							st->amount = words ? 2 : 1;
							haslabel = 0;
							goto next_item;
						}
						if (x.sym[0] && !words)
							die("%s: '%s' is an address, not a byte", dir, x.sym);
						if (x.sym[0]) {
							st = newdata(out, &n, maxstmts, STMT_WORD,
								cursection, haslabel ? label : NULL);
							strcpy(st->quadtarget, x.sym);
							st->quadaddend = x.v;
						} else {
							if (st == NULL || st->kind != STMT_BYTES ||
							    st->nbytes + 2 > MaxDirectiveBytes)
								st = newdata(out, &n, maxstmts, STMT_BYTES,
									cursection, haslabel ? label : NULL);
							st->bytes[st->nbytes++] = (unsigned char)x.v;
							if (words)
								st->bytes[st->nbytes++] = (unsigned char)(x.v >> 8);
						}
						haslabel = 0;
					}
				next_item:
					p = skipws(p);
					if (*p != ',')
						break;
					p++;
				}
				if (*p)
					die("unexpected '%c' after %s list", *p, dir);
			} else if (!strcmp(dir, ".ds") || !strcmp(dir, ".defs")) {
				/* .ds N[, fill]: N bytes, zero or fill.  N may count from the place
				 * itself - `.ds 0x78-(.-start)`, up to offset 0x78
				 * from start - and is then worked out as the code
				 * is laid out, a label left here standing for `.` */
				Stmt *st;
				Zexpr x;
				char buf[1024], here[MaxIdent], *q;
				size_t len = strlen(p), i, k = 0;
				long fill = 0;
				int depth = 0;

				while (len > 0 && isspace((unsigned char)p[len - 1]))
					len--;
				/* `, fill`: the byte the space is filled with */
				for (i = 0; i < len; i++) {
					if (p[i] == '(')
						depth++;
					else if (p[i] == ')')
						depth--;
					else if (p[i] == ',' && depth == 0) {
						char *f = p + i + 1;
						Zexpr fx;

						zx_expr(&f, &fx);
						if (fx.sym[0] || fx.v < -128 || fx.v > 255 || *skipws(f))
							die("%s fill must be a byte value", dir);
						fill = fx.v;
						len = i;
						while (len > 0 && isspace((unsigned char)p[len - 1]))
							len--;
						break;
					}
				}
				here[0] = '\0';
				for (i = 0; i < len; i++) {
					if (p[i] == '.' && (i == 0 || !isidchar((unsigned char)p[i - 1])) &&
					    (i + 1 == len || !isidchar((unsigned char)p[i + 1]))) {
						if (!here[0]) {
							snprintf(here, sizeof here, "..here%d", g_anon++);
							st = newdata(out, &n, maxstmts, STMT_LABEL, cursection, here);
							st->labeladd = 0;
						}
						if (k + strlen(here) + 1 >= sizeof buf)
							die("expression too long");
						strcpy(buf + k, here);
						k += strlen(here);
						continue;
					}
					if (k + 2 >= sizeof buf)
						die("expression too long");
					buf[k++] = p[i];
				}
				buf[k] = '\0';
				q = buf;
				zx_or(&q, &x);
				if (*skipws(q))
					die("unexpected '%c' after %s size", *skipws(q), dir);
				st = newdata(out, &n, maxstmts, STMT_SPACE, cursection,
					haslabel ? label : NULL);
				st->bytes[0] = (unsigned char)fill;
				if (x.complex || x.nsym[0]) {
					st->amount = 0;
					strcpy(st->quadtarget, setdeferred(NULL, buf, k));
				} else {
					if (x.sym[0] || x.v < 0)
						die("%s needs a non-negative constant size", dir);
					st->amount = x.v;
				}
				p += strlen(p);
			} else if (!strcmp(dir, ".org")) {
				/* .org N[, fill]: offset N of this section */
				Stmt *st;
				Zexpr x, fill;

				zx_expr(&p, &x);
				if (x.sym[0] || x.v < 0)
					die(".org needs a non-negative constant offset");
				fill.v = 0;
				p = skipws(p);
				if (*p == ',') {
					p = skipws(p + 1);
					zx_expr(&p, &fill);
					if (fill.sym[0] || fill.v < -128 || fill.v > 255)
						die(".org fill must be a byte value");
				}
				st = newdata(out, &n, maxstmts, STMT_ORG, cursection,
					haslabel ? label : NULL);
				st->amount = x.v;
				st->bytes[0] = (unsigned char)fill.v;
				p = skipws(p);
				if (*p)
					die("unexpected '%c' after .org", *p);
			} else {
				die("unknown directive '%s'", dir);
			}
			continue;
		}

		{
			char *q = p;
			char name[MaxIdent];
			Macro *m;

			readtoken(&q, name, sizeof name);
			if ((m = findmacro(name)) != NULL) {
				/* a macro use: its label first, then its lines */
				if (haslabel) {
					if (n >= maxstmts)
						die("too many statements (max %d)", maxstmts);
					out[n].kind = STMT_LABEL;
					out[n].labeladd = 0;
					out[n].lineno = g_lineno;
					out[n].section = cursection;
					strcpy(out[n].label, label);
					n++;
				}
				expandmacro(m, q);
				continue;
			}
		}

		{
			Stmt *st;
			char mnem[32];

			if (n >= maxstmts)
				die("too many statements (max %d)", maxstmts);
			st = &out[n++];
			st->kind = STMT_INSN;
			st->lineno = g_lineno;
			st->section = cursection;
			st->label[0] = '\0';
			if (haslabel)
				strcpy(st->label, label);

			readtoken(&p, mnem, sizeof mnem);
			if (!mnem[0])
				die("expected a mnemonic");
			if (strlen(mnem) >= sizeof st->mnemonic)
				die("mnemonic '%s' too long", mnem);
			strcpy(st->mnemonic, mnem);

			st->noperands = 0;
			p = skipws(p);
			/*
			 * `rep movsb` / `lock cmpxchg ...` on one line (musl
			 * memmove.s, att_cmpxchg.s uses a newline). Emit the
			 * prefix as its own 0-operand insn, then parse the
			 * rest of the line as the following instruction.
			 */
			if ((!strcmp(mnem, "rep") || !strcmp(mnem, "repe") ||
			     !strcmp(mnem, "repz") || !strcmp(mnem, "repne") ||
			     !strcmp(mnem, "repnz") || !strcmp(mnem, "lock")) && *p) {
				st->att = 0;
				/* prefix stmt already recorded; fall through to another insn */
				if (n >= maxstmts)
					die("too many statements (max %d)", maxstmts);
				st = &out[n++];
				st->kind = STMT_INSN;
				st->lineno = g_lineno;
				st->section = cursection;
				st->label[0] = '\0';
				readtoken(&p, mnem, sizeof mnem);
				if (!mnem[0])
					die("expected a mnemonic after prefix");
				if (strlen(mnem) >= sizeof st->mnemonic)
					die("mnemonic '%s' too long", mnem);
				strcpy(st->mnemonic, mnem);
				st->noperands = 0;
				p = skipws(p);
			}
			st->norelax = norelax;
			for (c = st->mnemonic; *c; c++)
				*c = (char)tolower((unsigned char)*c);
			st->att = *p && isattoperand(p);
			/* `.` in an operand is the place of this instruction: it
			 * stands for the label of the instruction, which gets one
			 * when it has none */
			if (!st->att) {
				static char dotbuf[1024];
				size_t i, k = 0, len = strlen(p);
				int dots = 0;
				char quote = 0;

				for (i = 0; i < len; i++) {
					if (quote) {
						if (p[i] == quote)
							quote = 0;
					} else if (p[i] == '"' || p[i] == '\'') {
						quote = p[i];
					} else if (p[i] == '.' && (i == 0 || !isidchar((unsigned char)p[i - 1])) &&
					    !isidchar((unsigned char)p[i + 1])) {
						if (!st->label[0])
							snprintf(st->label, sizeof st->label, "..here%d", g_anon++);
						if (k + strlen(st->label) + 1 >= sizeof dotbuf)
							die("operand too long");
						strcpy(dotbuf + k, st->label);
						k += strlen(st->label);
						dots = 1;
						continue;
					}
					if (k + 2 >= sizeof dotbuf)
						die("operand too long");
					dotbuf[k++] = p[i];
				}
				if (dots) {
					dotbuf[k] = '\0';
					p = dotbuf;
				}
			}
			while (*p) {
				if (st->noperands >= MaxOperands)
					die("too many operands (max %d)", MaxOperands);
				memset(&st->operands[st->noperands], 0, sizeof st->operands[0]);
				if (st->att)
					parseoperand_att(&p, &st->operands[st->noperands++]);
				else
					parseoperand(&p, &st->operands[st->noperands++]);
				p = skipws(p);
				if (*p == ',') {
					p = skipws(p + 1);
					continue;
				}
				if (*p)
					die("unexpected '%c' after operand", *p);
			}
			if (st->att) {	/* AT&T is source,dest: the tables are dest,source */
				int a, b;
				Operand tmp;

				for (a = 0, b = st->noperands - 1; a < b; a++, b--) {
					tmp = st->operands[a];
					st->operands[a] = st->operands[b];
					st->operands[b] = tmp;
				}
			}
		}
	}

	if (g_phase)
		die(".phase without .dephase");
	/* a relative jump to a label of .phase code aims at the place the
	 * label is, not at the number it stands for */
	{
		int i, k;

		for (i = 0; i < n; i++) {
			Stmt *st = &out[i];

			if (st->kind != STMT_INSN || (strncmp(st->mnemonic, "jr", 2) != 0 &&
			    strncmp(st->mnemonic, "djnz", 4) != 0))
				continue;
			for (k = 0; k < st->noperands; k++) {
				Operand *op = &st->operands[k];
				char phys[MaxIdent];
				int j;

				if (op->kind != OP_LABEL || strcmp(op->sublabel, AS_ABSZERO) != 0 ||
				    strlen(op->u.label) + sizeof PHASED >= sizeof phys)
					continue;
				strcpy(phys, PHASED);
				strcat(phys, op->u.label);
				for (j = 0; j < n; j++)
					if (out[j].label[0] && !strcmp(out[j].label, phys))
						break;
				if (j == n)
					continue;
				strcpy(op->u.label, phys);
				op->sublabel[0] = '\0';
			}
		}
	}
	return n;
}
