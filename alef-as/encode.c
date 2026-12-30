#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "encode.h"
#include "roles.h"

enum { MaxSyms = 65536 };

typedef struct {
	char name[MaxIdent];
	long offset;
	int section;	/* Obj6Code, Obj6Data, or Obj6Bss */
	int defined;
	int global;	/* .globl'd (real assembler default: local unless exported - v1 used
			 * to make every label global, see the corresponding component's own History) */
	int weak;	/* .weak: a definition another, strong one replaces */
	long size;	/* .size name, .-name; 0: unknown */
} Sym;

/* Heap, allocated on first use: two static arrays this size (~11 MB) would
 * blow the native backend's own 1 MB data-segment limit when the
 * assembler is self-hosted into alef-cc (Makefile.alef). */
static Sym *g_syms;
static int g_nsyms;

enum { MaxRelocs = 65536 };
static Obj6Reloc *g_relocs;
static int g_nrelocs;

static const TabArchitecture *g_arch;
static const TabCpu *g_cpu;	/* NULL: every class */

void
as_setcpu(const TabCpu *cpu)
{
	g_cpu = cpu;
}

static void
die(int lineno, const char *fmt, ...)
{
	va_list ap;

	fprintf(stderr, "line %d: error: ", lineno);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
	exit(1);
}

static Sym *
findsym(const char *name)
{
	int i;

	for (i = 0; i < g_nsyms; i++)
		if (!strcmp(g_syms[i].name, name))
			return &g_syms[i];
	return NULL;
}

/*
 * The expressions that wait for the layout (parse.h): worked out here,
 * when the first statement asks, from the offsets the labels have by
 * then.  A label is an address in its section, and only this is done
 * with one: add or take a number, take another label of its section (a
 * number again).  Everything else - times, divided, shifts, bits - is for
 * numbers.  The result has to be a number.
 */
typedef struct {
	long v;
	int sec;	/* -1: a number; else the section v is an offset in */
} DVal;

enum { MaxDeferredDepth = 32 };
static struct {
	char name[MaxIdent];
	long v;
} *g_dvals;
static int g_ndvals, g_dvalcap, g_ddepth;
static int g_dlayout;	/* while the code is laid out: nothing is kept, the
			 * labels still move from one round to the next */
static const char *g_dp;
static int g_dline;

static DVal dv_or(void);
static int deferredvalue(const char *name, long *v);

static void
dv_ws(void)
{
	while (*g_dp == ' ' || *g_dp == '\t')
		g_dp++;
}

static void
dv_numbers(DVal a, DVal b, const char *op)
{
	if (a.sec >= 0 || b.sec >= 0)
		die(g_dline, "'%s' applied to an address: only a number, or the distance of two labels", op);
}

static DVal
dv_primary(void)
{
	DVal d = { 0, -1 };
	char tok[MaxIdent];
	size_t n = 0;
	const Sym *s;

	dv_ws();
	if (*g_dp == '(') {
		g_dp++;
		d = dv_or();
		dv_ws();
		if (*g_dp != ')')
			die(g_dline, "missing ')' in expression");
		g_dp++;
		return d;
	}
	if (*g_dp == '\'' && g_dp[1] && g_dp[2] == '\'') {
		d.v = (unsigned char)g_dp[1];
		g_dp += 3;
		return d;
	}
	if (!isalnum((unsigned char)*g_dp) && *g_dp != '_' && *g_dp != '.')
		die(g_dline, "expected an operand in an expression");
	while (isalnum((unsigned char)*g_dp) || *g_dp == '_' || *g_dp == '.') {
		if (n + 1 >= sizeof tok)
			die(g_dline, "name too long in an expression");
		tok[n++] = *g_dp++;
	}
	tok[n] = '\0';
	if (isdigit((unsigned char)tok[0])) {
		if (!as_number(tok, &d.v))
			die(g_dline, "bad number '%s'", tok);
		return d;
	}
	if (!strcmp(tok, AS_ABSZERO) || as_constant(tok, &d.v) || deferredvalue(tok, &d.v))
		return d;
	s = findsym(tok);
	if (s == NULL || !s->defined)
		die(g_dline, "'%s' in an expression: not a constant, nor a label of this file", tok);
	d.v = s->offset;
	d.sec = s->section;
	return d;
}

static DVal
dv_unary(void)
{
	DVal d;
	int op;

	dv_ws();
	if (*g_dp != '-' && *g_dp != '+' && *g_dp != '~')
		return dv_primary();
	op = *g_dp++;
	d = dv_unary();
	if (op != '+') {
		dv_numbers(d, d, op == '-' ? "-" : "~");
		d.v = op == '-' ? -d.v : ~d.v;
	}
	return d;
}

static DVal
dv_mul(void)
{
	DVal d = dv_unary(), e;
	int op;

	for (;;) {
		dv_ws();
		if (*g_dp != '*' && *g_dp != '/' && *g_dp != '%')
			return d;
		op = *g_dp++;
		e = dv_unary();
		dv_numbers(d, e, op == '*' ? "*" : op == '/' ? "/" : "%");
		if (op != '*' && e.v == 0)
			die(g_dline, "division by zero in an expression");
		d.v = op == '*' ? d.v * e.v : op == '/' ? d.v / e.v : d.v % e.v;
	}
}

static DVal
dv_add(void)
{
	DVal d = dv_mul(), e;
	int op;

	for (;;) {
		dv_ws();
		if (*g_dp != '+' && *g_dp != '-')
			return d;
		op = *g_dp++;
		e = dv_mul();
		if (op == '+') {
			if (d.sec >= 0 && e.sec >= 0)
				die(g_dline, "two addresses added in an expression");
			if (e.sec >= 0)
				d.sec = e.sec;
			d.v += e.v;
		} else {
			if (e.sec >= 0) {
				if (d.sec != e.sec)
					die(g_dline, "an address taken from a number, or from one of another section");
				d.sec = -1;
			}
			d.v -= e.v;
		}
	}
}

static DVal
dv_shift(void)
{
	DVal d = dv_add(), e;
	int left;

	for (;;) {
		dv_ws();
		if (!((g_dp[0] == '<' && g_dp[1] == '<') || (g_dp[0] == '>' && g_dp[1] == '>')))
			return d;
		left = *g_dp == '<';
		g_dp += 2;
		e = dv_add();
		dv_numbers(d, e, left ? "<<" : ">>");
		d.v = left ? d.v << e.v : d.v >> e.v;
	}
}

static DVal
dv_bits(int level)
{
	static const char ops[] = "&^|";
	DVal d = level == 0 ? dv_shift() : dv_bits(level - 1), e;
	char name[2] = { ops[level], 0 };

	for (;;) {
		dv_ws();
		if (*g_dp != ops[level])
			return d;
		g_dp++;
		e = level == 0 ? dv_shift() : dv_bits(level - 1);
		dv_numbers(d, e, name);
		d.v = level == 0 ? (d.v & e.v) : level == 1 ? (d.v ^ e.v) : (d.v | e.v);
	}
}

static DVal
dv_or(void)
{
	return dv_bits(2);
}

/* the value of the expression waiting under `name`: 0 when name is not
 * one.  Kept once worked out; the labels do not move after that */
static int
deferredvalue(const char *name, long *v)
{
	const char *text, *savep = g_dp;
	int lineno, saveline = g_dline, i;
	DVal d;

	for (i = 0; i < g_ndvals && !g_dlayout; i++)
		if (!strcmp(g_dvals[i].name, name)) {
			*v = g_dvals[i].v;
			return 1;
		}
	text = as_deferred(name, &lineno);
	if (text == NULL)
		return 0;
	if (text[0] == '\0')
		die(lineno, "'%s' is used as a value, but never defined as one", name);
	if (g_ddepth >= MaxDeferredDepth)
		die(lineno, "'%s' is defined from itself", name);
	g_ddepth++;
	g_dp = text;
	g_dline = lineno;
	d = dv_or();
	dv_ws();
	if (*g_dp)
		die(lineno, "unexpected '%c' in the expression of '%s'", *g_dp, name);
	if (d.sec >= 0)
		die(lineno, "'%s' is an address, not a number", name);
	g_ddepth--;
	g_dp = savep;
	g_dline = saveline;
	*v = d.v;
	if (g_dlayout)
		return 1;
	if (g_ndvals == g_dvalcap) {
		g_dvalcap = g_dvalcap ? g_dvalcap * 2 : 64;
		g_dvals = realloc(g_dvals, sizeof *g_dvals * (size_t)g_dvalcap);
		if (g_dvals == NULL)
			die(lineno, "out of memory");
	}
	strcpy(g_dvals[g_ndvals].name, name);
	g_dvals[g_ndvals++].v = d.v;
	*v = d.v;
	return 1;
}

/* `a-b+addend`: the distance of two labels this file defines in one
 * section, known once the section is laid out; with AS_ABSZERO for b, a
 * is a value that waited for the layout */
static long
labeldiff(const char *a, const char *b, long addend, int lineno)
{
	const Sym *sa, *sb;
	long v;

	if (!strcmp(b, AS_ABSZERO)) {
		if (!deferredvalue(a, &v))
			die(lineno, "'%s' is not a value defined in this file", a);
		return v + addend;
	}
	sa = findsym(a);
	sb = findsym(b);

	if (sa == NULL || !sa->defined || sb == NULL || !sb->defined)
		die(lineno, "'%s-%s': both labels must be defined in this file", a, b);
	if (sa->section != sb->section)
		die(lineno, "'%s-%s': the labels are in different sections", a, b);
	return sa->offset - sb->offset + addend;
}

static Sym *
internsym(const char *name)
{
	Sym *s = findsym(name);

	if (s)
		return s;
	if (g_nsyms >= MaxSyms) {
		fprintf(stderr, "alef-as: too many labels (max %d)\n", MaxSyms);
		exit(1);
	}
	s = &g_syms[g_nsyms++];
	strncpy(s->name, name, sizeof s->name - 1);
	s->name[sizeof s->name - 1] = '\0';
	s->offset = 0;
	s->section = Obj6Code;
	s->defined = 0;
	s->global = 0;
	s->weak = 0;
	s->size = 0;
	return s;
}

/*
 * .set name, target: name takes target's section and offset. A target
 * may itself be a .set name, so this runs until nothing changes.
 */
static void
setaliases(Stmt *stmts, int nstmts)
{
	int i, changed, left;
	Sym *a, *t;

	do {
		changed = 0;
		left = 0;
		for (i = 0; i < nstmts; i++) {
			if (stmts[i].kind != STMT_SET || !stmts[i].label[0])
				continue;
			a = internsym(stmts[i].label);
			if (a->defined)
				continue;
			t = findsym(stmts[i].quadtarget);
			if (t == NULL || !t->defined) {
				left = i + 1;
				continue;
			}
			a->offset = t->offset + stmts[i].quadaddend;
			a->section = t->section;
			a->defined = 1;
			changed = 1;
		}
	} while (changed);
	if (left)
		die(stmts[left - 1].lineno, "'.set %s, %s': %s is not defined in this file",
			stmts[left - 1].label, stmts[left - 1].quadtarget, stmts[left - 1].quadtarget);
}

/* `.set a, b` (`a = b`) with b not defined in this file (an external
 * symbol): every reference to a is one to b, as GNU as resolves it */
static void
renamesym(char *name, const char *from, const char *to)
{
	if (name[0] && !strcmp(name, from))
		strcpy(name, to);
}

static void
externaliases(Stmt *stmts, int nstmts)
{
	int i, j, k, local;

	for (i = 0; i < nstmts; i++) {
		Stmt *a = &stmts[i];

		if (a->kind != STMT_SET || !a->label[0])
			continue;
		local = 0;
		for (j = 0; j < nstmts && !local; j++)
			local = stmts[j].kind != STMT_GLOBL && stmts[j].kind != STMT_WEAK &&
				!strcmp(stmts[j].label, a->quadtarget);
		if (local)
			continue;
		if (a->quadaddend != 0)
			die(a->lineno, "'%s = %s%+ld': %s is not defined in this file", a->label,
				a->quadtarget, a->quadaddend, a->quadtarget);
		for (j = 0; j < nstmts; j++) {
			Stmt *s = &stmts[j];

			if (j == i)
				continue;
			renamesym(s->quadtarget, a->label, a->quadtarget);
			renamesym(s->quadsub, a->label, a->quadtarget);
			if (s->kind != STMT_INSN)
				continue;
			for (k = 0; k < s->noperands; k++) {
				Operand *op = &s->operands[k];

				if (op->kind == OP_LABEL || op->kind == OP_RIPMEM)
					renamesym(op->u.label, a->label, a->quadtarget);
				renamesym(op->sublabel, a->label, a->quadtarget);
				renamesym(op->displabel, a->label, a->quadtarget);
			}
		}
		a->label[0] = '\0';	/* done: no symbol of its own */
	}
}

/* ---- matching a parsed Stmt against the table's TabInstr records ---- */

static int
operandmatches(const char *argrole, const Operand *op)
{
	IsaRole role;

	if (op->kind == OP_LABEL && (op->sublabel[0] || op->part)) {
		/* a distance, or a byte of an address: a number */
		Operand c = *op;

		c.kind = OP_IMM;
		c.u.imm = 0;
		c.part = 0;
		return operandmatches(argrole, &c);
	}
	switch (isa_role(g_arch->roles, g_arch->nroles, argrole, &role)) {
	case ROLE_REG:
		/* a register's width is the role's: "mov al,0" is no `mov
		 * reg32,imm32` (the same ModRM, another instruction) */
		return op->kind == OP_REG && isa_role_reg(&role, g_arch->regs, op->u.reg);
	case ROLE_MEM:
		return op->kind == OP_MEM && op->u.mem.hasindex == (role.index != NULL) &&
			!strcmp(g_arch->regs[op->u.mem.basereg].name, role.base) &&
			(role.index == NULL ||
			 !strcmp(g_arch->regs[op->u.mem.indexreg].name, role.index)) &&
			(role.bits == 0 || (op->u.mem.disp >= -(1L << (role.bits - 1)) &&
			                    op->u.mem.disp < (1L << (role.bits - 1))));
	case ROLE_REGOFF:
		return op->kind == OP_REGOFF &&
			!strcmp(g_arch->regs[op->u.mem.basereg].name, role.base);
	case ROLE_ABS:
		return op->kind == OP_RIPMEM;
	case ROLE_PORT:
		return op->kind == OP_RIPMEM && op->u.label[0] == '\0' &&
			op->addend >= 0 && op->addend <= 255;
	case ROLE_REL:
		return op->kind == OP_LABEL;
	case ROLE_SIZED:
		return op->kind == OP_MEM && (role.bits == 0 || op->u.mem.msize * 8 == role.bits);
	case ROLE_COUNT:
		return op->kind == OP_IMM && op->u.imm >= 0 && op->u.imm < 1L << role.bits;
	case ROLE_IMM:
		/* `ld hl,table`, `movabs reg,sym`: a symbol's address */
		if (role.label)
			return op->kind == OP_IMM || op->kind == OP_LABEL;
		if (op->kind != OP_IMM)
			return 0;
		if (role.bits == 0 || role.bits >= 64)
			return 1;
		/*
		 * The value fits the width - the signed and the unsigned
		 * ranges both (0xffffffff is a 32-bit mask), unless the CPU
		 * extends its sign to a wider operand (`signed`): 0xffffffff
		 * would be -1 in `mov rax,imm32`, so the imm64 record takes it.
		 */
		return op->u.imm >= -(1L << (role.bits - 1)) &&
		       (role.bits == 63 || op->u.imm < 1L << (role.sign ? role.bits - 1 : role.bits));
	}
	/*
	 * A fixed operand: a register by its name (`add ix,bc`: the forms
	 * of ADD IX,rr spelled one by one, `rr` would take HL too).
	 */
	if (op->kind == OP_REG)
		return !strcmp(g_arch->regs[op->u.reg].name, argrole);
	/*
	 * The other literal operands of the Zilog syntax: `(name)`, a
	 * register's memory form with no displacement (`jp (ix)`, `ex
	 * (sp),hl`, `out (c),a`); a number (`rst 0x38`, `im 1`); and a
	 * keyword - a condition (`jp nz,x`, `ret pe`), `i`/`r` (`ld a,i`),
	 * `af'`. A keyword is no register: it means itself only where a
	 * record puts it, and stays a symbol name everywhere else (`p`, `m`
	 * and `i` are ordinary C names). The condition `c` is the register
	 * C, matched just above.
	 */
	if (argrole[0] == '(') {
		const char *name;
		size_t n;

		if (op->kind != OP_MEM || op->u.mem.hasindex || op->u.mem.disp != 0)
			return 0;
		name = g_arch->regs[op->u.mem.basereg].name;
		n = strlen(name);
		return strlen(argrole) == n + 2 && !strncmp(argrole + 1, name, n) &&
			argrole[n + 1] == ')';
	}
	if (isdigit((unsigned char)argrole[0])) {
		char *end;
		long v = strtol(argrole, &end, 0);

		return *end == '\0' && op->kind == OP_IMM && op->u.imm == v;
	}
	if (op->kind == OP_LABEL && op->addend == 0 && !op->plt) {
		const char *a = argrole, *b = op->u.label;

		for (; *a && *b; a++, b++)
			if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
				return 0;
		return *a == *b;
	}
	return 0;
}

/* whether the table has any form of `mnemonic` */
static int
hasmnemonic(const char *mnemonic)
{
	int i;

	for (i = 0; i < g_arch->ninstr; i++)
		if (!strcmp(g_arch->instrs[i].mnemonic, mnemonic))
			return 1;
	return 0;
}

static const TabInstr *
matchinstr(const Stmt *st)
{
	int lo = 0, hi = g_arch->ninstr - 1;
	int mid, i, j;

	/* binary search instr_order[] for the first record with this mnemonic */
	while (lo <= hi) {
		mid = (lo + hi) / 2;
		int c = strcmp(g_arch->instrs[g_arch->instr_order[mid]].mnemonic, st->mnemonic);
		if (c == 0)
			break;
		if (c < 0)
			lo = mid + 1;
		else
			hi = mid - 1;
	}
	if (lo > hi)
		return NULL;
	while (mid > 0 && !strcmp(g_arch->instrs[g_arch->instr_order[mid - 1]].mnemonic, st->mnemonic))
		mid--;

	for (i = mid; i < g_arch->ninstr; i++) {
		const TabInstr *in = &g_arch->instrs[g_arch->instr_order[i]];

		if (strcmp(in->mnemonic, st->mnemonic))
			break;
		if (in->nargs != st->noperands)
			continue;
		if (g_cpu && !(in->class_bit & g_cpu->classes))
			continue;
		for (j = 0; j < in->nargs; j++)
			if (!operandmatches(in->argv[j], &st->operands[j]))
				break;
		if (j == in->nargs)
			return in;
	}
	return NULL;
}

/*
 * AT&T spells the operand size as a mnemonic suffix (`incl`, `orq`,
 * `movb`): when the mnemonic as written has no encoding, strip a
 * trailing b/w/l/q, record that size on every memory operand (the
 * `memNN` roles match on it) and try again.
 */
/*
 * AT&T source names the x87 subtractions and divisions by what the
 * original assembler emitted: when the destination is st(i) - any popping
 * form, and the two-operand one whose destination is not st(0) - `fsub`
 * is Intel's fsubr and `fsubr` its fsub, and so fdiv and fdivr. GNU as
 * keeps this, and the code written for it depends on it. A line with no
 * operands (`fsubrp`) shows no syntax and is read the same way.
 */
static void
attx87(Stmt *st)
{
	char *r = st->mnemonic + 4;
	size_t n;
	int pop;

	if (strncmp(st->mnemonic, "fsub", 4) != 0 && strncmp(st->mnemonic, "fdiv", 4) != 0)
		return;
	n = strlen(r);
	pop = n > 0 && r[n - 1] == 'p';
	if (strcmp(r, "") != 0 && strcmp(r, "r") != 0 && strcmp(r, "p") != 0 && strcmp(r, "rp") != 0)
		return;		/* fsubs: from memory */
	if (!pop && (st->noperands != 2 || st->operands[0].kind != OP_REG ||
	             g_arch->regs[st->operands[0].u.reg].enc == 0))
		return;
	strcpy(r, r[0] == 'r' ? (pop ? "p" : "") : (pop ? "rp" : "r"));
}

static const TabInstr *
matchinstr_att(Stmt *st)
{
	size_t len = strlen(st->mnemonic);
	char last;
	const TabInstr *in;
	int i;

	if (len < 2)
		return NULL;
	last = st->mnemonic[len - 1];
	if (last != 'b' && last != 'w' && last != 'l' && last != 'q')
		return NULL;
	st->mnemonic[len - 1] = '\0';
	for (i = 0; i < st->noperands; i++)
		if (st->operands[i].kind == OP_MEM)
			st->operands[i].u.mem.msize = last == 'b' ? 1 : last == 'w' ? 2 : last == 'l' ? 4 : 8;
	in = matchinstr(st);
	if (!in)
		st->mnemonic[len - 1] = last;
	return in;
}

/* ---- REX computation: scan a matched record's tokens once, decide
 * whether a REX byte is needed and what its R/X/B bits are, from the
 * ACTUAL operands this statement supplies - see encode.h's own note
 * on why this can't be baked into the table at compile time. ---- */

static int
regext(int regidx)
{
	return g_arch->regs[regidx].enc >= 8;
}

static void
scanrex(const TabInstr *in, const Operand *ops, int *needrex, int *w, int *extr, int *extx, int *extb)
{
	int i;
	int sawrexw = 0, sawrexopt = 0, sawrex8 = 0, sawbyterex = 0;

	*extr = 0;
	*extx = 0;
	*extb = 0;
	for (i = 0; i < in->enc.bytes.ntoks; i++) {
		const TabEncTok *t = &in->enc.bytes.toks[i];

		switch (t->kind) {
		case TOK_REXW:
			sawrexw = 1;
			break;
		case TOK_REXOPT:
			sawrexopt = 1;
			break;
		case TOK_REX8:
			sawrex8 = 1;
			break;
		case TOK_MODRM_REG:
			if (ops[t->u.modrm.reg_operand - 1].kind == OP_REG && regext(ops[t->u.modrm.reg_operand - 1].u.reg))
				*extr = 1;
			if (ops[t->u.modrm.rm_operand - 1].kind == OP_REG && regext(ops[t->u.modrm.rm_operand - 1].u.reg))
				*extb = 1;
			if (ops[t->u.modrm.rm_operand - 1].kind == OP_MEM) {
				if (!ops[t->u.modrm.rm_operand - 1].u.mem.nobase && regext(ops[t->u.modrm.rm_operand - 1].u.mem.basereg))
					*extb = 1;
				if (ops[t->u.modrm.rm_operand - 1].u.mem.hasindex && regext(ops[t->u.modrm.rm_operand - 1].u.mem.indexreg))
					*extx = 1;
			}
			break;
		case TOK_MODRM_DIGIT:
			if (ops[t->u.modrmdigit.rm_operand - 1].kind == OP_REG && regext(ops[t->u.modrmdigit.rm_operand - 1].u.reg))
				*extb = 1;
			if (ops[t->u.modrmdigit.rm_operand - 1].kind == OP_MEM) {
				if (!ops[t->u.modrmdigit.rm_operand - 1].u.mem.nobase && regext(ops[t->u.modrmdigit.rm_operand - 1].u.mem.basereg))
					*extb = 1;
				if (ops[t->u.modrmdigit.rm_operand - 1].u.mem.hasindex && regext(ops[t->u.modrmdigit.rm_operand - 1].u.mem.indexreg))
					*extx = 1;
			}
			break;
		case TOK_MODRM_RIP:
			/* rm is FIXED (RIP-relative, no real register there) -
			 * only the reg operand can ever need REX.R. */
			if (t->u.modrmrip.reg_operand != 0 && ops[t->u.modrmrip.reg_operand - 1].kind == OP_REG && regext(ops[t->u.modrmrip.reg_operand - 1].u.reg))
				*extr = 1;
			break;
		case TOK_PLUSR:
			if (ops[t->u.plusr.operand - 1].kind == OP_REG && regext(ops[t->u.plusr.operand - 1].u.reg))
				*extb = 1;
			break;
		default:
			break;
		}
	}
	/* A byte register numbered 4..7 names SPL/BPL/SIL/DIL only when
	 * ANY REX prefix is present; without one it names AH/CH/DH/BH.
	 * Extended byte registers already set an extension bit above. */
	for (i = 0; i < in->nargs; i++)
		if (ops[i].kind == OP_REG &&
		    !strcmp(g_arch->regs[ops[i].u.reg].regclass, "GPR") &&
		    g_arch->regs[ops[i].u.reg].size == 1 &&
		    g_arch->regs[ops[i].u.reg].enc >= 4 &&
		    g_arch->regs[ops[i].u.reg].enc <= 7)
			sawbyterex = 1;
	*w = sawrexw;
	if (sawrexw)
		*needrex = 1;
	else if (sawrexopt)
		*needrex = *extr || *extx || *extb || sawbyterex;
	else if (sawrex8)
		*needrex = *extr || *extx || *extb || sawbyterex;
	else
		*needrex = 0; /* no REX token in this record at all - the table's own responsibility, see the table-format contract */
}

/*
 * ModRM (+SIB) + disp32 for a memory operand, `regfield` in the ModRM
 * reg slot. Covers every shape the table's `mem` role can now carry:
 * [base+disp], [base+index*scale+disp] and the base-less absolute
 * [disp32] (what `%fs:0` is). Always disp32 - simple, and the same
 * length in both assembler passes.
 */
static void
emitmem(unsigned char *tmp, long *np, int regfield, const Operand *m, int lineno)
{
	long n = *np;
	int ss = 0, base, idx = 4, needsib;

	if (m->u.mem.hasindex) {
		idx = g_arch->regs[m->u.mem.indexreg].enc & 7;
		if (g_arch->regs[m->u.mem.indexreg].enc == 4)
			die(lineno, "%%rsp cannot be an index register");
		switch (m->u.mem.scale ? m->u.mem.scale : 1) {
		case 1: ss = 0; break;
		case 2: ss = 1; break;
		case 4: ss = 2; break;
		case 8: ss = 3; break;
		default: die(lineno, "scale must be 1, 2, 4 or 8");
		}
	}
	if (m->u.mem.nobase) {
		tmp[n++] = (unsigned char)((0 << 6) | (regfield << 3) | 4);
		tmp[n++] = (unsigned char)((ss << 6) | (idx << 3) | 5);
	} else {
		base = g_arch->regs[m->u.mem.basereg].enc & 7;
		needsib = base == 4 || m->u.mem.hasindex;
		tmp[n++] = (unsigned char)((2 << 6) | (regfield << 3) | (needsib ? 4 : base));
		if (needsib)
			tmp[n++] = (unsigned char)((ss << 6) | (idx << 3) | base);
	}
	tmp[n++] = (unsigned char)(m->u.mem.disp);
	tmp[n++] = (unsigned char)(m->u.mem.disp >> 8);
	tmp[n++] = (unsigned char)(m->u.mem.disp >> 16);
	tmp[n++] = (unsigned char)(m->u.mem.disp >> 24);
	*np = n;
}

/*
 * mode: NULL codebuf -> just compute length (thisoff/thislen/lineno
 * unused, pass 0). Non-NULL -> emit real bytes at codebuf+thisoff,
 * resolving labels via g_syms; `thislen` is THIS instruction's own
 * already-known total length (computed by an earlier NULL-codebuf
 * call, during as_encode()'s pass 1) - TOK_REL needs it to compute
 * "relative to the end of this instruction", but must NOT recompute
 * it by calling back into walk() itself (that was a real bug this
 * session found: unconditionally recursing into the same TOK_REL case
 * forever, since a jump/call record's own token list never changes
 * between calls - fixed by having the ONE caller who already knows
 * the length, as_encode(), hand it down instead).
 */
static long
walk(const TabInstr *in, const Operand *ops, unsigned char *codebuf, long thisoff, long thislen, int lineno)
{
	int needrex, w, extr, extx, extb;
	long n = 0;
	int i;
	int lastopcode = -1; /* index into local buffer of the most recent literal opcode byte, for +r folding */
	unsigned char tmp[32];

	scanrex(in, ops, &needrex, &w, &extr, &extx, &extb);
	/* `mov ah,[r9]`: r9 needs a prefix that would make ah spl */
	if (codebuf && !needrex && (extr || extx || extb))
		die(lineno, "%s %s: this form takes no register that needs a REX prefix",
			g_arch->name, in->mnemonic);

	/* %fs:/%gs: segment override: a legacy prefix, so before everything else */
	for (i = 0; i < in->nargs; i++)
		if (ops[i].kind == OP_MEM && ops[i].u.mem.seg)
			tmp[n++] = ops[i].u.mem.seg == 1 ? 0x64 : 0x65;

	for (i = 0; i < in->enc.bytes.ntoks; i++) {
		const TabEncTok *t = &in->enc.bytes.toks[i];

		switch (t->kind) {
		case TOK_BYTE:
			tmp[n] = t->u.literal;
			lastopcode = (int)n;
			n++;
			break;
		case TOK_REXW:
		case TOK_REXOPT:
		case TOK_REX8:
			if (needrex)
				tmp[n++] = (unsigned char)(0x40 | (w ? 8 : 0) | (extr ? 4 : 0) | (extx ? 2 : 0) | (extb ? 1 : 0));
			break;
		case TOK_PLUSR: {
			const Operand *op = &ops[t->u.plusr.operand - 1];
			if (lastopcode < 0)
				die(lineno, "internal: +r token with no preceding opcode byte");
			tmp[lastopcode] = (unsigned char)(tmp[lastopcode] + (g_arch->regs[op->u.reg].enc & 7));
			break;
		}
		case TOK_MODRM_REG: {
			const Operand *rop = &ops[t->u.modrm.reg_operand - 1];
			const Operand *mop = &ops[t->u.modrm.rm_operand - 1];
			int reg = g_arch->regs[rop->u.reg].enc & 7;

			if (mop->kind == OP_REG) {
				tmp[n++] = (unsigned char)((3 << 6) | (reg << 3) | (g_arch->regs[mop->u.reg].enc & 7));
			} else if (mop->kind == OP_MEM) {
				emitmem(tmp, &n, reg, mop, lineno);
			} else {
				die(lineno, "internal: /r rm operand is neither a register nor memory");
			}
			break;
		}
		case TOK_MODRM_DIGIT: {
			const Operand *mop = &ops[t->u.modrmdigit.rm_operand - 1];

			if (mop->kind == OP_REG) {
				tmp[n++] = (unsigned char)((3 << 6) | (t->u.modrmdigit.digit << 3) | (g_arch->regs[mop->u.reg].enc & 7));
			} else if (mop->kind == OP_MEM) {
				emitmem(tmp, &n, t->u.modrmdigit.digit, mop, lineno);
			} else {
				die(lineno, "internal: /digit rm operand is neither a register nor memory");
			}
			break;
		}
		case TOK_MODRM_RIP: {
			/* mod=00, rm=101 (fixed - RIP-relative), reg = operand's
			 * encoding, or the digit. The disp32 that follows is a SEPARATE TOK_REL
			 * token in the same record (the table-format contract's own
			 * note on modrm()) - this case emits only the ModRM byte. */
			int reg = t->u.modrmrip.reg_operand == 0 ? t->u.modrmrip.digit :
				g_arch->regs[ops[t->u.modrmrip.reg_operand - 1].u.reg].enc & 7;

			tmp[n++] = (unsigned char)((0 << 6) | (reg << 3) | 5);
			break;
		}
		case TOK_IMM: {
			const Operand *iop = &ops[t->u.imm.operand - 1];
			int k;

			if (iop->kind == OP_LABEL && iop->part) {
				/* one byte of the symbol's address, filled in by
				 * the linker */
				if (t->u.imm.size != 1)
					die(lineno, "a byte of the address of '%s' where %d bytes go",
						iop->u.label, t->u.imm.size);
				if (codebuf) {
					if (g_nrelocs >= MaxRelocs)
						die(lineno, "too many external references (max %d)", MaxRelocs);
					strncpy(g_relocs[g_nrelocs].name, iop->u.label, sizeof g_relocs[g_nrelocs].name - 1);
					g_relocs[g_nrelocs].name[sizeof g_relocs[g_nrelocs].name - 1] = '\0';
					g_relocs[g_nrelocs].section = Obj6Code;
					g_relocs[g_nrelocs].type = iop->part == 1 ? RelAbsLo8 : RelAbsHi8;
					g_relocs[g_nrelocs].offset = thisoff + n;
					g_relocs[g_nrelocs].addend = iop->addend;
					g_nrelocs++;
				}
				tmp[n++] = 0;
			} else if ((iop->kind == OP_LABEL || iop->kind == OP_RIPMEM) && iop->sublabel[0]) {
				/* a distance - or, in `(...)`, a value that waited
				 * for the layout as an address of memory */
				long v = codebuf ? labeldiff(iop->u.label, iop->sublabel, iop->addend, lineno) : 0;

				if (t->u.imm.size == 1 && (v < -128 || v > 255))
					die(lineno, "'%s-%s' is %ld, not a byte", iop->u.label, iop->sublabel, v);
				for (k = 0; k < t->u.imm.size; k++)
					tmp[n++] = (unsigned char)(v >> (8 * k));
			} else
			if ((iop->kind == OP_LABEL || iop->kind == OP_RIPMEM) && iop->u.label[0]) {
				/*
				 * "movabs reg, symbol" - loading a symbol's own
				 * ADDRESS as an absolute value, not a literal the
				 * user wrote. `OP_RIPMEM` (Z80's own `(symbol)`
				 * dereference syntax, parse.c's own new note) needs
				 * the exact SAME relocation - the address of the
				 * SYMBOL, patched into this field - the difference
				 * between "load this symbol's address" (`OP_LABEL`,
				 * e.g. `ld hl,label`, opcode 0x21) and "load the
				 * value stored at this symbol's address" (`OP_RIPMEM`,
				 * `ld hl,(label)`, opcode 0x2A) is entirely which
				 * `.INSTR` record's own OPCODE got chosen, never how
				 * the relocation itself is computed. ALWAYS a
				 * relocation, even for a symbol this exact file
				 * defines: unlike a same-
				 * file TOK_REL (pure relative arithmetic between
				 * two offsets already known within this one
				 * object), an ABSOLUTE address depends on where
				 * alef-ld ultimately places the section - never
				 * knowable at assemble time. size 2 -> RelAbs16
				 * (Z80's own JP/CALL nn, LD (nn),rr - this ISA's
				 * real, native 16-bit address width, isa/tables/
				 * z80.tab's own trigger for RelAbs16 existing at
				 * all), size 4 -> RelAbs32, size 8 -> RelAbs64
				 * (objfmt/reloc.h's own note on all three widths).
				 */
				if (codebuf) {
					if (g_nrelocs >= MaxRelocs)
						die(lineno, "too many external references (max %d)", MaxRelocs);
					strncpy(g_relocs[g_nrelocs].name, iop->u.label, sizeof g_relocs[g_nrelocs].name - 1);
					g_relocs[g_nrelocs].name[sizeof g_relocs[g_nrelocs].name - 1] = '\0';
					g_relocs[g_nrelocs].section = Obj6Code;
					g_relocs[g_nrelocs].type = t->u.imm.size == 8 ? RelAbs64
						: t->u.imm.size == 2 ? RelAbs16 : RelAbs32;
					g_relocs[g_nrelocs].offset = thisoff + n;
					g_relocs[g_nrelocs].addend = iop->addend;
					g_nrelocs++;
				}
				for (k = 0; k < t->u.imm.size; k++)
					tmp[n++] = 0;
			} else {
				/*
				 * `iop->kind == OP_MEM`: `(ix+d)`/`(iy+d)`'s own
				 * displacement, not a literal the user wrote as a
				 * bare number - z80.tab's own `ixmem`/`iymem` roles
				 * (encoded as that operand's byte) reuse
				 * this same token instead of a dedicated one, since
				 * both cases just mean "emit these bytes from
				 * SOME integer value" - only which struct member
				 * holds that value differs.
				 */
				long v = iop->kind == OP_MEM || iop->kind == OP_REGOFF ?
					iop->u.mem.disp : iop->kind == OP_RIPMEM ? iop->addend : iop->u.imm;

				if ((iop->kind == OP_MEM || iop->kind == OP_REGOFF) && iop->displabel[0]) {
					v = codebuf ? labeldiff(iop->displabel, iop->sublabel, v, lineno) : 0;
					if (t->u.imm.size == 1 && (v < -128 || v > 127))
						die(lineno, "'%s-%s' is %ld, out of a displacement byte",
							iop->displabel, iop->sublabel, v);
				}
				/* `mov al,0x12345`, an imm32 record of a byte: the
				 * number fits, signed or not, or it is an error.  Two
				 * bytes may hold an address, and minus an address
				 * (`ld bc,-0xF1C9`) wraps round as addresses do */
				if (codebuf && iop->kind == OP_IMM && t->u.imm.size < 4 &&
				    (v < (t->u.imm.size == 2 ? -0xffffL : -(1L << (8 * t->u.imm.size - 1))) || v >= 1L << (8 * t->u.imm.size)))
					die(lineno, "%s %s: %ld does not fit in %d byte%s", g_arch->name, in->mnemonic, v,
						t->u.imm.size, t->u.imm.size == 1 ? "" : "s");
				for (k = 0; k < t->u.imm.size; k++)
					tmp[n++] = (unsigned char)(v >> (8 * k));
			}
			break;
		}
		case TOK_BITFIELD: {
			/*
			 * Fold operand's low `width` bits into the PREVIOUS
			 * literal byte, at bit offset `shift` - a register
			 * operand contributes its own `enc` (same convention as
			 * TOK_PLUSR), a plain immediate contributes its literal
			 * value (Z80's BIT/RES/SET's own bit-number 0-7). See
			 * tab_runtime.h's own TOK_BITFIELD note for why one token
			 * covers both.
			 */
			const Operand *op = &ops[t->u.bitfield.operand - 1];
			unsigned val = 0;

			if (lastopcode < 0)
				die(lineno, "internal: /f token with no preceding opcode byte");
			if (op->kind == OP_REG)
				val = (unsigned)g_arch->regs[op->u.reg].enc;
			else if (op->kind == OP_IMM)
				val = (unsigned)op->u.imm;
			else
				die(lineno, "internal: /f operand is neither a register nor an immediate");
			val &= (1u << t->u.bitfield.width) - 1;
			tmp[lastopcode] = (unsigned char)(tmp[lastopcode] | (val << t->u.bitfield.shift));
			break;
		}
		case TOK_REL: {
			int k;

			if (codebuf) {
				const char *label = ops[t->u.rel.operand - 1].u.label;
				Sym *s = findsym(label);

				if (ops[t->u.rel.operand - 1].gotpcrel || ops[t->u.rel.operand - 1].plt) {
					/* always left to alef-ld, which owns the GOT and
					 * the PLT; S + A - P from the end of the instruction */
					if (g_nrelocs >= MaxRelocs)
						die(lineno, "too many external references (max %d)", MaxRelocs);
					strncpy(g_relocs[g_nrelocs].name, label, sizeof g_relocs[g_nrelocs].name - 1);
					g_relocs[g_nrelocs].name[sizeof g_relocs[g_nrelocs].name - 1] = '\0';
					g_relocs[g_nrelocs].section = Obj6Code;
					g_relocs[g_nrelocs].type = ops[t->u.rel.operand - 1].plt ?
						RelPlt32 : RelGotPCRel32;
					g_relocs[g_nrelocs].offset = thisoff + n;
					g_relocs[g_nrelocs].addend = n - thislen;
					g_nrelocs++;
					for (k = 0; k < t->u.rel.size; k++)
						tmp[n++] = 0;
					break;
				}

				/*
				 * `s->section == Obj6Code` too, not just `defined` -
				 * a real, confirmed bug found running this exact
				 * mechanism against a `[label]` in .data for the
				 * first time (mov reg64,ripmem, the implementation): resolving
				 * "locally" only means anything when both this
				 * instruction and the target are a FIXED relative
				 * distance apart no matter where the linked binary
				 * finally places this file's own bytes - true when
				 * both live in .text (this section's own internal
				 * layout is already fixed once pass 1 finishes),
				 * false the instant the target lives in .data
				 * instead: the code/data GAP isn't fixed until
				 * alef-ld lays out the whole binary. A same-file,
				 * cross-section PC-relative reference must go
				 * through the relocation path below regardless of
				 * `defined`, exactly like a genuinely external one.
				 */
				if (s && s->defined && s->section == Obj6Code) {
					/* relative to the END of this instruction - thislen is
					 * the caller's own already-known total length (see this
					 * function's own top note on why it's a parameter, not
					 * recomputed here). */
					long rel = s->offset + ops[t->u.rel.operand - 1].addend - (thisoff + thislen);

					if (t->u.rel.size < 8) {
						long lim = 1L << (8 * t->u.rel.size - 1);

						if (rel < -lim || rel >= lim)
							die(lineno, "'%s' is %ld bytes away, out of reach of a %d-byte displacement",
								label, rel, t->u.rel.size);
					}
					for (k = 0; k < t->u.rel.size; k++)
						tmp[n++] = (unsigned char)(rel >> (8 * k));
				} else {
					/* not defined anywhere in this file - an external
					 * reference for alef-ld to resolve, not an error (the
					 * actual point of this session's switch to object-file
					 * output). Every TOK_REL is pc-relative by construction
					 * (that's what "cb"/"cd" mean), so RelPC32 always - see
					 * encode.h's own note on why no per-table reloc-type
					 * lookup is needed here. Placeholder bytes: 0. */
					if (g_nrelocs >= MaxRelocs)
						die(lineno, "too many external references (max %d)", MaxRelocs);
					strncpy(g_relocs[g_nrelocs].name, label, sizeof g_relocs[g_nrelocs].name - 1);
					g_relocs[g_nrelocs].name[sizeof g_relocs[g_nrelocs].name - 1] = '\0';
					g_relocs[g_nrelocs].section = Obj6Code;
					g_relocs[g_nrelocs].type = RelPC32;
					g_relocs[g_nrelocs].offset = thisoff + n;
					g_relocs[g_nrelocs].addend = ops[t->u.rel.operand - 1].addend;
					g_nrelocs++;
					for (k = 0; k < t->u.rel.size; k++)
						tmp[n++] = 0;
				}
			} else {
				n += t->u.rel.size; /* length-only pass: no symbol table to resolve against yet */
			}
			break;
		}
		}
		if (n > (long)sizeof tmp)
			die(lineno, "internal: instruction longer than %d bytes", (int)sizeof tmp);
	}

	if (codebuf)
		memcpy(codebuf + thisoff, tmp, (size_t)n);
	return n;
}

/* ---- "fields" style (RISC-V and friends) - see the table-format contract's
 * own section on this shape. Unlike walk()'s bytes-style records,
 * every fields-style instruction in a given .FORMAT is exactly the
 * same fixed width (fmt->bits/8) - no variable-length choice at all,
 * so there is no length-only pass here the way walk()'s NULL-codebuf
 * mode exists for bytes-style: instrlength() below computes the
 * length directly from the format, and walkfields() only ever runs
 * once labels are resolved (pass 2). ---- */

static const TabFormat *
findformat(const char *name)
{
	int i;

	for (i = 0; i < g_arch->nformats; i++)
		if (!strcmp(g_arch->formats[i].name, name))
			return &g_arch->formats[i];
	return NULL;
}

/* the object-file type of a relocation the table names on a field (.RELOC,
 * `imm@R_RISCV_HI20`) */
static int
reloctype(const char *name, int lineno)
{
	static const struct { const char *name; int type; } types[] = {
		{ "R_RISCV_HI20",	RelRiscvHi20 },
		{ "R_RISCV_LO12_I",	RelRiscvLo12I },
		{ "R_RISCV_JAL",	RelRiscvJal },
		{ "R_RISCV_BRANCH",	RelRiscvBranch },
		{ "R_RISCV_PCREL_HI20",	RelRiscvPcrelHi20 },
		{ "R_RISCV_PCREL_LO12_I", RelRiscvPcrelLo12I },
	};
	size_t i;

	for (i = 0; i < sizeof types / sizeof types[0]; i++)
		if (!strcmp(types[i].name, name))
			return types[i].type;
	die(lineno, "internal: relocation '%s' has no object-file type", name);
	return 0;
}

/* the last instruction whose relocation says what the next one's is
 * (.RELOC next=): its place, end and symbol */
static const TabReloc *pairreloc;
static char pairsym[MaxIdent];
static long pairoff, pairend, pairadd;

/* queue the relocation of a symbol's address or place in the instruction
 * of len bytes at thisoff */
static void
fieldreloc(const TabInstr *in, const Operand *op, long thisoff, long len, int lineno)
{
	const char *name = in->reloc;
	long addend = op->addend;
	Obj6Reloc *r;
	int i;

	if (pairreloc != NULL && thisoff == pairend && op->addend == pairadd &&
	    !strcmp(pairsym, op->u.label) && !strcmp(name, pairreloc->nextfrom)) {
		/* the low half of the address the instruction before began:
		 * still relative to that one */
		name = pairreloc->nextto;
		addend += thisoff - pairoff;
	}
	if (g_nrelocs >= MaxRelocs)
		die(lineno, "too many external references (max %d)", MaxRelocs);
	r = &g_relocs[g_nrelocs++];
	strncpy(r->name, op->u.label, sizeof r->name - 1);
	r->name[sizeof r->name - 1] = '\0';
	r->section = Obj6Code;
	r->type = reloctype(name, lineno);
	r->offset = thisoff;
	r->addend = addend;

	for (i = 0; i < g_arch->nrelocs; i++)
		if (!strcmp(g_arch->relocs[i].name, name) && g_arch->relocs[i].nextfrom != NULL) {
			pairreloc = &g_arch->relocs[i];
			strncpy(pairsym, op->u.label, sizeof pairsym - 1);
			pairoff = thisoff;
			pairend = thisoff + len;
			pairadd = op->addend;
		}
}

/* the range of a role's number or distance; 0: any, or checked by the match */
static int
rolerange(const TabInstr *in, int operand, long *lo, long *hi)
{
	IsaRole role;

	isa_role(g_arch->roles, g_arch->nroles, in->argv[operand], &role);
	if ((role.kind != ROLE_IMM && role.kind != ROLE_REL) || role.bits == 0 || role.bits >= 63)
		return 0;
	*lo = role.nosign ? 0 : -(1L << (role.bits - 1));
	*hi = *lo + (1L << role.bits) - 1;
	return 1;
}

/* the low bits of operand's value that no field holds, always 0: the 1 of a
 * RISC-V distance */
static long
unheld(const TabInstr *in, const TabFormat *fmt, int operand)
{
	const TabFieldVal *fv = in->enc.fields.vals;
	int i, k, low = 31;

	for (i = 0; i < in->enc.fields.nvals; i++)
		if (fv[i].is_operand && fv[i].operand == operand + 1)
			for (k = 0; k < fmt->fields[fv[i].field].nparts; k++)
				if (fmt->fields[fv[i].field].part[k].lo < low)
					low = fmt->fields[fv[i].field].part[k].lo;
	return (1L << low) - 1;
}

/* what the fields of an operand hold: a register's number, a number, or a
 * target's distance - in its range, or an error, never its low bits alone.
 * A symbol the linker places is 0 and a relocation. */
static long
fieldvalue(const TabInstr *in, const TabFormat *fmt, const Operand *op, int operand,
	const unsigned char *codebuf, long thisoff, int lineno)
{
	const char *label = op->u.label;
	const Sym *s;
	IsaRole role;
	long v, lo, hi;

	if (op->kind == OP_REG)
		return g_arch->regs[op->u.reg].enc;
	if (op->kind == OP_IMM || (op->kind == OP_LABEL && op->sublabel[0])) {
		v = op->kind == OP_IMM ? op->u.imm :
			codebuf ? labeldiff(label, op->sublabel, op->addend, lineno) : 0;
		if (rolerange(in, operand, &lo, &hi) && (v < lo || v > hi))
			die(lineno, "%s %s: %ld is out of range (%ld to %ld)",
				g_arch->name, in->mnemonic, v, lo, hi);
		return v;
	}
	if (op->kind != OP_LABEL)
		die(lineno, "internal: unexpected kind of operand %d of '%s'", operand + 1, in->mnemonic);
	if (op->part)
		die(lineno, "%s %s: a byte of the address of '%s' does not go in a field",
			g_arch->name, in->mnemonic, label);

	isa_role(g_arch->roles, g_arch->nroles, in->argv[operand], &role);
	s = findsym(label);
	if (role.kind == ROLE_REL && s && s->defined && s->section == Obj6Code) {
		v = s->offset + op->addend - thisoff;
		if (v & unheld(in, fmt, operand))
			die(lineno, "%s %s: '%s' is at an odd distance (%ld)", g_arch->name, in->mnemonic, label, v);
		if (rolerange(in, operand, &lo, &hi) && (v < lo || v > hi))
			die(lineno, "%s %s: '%s' is %ld bytes away, out of reach", g_arch->name, in->mnemonic, label, v);
		return v;
	}
	if (in->reloc == NULL || in->reloc_operand != operand + 1)
		die(lineno, "%s %s: takes no symbol ('%s'): it has no relocation for one",
			g_arch->name, in->mnemonic, label);
	if (codebuf)
		fieldreloc(in, op, thisoff, fmt->bits / 8, lineno);
	return 0;
}

static long
walkfields(const TabInstr *in, const Operand *ops, unsigned char *codebuf, long thisoff, int lineno)
{
	const TabFormat *fmt = findformat(in->enc.fields.format);
	long value[MaxOperands];
	unsigned word = 0;
	int shift[32], i, off = 0;

	if (!fmt)
		die(lineno, "internal: format '%s' not found", in->enc.fields.format);
	/* fields[] is declared from the top of the word down */
	for (i = fmt->nfields - 1; i >= 0; i--) {
		shift[i] = off;
		off += fmt->fields[i].width;
	}
	for (i = 0; i < in->nargs; i++)
		value[i] = fieldvalue(in, fmt, &ops[i], i, codebuf, thisoff, lineno);
	for (i = 0; i < in->enc.fields.nvals; i++) {
		const TabFieldVal *fv = &in->enc.fields.vals[i];

		word |= (fv->is_operand ? isa_field_bits(&fmt->fields[fv->field], value[fv->operand - 1])
			: fv->literal) << shift[fv->field];
	}

	if (codebuf) {
		codebuf[thisoff + 0] = (unsigned char)(word);
		codebuf[thisoff + 1] = (unsigned char)(word >> 8);
		codebuf[thisoff + 2] = (unsigned char)(word >> 16);
		codebuf[thisoff + 3] = (unsigned char)(word >> 24);
	}
	return fmt->bits / 8;
}

static long
instrlength(const TabInstr *in, const Operand *ops)
{
	if (in->style == TAB_ENC_FIELDS) {
		const TabFormat *fmt = findformat(in->enc.fields.format);

		if (!fmt)
			die(0, "internal: format '%s' not found", in->enc.fields.format);
		return fmt->bits / 8;
	}
	return walk(in, ops, NULL, 0, 0, 0);
}

/*
 * Branch relaxation (.RELAX in the table): after a pass 1 that laid
 * every jump out in its long form, a jump to a label of this file's
 * .text whose short form reaches it is rewritten to the short form; the
 * caller then lays the code out again. A shortened jump only brings
 * every other one's target closer, so whatever reached still reaches.
 * Returns how many it shortened.
 */
static int
relax(Stmt *stmts, int nstmts, const long *insnoff)
{
	int i, k, n = 0;

	for (i = 0; i < nstmts; i++) {
		Stmt *st = &stmts[i];
		const TabInstr *in;
		const Sym *t;
		char longform[sizeof st->mnemonic];
		long len, d;

		/* the target is the last operand (`jp x`, `jp nz,x`) */
		if (st->kind != STMT_INSN || st->norelax || st->noperands < 1 ||
		    st->operands[st->noperands - 1].kind != OP_LABEL ||
		    st->operands[st->noperands - 1].sublabel[0])
			continue;
		for (k = 0; k < g_arch->nrelax; k++)
			if (!strcmp(st->mnemonic, g_arch->relax[k].longform))
				break;
		if (k == g_arch->nrelax)
			continue;
		t = findsym(st->operands[st->noperands - 1].u.label);
		if (t == NULL || !t->defined || t->section != Obj6Code)
			continue;
		strcpy(longform, st->mnemonic);
		strncpy(st->mnemonic, g_arch->relax[k].shortform, sizeof st->mnemonic - 1);
		in = matchinstr(st);
		len = in != NULL ? instrlength(in, st->operands) : 0;
		d = t->offset + st->operands[st->noperands - 1].addend - (insnoff[i] + len);
		if (in == NULL || d < -128 || d > 127) {
			strcpy(st->mnemonic, longform);
			continue;
		}
		n++;
	}
	return n;
}

/*
 * A conditional branch may reach less than the body of a long `if` (4 KiB
 * on RISC-V): one whose label of this file is further becomes, as in GNU
 * as, the opposite branch over a jump (.FAR in the table). far[i] is the
 * length of the two, 0 for the others; the caller then lays the code out
 * again, until none is added (code only grows, so one marked stays needed).
 * Returns how many it marked.
 */
static const TabFar *
findfar(const Stmt *st)
{
	int i;

	if (st->noperands < 1 || st->operands[st->noperands - 1].kind != OP_LABEL)
		return NULL;
	for (i = 0; i < g_arch->nfar; i++)
		if (!strcmp(g_arch->far[i].branch, st->mnemonic))
			return &g_arch->far[i];
	return NULL;
}

/* the two instructions of a far branch, in opp and jump, and their records */
static void
farparts(const Stmt *st, Stmt *opp, Stmt *jump, const TabInstr **oppin, const TabInstr **jumpin)
{
	const TabFar *f = findfar(st);
	int r;

	*opp = *st;
	strncpy(opp->mnemonic, f->opposite, sizeof opp->mnemonic - 1);
	*jump = *st;
	strncpy(jump->mnemonic, f->jump, sizeof jump->mnemonic - 1);
	jump->noperands = 0;
	if (f->reg != NULL) {
		for (r = 0; r < g_arch->nregs && strcmp(g_arch->regs[r].name, f->reg) != 0; r++)
			;
		memset(&jump->operands[0], 0, sizeof jump->operands[0]);
		jump->operands[0].kind = OP_REG;
		jump->operands[0].u.reg = r;
		jump->noperands = 1;
	}
	jump->operands[jump->noperands++] = st->operands[st->noperands - 1];
	*oppin = matchinstr(opp);
	*jumpin = matchinstr(jump);
	if (*oppin == NULL || *jumpin == NULL)
		die(st->lineno, "internal: .FAR of '%s' matches no instruction", st->mnemonic);
}

static int
growbranches(const Stmt *stmts, int nstmts, const TabInstr *const *matched, const long *insnoff, long *far)
{
	int i, n = 0;

	for (i = 0; i < nstmts; i++) {
		const Operand *op;
		const TabInstr *oppin, *jumpin;
		const Sym *t;
		Stmt opp, jump;
		long d, lo, hi;

		if (stmts[i].kind != STMT_INSN || far[i] || findfar(&stmts[i]) == NULL)
			continue;
		op = &stmts[i].operands[stmts[i].noperands - 1];
		t = findsym(op->u.label);
		if (t == NULL || !t->defined || t->section != Obj6Code)
			continue;
		d = t->offset + op->addend - insnoff[i];
		if (!rolerange(matched[i], stmts[i].noperands - 1, &lo, &hi) || (d >= lo && d <= hi))
			continue;
		farparts(&stmts[i], &opp, &jump, &oppin, &jumpin);
		far[i] = instrlength(oppin, opp.operands) + instrlength(jumpin, jump.operands);
		n++;
	}
	return n;
}

static void
farbranch(const Stmt *st, unsigned char *codebuf, long off, long len)
{
	const TabInstr *oppin, *jumpin;
	Stmt opp, jump;
	Operand *target;

	farparts(st, &opp, &jump, &oppin, &jumpin);
	target = &opp.operands[opp.noperands - 1];
	target->kind = OP_IMM;		/* over the jump */
	target->u.imm = len;
	off += walkfields(oppin, opp.operands, codebuf, off, st->lineno);
	walkfields(jumpin, jump.operands, codebuf, off, st->lineno);
}

/* The next multiple of n at or after off. n is a positive power of two
 * for .align; the modulo form is the same result. */
static long
alignup(long off, long n)
{
	long r;

	if (n <= 1)
		return off;
	r = off % n;
	return r == 0 ? off : off + (n - r);
}

long
as_encode(Stmt *stmts, int nstmts, const TabArchitecture *arch,
	unsigned char *codebuf, long codecap,
	unsigned char *databuf, long datacap, long *datalen, long *bsslen,
	unsigned char *initbuf, long initcap, long *initlen,
	unsigned char *finibuf, long finicap, long *finilen,
	unsigned char *rodatabuf, long rodatacap, long *rodatalen,
	Obj6Sym *syms, int maxsyms, int *nsyms, Obj6Reloc *relocs, int maxrelocs, int *nrelocs,
	Obj6Line *lines, int maxlines, int *nlines)
{
	long *lens, *insnoff;
	long *far;
	const TabInstr **matched;
	enum { NSec = Obj6Rodata + 1 };
	static const char *secname[NSec] = { "code", "data", "bss", "init_array", "fini_array", "rodata" };
	unsigned char *secbuf[NSec];
	long seccap[NSec], secoff[NSec];
	int s;
	int i, round;

	externaliases(stmts, nstmts);
	if (nlines)
		*nlines = 0;

	secbuf[Obj6Code] = codebuf; seccap[Obj6Code] = codecap;
	secbuf[Obj6Data] = databuf; seccap[Obj6Data] = datacap;
	secbuf[Obj6Bss] = NULL; seccap[Obj6Bss] = LONG_MAX;
	secbuf[Obj6Init] = initbuf; seccap[Obj6Init] = initcap;
	secbuf[Obj6Fini] = finibuf; seccap[Obj6Fini] = finicap;
	secbuf[Obj6Rodata] = rodatabuf; seccap[Obj6Rodata] = rodatacap;
	g_arch = arch;
	if (!g_syms)
		g_syms = malloc(sizeof(Sym) * MaxSyms);
	if (!g_relocs)
		g_relocs = malloc(sizeof(Obj6Reloc) * MaxRelocs);
	if (!g_syms || !g_relocs)
		die(0, "out of memory");
	g_nsyms = 0;
	g_nrelocs = 0;
	pairreloc = NULL;
	g_ndvals = 0;
	g_ddepth = 0;

	lens = malloc(sizeof(long) * (size_t)nstmts);
	matched = malloc(sizeof(const TabInstr *) * (size_t)nstmts);
	insnoff = malloc(sizeof(long) * (size_t)nstmts);
	far = calloc((size_t)nstmts + 1, sizeof *far);
	if (!lens || !matched || !insnoff || !far) {
		fprintf(stderr, "alef-as: out of memory\n");
		exit(1);
	}

	/*
	 * pass 1: match every instruction, compute lengths, resolve every
	 * label's (section, offset), copy every literal .byte/.ascii
	 * payload directly into its own section's buffer (a literal has
	 * no forward reference to defer - unlike an instruction, which
	 * may jump/call/movabs to a label not seen yet), apply .globl.
	 */
	for (round = 0; ; round++) {
	/* another round lays the code out again after relax(), growbranches() */
	g_nsyms = 0;
	g_nrelocs = 0;
	if (nlines)
		*nlines = 0;
	for (s = 0; s < NSec; s++)
		secoff[s] = 0;
	for (i = 0; i < nstmts; i++) {
		Stmt *st = &stmts[i];

		insnoff[i] = secoff[Obj6Code];
		if (st->kind == STMT_GLOBL) {
			internsym(st->label)->global = 1;
			continue;
		}
		if (st->kind == STMT_WEAK) {
			internsym(st->label)->weak = 1;
			continue;
		}
		if (st->kind == STMT_SET)
			continue;	/* after the last round: setaliases() */

		if (st->label[0]) {
			Sym *sym = internsym(st->label);
			if (sym->defined)
				die(st->lineno, "label '%s' redefined", st->label);
			sym->offset = secoff[st->section];
			if (st->kind == STMT_LABEL)
				sym->offset += st->labeladd;
			sym->section = st->section;
			sym->defined = 1;
		}
		if (st->kind == STMT_LABEL)
			continue;

		if (st->kind == STMT_ALIGN || st->kind == STMT_SPACE) {
			long *off = &secoff[st->section];
			long old = *off;

			if (st->kind == STMT_SPACE && st->quadtarget[0]) {
				/* a size counted from the place itself */
				long v;

				g_dlayout = 1;
				if (!deferredvalue(st->quadtarget, &v))
					die(st->lineno, ".ds: no size");
				g_dlayout = 0;
				if (v < 0)
					die(st->lineno, ".ds: %ld bytes - the code is already past that place", v);
				st->amount = v;
			}
			if (st->kind == STMT_ALIGN)
				*off = alignup(*off, st->amount);
			else
				*off += st->amount;
			if (*off < old)
				die(st->lineno, "section size overflow");
			if (secbuf[st->section] != NULL) {
				if (*off > seccap[st->section])
					die(st->lineno, "%s section exceeds buffer capacity (%ld)",
						secname[st->section], seccap[st->section]);
				memset(secbuf[st->section] + old, st->bytes[0],
					(size_t)(*off - old));
			}
			continue;
		}

		if (st->kind == STMT_ORG) {
			long *off = &secoff[st->section];
			long old = *off;

			if (st->amount < old)
				die(st->lineno, ".org 0x%lx moves back: the %s section is already at 0x%lx",
					st->amount, secname[st->section], old);
			*off = st->amount;
			if (secbuf[st->section] != NULL) {
				if (*off > seccap[st->section])
					die(st->lineno, "%s section exceeds buffer capacity (%ld)",
						secname[st->section], seccap[st->section]);
				memset(secbuf[st->section] + old, st->bytes[0], (size_t)(*off - old));
			}
			continue;
		}

		if (st->kind == STMT_SIZE) {
			Sym *sym = findsym(st->quadtarget);

			/* of a name defined before it in its section; else
			 * skipped, as any other .size */
			if (sym != NULL && sym->defined && sym->section == st->section)
				sym->size = secoff[st->section] - sym->offset;
			continue;
		}

		if (st->kind == STMT_LOC) {
			if (lines) {
				if (*nlines >= maxlines)
					die(st->lineno, "too many .loc directives (max %d)", maxlines);
				lines[*nlines].offset = secoff[Obj6Code];
				lines[*nlines].srcline = (int)st->srcline;
				(*nlines)++;
			}
			continue;
		}

		if (st->kind == STMT_DIFF) {
			long *off = &secoff[st->section];

			if (st->section == Obj6Bss)
				die(st->lineno, "initialized bytes are not allowed in .bss; use .zero or .space");
			if (*off + st->amount > seccap[st->section])
				die(st->lineno, "%s section exceeds buffer capacity (%ld)",
					secname[st->section], seccap[st->section]);
			st->diffoff = *off;
			memset(secbuf[st->section] + *off, 0, (size_t)st->amount);
			*off += st->amount;
			continue;
		}

		if (st->kind == STMT_BYTES) {
			long *off = &secoff[st->section];

			if (st->section == Obj6Bss)
				die(st->lineno, "initialized bytes are not allowed in .bss; use .zero or .space");
			if (*off + st->nbytes > seccap[st->section])
				die(st->lineno, "%s section exceeds buffer capacity (%ld)",
					secname[st->section], seccap[st->section]);
			memcpy(secbuf[st->section] + *off, st->bytes, (size_t)st->nbytes);
			*off += st->nbytes;
			continue;
		}

		if (st->kind == STMT_WORD || st->kind == STMT_QUAD) {
			/*
			 * A symbol ADDRESS slot - unlike .byte, the value is
			 * never a literal this file knows; always a relocation,
			 * even for a symbol this same file defines (same
			 * reasoning as TOK_IMM's own label case: an absolute
			 * address isn't known until alef-ld places sections).
			 * Placeholder zero bytes now, relocation queued at the
			 * same position.
			 */
			int size = st->kind == STMT_WORD ? 2 : 8;
			long *off = &secoff[st->section];

			if (st->section == Obj6Bss)
				die(st->lineno, "symbol addresses are not allowed in .bss");
			if (*off + size > seccap[st->section])
				die(st->lineno, "%s section exceeds buffer capacity (%ld)",
					secname[st->section], seccap[st->section]);
			memset(secbuf[st->section] + *off, 0, (size_t)size);
			if (g_nrelocs >= MaxRelocs)
				die(st->lineno, "too many external references (max %d)", MaxRelocs);
			strncpy(g_relocs[g_nrelocs].name, st->quadtarget, sizeof g_relocs[g_nrelocs].name - 1);
			g_relocs[g_nrelocs].name[sizeof g_relocs[g_nrelocs].name - 1] = '\0';
			g_relocs[g_nrelocs].section = st->section;
			g_relocs[g_nrelocs].type = size == 2 ? RelAbs16 : RelAbs64;
			g_relocs[g_nrelocs].offset = *off;
			g_relocs[g_nrelocs].addend = st->quadaddend;
			g_nrelocs++;
			*off += size;
			continue;
		}

		/* STMT_INSN */
		if (st->section != Obj6Code)
			die(st->lineno, "instructions are only allowed in .text");
		if ((st->att || st->noperands == 0) && round == 0)
			attx87(st);
		matched[i] = matchinstr(st);
		if (!matched[i] && st->att)
			matched[i] = matchinstr_att(st);
		/* each processor is its own table (8080, z80, ez80, ...): name it */
		if (!matched[i] && !hasmnemonic(st->mnemonic))
			die(st->lineno, "'%s' is not an instruction of %s",
				st->mnemonic, g_arch->name);
		if (!matched[i])
			die(st->lineno, "no encoding for '%s' with %d operand%s of this shape on %s",
				st->mnemonic, st->noperands, st->noperands == 1 ? "" : "s", g_arch->name);
		lens[i] = far[i] ? far[i] : instrlength(matched[i], st->operands);
		secoff[Obj6Code] += lens[i];
	}

	if (growbranches(stmts, nstmts, matched, insnoff, far) > 0)
		continue;
	if (round > 0 || g_arch->nrelax == 0 || relax(stmts, nstmts, insnoff) == 0)
		break;
	}
	if (secoff[Obj6Code] > codecap)
		die(0, "encoded program (%ld bytes) exceeds buffer capacity (%ld)", secoff[Obj6Code], codecap);
	setaliases(stmts, nstmts);

	/*
	 * pass 2: re-emit every INSTRUCTION only, every label now
	 * resolved. Mirrors pass 1's own code-offset progression exactly
	 * (STMT_BYTES-in-.text already has its final bytes from pass 1 -
	 * this just has to advance `off` past them the same way, not
	 * rewrite them) so `off` lands each instruction at the identical
	 * spot pass 1 already computed lengths/label offsets against.
	 */
	{
		long off = 0;

		for (i = 0; i < nstmts; i++) {
			Stmt *st = &stmts[i];

			if (st->kind == STMT_INSN) {
				if (far[i])
					farbranch(st, codebuf, off, far[i]);
				else if (matched[i]->style == TAB_ENC_FIELDS)
					walkfields(matched[i], st->operands, codebuf, off, st->lineno);
				else
					walk(matched[i], st->operands, codebuf, off, lens[i], st->lineno);
				off += lens[i];
			} else if (st->kind == STMT_BYTES && st->section == Obj6Code) {
				off += st->nbytes;
			} else if ((st->kind == STMT_WORD || st->kind == STMT_QUAD) &&
			           st->section == Obj6Code) {
				off += st->kind == STMT_WORD ? 2 : 8;
			} else if ((st->kind == STMT_ALIGN || st->kind == STMT_SPACE) &&
			           st->section == Obj6Code) {
				if (st->kind == STMT_ALIGN)
					off = alignup(off, st->amount);
				else
					off += st->amount;
			} else if (st->kind == STMT_DIFF && st->section == Obj6Code) {
				off += st->amount;
			} else if (st->kind == STMT_ORG && st->section == Obj6Code) {
				off = st->amount;
			}
		}
	}

	/* the label differences of .db/.dw, now that every label is placed */
	for (i = 0; i < nstmts; i++) {
		Stmt *st = &stmts[i];
		long v;

		if (st->kind != STMT_DIFF)
			continue;
		v = labeldiff(st->quadtarget, st->quadsub, st->quadaddend, st->lineno);
		if (st->amount == 1 && (v < -128 || v > 255))
			die(st->lineno, "'%s-%s' is %ld, not a byte", st->quadtarget, st->quadsub, v);
		secbuf[st->section][st->diffoff] = (unsigned char)v;
		if (st->amount == 2)
			secbuf[st->section][st->diffoff + 1] = (unsigned char)(v >> 8);
	}

	free(lens);
	free(matched);
	free(insnoff);
	free(far);

	for (i = 0; i < g_nsyms; i++) {
		if (g_syms[i].global && !g_syms[i].defined)
			die(0, "'.globl %s' but '%s' is never defined in this file",
				g_syms[i].name, g_syms[i].name);
		/* a weak definition is a global one; a weak reference stays
		 * an ordinary undefined one */
		if (g_syms[i].weak && g_syms[i].defined)
			g_syms[i].global = 1;
		else
			g_syms[i].weak = 0;
	}

	if (g_nsyms > maxsyms)
		die(0, "too many labels (%d, max %d)", g_nsyms, maxsyms);
	for (i = 0; i < g_nsyms; i++) {
		strncpy(syms[i].name, g_syms[i].name, sizeof syms[i].name - 1);
		syms[i].name[sizeof syms[i].name - 1] = '\0';
		syms[i].section = g_syms[i].section;
		syms[i].global = g_syms[i].global;
		syms[i].weak = g_syms[i].weak;
		syms[i].offset = g_syms[i].offset;
		syms[i].size = g_syms[i].size;
	}
	*nsyms = g_nsyms;

	if (g_nrelocs > maxrelocs)
		die(0, "too many external references (%d, max %d)", g_nrelocs, maxrelocs);
	memcpy(relocs, g_relocs, sizeof(Obj6Reloc) * (size_t)g_nrelocs);
	*nrelocs = g_nrelocs;

	*datalen = secoff[Obj6Data];
	*bsslen = secoff[Obj6Bss];
	*initlen = secoff[Obj6Init];
	*finilen = secoff[Obj6Fini];
	*rodatalen = secoff[Obj6Rodata];
	return secoff[Obj6Code];
}
